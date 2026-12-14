#include "error.h"

#include <zpp/spdlog.h>
#include <zpp/web/curl/http.h>

#include <limits>
#include <new>
#include <stdexcept>
#include <string>
#include <utility>

NSB_CURL
namespace {

void require_setup(CURLcode code, const char *operation) {
  if (const auto error = to_error_code(code); error) {
    throw std::system_error(error, operation);
  }
}

// Computes a clamped 0-100 percentage. An unknown total (zero) yields 0.
int progress_percent(std::size_t total, std::size_t now) noexcept {
  if (total == 0) {
    return 0;
  }
  const auto permille = now >= total ? 1000 : now * 1000 / total;
  return static_cast<int>(permille / 10);
}

} // namespace

http::http() {
  require_setup(easy_.init(), "init");
  require_setup(easy_.set_write_callback(&http::do_write),
                "set_write_callback");
  require_setup(easy_.set_write_data(this), "set_write_data");
  require_setup(easy_.set_progress_callback(&http::do_progress),
                "set_progress_callback");
  require_setup(easy_.set_progress_data(this), "set_progress_data");
  require_setup(easy_.set_progress_enabled(true), "set_progress_enabled");
  spd_trc("[curl:http] http()");
}

http::~http() noexcept { spd_trc("[curl:http] ~http()"); }

std::error_code http::verbose(bool enabled) noexcept {
  return to_error_code(easy_.set_verbose(enabled));
}

std::error_code http::set_url(std::string_view url) noexcept {
  if (url.empty() || url.find('\0') != std::string_view::npos) {
    return std::make_error_code(std::errc::invalid_argument);
  }
  try {
    const std::string terminated_url{url};
    return to_error_code(easy_.set_url(terminated_url.c_str()));
  } catch (const std::bad_alloc &) {
    return std::make_error_code(std::errc::not_enough_memory);
  } catch (const std::length_error &) {
    return std::make_error_code(std::errc::value_too_large);
  }
}

std::error_code http::perform() noexcept {
  return to_error_code(easy_.perform());
}

std::size_t http::on_write(char *, std::size_t size, std::size_t count) {
  if (size != 0 && count > std::numeric_limits<std::size_t>::max() / size) {
    return 0;
  }
  const auto bytes = size * count;
  spd_trc("[curl:http] on_write({} bytes)", bytes);
  return bytes;
}

int http::on_progress(std::size_t download_total, std::size_t download_now,
                      std::size_t upload_total, std::size_t upload_now) {
  spd_trc("[curl:http] on_progress(download({}%)={}/{}, upload({}%)={}/{})",
          progress_percent(download_total, download_now), download_now,
          download_total, progress_percent(upload_total, upload_now),
          upload_now, upload_total);
  return 0;
}

int http::do_progress(void *context, curl_off_t download_total,
                      curl_off_t download_now, curl_off_t upload_total,
                      curl_off_t upload_now) noexcept {
  if (!std::in_range<std::size_t>(download_total) ||
      !std::in_range<std::size_t>(download_now) ||
      !std::in_range<std::size_t>(upload_total) ||
      !std::in_range<std::size_t>(upload_now)) {
    return 1;
  }
  http *cli = static_cast<http *>(context);
  // libcurl can report identical values in consecutive progress callbacks.
  if (download_total == cli->download_total_ &&
      download_now == cli->download_now_ &&
      upload_total == cli->upload_total_ && upload_now == cli->upload_now_) {
    return 0;
  }
  cli->download_total_ = download_total;
  cli->download_now_ = download_now;
  cli->upload_total_ = upload_total;
  cli->upload_now_ = upload_now;

  try {
    return cli->on_progress(static_cast<std::size_t>(download_total),
                            static_cast<std::size_t>(download_now),
                            static_cast<std::size_t>(upload_total),
                            static_cast<std::size_t>(upload_now)) != 0;
  } catch (...) {
    return 1;
  }
}

std::size_t http::do_write(char *data, std::size_t size, std::size_t count,
                           void *context) noexcept {
  // libcurl supplies byte-sized elements to the write callback.
  if (size != 1) {
    return CURL_WRITEFUNC_ERROR;
  }
  try {
    const auto consumed =
        static_cast<http *>(context)->on_write(data, size, count);
    return consumed == count ? consumed : CURL_WRITEFUNC_ERROR;
  } catch (...) {
    return CURL_WRITEFUNC_ERROR;
  }
}

NSE_CURL
