#include <zpp/spdlog.h>
#include <zpp/web/curl/global.h>
#include <zpp/web/curl/version.h>

#include <stdexcept>
#include <string>

#include <curl/curl.h>

NSB_CURL
namespace {

std::runtime_error initialization_error(const char *operation, CURLcode code) {
  return std::runtime_error(std::string{operation} + " failed (" +
                            std::to_string(static_cast<int>(code)) +
                            "): " + curl_easy_strerror(code));
}

} // namespace

global::global() : global(nullptr) {}

global::global(const char *trace_config) {
  if (const CURLcode code = curl_global_init(CURL_GLOBAL_DEFAULT);
      code != CURLE_OK) {
    throw initialization_error("curl_global_init", code);
  }

  if (trace_config == nullptr || *trace_config == '\0') {
    return;
  }

  if (const CURLcode code = curl_global_trace(trace_config); code != CURLE_OK) {
    curl_global_cleanup();
    throw initialization_error("curl_global_trace", code);
  }
}

global::~global() noexcept { curl_global_cleanup(); }

z::web::curl::version_info global::version_info() const {
  const auto *native = curl_version_info(CURLVERSION_NOW);
  z::web::curl::version_info result{
      .version = native->version,
      .tls_version = native->ssl_version != nullptr ? native->ssl_version : "",
      .features = {},
  };

  if (native->age >= CURLVERSION_ELEVENTH && native->feature_names != nullptr) {
    for (auto feature = native->feature_names; *feature != nullptr; ++feature) {
      result.features.emplace_back(*feature);
    }
  }
  std::string features;
  for (auto &feature : result.features) {
    features.append(feature);
    features.append(",");
  }
  spd_trc("[curl:global] version_info():{}:{} features:{}", result.version,
          result.tls_version.empty() ? "(none)" : result.tls_version, features);
  return result;
}

NSE_CURL
