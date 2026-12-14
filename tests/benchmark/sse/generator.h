#pragma once
#include "scenario.h"

namespace sse_test {
struct chunk_range {
  std::size_t offset;
  std::size_t size;
};

class generator {
public:
  explicit generator(const scenario &spec);
  std::size_t bytes() const noexcept { return storage_.size(); }
  std::size_t chunks() const noexcept { return ranges_.size(); }
  std::string_view chunk(std::size_t index) const noexcept {
    const auto range = ranges_[index];
    return {storage_.data() + range.offset, range.size};
  }
  std::uint64_t hash() const noexcept { return hash_; }

private:
  void mixed(const scenario &spec);
  std::string storage_;
  std::vector<chunk_range> ranges_;
  std::uint64_t hash_{};
};

// Verification runs separately from measurement and checks both input
// lifetimes.
metrics verify(const scenario &spec, const generator &input);
} // namespace sse_test
