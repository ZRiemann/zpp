#pragma once

#include <zpp/namespace.h>
#include <zpp/spdlog.h>

#include <cstddef>
#include <curl/curl.h>
#include <string_view>

NSB_ZPP
namespace curl_test {

/// Last download sample reported by the transfer.
struct download_progress {
  curl_off_t current = 0;
  curl_off_t total = 0;
};

/// Logs changes in download progress.
inline int log_download_progress(void *context, curl_off_t total,
                                 curl_off_t current, curl_off_t,
                                 curl_off_t) noexcept {
  auto &previous = *static_cast<download_progress *>(context);
  if (current == previous.current && total == previous.total) {
    return 0;
  }

  previous = {current, total};
  if (total > 0) {
    spd_inf("[curl:easy] downloaded {}/{} bytes", current, total);
  } else {
    spd_inf("[curl:easy] downloaded {} bytes", current);
  }
  return 0;
}

/// Logs transfer diagnostics without dumping headers or body data.
inline int debug_callback(CURL *, curl_infotype type, char *data,
                          std::size_t size, void *) noexcept {
  switch (type) {
  case CURLINFO_TEXT: {
    std::string_view text(data, size);
    while (!text.empty() && (text.back() == '\r' || text.back() == '\n')) {
      text.remove_suffix(1);
    }
    spd_inf("[curl:easy] debug_callback {}", text);
    break;
  }
  case CURLINFO_HEADER_IN:
    spd_inf("[curl:easy] debug_callback HTTP header in {} bytes", size);
    break;
  case CURLINFO_HEADER_OUT:
    spd_inf("[curl:easy] debug_callback HTTP header out {} bytes", size);
    break;
  case CURLINFO_DATA_IN:
    spd_inf("[curl:easy] debug_callback body in {} bytes", size);
    break;
  case CURLINFO_DATA_OUT:
    spd_inf("[curl:easy] debug_callback body out {} bytes", size);
    break;
  case CURLINFO_SSL_DATA_IN:
    spd_inf("[curl:easy] debug_callback TLS data in {} bytes", size);
    break;
  case CURLINFO_SSL_DATA_OUT:
    spd_inf("[curl:easy] debug_callback TLS data out {} bytes", size);
    break;
  default:
    spd_war("[curl:easy] debug_callback unsupport type={} {} bytes",
            static_cast<int>(type), size);
    break;
  }
  return 0;
}

} // namespace curl_test
NSE_ZPP
