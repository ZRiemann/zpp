#include <zpp/spdlog.h>
#include <zpp/web/curl/easy.h>

#include <cstdint>
#include <type_traits>
#include <utility>

NSB_CURL
namespace {

template <typename Value>
CURLcode set_option(CURL *handle, CURLoption option, Value value) noexcept {
  return curl_easy_setopt(handle, option, value);
}

template <typename Value>
CURLcode set_logged_option(CURL *handle, CURLoption option, Value value,
                           [[maybe_unused]] const char *operation) noexcept {
  const CURLcode error = set_option(handle, option, value);
  if constexpr (std::is_pointer_v<Value>) {
    spd_trc("[curl:easy] {}({:p}):{}:{}", operation,
            reinterpret_cast<const void *>(value), static_cast<int>(error),
            curl_easy_strerror(error));
  } else {
    spd_trc("[curl:easy] {}({}):{}:{}", operation, value,
            static_cast<int>(error), curl_easy_strerror(error));
  }
  return error;
}

template <CURLINFO Field, typename Value>
CURLcode get_info(CURL *handle, Value &result) noexcept {
  constexpr unsigned int type =
      static_cast<unsigned int>(Field) & CURLINFO_TYPEMASK;
  static_assert(type == CURLINFO_STRING || type == CURLINFO_LONG ||
                type == CURLINFO_OFF_T);
  using native_type = std::conditional_t<
      type == CURLINFO_STRING, char *,
      std::conditional_t<type == CURLINFO_LONG, long, curl_off_t>>;
  native_type value{};
  if (const CURLcode error = curl_easy_getinfo(handle, Field, &value);
      error != CURLE_OK) {
    return error;
  }
  if constexpr (type == CURLINFO_OFF_T) {
    static_assert(std::is_same_v<Value, std::int64_t>);
    if (!std::in_range<Value>(value)) {
      return CURLE_BAD_FUNCTION_ARGUMENT;
    }
  }
  result = value;
  return CURLE_OK;
}

const char *null_if_empty(const char *value) noexcept {
  return value != nullptr && *value != '\0' ? value : nullptr;
}

CURLcode set_header_option(CURL *handle, CURLoption option,
                           const char *value) noexcept {
  if (value != nullptr &&
      std::string_view{value}.find_first_of("\r\n") != std::string_view::npos) {
    return CURLE_BAD_FUNCTION_ARGUMENT;
  }
  return set_option(handle, option, value);
}

CURLcode set_post_body(CURL *handle, CURLoption option,
                       std::string_view body) noexcept {
  if (!std::in_range<curl_off_t>(body.size())) {
    return CURLE_BAD_FUNCTION_ARGUMENT;
  }
  if (const CURLcode error = set_option(handle, CURLOPT_POSTFIELDSIZE_LARGE,
                                        static_cast<curl_off_t>(body.size()));
      error != CURLE_OK) {
    return error;
  }
  // A null pointer selects the native read callback instead of an empty body.
  return set_option(handle, option, body.empty() ? "" : body.data());
}

} // namespace

easy::~easy() noexcept {
  curl_easy_cleanup(h_);
  spd_trc("[curl:easy] ~easy()");
}

CURLcode easy::init() noexcept {
  if (h_ == nullptr) {
    h_ = curl_easy_init();
  }
  const CURLcode error = h_ == nullptr ? CURLE_FAILED_INIT : CURLE_OK;
  spd_trc("[curl:easy] init():{}:{}", static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::reset() noexcept {
  const CURLcode error = h_ == nullptr ? CURLE_FAILED_INIT : CURLE_OK;
  if (error == CURLE_OK) {
    curl_easy_reset(h_);
  }
  spd_trc("[curl:easy] reset():{}:{}", static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::perform() noexcept {
  const CURLcode error = curl_easy_perform(h_);
  spd_trc("[curl:easy] perform():{}:{}", static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_url(const char *url) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_URL, url);
  spd_trc("[curl:easy] set_url({:.256}):{}:{}", url ? url : "(null)",
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_method(http::method method) noexcept {
  const CURLcode error = [&]() -> CURLcode {
    switch (method) {
    case http::method::get:
      return set_option(h_, CURLOPT_HTTPGET, 1L);
    case http::method::head:
      return set_option(h_, CURLOPT_NOBODY, 1L);
    case http::method::post:
      return set_option(h_, CURLOPT_POST, 1L);
    case http::method::put:
      return set_option(h_, CURLOPT_UPLOAD, 1L);
    }
    return CURLE_BAD_FUNCTION_ARGUMENT;
  }();
  spd_trc("[curl:easy] set_method({}):{}:{}", static_cast<int>(method),
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_custom_method(const char *method) noexcept {
  const CURLcode error = [&]() -> CURLcode {
    constexpr std::string_view token_chars =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
        "!#$%&'*+-.^`_|~";
    if (method != nullptr && std::string_view{method}.find_first_not_of(
                                 token_chars) != std::string_view::npos) {
      return CURLE_BAD_FUNCTION_ARGUMENT;
    }
    return set_option(h_, CURLOPT_CUSTOMREQUEST, null_if_empty(method));
  }();
  spd_trc("[curl:easy] set_custom_method({:.256}):{}:{}",
          method ? method : "(null)", static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_post_body_copy(std::string_view body) noexcept {
  const CURLcode error = set_post_body(h_, CURLOPT_COPYPOSTFIELDS, body);
  spd_trc("[curl:easy] set_post_body_copy({}):{}:{}", body.size(),
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_post_body_view(std::string_view body) noexcept {
  const CURLcode error = set_post_body(h_, CURLOPT_POSTFIELDS, body);
  spd_trc("[curl:easy] set_post_body_view({}):{}:{}", body.size(),
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_upload_size(curl_off_t size) noexcept {
  const CURLcode error = [&]() -> CURLcode {
    if (size < -1) {
      return CURLE_BAD_FUNCTION_ARGUMENT;
    }
    return set_option(h_, CURLOPT_INFILESIZE_LARGE, size);
  }();
  spd_trc("[curl:easy] set_upload_size({}):{}:{}", size,
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_headers(curl_slist *headers) noexcept {
  const CURLcode error = [&]() -> CURLcode {
    for (const curl_slist *entry = headers; entry != nullptr;
         entry = entry->next) {
      if (entry->data == nullptr || std::string_view{entry->data}.find_first_of(
                                        "\r\n") != std::string_view::npos) {
        return CURLE_BAD_FUNCTION_ARGUMENT;
      }
    }
    return set_option(h_, CURLOPT_HTTPHEADER, headers);
  }();
  spd_trc("[curl:easy] set_headers({:p}):{}:{}",
          static_cast<const void *>(headers), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_user_agent(const char *user_agent) noexcept {
  const CURLcode error =
      set_header_option(h_, CURLOPT_USERAGENT, null_if_empty(user_agent));
  spd_trc("[curl:easy] set_user_agent({:.256}):{}:{}",
          user_agent ? user_agent : "(null)", static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_verbose(bool enabled) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_VERBOSE, enabled ? 1L : 0L);
  spd_trc("[curl:easy] set_verbose({}):{}:{}", enabled, static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_error_buffer(std::span<char> buffer) noexcept {
  const CURLcode error = [&]() -> CURLcode {
    if (!buffer.empty() && buffer.size() < CURL_ERROR_SIZE) {
      return CURLE_BAD_FUNCTION_ARGUMENT;
    }
    return set_option(h_, CURLOPT_ERRORBUFFER,
                      buffer.empty() ? nullptr : buffer.data());
  }();
  spd_trc("[curl:easy] set_error_buffer({}):{}:{}", buffer.size(),
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_read_callback(curl_read_callback fn) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_READFUNCTION, fn);
  spd_trc("[curl:easy] set_read_callback({:p}):{}:{}",
          reinterpret_cast<const void *>(fn), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_read_data(void *context) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_READDATA, context);
  spd_trc("[curl:easy] set_read_data({:p}):{}:{}", context,
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_write_callback(curl_write_callback fn) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_WRITEFUNCTION, fn);
  spd_trc("[curl:easy] set_write_callback({:p}):{}:{}",
          reinterpret_cast<const void *>(fn), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_write_data(void *context) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_WRITEDATA, context);
  spd_trc("[curl:easy] set_write_data({:p}):{}:{}", context,
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_header_callback(curl_write_callback fn) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_HEADERFUNCTION, fn);
  spd_trc("[curl:easy] set_header_callback({:p}):{}:{}",
          reinterpret_cast<const void *>(fn), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_header_data(void *context) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_HEADERDATA, context);
  spd_trc("[curl:easy] set_header_data({:p}):{}:{}", context,
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_connect_timeout(std::chrono::milliseconds timeout) noexcept {
  const CURLcode error = [&]() -> CURLcode {
    if (timeout.count() < 0 || !std::in_range<long>(timeout.count())) {
      return CURLE_BAD_FUNCTION_ARGUMENT;
    }
    return set_option(h_, CURLOPT_CONNECTTIMEOUT_MS,
                      static_cast<long>(timeout.count()));
  }();
  spd_trc("[curl:easy] set_connect_timeout({}):{}:{}", timeout.count(),
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_timeout(std::chrono::milliseconds timeout) noexcept {
  const CURLcode error = [&]() -> CURLcode {
    if (timeout.count() < 0 || !std::in_range<long>(timeout.count())) {
      return CURLE_BAD_FUNCTION_ARGUMENT;
    }
    return set_option(h_, CURLOPT_TIMEOUT_MS,
                      static_cast<long>(timeout.count()));
  }();
  spd_trc("[curl:easy] set_timeout({}):{}:{}", timeout.count(),
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_low_speed_limit(long bytes_per_second,
                                   std::chrono::seconds duration) noexcept {
  const CURLcode error = [&]() -> CURLcode {
    if (bytes_per_second < 0 || duration.count() < 0 ||
        !std::in_range<long>(duration.count())) {
      return CURLE_BAD_FUNCTION_ARGUMENT;
    }
    if (const CURLcode error =
            set_option(h_, CURLOPT_LOW_SPEED_LIMIT,
                       duration.count() == 0 ? 0L : bytes_per_second);
        error != CURLE_OK) {
      return error;
    }
    return set_option(h_, CURLOPT_LOW_SPEED_TIME,
                      static_cast<long>(duration.count()));
  }();
  spd_trc("[curl:easy] set_low_speed_limit({}, {}):{}:{}", bytes_per_second,
          duration.count(), static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_follow_redirects(bool enabled) noexcept {
  const CURLcode error =
      set_option(h_, CURLOPT_FOLLOWLOCATION,
                 enabled ? static_cast<long>(CURLFOLLOW_OBEYCODE) : 0L);
  spd_trc("[curl:easy] set_follow_redirects({}):{}:{}", enabled,
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_max_redirects(long limit) noexcept {
  const CURLcode error = [&]() -> CURLcode {
    if (limit < -1) {
      return CURLE_BAD_FUNCTION_ARGUMENT;
    }
    return set_option(h_, CURLOPT_MAXREDIRS, limit);
  }();
  spd_trc("[curl:easy] set_max_redirects({}):{}:{}", limit,
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_fail_on_http_error(bool enabled) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_FAILONERROR, enabled ? 1L : 0L);
  spd_trc("[curl:easy] set_fail_on_http_error({}):{}:{}", enabled,
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_accept_encoding(const char *encodings) noexcept {
  const CURLcode error =
      set_header_option(h_, CURLOPT_ACCEPT_ENCODING, encodings);
  spd_trc("[curl:easy] set_accept_encoding({:.256}):{}:{}",
          encodings ? encodings : "(null)", static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_proxy(const char *proxy) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_PROXY, proxy);
  spd_trc("[curl:easy] set_proxy({:p}):{}:{}", static_cast<const void *>(proxy),
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_no_proxy(const char *hosts) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_NOPROXY, hosts);
  spd_trc("[curl:easy] set_no_proxy({:.256}):{}:{}", hosts ? hosts : "(null)",
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_http_basic_auth(const char *username,
                                   const char *password) noexcept {
  const CURLcode error = [&]() -> CURLcode {
    if (const CURLcode error = set_option(h_, CURLOPT_USERNAME, username);
        error != CURLE_OK) {
      return error;
    }
    return set_option(h_, CURLOPT_PASSWORD, password);
  }();
  spd_trc("[curl:easy] set_http_basic_auth({:p}, {:p}):{}:{}",
          static_cast<const void *>(username),
          static_cast<const void *>(password), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_ca_file(const char *path) noexcept {
  path = null_if_empty(path);
  [[maybe_unused]] const char *input_path = path;
  const CURLcode error = [&]() -> CURLcode {
    if (path == nullptr) {
      if (const CURLcode error = get_info<CURLINFO_CAINFO>(h_, path);
          error != CURLE_OK) {
        return error;
      }
    }
    return set_option(h_, CURLOPT_CAINFO, path);
  }();
  spd_trc("[curl:easy] set_ca_file({:p}):{}:{}",
          static_cast<const void *>(input_path), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_client_certificate(const char *path) noexcept {
  path = null_if_empty(path);
  const CURLcode error = set_option(h_, CURLOPT_SSLCERT, path);
  spd_trc("[curl:easy] set_client_certificate({:p}):{}:{}",
          static_cast<const void *>(path), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_client_key(const char *path) noexcept {
  path = null_if_empty(path);
  const CURLcode error = set_option(h_, CURLOPT_SSLKEY, path);
  spd_trc("[curl:easy] set_client_key({:p}):{}:{}",
          static_cast<const void *>(path), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::response_code(long &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_RESPONSE_CODE>(h_, value);
  spd_trc("[curl:easy] response_code({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::effective_url(const char *&value) const noexcept {
  const CURLcode error = get_info<CURLINFO_EFFECTIVE_URL>(h_, value);
  spd_trc("[curl:easy] effective_url({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::scheme(const char *&value) const noexcept {
  const CURLcode error = get_info<CURLINFO_SCHEME>(h_, value);
  spd_trc("[curl:easy] scheme({:p}):{}:{}", static_cast<const void *>(&value),
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::content_type(const char *&value) const noexcept {
  const CURLcode error = get_info<CURLINFO_CONTENT_TYPE>(h_, value);
  spd_trc("[curl:easy] content_type({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::http_version(long &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_HTTP_VERSION>(h_, value);
  spd_trc("[curl:easy] http_version({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::redirect_count(long &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_REDIRECT_COUNT>(h_, value);
  spd_trc("[curl:easy] redirect_count({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::uploaded_bytes(std::int64_t &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_SIZE_UPLOAD_T>(h_, value);
  spd_trc("[curl:easy] uploaded_bytes({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::downloaded_bytes(std::int64_t &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_SIZE_DOWNLOAD_T>(h_, value);
  spd_trc("[curl:easy] downloaded_bytes({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::primary_ip(const char *&value) const noexcept {
  const CURLcode error = get_info<CURLINFO_PRIMARY_IP>(h_, value);
  spd_trc("[curl:easy] primary_ip({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::primary_port(long &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_PRIMARY_PORT>(h_, value);
  spd_trc("[curl:easy] primary_port({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::local_ip(const char *&value) const noexcept {
  const CURLcode error = get_info<CURLINFO_LOCAL_IP>(h_, value);
  spd_trc("[curl:easy] local_ip({:p}):{}:{}", static_cast<const void *>(&value),
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::local_port(long &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_LOCAL_PORT>(h_, value);
  spd_trc("[curl:easy] local_port({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::proxy_connect_code(long &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_HTTP_CONNECTCODE>(h_, value);
  spd_trc("[curl:easy] proxy_connect_code({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::tls_verify_result(long &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_SSL_VERIFYRESULT>(h_, value);
  spd_trc("[curl:easy] tls_verify_result({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::name_lookup_time(std::int64_t &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_NAMELOOKUP_TIME_T>(h_, value);
  spd_trc("[curl:easy] name_lookup_time({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::connect_time(std::int64_t &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_CONNECT_TIME_T>(h_, value);
  spd_trc("[curl:easy] connect_time({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::app_connect_time(std::int64_t &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_APPCONNECT_TIME_T>(h_, value);
  spd_trc("[curl:easy] app_connect_time({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::pretransfer_time(std::int64_t &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_PRETRANSFER_TIME_T>(h_, value);
  spd_trc("[curl:easy] pretransfer_time({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::start_transfer_time(std::int64_t &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_STARTTRANSFER_TIME_T>(h_, value);
  spd_trc("[curl:easy] start_transfer_time({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::redirect_time(std::int64_t &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_REDIRECT_TIME_T>(h_, value);
  spd_trc("[curl:easy] redirect_time({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::total_time(std::int64_t &value) const noexcept {
  const CURLcode error = get_info<CURLINFO_TOTAL_TIME_T>(h_, value);
  spd_trc("[curl:easy] total_time({:p}):{}:{}",
          static_cast<const void *>(&value), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_seek_callback(curl_seek_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_SEEKFUNCTION, fn, "set_seek_callback");
}

CURLcode easy::set_seek_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_SEEKDATA, context, "set_seek_data");
}

CURLcode easy::set_progress_callback(curl_xferinfo_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_XFERINFOFUNCTION, fn,
                           "set_progress_callback");
}

CURLcode easy::set_progress_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_XFERINFODATA, context,
                           "set_progress_data");
}

CURLcode easy::set_debug_callback(curl_debug_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_DEBUGFUNCTION, fn, "set_debug_callback");
}

CURLcode easy::set_debug_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_DEBUGDATA, context, "set_debug_data");
}

CURLcode easy::set_prereq_callback(curl_prereq_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_PREREQFUNCTION, fn,
                           "set_prereq_callback");
}

CURLcode easy::set_prereq_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_PREREQDATA, context, "set_prereq_data");
}

CURLcode easy::set_trailer_callback(curl_trailer_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_TRAILERFUNCTION, fn,
                           "set_trailer_callback");
}

CURLcode easy::set_trailer_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_TRAILERDATA, context,
                           "set_trailer_data");
}

CURLcode easy::set_open_socket_callback(curl_opensocket_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_OPENSOCKETFUNCTION, fn,
                           "set_open_socket_callback");
}

CURLcode easy::set_open_socket_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_OPENSOCKETDATA, context,
                           "set_open_socket_data");
}

CURLcode
easy::set_close_socket_callback(curl_closesocket_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_CLOSESOCKETFUNCTION, fn,
                           "set_close_socket_callback");
}

CURLcode easy::set_close_socket_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_CLOSESOCKETDATA, context,
                           "set_close_socket_data");
}

CURLcode easy::set_socket_option_callback(curl_sockopt_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_SOCKOPTFUNCTION, fn,
                           "set_socket_option_callback");
}

CURLcode easy::set_socket_option_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_SOCKOPTDATA, context,
                           "set_socket_option_data");
}

CURLcode easy::set_ssl_ctx_callback(curl_ssl_ctx_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_SSL_CTX_FUNCTION, fn,
                           "set_ssl_ctx_callback");
}

CURLcode easy::set_ssl_ctx_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_SSL_CTX_DATA, context,
                           "set_ssl_ctx_data");
}

CURLcode
easy::set_resolver_start_callback(curl_resolver_start_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_RESOLVER_START_FUNCTION, fn,
                           "set_resolver_start_callback");
}

CURLcode easy::set_resolver_start_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_RESOLVER_START_DATA, context,
                           "set_resolver_start_data");
}

CURLcode easy::set_hsts_read_callback(curl_hstsread_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_HSTSREADFUNCTION, fn,
                           "set_hsts_read_callback");
}

CURLcode easy::set_hsts_read_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_HSTSREADDATA, context,
                           "set_hsts_read_data");
}

CURLcode easy::set_hsts_write_callback(curl_hstswrite_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_HSTSWRITEFUNCTION, fn,
                           "set_hsts_write_callback");
}

CURLcode easy::set_hsts_write_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_HSTSWRITEDATA, context,
                           "set_hsts_write_data");
}

CURLcode easy::set_ssh_host_key_callback(curl_sshhostkeycallback fn) noexcept {
  return set_logged_option(h_, CURLOPT_SSH_HOSTKEYFUNCTION, fn,
                           "set_ssh_host_key_callback");
}

CURLcode easy::set_ssh_host_key_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_SSH_HOSTKEYDATA, context,
                           "set_ssh_host_key_data");
}

CURLcode easy::set_ssh_key_callback(curl_sshkeycallback fn) noexcept {
  return set_logged_option(h_, CURLOPT_SSH_KEYFUNCTION, fn,
                           "set_ssh_key_callback");
}

CURLcode easy::set_ssh_key_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_SSH_KEYDATA, context,
                           "set_ssh_key_data");
}

CURLcode easy::set_interleave_callback(curl_write_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_INTERLEAVEFUNCTION, fn,
                           "set_interleave_callback");
}

CURLcode easy::set_interleave_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_INTERLEAVEDATA, context,
                           "set_interleave_data");
}

CURLcode easy::set_chunk_begin_callback(curl_chunk_bgn_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_CHUNK_BGN_FUNCTION, fn,
                           "set_chunk_begin_callback");
}

CURLcode easy::set_chunk_end_callback(curl_chunk_end_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_CHUNK_END_FUNCTION, fn,
                           "set_chunk_end_callback");
}

CURLcode easy::set_fnmatch_callback(curl_fnmatch_callback fn) noexcept {
  return set_logged_option(h_, CURLOPT_FNMATCH_FUNCTION, fn,
                           "set_fnmatch_callback");
}

CURLcode easy::set_fnmatch_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_FNMATCH_DATA, context,
                           "set_fnmatch_data");
}

CURLcode easy::set_chunk_data(void *context) noexcept {
  return set_logged_option(h_, CURLOPT_CHUNK_DATA, context, "set_chunk_data");
}

CURLcode easy::set_progress_enabled(bool enabled) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_NOPROGRESS, enabled ? 0L : 1L);
  spd_trc("[curl:easy] set_progress_enabled({}):{}:{}", enabled,
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_hsts_control(long flags) noexcept {
  return set_logged_option(h_, CURLOPT_HSTS_CTRL, flags, "set_hsts_control");
}

CURLcode easy::set_ssh_known_hosts(const char *path) noexcept {
  return set_logged_option(h_, CURLOPT_SSH_KNOWNHOSTS, path,
                           "set_ssh_known_hosts");
}

CURLcode easy::set_rtsp_request(long request) noexcept {
  return set_logged_option(h_, CURLOPT_RTSP_REQUEST, request,
                           "set_rtsp_request");
}

CURLcode easy::set_rtsp_stream_uri(const char *uri) noexcept {
  return set_logged_option(h_, CURLOPT_RTSP_STREAM_URI, uri,
                           "set_rtsp_stream_uri");
}

CURLcode easy::set_rtsp_transport(const char *transport) noexcept {
  return set_logged_option(h_, CURLOPT_RTSP_TRANSPORT, transport,
                           "set_rtsp_transport");
}

CURLcode easy::set_wildcard_match(bool enabled) noexcept {
  const CURLcode error = set_option(h_, CURLOPT_WILDCARDMATCH, enabled ? 1L : 0L);
  spd_trc("[curl:easy] set_wildcard_match({}):{}:{}", enabled,
          static_cast<int>(error), curl_easy_strerror(error));
  return error;
}

CURLcode easy::set_http_version(long version) noexcept {
  return set_logged_option(h_, CURLOPT_HTTP_VERSION, version,
                           "set_http_version");
}

CURLcode easy::set_share(CURLSH *share) noexcept {
  return set_logged_option(h_, CURLOPT_SHARE, share, "set_share");
}

CURLcode easy::pause(int action) noexcept {
  const CURLcode error =
      h_ == nullptr ? CURLE_BAD_FUNCTION_ARGUMENT : curl_easy_pause(h_, action);
  spd_trc("[curl:easy] pause({}):{}:{}", action, static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode easy::export_ssl_sessions(curl_ssls_export_cb *fn,
                                   void *context) noexcept {
  const CURLcode error = h_ == nullptr ? CURLE_BAD_FUNCTION_ARGUMENT
                                       : curl_easy_ssls_export(h_, fn, context);
  spd_trc("[curl:easy] export_ssl_sessions({:p}, {:p}):{}:{}",
          reinterpret_cast<const void *>(fn), context, static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

CURLcode
easy::import_ssl_session(const char *session_key,
                         std::span<const unsigned char> hash,
                         std::span<const unsigned char> data) noexcept {
  const CURLcode error =
      h_ == nullptr
          ? CURLE_BAD_FUNCTION_ARGUMENT
          : curl_easy_ssls_import(h_, session_key, hash.data(), hash.size(),
                                  data.data(), data.size());
  spd_trc("[curl:easy] import_ssl_session(<redacted>, {}, {}):{}:{}",
          hash.size(), data.size(), static_cast<int>(error),
          curl_easy_strerror(error));
  return error;
}

NSE_CURL
