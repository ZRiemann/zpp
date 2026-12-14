#include "report.h"
#include "provenance.h"

#include <charconv>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace sse_test {
namespace {
constexpr auto schema = "sse-v1";
constexpr std::string_view header =
    "schema,scenario,metrics,epoch_s,version,commit,tree,compiler,build,cpu,"
    "dataset_hash,config_hash,rounds,timed_bytes,timed_events,median_s,"
    "events_s,mib_s,ns_event,cold_allocs,warm_allocs,checksum,overhead_pct,"
    "events,zero_copy_events,zero_copy_data_events,payload_bytes,"
    "zero_copy_payload_bytes,copied_payload_bytes,fragmented_lines,"
    "fragmented_events,multiline_events,utf8_repairs,event_hit,data_hit,"
    "byte_hit,copy_amplification";

std::vector<std::string> split(std::string_view line) {
  std::vector<std::string> cells;
  for (;;) {
    auto comma = line.find(',');
    cells.emplace_back(line.substr(0, comma));
    if (comma == line.npos)
      return cells;
    line.remove_prefix(comma + 1);
  }
}

std::string cpu_model() {
  std::ifstream file("/proc/cpuinfo");
  std::string line;
  while (std::getline(file, line)) {
    if (line.starts_with("model name") && line.find(':') != line.npos) {
      line.erase(0, line.find(':') + 1);
      line.erase(0, line.find_first_not_of(" \t"));
      // Keep the v1 format single-line with no quoted fields.
      for (auto &c : line)
        if (c == ',' || c == '"' || c == '\r')
          c = ' ';
      return line;
    }
  }
  return SSE_CPU;
}

std::string ratio(double value, double divisor) {
  if (!divisor)
    return "N/A";
  std::ostringstream out;
  out << std::setprecision(9) << value / divisor;
  return out.str();
}

row describe(const result &r, bool enabled) {
  static const auto cpu = cpu_model();
  static const auto stamp = std::to_string(
      std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
  const auto &t = enabled ? r.on : r.off;
  const auto &m = r.stats;
  auto seconds = t.seconds * r.rounds;
  using std::to_string;
  return {
      {"schema", schema},
      {"scenario", r.name},
      {"metrics", enabled ? "on" : "off"},
      {"epoch_s", stamp},
      {"version", SSE_VERSION},
      {"commit", SSE_REVISION},
      {"tree", SSE_STATE},
      {"compiler", SSE_COMPILER},
      {"build", SSE_BUILD},
      {"cpu", cpu},
      {"dataset_hash", to_string(r.dataset)},
      {"config_hash", to_string(r.config)},
      {"rounds", to_string(r.rounds)},
      {"timed_bytes", to_string(t.bytes)},
      {"timed_events", to_string(t.events)},
      {"median_s", ratio(t.seconds, 1)},
      {"events_s", ratio(t.events, seconds)},
      {"mib_s", ratio(t.bytes, 1048576 * seconds)},
      {"ns_event", ratio(1e9 * seconds, t.events)},
      {"cold_allocs", to_string(t.cold)},
      {"warm_allocs", to_string(t.warm)},
      {"checksum", to_string(t.checksum)},
      {"overhead_pct",
       enabled ? ratio(100 * (r.on.seconds - r.off.seconds), r.off.seconds)
               : "N/A"},
      {"events", to_string(m.events)},
      {"zero_copy_events", to_string(m.zero_copy_events)},
      {"zero_copy_data_events", to_string(m.zero_copy_data_events)},
      {"payload_bytes", to_string(m.payload_bytes)},
      {"zero_copy_payload_bytes", to_string(m.zero_copy_payload_bytes)},
      {"copied_payload_bytes", to_string(m.copied_payload_bytes)},
      {"fragmented_lines", to_string(m.fragmented_lines)},
      {"fragmented_events", to_string(m.fragmented_events)},
      {"multiline_events", to_string(m.multiline_events)},
      {"utf8_repairs", to_string(m.utf8_repairs)},
      {"event_hit", ratio(m.zero_copy_events, m.events)},
      {"data_hit", ratio(m.zero_copy_data_events, m.events)},
      {"byte_hit", ratio(m.zero_copy_payload_bytes, m.payload_bytes)},
      {"copy_amplification", ratio(m.copied_payload_bytes, m.payload_bytes)}};
}

double number(const std::string &text) {
  double value{};
  auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
  if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() ||
      !std::isfinite(value))
    throw std::runtime_error("invalid baseline number");
  return value;
}

void compare(std::ostream &terminal, const row &current,
             const baseline &previous) {
  const auto key = std::pair{current.at("scenario"), current.at("metrics")};
  auto found = previous.find(key);
  terminal << key.first << ' ' << key.second;
  if (found == previous.end()) {
    terminal << " NO BASELINE\n";
    return;
  }
  const auto &old = found->second;
  if (old.at("dataset_hash") != current.at("dataset_hash") ||
      old.at("config_hash") != current.at("config_hash")) {
    terminal << " INCOMPARABLE dataset or configuration changed\n";
    return;
  }
  for (auto field : {"compiler", "build", "cpu"})
    if (old.at(field) != current.at(field))
      terminal << " WARNING " << field << " changed";
  const bool throughput = current.at("ns_event") == "N/A";
  const auto field = throughput ? "mib_s" : "ns_event";
  double before = number(old.at(field)), after = number(current.at(field));
  terminal << ' ' << field << ' ' << before << " -> " << after
           << " delta=" << after - before
           << " change_pct=" << ratio(100 * (after - before), before);
  if (throughput ? after < before : after > before)
    terminal << " WARNING regression";
  for (auto k : {"cold_allocs", "warm_allocs", "event_hit", "data_hit",
                 "byte_hit", "copy_amplification"}) {
    if (old.at(k) != current.at(k))
      terminal << ' ' << k << '=' << old.at(k) << "->" << current.at(k);
  }
  terminal << '\n';
}
} // namespace

baseline read_baseline(const fs::path &file) {
  std::ifstream in(file);
  std::string line;
  auto read_line = [&] {
    if (!std::getline(in, line))
      return false;
    if (line.ends_with('\r'))
      line.pop_back();
    return true;
  };
  if (!read_line() || line != header)
    throw std::runtime_error(file.string() + ":1: unsupported CSV header");
  const auto names = split(header);
  baseline previous;
  std::size_t n = 1;
  while (read_line()) {
    ++n;
    auto cells = split(line);
    auto error =
        file.string() + ":" + std::to_string(n) + ": invalid baseline row";
    if (cells.size() != names.size() || cells[0] != schema ||
        cells[1].empty() || (cells[2] != "on" && cells[2] != "off"))
      throw std::runtime_error(error);
    row record;
    for (std::size_t i = 0; i < names.size(); ++i)
      record.emplace(names[i], cells[i]);
    if (!previous.emplace(std::pair{cells[1], cells[2]}, std::move(record))
             .second)
      throw std::runtime_error(error);
  }
  if (previous.empty() || in.bad())
    throw std::runtime_error(file.string() + ": missing baseline data");
  return previous;
}

void report(std::ostream &terminal, const std::vector<result> &results,
            const fs::path &output, const baseline &previous) {
  std::vector<row> rows;
  for (const auto &r : results) {
    rows.push_back(describe(r, false));
    rows.push_back(describe(r, true));
  }
  terminal << "Performance and allocations\n";
  auto performance = [&](auto name, auto mode, auto events, auto throughput,
                         auto latency, auto cold, auto warm, auto overhead) {
    terminal << std::left << std::setw(28) << name << std::setw(8) << mode
             << std::right << std::setw(16) << events << std::setw(16)
             << throughput << std::setw(16) << latency << std::setw(7) << cold
             << std::setw(8) << warm << std::setw(18) << overhead << '\n';
  };
  performance("scenario", "metrics", "events/s", "MiB/s", "ns/event", "cold",
              "warm", "overhead_pct");
  for (const auto &v : rows)
    performance(v.at("scenario"), v.at("metrics"), v.at("events_s"),
                v.at("mib_s"), v.at("ns_event"), v.at("cold_allocs"),
                v.at("warm_allocs"), v.at("overhead_pct"));
  terminal << "Single replay\n";
  constexpr const char *columns[]{"event_hit",
                                  "data_hit",
                                  "byte_hit",
                                  "copy_amplification",
                                  "copied_payload_bytes",
                                  "fragmented_lines",
                                  "fragmented_events",
                                  "multiline_events",
                                  "utf8_repairs"};
  terminal << std::left << std::setw(28) << "scenario" << std::right;
  for (auto title : {"event_hit", "data_hit", "byte_hit", "copy_amp", "copied",
                     "split_lines", "split_events", "multiline", "repairs"})
    terminal << std::setw(15) << title;
  terminal << '\n';
  for (const auto &v : rows) {
    if (v.at("metrics") == "off")
      continue;
    terminal << std::left << std::setw(28) << v.at("scenario") << std::right;
    for (auto field : columns)
      terminal << std::setw(15) << v.at(field);
    terminal << '\n';
  }
  if (!previous.empty()) {
    terminal << "Comparison\n";
    for (const auto &v : rows)
      compare(terminal, v, previous);
  }
  if (!output.empty()) {
    std::ofstream out(output);
    out << header << '\n';
    const auto fields = split(header);
    for (const auto &v : rows) {
      for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i)
          out << ',';
        out << v.at(fields[i]);
      }
      out << '\n';
    }
    out.close();
    if (!out)
      throw std::runtime_error("failed to write " + output.string());
  }
}
} // namespace sse_test
