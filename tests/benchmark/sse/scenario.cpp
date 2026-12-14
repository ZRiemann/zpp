#include "scenario.h"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <stdexcept>

namespace sse_test {
void digest::add(std::string_view bytes) noexcept {
  for (unsigned char byte : bytes) {
    value ^= byte;
    value *= 1099511628211ULL;
  }
}

void digest::field(std::string_view bytes) noexcept {
  std::uint64_t n = bytes.size();
  for (int i = 0; i < 8; ++i) {
    value ^= n & 255;
    value *= 1099511628211ULL;
    n >>= 8;
  }
  add(bytes);
}

std::string read_file(const fs::path &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file || !fs::is_regular_file(path)) {
    throw std::runtime_error(path.string() + ":1: cannot read file");
  }
  return {std::istreambuf_iterator<char>(file), {}};
}

namespace {
std::string_view trim(std::string_view text) {
  constexpr auto space = " \t\r";
  text.remove_prefix(std::min(text.size(), text.find_first_not_of(space)));
  if (text.empty())
    return {};
  return text.substr(0, text.find_last_not_of(space) + 1);
}

struct entry {
  std::string_view value;
  std::size_t line;
};

class settings {
public:
  settings(const fs::path &path, std::string_view text) : file_(path.string()) {
    std::size_t line = 0;
    while (!text.empty()) {
      ++line;
      auto row = text.substr(0, text.find('\n'));
      text.remove_prefix(row.size() + (row.size() < text.size()));
      row = trim(row);
      if (row.empty() || row.front() == '#')
        continue;
      const auto eq = row.find('=');
      if (eq == row.npos)
        fail(line, "expected key = value");
      auto key = trim(row.substr(0, eq));
      auto value = trim(row.substr(eq + 1));
      if (key.empty() || value.empty() ||
          !values_.emplace(key, entry{value, line}).second)
        fail(line, "empty or duplicate setting: " + std::string(key));
    }
  }

  [[noreturn]] void fail(std::size_t line, const std::string &message) const {
    throw std::runtime_error(file_ + ":" + std::to_string(line) + ": " +
                             message);
  }
  bool has(std::string_view key) const { return values_.contains(key); }
  entry take(std::string_view key) {
    auto item = values_.extract(key);
    if (item.empty())
      fail(1, "missing " + std::string(key));
    return item.mapped();
  }
  template <class T = std::size_t> T number(entry item, int base = 10) const {
    T value{};
    auto s = trim(item.value);
    if (s.empty())
      fail(item.line, "empty integer");
    auto parsed = std::from_chars(s.data(), s.data() + s.size(), value, base);
    if (parsed.ec != std::errc{} || parsed.ptr != s.data() + s.size())
      fail(item.line, "invalid or overflowing integer");
    return value;
  }
  std::size_t positive(entry item) const {
    auto n = number(item);
    if (!n)
      fail(item.line, "expected a positive integer");
    return n;
  }
  void finish() const {
    if (!values_.empty()) {
      const auto &[key, item] = *values_.begin();
      fail(item.line, "unknown or inapplicable setting: " + std::string(key));
    }
  }

private:
  std::string file_;
  std::map<std::string_view, entry> values_;
};
} // namespace

scenario load_scenario(const fs::path &path) {
  scenario s;
  s.file = path;
  const auto text = read_file(path);
  digest hash;
  hash.add(text);
  s.config_hash = hash.value;
  settings cfg(path, text);
  auto name = cfg.take("name");
  s.name = name.value;
  if (s.name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTU"
                               "VWXYZ0123456789-_.") != s.name.npos)
    cfg.fail(name.line, "invalid scenario name");
  if (cfg.has("payload_size")) {
    auto size = cfg.take("payload_size");
    s.source_line = size.line;
    s.payload_size = cfg.number(size);
    if (s.payload_size < 12 || s.payload_size > 1024 * 1024 - 6)
      cfg.fail(size.line, "JSON size outside parser line limits");
  } else {
    auto source = cfg.take("source");
    s.source_line = source.line;
    s.source = path.parent_path() / source.value;
    if (!fs::is_regular_file(s.source))
      cfg.fail(source.line, "missing source " + s.source.string());
  }
  auto mode = cfg.take("mode");
  if (mode.value == "whole")
    s.mode = chunk_mode::whole;
  else if (mode.value == "explicit") {
    s.mode = chunk_mode::explicit_sizes;
    auto list = cfg.take("chunks");
    s.chunks_line = list.line;
    for (;;) {
      auto pos = list.value.find(',');
      s.chunks.push_back(cfg.positive({list.value.substr(0, pos), list.line}));
      if (pos == list.value.npos)
        break;
      list.value.remove_prefix(pos + 1);
    }
  } else if (mode.value == "fixed") {
    s.mode = chunk_mode::fixed;
    s.chunk_size = cfg.positive(cfg.take("chunk_size"));
  } else if (mode.value == "random") {
    s.mode = chunk_mode::random;
    s.seed = cfg.number<std::uint32_t>(cfg.take("seed"));
    s.min_chunk = cfg.positive(cfg.take("min_chunk_size"));
    auto max = cfg.take("max_chunk_size");
    s.max_chunk = cfg.positive(max);
    if (s.max_chunk < s.min_chunk ||
        s.max_chunk > std::numeric_limits<std::uint32_t>::max())
      cfg.fail(max.line, "invalid random range");
  } else if (mode.value == "mixed") {
    s.mode = chunk_mode::mixed;
    auto percent = cfg.take("whole_percent");
    s.whole_percent = cfg.number(percent);
    if (s.whole_percent > 100)
      cfg.fail(percent.line, "invalid percentage");
  } else
    cfg.fail(mode.line, "unknown chunk mode");

  if (cfg.has("eol") && s.mode != chunk_mode::mixed) {
    auto eol = cfg.take("eol");
    s.eol = eol.value;
    if (s.eol != "cr" && s.eol != "crlf" && s.eol != "mixed-eol")
      cfg.fail(eol.line, "unknown EOL transform");
  }
  if (cfg.has("invalid_offset")) {
    auto offset = cfg.take("invalid_offset");
    s.offset_line = offset.line;
    s.invalid_offset = cfg.number(offset);
  }
  auto bytes = cfg.take("expected_bytes");
  s.bytes_line = bytes.line;
  s.expected_bytes = cfg.positive(bytes);
  s.expected_events = cfg.number(cfg.take("expected_events"));
  s.expected_payload_bytes = cfg.number(cfg.take("expected_payload_bytes"));
  s.expected_digest =
      cfg.number<std::uint64_t>(cfg.take("expected_digest"), 16);
  if (cfg.has("expected_chunk_digest"))
    s.expected_chunk_digest =
        cfg.number<std::uint64_t>(cfg.take("expected_chunk_digest"), 16);
  if (cfg.has("expected_allocations"))
    s.expected_allocations = cfg.number(cfg.take("expected_allocations"));
  if (cfg.has("expected_retry_ms"))
    s.expected_retry_ms = cfg.number(cfg.take("expected_retry_ms"));
  auto check = [&](const char *key, std::uint64_t metrics::*field) {
    if (cfg.has(key))
      s.checks.push_back(
          {key, field, cfg.number<std::uint64_t>(cfg.take(key))});
  };
  check("expected_zero_copy_events", &metrics::zero_copy_events);
  check("expected_zero_copy_data_events", &metrics::zero_copy_data_events);
  check("expected_zero_copy_payload_bytes", &metrics::zero_copy_payload_bytes);
  check("expected_copied_payload_bytes", &metrics::copied_payload_bytes);
  check("expected_fragmented_events", &metrics::fragmented_events);
  check("expected_fragmented_lines", &metrics::fragmented_lines);
  check("expected_multiline_events", &metrics::multiline_events);
  check("expected_utf8_repairs", &metrics::utf8_repairs);
  cfg.finish();
  return s;
}

std::vector<scenario> discover() {
  std::vector<scenario> all;
  for (const auto &item : fs::directory_iterator(SSE_DATA_DIR)) {
    if (item.path().extension() == ".txt")
      all.push_back(load_scenario(item.path()));
  }
  std::ranges::sort(all, {}, &scenario::name);
  if (all.empty())
    throw std::runtime_error("no SSE scenarios found");
  for (std::size_t i = 1; i < all.size(); ++i)
    if (all[i - 1].name == all[i].name)
      throw std::runtime_error("duplicate scenario: " + all[i].name);
  return all;
}
} // namespace sse_test
