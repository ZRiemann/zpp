#include "generator.h"
#include <zpp/web/sse/parser.h>

#include <algorithm>
#include <random>
#include <stdexcept>

namespace sse_test {
namespace {
[[noreturn]] void fail(const scenario &s, std::size_t line,
                       const char *reason) {
  throw std::runtime_error(s.file.string() + ":" + std::to_string(line) + ": " +
                           reason);
}
} // namespace

generator::generator(const scenario &s) {
  if (s.payload_size)
    storage_ = "data: {\"delta\":\"" + std::string(s.payload_size - 12, 'x') +
               "\"}\n\n";
  else
    storage_ = read_file(s.source);
  if (!s.eol.empty()) {
    std::string converted;
    std::size_t n = 0;
    for (char ch : storage_) {
      if (ch != '\n')
        converted += ch;
      else if (s.eol == "cr")
        converted += '\r';
      else if (s.eol == "crlf")
        converted += "\r\n";
      else {
        constexpr std::string_view endings[]{"\n", "\r", "\r\n"};
        converted += endings[n++ % 3];
      }
    }
    storage_.swap(converted);
  }
  if (s.invalid_offset) {
    if (*s.invalid_offset >= bytes())
      fail(s, s.offset_line, "invalid byte offset");
    storage_[*s.invalid_offset] = '\xff';
  }

  if (s.mode == chunk_mode::mixed)
    mixed(s);
  else if (s.mode == chunk_mode::explicit_sizes) {
    std::size_t offset = 0;
    for (auto size : s.chunks) {
      if (size > bytes() - offset)
        fail(s, s.chunks_line, "chunk exceeds input");
      ranges_.push_back({offset, size});
      offset += size;
    }
    if (offset != bytes())
      fail(s, s.chunks_line, "chunks leave trailing input");
  } else {
    std::mt19937 rng(s.seed);
    for (std::size_t offset = 0; offset < bytes();) {
      auto size = bytes() - offset;
      if (s.mode == chunk_mode::fixed)
        size = std::min(size, s.chunk_size);
      if (s.mode == chunk_mode::random) {
        const auto draw = s.min_chunk + rng() % (s.max_chunk - s.min_chunk + 1);
        size = std::min<std::size_t>(size, draw);
      }
      ranges_.push_back({offset, size});
      offset += size;
    }
  }
  if (bytes() != s.expected_bytes)
    fail(s, s.bytes_line, "wire length mismatch");
  // Include chunk boundaries in the fingerprint, even for random schedules.
  digest d;
  for (std::size_t i = 0; i < chunks(); ++i)
    d.field(chunk(i));
  hash_ = d.value;
}

void generator::mixed(const scenario &s) {
  std::string output;
  std::string_view rest;
  for (std::size_t i = 0; i < 100; ++i) {
    if (rest.empty())
      rest = storage_;
    auto end = rest.find("\n\n");
    if (end == rest.npos || !rest.starts_with("data: ") || end < 8 ||
        rest.find('\n') != end)
      fail(s, s.source_line, "mixed needs complete single-line data records");
    auto record = rest.substr(0, end + 2);
    auto start = output.size();
    output += record;
    rest.remove_prefix(record.size());
    // Distribute exactly 100 - whole_percent cuts across 100 records.
    auto cuts = 100 - s.whole_percent;
    if ((i + 1) * cuts / 100 != i * cuts / 100) {
      auto split = 6 + (end - 6) / 2;
      ranges_.push_back({start, split});
      ranges_.push_back({start + split, record.size() - split});
    } else
      ranges_.push_back({start, record.size()});
  }
  storage_.swap(output);
}

namespace {
using namespace z::web::sse;
struct observer {
  digest contents;
  std::size_t events{}, payload{};
};

z::err_t collect(const event_view &ev, void *ctx) {
  auto &out = *static_cast<observer *>(ctx);
  ++out.events;
  out.payload += ev.data.size();
  out.contents.field(ev.type);
  out.contents.field(ev.data);
  out.contents.field(ev.id);
  return z::ERR_OK;
}

metrics check(const scenario &s, const generator &input, bool reusable,
              bool enabled) {
  parser decoder;
  metrics m;
  observer out;
  decoder.set_event_callback(collect, &out);
  if (enabled)
    decoder.set_metrics(&m);
  std::string scratch(reusable ? input.bytes() : 0, '?');
  const auto before = allocations();
  for (std::size_t i = 0; i < input.chunks(); ++i) {
    auto part = input.chunk(i);
    if (reusable) {
      std::copy(part.begin(), part.end(), scratch.begin());
      part = std::string_view(scratch).substr(0, part.size());
    }
    if (decoder.feed(part) != z::ERR_OK)
      throw std::runtime_error(s.name + ": feed failed at chunk " +
                               std::to_string(i));
    if (reusable)
      std::fill_n(scratch.begin(), part.size(), '?');
  }
  decoder.finish();
  const auto cold = allocations() - before;
  if (s.expected_allocations && *s.expected_allocations != cold)
    throw std::runtime_error(s.name + ": unexpected allocation count " +
                             std::to_string(cold));
  if (out.events != s.expected_events ||
      out.payload != s.expected_payload_bytes ||
      out.contents.value != s.expected_digest)
    throw std::runtime_error(
        s.name + ": event count, payload length or digest mismatch");
  if (s.expected_retry_ms &&
      (!decoder.retry() ||
       decoder.retry()->count() !=
           static_cast<std::chrono::milliseconds::rep>(*s.expected_retry_ms)))
    throw std::runtime_error(s.name + ": retry mismatch");
  if (enabled) {
    if (m.events != out.events || m.payload_bytes != out.payload)
      throw std::runtime_error(s.name + ": metrics disagree with callbacks");
    for (const auto &test : s.checks) {
      if (m.*test.field != test.expected)
        throw std::runtime_error(s.name + ": " + test.name + " expected " +
                                 std::to_string(test.expected) + ", got " +
                                 std::to_string(m.*test.field));
    }
  }
  return m;
}
} // namespace

metrics verify(const scenario &s, const generator &input) {
  if (s.expected_chunk_digest && input.hash() != *s.expected_chunk_digest)
    throw std::runtime_error(s.name + ": chunk schedule or input changed");
  check(s, input, false, false);
  check(s, input, true, true);
  return check(s, input, false, true);
}
} // namespace sse_test
