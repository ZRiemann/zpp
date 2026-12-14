#include "generator.h"
#include "report.h"
#include <zpp/web/sse/parser.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace {
using namespace sse_test;
using namespace z::web::sse;
using clock_type = std::chrono::steady_clock;

struct options {
  bool list{}, verify_only{};
  std::string name;
  fs::path input, output, compare;
  std::size_t rounds{5};
};

void help() {
  std::cout
      << R"(Offline SSE benchmark (C++20, build with SSE and tests enabled)
  --list                 List scenarios
  --scenario NAME        Select a full name or unique status suffix
  --input FILE           Load a standalone scenario instead of discovery
  --verify               Validate events and storage without timing
  --rounds N             Median over N rounds (default 5)
  --output FILE          Write a versioned CSV
  --compare FILE         Compare with a previous CSV
  --help                 Show this help
Examples:
  zpp_sse_benchmark --scenario ideal --verify
  zpp_sse_benchmark --output baseline.csv
  zpp_sse_benchmark --compare baseline.csv --output current.csv
)";
}

options parse(int argc, char **argv) {
  options args;
  for (int i = 1; i < argc; ++i) {
    const std::string_view key = argv[i];
    if (key == "--list")
      args.list = true;
    else if (key == "--verify")
      args.verify_only = true;
    else {
      if (++i == argc || !*argv[i] ||
          std::string_view(argv[i]).starts_with("--"))
        throw std::runtime_error("missing argument for " + std::string(key));
      const std::string_view value = argv[i];
      if (key == "--input")
        args.input = value;
      else if (key == "--scenario")
        args.name = value;
      else if (key == "--compare")
        args.compare = value;
      else if (key == "--output")
        args.output = value;
      else if (key == "--rounds") {
        auto parsed = std::from_chars(value.data(), value.data() + value.size(),
                                      args.rounds);
        if (parsed.ec != std::errc{} ||
            parsed.ptr != value.data() + value.size() || !args.rounds ||
            args.rounds > 10000)
          throw std::runtime_error("rounds must be in [1,10000]");
      } else
        throw std::runtime_error("unknown option " + std::string(key));
    }
  }
  if (!args.input.empty() && !args.name.empty())
    throw std::runtime_error("choose --input or --scenario");
  if ((args.list || args.verify_only) &&
      (!args.output.empty() || !args.compare.empty()))
    throw std::runtime_error("CSV requires a timed run");
  if (!args.compare.empty() && fs::exists(args.output) &&
      fs::equivalent(args.compare, args.output))
    throw std::runtime_error("output would overwrite the baseline");
  return args;
}

std::vector<scenario> select(const options &args) {
  if (!args.input.empty())
    return {load_scenario(args.input)};
  auto all = discover();
  if (args.name.empty())
    return all;
  for (const auto &s : all)
    if (s.name == args.name)
      return {s};
  std::erase_if(all, [&](const scenario &s) {
    return !s.name.ends_with("-" + args.name);
  });
  if (all.size() != 1)
    throw std::runtime_error("unknown or ambiguous scenario " + args.name);
  return all;
}

z::err_t consume(const event_view &ev, void *context) {
  auto &out = *static_cast<measurement *>(context);
  ++out.events;
  out.checksum +=
      ev.data.size() +
      (ev.data.empty() ? 0 : static_cast<unsigned char>(ev.data.front()));
  return z::ERR_OK;
}

measurement measure(const scenario &s, const generator &input,
                    std::size_t rounds, bool enabled) {
  measurement out;
  metrics stats;
  parser decoder;
  if (enabled)
    decoder.set_metrics(&stats);
  decoder.set_event_callback(consume, &out);
  auto replay = [&] {
    for (std::size_t i = 0; i < input.chunks(); ++i) {
      if (decoder.feed(input.chunk(i)) != z::ERR_OK)
        throw std::runtime_error("feed failed");
    }
    decoder.reset();
  };
  auto before = allocations();
  replay();
  out.cold = allocations() - before;
  if (s.expected_allocations && out.cold != *s.expected_allocations)
    throw std::runtime_error("unexpected cold allocations");
  replay();
  stats.reset();
  out.events = out.checksum = 0;
  constexpr std::size_t minimum = 4 * 1024 * 1024;
  const auto repeats = 1 + (minimum - 1) / input.bytes();
  std::vector<double> times(rounds);
  before = allocations();
  for (auto &time : times) {
    auto start = clock_type::now();
    for (std::size_t i = 0; i < repeats; ++i)
      replay();
    time = std::chrono::duration<double>(clock_type::now() - start).count();
  }
  out.warm = allocations() - before;
  if (s.expected_allocations == 0 && out.warm)
    throw std::runtime_error("unexpected timed allocations");
  if (out.events != s.expected_events * repeats * rounds ||
      (enabled && stats.events != out.events))
    throw std::runtime_error("timed callback count mismatch");
  std::ranges::sort(times);
  out.seconds = (times[(rounds - 1) / 2] + times[rounds / 2]) / 2;
  out.bytes = static_cast<std::uint64_t>(input.bytes()) * repeats * rounds;
  return out;
}
} // namespace

int main(int argc, char **argv) {
  const auto start = clock_type::now();
  try {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
      help();
      return 0;
    }
    auto args = parse(argc, argv);
    auto scenarios = select(args);
    if (!args.output.empty() && fs::exists(args.output)) {
      for (const auto &s : scenarios) {
        if (fs::equivalent(s.file, args.output) ||
            (!s.source.empty() && fs::equivalent(s.source, args.output)))
          throw std::runtime_error("output would overwrite an input file");
      }
    }
    if (args.list) {
      for (const auto &s : scenarios)
        std::cout << s.name << " " << s.file.filename().string() << '\n';
      return 0;
    }
    const auto previous =
        args.compare.empty() ? baseline{} : read_baseline(args.compare);
    std::vector<result> results;
    std::size_t failed = 0;
    for (const auto &s : scenarios) {
      try {
        generator input(s);
        auto stats = verify(s, input);
        if (args.verify_only) {
          std::cout << "PASS " << s.name << " events=" << stats.events
                    << " zero_copy=" << stats.zero_copy_events << '\n';
        } else {
          result r{s.name, input.hash(), s.config_hash, args.rounds, stats, {},
                   {}};
          r.off = measure(s, input, args.rounds, false);
          r.on = measure(s, input, args.rounds, true);
          if (r.off.checksum != r.on.checksum)
            throw std::runtime_error("checksum mismatch");
          results.push_back(r);
        }
      } catch (const std::exception &e) {
        ++failed;
        std::cerr << "FAIL " << s.name << " " << e.what() << '\n';
      }
    }
    if (!args.verify_only)
      report(std::cout, results, failed ? fs::path{} : args.output, previous);
    std::cout
        << "Passed " << scenarios.size() - failed << " Failed " << failed
        << " Elapsed "
        << std::chrono::duration<double>(clock_type::now() - start).count()
        << " s\n";
    return failed ? 1 : 0;
  } catch (const std::exception &e) {
    std::cerr << "SSE benchmark: " << e.what() << '\n';
    return 1;
  }
}
