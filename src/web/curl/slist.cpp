#include <zpp/spdlog.h>
#include <zpp/web/curl/slist.h>

#include <utility>

NSB_CURL

slist::~slist() noexcept {
  spd_trc("[curl:slist] ~slist() this={:p} head={:p}",
          static_cast<const void *>(this), static_cast<const void *>(head_));
  curl_slist_free_all(head_);
}

slist::slist(slist &&other) noexcept
    : head_(std::exchange(other.head_, nullptr)) {
  spd_trc("[curl:slist] slist({:p}) this={:p} head={:p}",
          static_cast<const void *>(&other), static_cast<const void *>(this),
          static_cast<const void *>(head_));
}

slist &slist::operator=(slist &&other) noexcept {
  spd_trc("[curl:slist] operator=({:p}) this={:p} old_head={:p} new_head={:p}",
          static_cast<const void *>(&other), static_cast<const void *>(this),
          static_cast<const void *>(head_),
          static_cast<const void *>(other.head_));
  if (this != &other) {
    curl_slist_free_all(head_);
    head_ = std::exchange(other.head_, nullptr);
  }
  return *this;
}

CURLcode slist::append(const char *value) noexcept {
  const CURLcode error = [&]() noexcept -> CURLcode {
    if (value == nullptr) {
      return CURLE_BAD_FUNCTION_ARGUMENT;
    }
    auto *head = curl_slist_append(head_, value);
    if (head == nullptr) {
      return CURLE_OUT_OF_MEMORY;
    }
    head_ = head;
    return CURLE_OK;
  }();
  // List entries may contain credentials. Log only the input address.
  spd_trc("[curl:slist] append({:p}):{}:{} this={:p} head={:p}",
          static_cast<const void *>(value), static_cast<int>(error),
          curl_easy_strerror(error), static_cast<const void *>(this),
          static_cast<const void *>(head_));
  return error;
}

curl_slist *slist::get() const noexcept {
  spd_trc("[curl:slist] get() this={:p} head={:p}",
          static_cast<const void *>(this), static_cast<const void *>(head_));
  return head_;
}

curl_slist *slist::release() noexcept {
  spd_trc("[curl:slist] release() this={:p} head={:p}",
          static_cast<const void *>(this), static_cast<const void *>(head_));
  return std::exchange(head_, nullptr);
}

bool slist::empty() const noexcept {
  spd_trc("[curl:slist] empty() this={:p} result={}",
          static_cast<const void *>(this), head_ == nullptr);
  return head_ == nullptr;
}

void slist::clear() noexcept {
  spd_trc("[curl:slist] clear() this={:p} head={:p}",
          static_cast<const void *>(this), static_cast<const void *>(head_));
  curl_slist_free_all(std::exchange(head_, nullptr));
}

NSE_CURL
