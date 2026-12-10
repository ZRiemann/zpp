#include "tests.h"

#include <zpp/spdlog.h>
#include <zpp/web/curl/easy.h>
#include <zpp/web/curl/global.h>
#include <zpp/web/curl/http.h>

#include <stdexcept>
#include <system_error>

NSB_ZPP
namespace {

struct download_progress {
  curl_off_t current = 0;
  curl_off_t total = 0;
};

int log_download_progress(void *context, curl_off_t total, curl_off_t current,
                          curl_off_t, curl_off_t) noexcept {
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

std::size_t count_chunk(char *, std::size_t size, std::size_t count,
                        void *context) noexcept {
  if (size != 1) {
    return 0;
  }
  *static_cast<std::size_t *>(context) += count;
  spd_inf("count_chunk {} bytes", count);
  return count;
}
} // namespace

void test_zpp_curl() {
  // const web::curl::global environment("dns,ssl,http/2");
  const web::curl::global environment;
  std::size_t total = 0;
  download_progress progress;
  web::curl::easy transfer;
  long status = 0;
  if (transfer.init() || // transfer.set_verbose(true) ||
      transfer.set_url("https://www.baidu.com") ||
      transfer.set_write_callback(count_chunk) ||
      transfer.set_write_data(&total) ||
      transfer.set_progress_callback(log_download_progress) ||
      transfer.set_progress_data(&progress) ||
      transfer.set_progress_enabled(true) || transfer.perform() ||
      transfer.response_code(status)) {
    spd_err("[curl:easy] run failed");
  } else {
    spd_inf("[curl:easy] response code={} body_bytes={}", status, total);
  }
}

void test_curl_http() {
  const auto failed = [](const char *operation, const std::error_code &error) {
    if (error) {
      spd_err("[curl:http] {} failed ({}:{}): {}", operation,
              error.category().name(), error.value(), error.message());
    }
    return static_cast<bool>(error);
  };

  try {
    const web::curl::global environment;
    web::curl::http cli;
    if (failed("verbose", cli.verbose(false)) ||
        failed("set_url", cli.set_url("https://www.baidu.com")) ||
        failed("perform", cli.perform())) {
      return;
    }
    spd_inf("[curl:http] OK");
  } catch (const std::system_error &error) {
    spd_err("[curl:http] setup failed ({}:{}): {}",
            error.code().category().name(), error.code().value(), error.what());
  } catch (const std::runtime_error &error) {
    spd_err("[curl:http] global setup failed: {}", error.what());
  }
}

void test_web() {
  test_curl_http();
}
NSE_ZPP
