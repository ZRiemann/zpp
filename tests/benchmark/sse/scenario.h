#pragma once

#include <zpp/web/sse/metrics.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sse_test {
namespace fs = std::filesystem;
using z::web::sse::metrics;

enum class chunk_mode { explicit_sizes, whole, fixed, random, mixed };

struct metric_check {
  std::string name;
  std::uint64_t metrics::*field;
  std::uint64_t expected;
};

struct scenario {
  fs::path file;
  fs::path source;
  std::string name;
  chunk_mode mode{};
  std::vector<std::size_t> chunks;
  std::size_t chunk_size{}, min_chunk{}, max_chunk{}, whole_percent{};
  std::uint32_t seed{};
  std::string eol;
  std::optional<std::size_t> invalid_offset;
  std::size_t payload_size{};

  std::size_t expected_bytes{}, expected_events{}, expected_payload_bytes{};
  std::uint64_t expected_digest{}, config_hash{};
  std::optional<std::uint64_t> expected_chunk_digest;
  std::optional<std::size_t> expected_allocations, expected_retry_ms;
  std::vector<metric_check> checks;
  std::size_t source_line{}, chunks_line{}, offset_line{}, bytes_line{};
};

struct digest {
  std::uint64_t value{14695981039346656037ULL};
  void add(std::string_view bytes) noexcept;
  void field(std::string_view bytes) noexcept;
};

std::string read_file(const fs::path &path);
scenario load_scenario(const fs::path &path);
std::vector<scenario> discover();
std::size_t allocations() noexcept;
} // namespace sse_test
