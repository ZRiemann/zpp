#include "curl_callbacks.h"
#include "tests.h"

#include <zpp/web/curl/easy.h>
#include <zpp/web/curl/global.h>
#include <zpp/web/curl/http.h>
#include <zpp/web/curl/version.h>

#include <zpp/spdlog.h>

#include <cstddef>

NSB_ZPP
namespace {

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

void test_curl_http() {
  const web::curl::global environment;
  // const web::curl::global environment("dns,ssl,http/2");
  environment.version_info();
  web::curl::http cli;
  if (cli.verbose(false) || cli.set_url("https://www.baidu.com") ||
      cli.perform()) {
    spd_inf("[curl:http] failed");
  } else {
    spd_inf("[curl:http] OK");
  }
}

void test_zpp_curl() {
  const web::curl::global environment;
  environment.version_info();
  std::size_t total = 0;
  curl_test::download_progress progress;
  web::curl::easy transfer;
  long status = 0;
  if (transfer.init() || transfer.set_verbose(false) ||
      transfer.set_debug_callback(curl_test::debug_callback) ||
      transfer.set_url("https://www.baidu.com") ||
      transfer.set_write_callback(count_chunk) ||
      transfer.set_write_data(&total) ||
      transfer.set_progress_callback(curl_test::log_download_progress) ||
      transfer.set_progress_data(&progress) ||
      transfer.set_progress_enabled(true) || transfer.perform() ||
      transfer.response_code(status)) {
    spd_err("[curl:easy] run failed");
  } else {
    spd_inf("[curl:easy] response code={} body_bytes={}", status, total);
  }
}

void test_web() {
  test_zpp_curl();
  // test_curl_http();
}
NSE_ZPP
