#pragma once

#include <zpp/web/sse/defs.h>

#include <cstdint>

NSB_SSE

/// Cumulative, non-atomic counters. Serialize access with parser calls.
/// Completed events count before the callback, even when it is absent or fails.
struct metrics {
  std::uint64_t events{};
  std::uint64_t zero_copy_events{};      ///< No event field needed copying.
  std::uint64_t zero_copy_data_events{}; ///< Payload borrowed from this feed.

  std::uint64_t payload_bytes{}; ///< Includes multiline separators.
  /// Bytes in fully borrowed payloads.
  std::uint64_t zero_copy_payload_bytes{};
  /// Explicit payload copies, including line staging and UTF-8 repair.
  /// Excludes protocol bytes, inserted separators and container reallocations.
  std::uint64_t copied_payload_bytes{};

  std::uint64_t fragmented_lines{};  ///< Lines completed after multiple feeds.
  std::uint64_t fragmented_events{}; ///< Events with fields spanning feeds.
  std::uint64_t multiline_events{};  ///< Events with multiple data fields.
  std::uint64_t utf8_repairs{};      ///< Malformed subsequences replaced.

  void reset() noexcept { *this = {}; }
};

NSE_SSE
