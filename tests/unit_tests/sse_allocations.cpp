#include "sse_sample.h"

#include <atomic>
#include <cstdlib>
#include <new>

namespace {
std::atomic<std::size_t> count{};
}

std::size_t sse_test::allocations() noexcept {
  return count.load(std::memory_order_relaxed);
}

void *operator new(std::size_t size) {
  if (auto *ptr = std::malloc(size ? size : 1)) {
    count.fetch_add(1, std::memory_order_relaxed);
    return ptr;
  }
  throw std::bad_alloc{};
}

void *operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void *ptr) noexcept { std::free(ptr); }
void operator delete[](void *ptr) noexcept { std::free(ptr); }
void operator delete(void *ptr, std::size_t) noexcept { std::free(ptr); }
void operator delete[](void *ptr, std::size_t) noexcept { std::free(ptr); }
