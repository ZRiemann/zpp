#include "generator.h"
#include "report.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace sse_test;

namespace {
void check_invalid(const fs::path &path) {
  const std::string valid =
      read_file(fs::path(SSE_DATA_DIR) / "deepinfra-sse-payload-64.txt");
  auto reject = [&](const std::string &text) {
    std::ofstream(path) << text;
    try {
      generator input(load_scenario(path));
    } catch (const std::runtime_error &error) {
      if (!std::string_view(error.what()).starts_with(path.string() + ":"))
        throw;
      return;
    }
    throw std::runtime_error("invalid configuration accepted");
  };
  reject(valid + "unknown = x\n");
  reject(valid + "name = duplicate\n");
  reject(valid + "invalid_offset = 18446744073709551616\n");
  reject(valid + "invalid_offset = 72\n");
  reject("name = missing\nsource = no-such-data\n");
  const auto mode = valid.find("mode = whole");
  for (auto replacement :
       {"mode = fixed\nchunk_size = 0", "mode = explicit\nchunks = 71",
        "mode = explicit\nchunks = 73", "mode = explicit\nchunks = 72,",
        "mode = fixed\nchunk_size = -1"}) {
    auto text = valid;
    text.replace(mode, 12, replacement);
    reject(text);
  }
  fs::remove(path);
}

void check_csv(const fs::path &file) {
  std::ostringstream text;
  result r{"sample", 123, 456, 1, {}, {}, {}};
  r.off.seconds = r.on.seconds = 1;
  r.off.bytes = r.on.bytes = 1024;
  report(text, {r}, file, {});
  auto old = read_baseline(file);
  fs::remove(file);
  if (old.size() != 2 || old.at({"sample", "off"}).at("ns_event") != "N/A")
    throw std::runtime_error("CSV roundtrip failed");
  auto expect = [&](const char *message) {
    text.str("");
    report(text, {r}, {}, old);
    if (text.str().find(message) == std::string::npos)
      throw std::runtime_error("comparison failed");
  };
  expect("delta=0");
  ++r.config;
  expect("INCOMPARABLE");
  --r.config;
  ++r.dataset;
  expect("INCOMPARABLE");
}

void check_random(const scenario &s, const generator &input) {
  if (generator(s).hash() != input.hash())
    throw std::runtime_error(s.name + ": unstable random sequence");
}

void check_mixed_series(const std::vector<scenario> &all) {
  std::string control;
  for (std::size_t percent : {100, 99, 95, 50}) {
    const auto name = "deepinfra-mixed-" + std::to_string(percent);
    const auto spec = std::ranges::find(all, name, &scenario::name);
    if (spec == all.end() || spec->mode != chunk_mode::mixed ||
        spec->whole_percent != percent)
      throw std::runtime_error(name + ": missing or misconfigured scenario");
    const generator input(*spec);
    std::string wire;
    for (std::size_t i = 0; i < input.chunks(); ++i)
      wire.append(input.chunk(i));
    if (percent == 100)
      control = wire;
    if (wire != control || input.chunks() != 100 + (100 - percent))
      throw std::runtime_error(name + ": mixed replay differs from control");
  }
}
} // namespace
int main() {
  try {
    const auto temp =
        fs::temp_directory_path() /
        ("zpp-sse-" +
         std::to_string(
             std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(temp))
      throw std::runtime_error("cannot create temporary directory");
    check_invalid(temp / "invalid-scenario.tmp");
    check_csv(temp / "report-test.csv");
    fs::remove(temp);
    auto all = discover();
    if (all.size() < 27)
      throw std::runtime_error("missing standard scenarios");
    check_mixed_series(all);
    for (const auto &s : all) {
      generator input(s);
      std::size_t total = 0;
      for (std::size_t i = 0; i < input.chunks(); ++i) {
        const auto part = input.chunk(i);
        if (part.empty() || part.data() != input.chunk(0).data() + total)
          throw std::runtime_error(s.name + ": noncontiguous ranges");
        total += part.size();
      }
      if (total != s.expected_bytes)
        throw std::runtime_error(s.name + ": length mismatch");
      if (s.mode == chunk_mode::random)
        check_random(s, input);
      auto stats = verify(s, input);
      std::cout << s.name << " " << input.chunks() << " chunks, "
                << stats.events << " events, " << stats.zero_copy_events
                << " zero copy, " << stats.copied_payload_bytes
                << " copied, hash " << std::hex << input.hash() << std::dec
                << '\n';
    }
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
