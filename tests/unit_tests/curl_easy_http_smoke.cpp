#include <zpp/web/curl/easy.h>
#include <zpp/web/curl/global.h>
#include <zpp/web/curl/http.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace {

using z::web::curl::easy;
using z::web::http::method;
using namespace std::chrono_literals;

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

class recording_http final : public z::web::curl::http {
public:
  enum class callback_failure {
    none,
    write_invalid_count,
    write_exception,
    progress_abort,
    progress_exception
  };

  std::size_t on_write(char *data, std::size_t size,
                       std::size_t count) override {
    if (failure == callback_failure::write_invalid_count) {
      return CURL_WRITEFUNC_PAUSE;
    }
    if (failure == callback_failure::write_exception) {
      throw std::runtime_error("write callback failed");
    }
    const auto bytes = http::on_write(data, size, count);
    if (bytes != 0) {
      body.append(data, bytes);
    }
    return bytes;
  }

  int on_progress(std::size_t download_total, std::size_t download_now,
                  std::size_t upload_total, std::size_t upload_now) override {
    if (failure == callback_failure::progress_exception) {
      throw std::runtime_error("progress callback failed");
    }
    progress = {download_total, download_now, upload_total, upload_now};
    return failure == callback_failure::progress_abort ? -1 : 0;
  }

  std::string body;
  std::array<std::size_t, 4> progress{};
  callback_failure failure = callback_failure::none;
};

void require_adapter_error(const std::error_code &error, CURLcode expected,
                           const char *operation) {
  if (!error || std::string_view{error.category().name()} != "curl" ||
      error.value() != static_cast<int>(expected) ||
      error.message() != curl_easy_strerror(expected)) {
    throw std::runtime_error(
        std::string{operation} +
        " did not preserve the libcurl error: " + error.message());
  }
}

void check_http_adapter(const std::string &base) {
  constexpr std::string_view probe_path = "/probe";
  constexpr std::string_view probe_body = "GET|||";
  recording_http transfer;
  z::web::http::client &client = transfer;
  require(client.verbose(false) == std::error_code{}, "set adapter verbosity");
  {
    const std::string storage = base + "/probe/suffix";
    const auto url =
        std::string_view{storage}.substr(0, base.size() + probe_path.size());
    require(client.set_url(url) == std::error_code{},
            "set bounded adapter URL");
  }
  require(client.set_url({}) == std::errc::invalid_argument,
          "Adapter accepted an empty URL");
  constexpr char embedded_nul[] = "http://localhost/\0probe";
  require(client.set_url(
              std::string_view{embedded_nul, sizeof(embedded_nul) - 1}) ==
              std::errc::invalid_argument,
          "Adapter accepted a URL containing a NUL");
  require(client.perform() == std::error_code{} && transfer.body == probe_body,
          "Adapter did not use the copied URL subview");
  require(transfer.progress == std::array<std::size_t, 4>{probe_body.size(),
                                                          probe_body.size(), 0,
                                                          0},
          "Adapter did not report download and upload progress in order");

  char chunk[6]{};
  require(transfer.http::on_write(chunk, 2, 3) == sizeof(chunk) &&
              transfer.http::on_write(
                  chunk, 2, std::numeric_limits<std::size_t>::max()) == 0,
          "Default writer did not use a checked byte count");

  transfer.body.clear();
  require(!client.set_url(base + "/status") && !client.perform() &&
              transfer.body == "not found",
          "Adapter treated a completed HTTP 404 as a transfer error");
  require(!client.set_url("http://[::1"),
          "Adapter rejected URL before transfer");
  require_adapter_error(client.perform(), CURLE_URL_MALFORMAT, "malformed URL");

  require(!client.set_url(base + "/probe"), "set adapter callback test URL");
  using callback_failure = recording_http::callback_failure;
  transfer.failure = callback_failure::write_invalid_count;
  require_adapter_error(client.perform(), CURLE_WRITE_ERROR,
                        "invalid write count");
  transfer.failure = callback_failure::write_exception;
  require_adapter_error(client.perform(), CURLE_WRITE_ERROR, "throwing writer");
  transfer.failure = callback_failure::progress_abort;
  require_adapter_error(client.perform(), CURLE_ABORTED_BY_CALLBACK,
                        "progress cancellation");
  transfer.failure = callback_failure::progress_exception;
  require_adapter_error(client.perform(), CURLE_ABORTED_BY_CALLBACK,
                        "throwing progress callback");
  transfer.failure = callback_failure::none;
  transfer.body.clear();
  require(!client.perform() && transfer.body == probe_body,
          "Adapter could not retry after a callback failure");
}

template <typename Value>
Value query(const easy &transfer,
            CURLcode (easy::*read)(Value &) const noexcept) {
  Value value{};
  require_ok((transfer.*read)(value), "query transfer");
  return value;
}

std::string_view text(const char *value) {
  return value != nullptr ? std::string_view{value} : std::string_view{};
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

struct upload_cursor {
  std::string_view remaining;

  static std::size_t read(char *buffer, std::size_t size, std::size_t count,
                          void *context) noexcept {
    if (size != 1) {
      return CURL_READFUNC_ABORT;
    }
    auto &source = *static_cast<upload_cursor *>(context);
    const auto length =
        std::min({count, source.remaining.size(), std::size_t{2}});
    if (length != 0) {
      std::memcpy(buffer, source.remaining.data(), length);
      source.remaining.remove_prefix(length);
    }
    return length;
  }
};

void record_body(easy &transfer, std::string &body) {
  require_ok(transfer.set_write_callback(append_chunk), "set writer");
  require_ok(transfer.set_write_data(&body), "set writer context");
}

void check_http(const std::string &base, const char *proxy) {
  std::string body;
  std::string headers;
  std::array<char, CURL_ERROR_SIZE> diagnostic{};
  const std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>
      request_headers{curl_slist_append(nullptr, "X-Test: borrowed"),
                      curl_slist_free_all};
  require(request_headers != nullptr, "Could not allocate the request header");
  const std::string payload{"a\0b\xff", 4};
  upload_cursor source{payload};
  easy transfer;
  require_ok(transfer.init(), "init HTTP");
  require_ok(transfer.set_proxy(""), "disable proxy");
  require_ok(transfer.set_connect_timeout(2s), "set connect timeout");
  require_ok(transfer.set_timeout(5s), "set transfer timeout");
  require_ok(transfer.set_error_buffer(diagnostic), "set error buffer");
  record_body(transfer, body);
  require_ok(transfer.set_header_callback(append_chunk), "set header callback");
  require_ok(transfer.set_header_data(&headers), "set header context");

  const auto set_path = [&](std::string_view path) {
    require_ok(transfer.set_url((base + std::string{path}).c_str()),
               "set HTTP URL");
  };
  const auto request = [&](std::string_view path, std::string_view expected) {
    body.clear();
    headers.clear();
    set_path(path);
    require_ok(transfer.perform(), "perform HTTP request");
    if (body != expected) {
      throw std::runtime_error("Unexpected body for " + std::string{path} +
                               ": expected " + std::string{expected} +
                               ", got " + body);
    }
  };

  require_ok(transfer.set_headers(request_headers.get()),
             "set request headers");
  require_ok(transfer.set_user_agent("zpp-test"), "set user agent");
  require_ok(transfer.set_post_body_copy(std::string{payload}),
             "copy POST body");
  request("/probe", "POST|borrowed|zpp-test|" + payload);
  require(headers.find("X-Response: fixture") != std::string::npos &&
              body.find("X-Response") == std::string::npos,
          "Response headers and body were not received separately");
  const auto scheme = text(query(transfer, &easy::scheme));
  require(query(transfer, &easy::response_code) == 200 &&
              text(query(transfer, &easy::effective_url)) == base + "/probe" &&
              (scheme == "http" || scheme == "HTTP") &&
              text(query(transfer, &easy::content_type)) ==
                  "application/octet-stream" &&
              query(transfer, &easy::http_version) == CURL_HTTP_VERSION_1_1 &&
              query(transfer, &easy::redirect_count) == 0 &&
              query(transfer, &easy::uploaded_bytes) ==
                  static_cast<std::int64_t>(payload.size()) &&
              query(transfer, &easy::downloaded_bytes) ==
                  static_cast<std::int64_t>(body.size()),
          "Unexpected native HTTP transfer diagnostics");
  const auto server_port = std::stol(base.substr(base.rfind(':') + 1));
  require(text(query(transfer, &easy::primary_ip)) == "127.0.0.1" &&
              query(transfer, &easy::primary_port) == server_port &&
              text(query(transfer, &easy::local_ip)) == "127.0.0.1" &&
              query(transfer, &easy::local_port) != 0 &&
              query(transfer, &easy::proxy_connect_code) == 0,
          "Unexpected native HTTP connection diagnostics");
  require(query(transfer, &easy::total_time) >=
              query(transfer, &easy::start_transfer_time),
          "Unexpected native HTTP timing diagnostics");

  require_ok(transfer.set_header_callback(reject_chunk),
             "reject response header");
  require_native_error(transfer.perform(), CURLE_WRITE_ERROR);
  require(query(transfer, &easy::response_code) == 200,
          "Response callback failure lost the response code");
  require_ok(transfer.set_header_data(nullptr), "clear header context");
  require_ok(transfer.set_header_callback(nullptr), "clear header callback");
  require_ok(transfer.set_headers(nullptr), "detach request headers");
  require_ok(transfer.set_user_agent(nullptr), "clear user agent");
  require_ok(transfer.set_post_body_view(payload), "borrow POST body");
  require_ok(transfer.set_custom_method("PATCH"), "set custom method");
  request("/probe", "PATCH|||" + payload);
  require(headers.empty(), "Cleared response header callback ran");
  require_ok(transfer.set_custom_method(""), "clear custom method");
  require_ok(transfer.set_post_body_view({}), "set empty borrowed POST body");
  request("/probe", "POST|||");
  require_ok(transfer.set_post_body_copy({}), "set empty copied POST body");
  request("/probe", "POST|||");

  require_ok(transfer.set_method(method::put), "select PUT");
  require_ok(transfer.set_read_callback(upload_cursor::read), "set reader");
  require_ok(transfer.set_read_data(&source), "set reader context");
  require_ok(transfer.set_upload_size(static_cast<curl_off_t>(payload.size())),
             "set upload size");
  request("/probe", "PUT|||" + payload);
  require(source.remaining.empty(), "PUT did not consume the input");
  require_ok(transfer.set_method(method::head), "select HEAD after PUT");
  request("/probe", "");
  require_ok(transfer.set_method(method::get), "select GET after HEAD");
  request("/probe", "GET|||");

  require_ok(transfer.set_follow_redirects(true), "follow redirects");
  require_ok(transfer.set_max_redirects(2), "set redirect limit");
  require_ok(transfer.set_post_body_copy(payload), "set redirected POST body");
  request("/redirect", "POST|||" + payload);
  require(text(query(transfer, &easy::effective_url)) == base + "/probe" &&
              query(transfer, &easy::redirect_count) == 1,
          "Redirect diagnostics did not describe the final request");
  request("/redirect-get", "GET|||");
  require_ok(transfer.set_max_redirects(0), "disallow redirects");
  set_path("/redirect");
  require_native_error(transfer.perform(), CURLE_TOO_MANY_REDIRECTS);
  require_ok(transfer.set_follow_redirects(false), "stop following redirects");
  require_ok(transfer.set_method(method::get), "select GET");

  require_ok(transfer.set_accept_encoding(), "enable decoding");
  request("/gzip", "compressed payload");
  require_ok(transfer.set_accept_encoding(nullptr), "disable decoding");
  request("/gzip", "identity payload");
  request("/auth", "denied");
  require(query(transfer, &easy::response_code) == 401,
          "Expected a Basic challenge");
  require_ok(transfer.set_http_basic_auth("user", "test-secret"),
             "set Basic credentials");
  request("/auth", "authorized");
  require_ok(transfer.set_http_basic_auth(nullptr, nullptr),
             "clear Basic credentials");
  request("/auth", "denied");
  request("/status", "not found");
  require_ok(transfer.set_fail_on_http_error(true), "enable HTTP errors");
  require_native_error(transfer.perform(), CURLE_HTTP_RETURNED_ERROR);
  require(query(transfer, &easy::response_code) == 404 &&
              std::string_view{diagnostic.data()}.find("404") !=
                  std::string_view::npos,
          "HTTP error lost the response code or native diagnostic");
  require_ok(transfer.set_fail_on_http_error(false), "disable HTTP errors");

  require_ok(transfer.set_timeout(80ms), "set short timeout");
  set_path("/slow");
  require_native_error(transfer.perform(), CURLE_OPERATION_TIMEDOUT);
  require_ok(transfer.set_timeout(5s), "restore timeout");
  require_ok(transfer.set_low_speed_limit(100L, 1s), "set low speed limit");
  require_native_error(transfer.perform(), CURLE_OPERATION_TIMEDOUT);
  require_ok(transfer.set_low_speed_limit(0L, 0s), "clear low speed limit");

  require_ok(transfer.set_proxy(proxy), "set proxy");
  require_ok(transfer.set_no_proxy(""), "clear proxy bypass");
  request("/probe", "proxied");
  require_ok(transfer.set_no_proxy("127.0.0.1"), "bypass proxy");
  request("/probe", "GET|||");

  constexpr auto invalid = CURLE_BAD_FUNCTION_ARGUMENT;
  char invalid_header[] = "X-Test: first\r\nX-Extra: second";
  curl_slist invalid_headers{invalid_header, nullptr};
  require(transfer.set_headers(&invalid_headers) == invalid &&
              transfer.set_custom_method("GET\r\n") == invalid &&
              transfer.set_user_agent("first\r\nsecond") == invalid &&
              transfer.set_timeout(-1ms) == invalid &&
              transfer.set_connect_timeout(-1ms) == invalid &&
              transfer.set_low_speed_limit(-1L, 1s) == invalid &&
              transfer.set_max_redirects(-2) == invalid &&
              transfer.set_upload_size(-2) == invalid &&
              transfer.set_error_buffer(std::span{diagnostic}.first(1)) ==
                  invalid,
          "Invalid arguments did not return the expected error");

  require_ok(transfer.reset(), "reset HTTP handle");
  require(query(transfer, &easy::response_code) == 0,
          "Reset retained the HTTP status");
  record_body(transfer, body);
  request("/probe", "proxied");
  require_ok(transfer.set_proxy(""), "disable proxy");
  request("/probe", "GET|||");
}

void check_proxy_connect(const char *url, const char *proxy) {
  easy transfer;
  require_ok(transfer.init(), "init proxy transfer");
  require_ok(transfer.set_timeout(5s), "set proxy timeout");
  require_ok(transfer.set_url(url), "set TLS URL");
  require_ok(transfer.set_proxy(proxy), "set tunnel proxy");
  require_ok(transfer.set_no_proxy(""), "clear proxy bypass");
  const auto error = transfer.perform();
  require(error != CURLE_OK &&
              query(transfer, &easy::proxy_connect_code) == 403 &&
              query(transfer, &easy::response_code) == 0,
          "Rejected proxy CONNECT did not report its native status");
}

void check_https(const char *url, const char *ca, const char *cert,
                 const char *key) {
  std::string body;
  easy transfer;
  require_ok(transfer.init(), "init HTTPS");
  require_ok(transfer.set_proxy(""), "disable proxy for HTTPS");
  require_ok(transfer.set_timeout(5s), "set HTTPS timeout");
  require_ok(transfer.set_url(url), "set HTTPS URL");
  record_body(transfer, body);
  require_native_error(transfer.perform(), CURLE_PEER_FAILED_VERIFICATION);
  require(query(transfer, &easy::tls_verify_result) != 0,
          "Untrusted peer did not leave a native verification result");

  require_ok(transfer.set_ca_file(ca), "set CA bundle");
  require_ok(transfer.perform(), "perform trusted HTTPS request");
  require(query(transfer, &easy::tls_verify_result) == 0 &&
              query(transfer, &easy::response_code) == 200 &&
              query(transfer, &easy::app_connect_time) > 0 &&
              body == "no-client-cert",
          "Trusted HTTPS did not report a successful TLS handshake");

  body.clear();
  require_ok(transfer.set_client_certificate(cert), "set client certificate");
  require_ok(transfer.set_client_key(key), "set client key");
  require_ok(transfer.perform(), "perform client-authenticated request");
  require(body == "client-cert", "Server did not see the client certificate");

  body.clear();
  require_ok(transfer.set_client_certificate(nullptr),
             "clear client certificate");
  require_ok(transfer.set_client_key(nullptr), "clear client key");
  require_ok(transfer.perform(), "perform request without client certificate");
  require(body == "no-client-cert",
          "Cleared client certificate was still sent");
  require_ok(transfer.set_ca_file(nullptr), "restore default CA configuration");
  require_native_error(transfer.perform(), CURLE_PEER_FAILED_VERIFICATION);
}

} // namespace

int main(int argc, char **argv) {
  try {
    require(
        argc == 2 || argc == 7,
        "Expected an adapter URL or HTTP, proxy and HTTPS fixture arguments");
    const z::web::curl::global global;
    if (argc == 2) {
      check_http_adapter(argv[1]);
      return 0;
    }
    check_http(argv[1], argv[2]);
    check_proxy_connect(argv[3], argv[2]);
    check_https(argv[3], argv[4], argv[5], argv[6]);
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
