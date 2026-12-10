#include <zpp/web/curl/easy.h>
#include <zpp/web/curl/global.h>

#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace {

using z::web::curl::easy;

static_assert(sizeof(easy) == sizeof(void *));
static_assert(!std::is_copy_constructible_v<easy>);
static_assert(!std::is_copy_assignable_v<easy>);
static_assert(!std::is_move_constructible_v<easy>);
static_assert(!std::is_move_assignable_v<easy>);
static_assert(std::is_nothrow_default_constructible_v<easy>);
static_assert(std::is_nothrow_destructible_v<easy>);
static_assert(noexcept(std::declval<easy &>().perform()));
static_assert(
    std::is_same_v<decltype(std::declval<easy &>().init()), CURLcode>);
static_assert(
    std::is_same_v<decltype(std::declval<easy &>().perform()), CURLcode>);

void require(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

void require_ok(CURLcode code, const char *operation) {
  if (code != CURLE_OK) {
    throw std::runtime_error(std::string{operation} + ": " +
                             curl_easy_strerror(code));
  }
}

void require_native_error(CURLcode code, CURLcode expected) {
  if (code != expected) {
    throw std::runtime_error(std::string{"Expected "} +
                             curl_easy_strerror(expected) + ", got " +
                             std::to_string(static_cast<int>(code)) + ' ' +
                             curl_easy_strerror(code));
  }
}

std::size_t append_chunk(char *data, std::size_t size, std::size_t count,
                         void *context) noexcept {
  if (size != 1) {
    return 0;
  }
  try {
    static_cast<std::string *>(context)->append(data, count);
    return count;
  } catch (...) {
    return 0;
  }
}

std::size_t reject_chunk(char *, std::size_t, std::size_t, void *) noexcept {
  return CURL_WRITEFUNC_ERROR;
}

std::string fixture_url(std::string_view path) {
  constexpr std::string_view hex = "0123456789ABCDEF";
  constexpr std::string_view literal =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/-._~:";
  std::string url{"file://"};
  if (!path.starts_with('/')) {
    url += '/';
  }
  for (const auto character : path) {
    if (literal.find(character) != std::string_view::npos) {
      url += character;
    } else {
      const auto byte = static_cast<unsigned char>(character);
      url += '%';
      url += hex[byte >> 4];
      url += hex[byte & 0x0F];
    }
  }
  return url;
}

} // namespace

int main(int argc, char **argv) {
  try {
    require(argc == 2, "Expected a local fixture path");
    std::ifstream fixture{argv[1], std::ios::binary};
    require(fixture.is_open(), "Could not open the local fixture");
    const std::string expected{std::istreambuf_iterator<char>{fixture}, {}};
    require(!expected.empty(), "Expected a nonempty fixture");
    const auto url = fixture_url(argv[1]);
    std::string body;
    const z::web::curl::global environment;
    easy transfer;

    long status = -1;
    const char *effective_url = "sentinel";
    require_native_error(transfer.response_code(status),
                         CURLE_BAD_FUNCTION_ARGUMENT);
    require_native_error(transfer.effective_url(effective_url),
                         CURLE_BAD_FUNCTION_ARGUMENT);
    require(status == -1 && std::string_view{effective_url} == "sentinel",
            "A failed query changed its output");
    require(transfer.set_timeout(std::chrono::milliseconds{-1}) ==
                CURLE_BAD_FUNCTION_ARGUMENT,
            "Expected an invalid timeout argument");
    require_native_error(transfer.set_url(url.c_str()),
                         CURLE_BAD_FUNCTION_ARGUMENT);
    require_native_error(transfer.perform(), CURLE_BAD_FUNCTION_ARGUMENT);

    require_ok(transfer.init(), "init");
    require_ok(transfer.response_code(status), "response code before transfer");
    require(status == 0, "Unexpected native response code before transfer");
    require_native_error(transfer.perform(), CURLE_URL_MALFORMAT);

    require_ok(transfer.set_url(url.c_str()), "set URL");
    require_ok(transfer.set_write_callback(append_chunk), "set writer");
    require_ok(transfer.set_write_data(&body), "set writer context");
    require_ok(transfer.init(), "repeat init");
    require_ok(transfer.perform(), "file transfer");
    require(body == expected, "Received unexpected response bytes");

    std::int64_t downloaded = 0;
    std::int64_t uploaded = -1;
    std::int64_t handshake_time = -1;
    std::int64_t total_time = -1;
    long redirects = -1;
    require_ok(transfer.effective_url(effective_url), "effective URL");
    require_ok(transfer.downloaded_bytes(downloaded), "downloaded bytes");
    require_ok(transfer.uploaded_bytes(uploaded), "uploaded bytes");
    require_ok(transfer.app_connect_time(handshake_time), "handshake time");
    require_ok(transfer.total_time(total_time), "total time");
    require_ok(transfer.redirect_count(redirects), "redirect count");
    require(effective_url != nullptr && effective_url == url &&
                downloaded == static_cast<std::int64_t>(expected.size()) &&
                uploaded == 0 && handshake_time == 0 && total_time >= 0 &&
                redirects == 0,
            "Unexpected native file transfer diagnostics");

    require_ok(transfer.set_write_callback(reject_chunk), "reject file data");
    require_native_error(transfer.perform(), CURLE_WRITE_ERROR);
    require_ok(transfer.reset(), "reset");
    require_native_error(transfer.perform(), CURLE_URL_MALFORMAT);

    body.clear();
    require_ok(transfer.set_url(url.c_str()), "restore URL");
    require_ok(transfer.set_write_callback(append_chunk), "restore writer");
    require_ok(transfer.set_write_data(&body), "restore writer context");
    require_ok(transfer.perform(), "file transfer after reset");
    require(body == expected, "Transfer after reset returned different bytes");
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
