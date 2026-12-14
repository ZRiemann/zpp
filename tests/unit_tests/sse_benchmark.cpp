#include "sse_sample.h"
#include <zpp/web/sse/sse.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace z::web::sse;

struct sink {
  std::size_t events{};
  std::size_t checksum{};
};

z::err_t consume(const event_view &ev, void *context) {
  auto &s = *static_cast<sink *>(context);
  ++s.events;
  s.checksum += ev.data.size() + static_cast<unsigned char>(ev.data.front());
  return z::ERR_OK;
}

using fragments = std::vector<std::string_view>;

double measure(std::string_view name, const fragments &parts,
               std::size_t events, bool enabled) {
  std::size_t bytes = 0;
  for (auto part : parts) {
    bytes += part.size();
  }
  const auto repeats = std::max<std::size_t>(1, (4 * 1024 * 1024) / bytes);
  sink output;
  parser decoder;
  decoder.set_event_callback(consume, &output);
  metrics stats;
  if (enabled) {
    decoder.set_metrics(&stats);
  }
  auto run = [&] {
    for (auto part : parts) {
      if (decoder.feed(part) != z::ERR_OK) {
        throw std::runtime_error("feed failed");
      }
    }
  };

  const auto initial = sse_test::allocations();
  run();
  const auto cold = sse_test::allocations() - initial;
  std::array<double, 5> times{};
  const auto warm = sse_test::allocations();
  for (auto &time : times) {
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < repeats; ++i) {
      run();
    }
    time =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start)
            .count();
  }
  const auto allocations = sse_test::allocations() - warm;
  if (output.events != (1 + times.size() * repeats) * events) {
    throw std::runtime_error("event count mismatch");
  }
  std::sort(times.begin(), times.end());
  const auto rate = repeats / times[times.size() / 2];
  std::cout << name << ' ' << rate * events << ' ' << rate * bytes / 1048576
            << ' ' << 1e9 / (rate * events) << ' ' << cold << ' ' << allocations
            << ' ' << output.checksum;
  if (enabled) {
    std::cout << " on "
              << static_cast<double>(stats.zero_copy_data_events) / stats.events
              << ' ' << stats.copied_payload_bytes << ' '
              << static_cast<double>(stats.copied_payload_bytes) /
                     stats.payload_bytes;
  } else {
    std::cout << " off - - -";
  }
  return 1e9 / (rate * events);
}

void measure(std::string_view name, const fragments &parts,
             std::size_t events) {
  const auto off = measure(name, parts, events, false);
  std::cout << " -\n";
  const auto on = measure(name, parts, events, true);
  std::cout << ' ' << (on / off - 1) * 100 << '\n';
}

void workloads() {
  const auto sample = sse_test::sample();
  std::string_view rest = sample;
  fragments parts;
  for (auto n : sse_test::chunks) {
    parts.push_back(rest.substr(0, n));
    rest.remove_prefix(n);
  }
  measure("deepinfra", parts, parts.size());
  measure("batch", {sample}, parts.size());
  for (auto size : {64, 256, 1024, 4096, 65536, 524288}) {
    const auto wire = sse_test::json_event(size);
    measure("json-" + std::to_string(size), {wire}, 1);
  }

  const auto wire = sse_test::json_event(256);
  const std::string_view view = wire;
  parts.assign(99, view);
  parts.push_back(view.substr(0, 100));
  parts.push_back(view.substr(100));
  measure("mixed-99", parts, 100);
  for (std::size_t step : {1, 64}) {
    parts.clear();
    for (std::size_t i = 0; i < wire.size(); i += step) {
      parts.push_back(view.substr(i, step));
    }
    measure("split-" + std::to_string(step), parts, 1);
  }
  measure("multiline", {"data: first\ndata: second\n\n"}, 1);
  measure("repair", {"data: bad\xff\n\n"}, 1);
}
} // namespace

int main() {
  std::cout
      << "case events/s MiB/s ns/event cold_allocs timed_allocs checksum "
         "metrics borrowed_ratio copied_bytes amplification overhead_pct\n";
  workloads();
}
