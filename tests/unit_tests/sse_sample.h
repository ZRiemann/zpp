#pragma once

#include <array>
#include <cstddef>
#include <stdexcept>
#include <string>

namespace sse_test {

// Only the curl write lengths from the DeepInfra trace, no captured content.
inline constexpr std::array<std::size_t, 26> chunks{
    330, 353, 389, 375, 391, 388, 385, 390, 371, 385, 372, 385, 375,
    386, 391, 368, 381, 375, 380, 397, 394, 382, 395, 376, 411, 14};

inline std::string json_event(std::size_t payload) {
  constexpr auto overhead = sizeof(R"({"delta":""})") - 1;
  if (payload < overhead) {
    throw std::invalid_argument("payload too short for JSON");
  }
  return "data: {\"delta\":\"" + std::string(payload - overhead, 'x') +
         "\"}\n\n";
}

inline std::string sample() {
  std::string body;
  for (std::size_t i = 0; i + 1 < chunks.size(); ++i) {
    body += json_event(chunks[i] - 8);
  }
  body += "data: [DONE]\n\n";
  return body;
}

// Snapshot the process-wide ordinary C++ allocation count in isolated tests.
std::size_t allocations() noexcept;

} // namespace sse_test
