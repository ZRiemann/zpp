#pragma once

#include "scenario.h"

#include <iosfwd>
#include <map>
#include <vector>

namespace sse_test {
struct measurement {
  double seconds{};
  std::uint64_t bytes{}, events{}, cold{}, warm{}, checksum{};
};

struct result {
  std::string name;
  std::uint64_t dataset{}, config{};
  std::size_t rounds{};
  metrics stats;
  measurement off, on;
};

using row = std::map<std::string, std::string>;
using baseline = std::map<std::pair<std::string, std::string>, row>;
baseline read_baseline(const fs::path &file);
void report(std::ostream &terminal, const std::vector<result> &results,
            const fs::path &output, const baseline &previous);
} // namespace sse_test
