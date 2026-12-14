#pragma once

#include <zpp/web/sse/defs.h>

#include <cstddef>

NSB_SSE
namespace detail {

/// Finds the first malformed UTF-8 subsequence, leaving the next starter
/// intact.
inline std::string_view invalid_sequence(std::string_view text) noexcept {
  while (!text.empty()) {
    const auto lead = static_cast<unsigned char>(text.front());
    if (lead < 0x80) {
      text.remove_prefix(1);
      continue;
    }
    if (lead < 0xc2 || lead > 0xf4) {
      return text.substr(0, 1);
    }
    const std::size_t width = lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
    // Exclude overlong encodings, surrogates and values above U+10FFFF.
    unsigned low = lead == 0xe0 ? 0xa0 : lead == 0xf0 ? 0x90 : 0x80;
    unsigned high = lead == 0xed ? 0x9f : lead == 0xf4 ? 0x8f : 0xbf;
    for (std::size_t i = 1; i < width; ++i) {
      if (i == text.size()) {
        return text;
      }
      const auto byte = static_cast<unsigned char>(text[i]);
      if (byte < low || byte > high) {
        return text.substr(0, i);
      }
      low = 0x80;
      high = 0xbf;
    }
    text.remove_prefix(width);
  }
  return {};
}

} // namespace detail
NSE_SSE
