#include "error.h"

#include <string>

NSB_CURL
namespace {

class curl_error_category final : public std::error_category {
public:
  const char *name() const noexcept override { return "curl"; }

  std::string message(int value) const override {
    if (value < CURLE_OK || value >= CURL_LAST) {
      return "Unknown libcurl error";
    }
    return curl_easy_strerror(static_cast<CURLcode>(value));
  }
};

} // namespace

std::error_code to_error_code(CURLcode code) noexcept {
  if (code == CURLE_OK) {
    return {};
  }
  static const curl_error_category category;
  return {static_cast<int>(code), category};
}

NSE_CURL
