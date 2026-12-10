#include <zpp/web/curl/easy.h>
#include <zpp/web/curl/global.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/socket.h>
#include <unistd.h>
#endif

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

void require_code(CURLcode code, CURLcode expected, const char *operation) {
  if (code != expected) {
    throw std::runtime_error(std::string{operation} + " expected " +
                             curl_easy_strerror(expected) + ", got " +
                             std::to_string(static_cast<int>(code)) + ' ' +
                             curl_easy_strerror(code));
  }
}

void configure(easy &transfer, const std::string &url) {
  require_ok(transfer.init(), "init native test transfer");
  require_ok(transfer.set_proxy(""), "disable proxy");
  require_ok(transfer.set_connect_timeout(2s), "set connect timeout");
  require_ok(transfer.set_timeout(5s), "set transfer timeout");
  require_ok(transfer.set_url(url.c_str()), "set fixture URL");
}

std::size_t append_chunk(char *data, std::size_t size, std::size_t count,
                         void *context) noexcept {
  try {
    static_cast<std::string *>(context)->append(data, size * count);
    return size * count;
  } catch (...) {
    return CURL_WRITEFUNC_ERROR;
  }
}

void record_body(easy &transfer, std::string &body) {
  require_ok(transfer.set_write_callback(append_chunk),
             "set native test writer");
  require_ok(transfer.set_write_data(&body), "set native test writer context");
}

template <typename Value>
void check_option(easy &empty, easy &transfer, CURL *reference,
                  CURLcode (easy::*set)(Value) noexcept, CURLoption option,
                  Value value) {
  const curl_easyoption *description = curl_easy_option_by_id(option);
  require(description != nullptr, "Native option missing");
  require_code((empty.*set)(value), CURLE_BAD_FUNCTION_ARGUMENT,
               description->name);
  require_code((transfer.*set)(value),
               curl_easy_setopt(reference, option, value), description->name);
  require_code((transfer.*set)(nullptr),
               curl_easy_setopt(reference, option, static_cast<Value>(nullptr)),
               description->name);
}

CURLcode empty_session_export(CURL *, void *, const char *,
                              const unsigned char *, std::size_t,
                              const unsigned char *, std::size_t, curl_off_t,
                              int, const char *, std::size_t) noexcept {
  return CURLE_OK;
}

int reject_ssh_host_key(void *, int, const char *, std::size_t) noexcept {
  return CURLE_PEER_FAILED_VERIFICATION;
}

int reject_unknown_ssh_key(CURL *, const curl_khkey *, const curl_khkey *,
                           curl_khmatch, void *) noexcept {
  return CURLKHSTAT_REJECT;
}

void check_registrations() {
  using curl_handle = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;
  const curl_handle reference{curl_easy_init(), curl_easy_cleanup};
  require(reference != nullptr, "init reference curl handle");
  int context = 0;
  easy empty;
  easy transfer;
  require_ok(transfer.init(), "init callback registration handle");

  check_option<curl_seek_callback>(empty, transfer, reference.get(),
                                   &easy::set_seek_callback,
                                   CURLOPT_SEEKFUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(), &easy::set_seek_data,
                       CURLOPT_SEEKDATA, &context);
  check_option<curl_xferinfo_callback>(empty, transfer, reference.get(),
                                       &easy::set_progress_callback,
                                       CURLOPT_XFERINFOFUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_progress_data, CURLOPT_XFERINFODATA,
                       &context);
  check_option<curl_debug_callback>(empty, transfer, reference.get(),
                                    &easy::set_debug_callback,
                                    CURLOPT_DEBUGFUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(), &easy::set_debug_data,
                       CURLOPT_DEBUGDATA, &context);
  check_option<curl_prereq_callback>(empty, transfer, reference.get(),
                                     &easy::set_prereq_callback,
                                     CURLOPT_PREREQFUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(), &easy::set_prereq_data,
                       CURLOPT_PREREQDATA, &context);
  check_option<curl_trailer_callback>(empty, transfer, reference.get(),
                                      &easy::set_trailer_callback,
                                      CURLOPT_TRAILERFUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_trailer_data, CURLOPT_TRAILERDATA, &context);
  check_option<curl_opensocket_callback>(empty, transfer, reference.get(),
                                         &easy::set_open_socket_callback,
                                         CURLOPT_OPENSOCKETFUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_open_socket_data, CURLOPT_OPENSOCKETDATA,
                       &context);
  check_option<curl_closesocket_callback>(empty, transfer, reference.get(),
                                          &easy::set_close_socket_callback,
                                          CURLOPT_CLOSESOCKETFUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_close_socket_data, CURLOPT_CLOSESOCKETDATA,
                       &context);
  check_option<curl_sockopt_callback>(empty, transfer, reference.get(),
                                      &easy::set_socket_option_callback,
                                      CURLOPT_SOCKOPTFUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_socket_option_data, CURLOPT_SOCKOPTDATA,
                       &context);
  check_option<curl_ssl_ctx_callback>(empty, transfer, reference.get(),
                                      &easy::set_ssl_ctx_callback,
                                      CURLOPT_SSL_CTX_FUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_ssl_ctx_data, CURLOPT_SSL_CTX_DATA, &context);
  check_option<curl_resolver_start_callback>(
      empty, transfer, reference.get(), &easy::set_resolver_start_callback,
      CURLOPT_RESOLVER_START_FUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_resolver_start_data,
                       CURLOPT_RESOLVER_START_DATA, &context);
  check_option<curl_hstsread_callback>(empty, transfer, reference.get(),
                                       &easy::set_hsts_read_callback,
                                       CURLOPT_HSTSREADFUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_hsts_read_data, CURLOPT_HSTSREADDATA,
                       &context);
  check_option<curl_hstswrite_callback>(empty, transfer, reference.get(),
                                        &easy::set_hsts_write_callback,
                                        CURLOPT_HSTSWRITEFUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_hsts_write_data, CURLOPT_HSTSWRITEDATA,
                       &context);
  check_option<curl_sshhostkeycallback>(
      empty, transfer, reference.get(), &easy::set_ssh_host_key_callback,
      CURLOPT_SSH_HOSTKEYFUNCTION, reject_ssh_host_key);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_ssh_host_key_data, CURLOPT_SSH_HOSTKEYDATA,
                       &context);
  check_option<curl_sshkeycallback>(
      empty, transfer, reference.get(), &easy::set_ssh_key_callback,
      CURLOPT_SSH_KEYFUNCTION, reject_unknown_ssh_key);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_ssh_key_data, CURLOPT_SSH_KEYDATA, &context);
  check_option<const char *>(empty, transfer, reference.get(),
                             &easy::set_ssh_known_hosts, CURLOPT_SSH_KNOWNHOSTS,
                             "fixture-known-hosts");
  check_option<curl_write_callback>(empty, transfer, reference.get(),
                                    &easy::set_interleave_callback,
                                    CURLOPT_INTERLEAVEFUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_interleave_data, CURLOPT_INTERLEAVEDATA,
                       &context);
  check_option<curl_chunk_bgn_callback>(empty, transfer, reference.get(),
                                        &easy::set_chunk_begin_callback,
                                        CURLOPT_CHUNK_BGN_FUNCTION, nullptr);
  check_option<curl_chunk_end_callback>(empty, transfer, reference.get(),
                                        &easy::set_chunk_end_callback,
                                        CURLOPT_CHUNK_END_FUNCTION, nullptr);
  check_option<curl_fnmatch_callback>(empty, transfer, reference.get(),
                                      &easy::set_fnmatch_callback,
                                      CURLOPT_FNMATCH_FUNCTION, nullptr);
  check_option<void *>(empty, transfer, reference.get(),
                       &easy::set_fnmatch_data, CURLOPT_FNMATCH_DATA, &context);
  check_option<void *>(empty, transfer, reference.get(), &easy::set_chunk_data,
                       CURLOPT_CHUNK_DATA, &context);
  require_code(empty.reset(), CURLE_FAILED_INIT, "reset empty handle");
  require_code(empty.pause(CURLPAUSE_CONT), CURLE_BAD_FUNCTION_ARGUMENT,
               "pause empty handle");
  require_code(empty.export_ssl_sessions(empty_session_export, nullptr),
               CURLE_BAD_FUNCTION_ARGUMENT, "export from empty handle");
  require_code(empty.import_ssl_session(nullptr, {}, {}),
               CURLE_BAD_FUNCTION_ARGUMENT, "import into empty handle");
}

struct upload_stream {
  std::string_view payload;
  std::size_t position{0};
  unsigned rewinds{0};

  static std::size_t read(char *buffer, std::size_t size, std::size_t count,
                          void *context) noexcept {
    auto &self = *static_cast<upload_stream *>(context);
    const auto length =
        std::min(size * count, self.payload.size() - self.position);
    if (length != 0) {
      std::memcpy(buffer, self.payload.data() + self.position, length);
      self.position += length;
    }
    return length;
  }

  static int seek(void *context, curl_off_t offset, int origin) noexcept {
    auto &self = *static_cast<upload_stream *>(context);
    if (origin != SEEK_SET || offset != 0) {
      return CURL_SEEKFUNC_CANTSEEK;
    }
    self.position = 0;
    ++self.rewinds;
    return CURL_SEEKFUNC_OK;
  }
};

void configure_upload(easy &transfer, upload_stream &upload, curl_off_t size) {
  require_ok(transfer.set_method(method::put), "select PUT");
  require_ok(transfer.set_upload_size(size), "set upload size");
  require_ok(transfer.set_read_callback(upload_stream::read),
             "set stream reader");
  require_ok(transfer.set_read_data(&upload), "set stream reader context");
}

int checksum_trailer(curl_slist **list, void *context) noexcept {
  ++*static_cast<unsigned *>(context);
  *list = curl_slist_append(nullptr, "X-Checksum: fixture-value");
  return *list != nullptr ? CURL_TRAILERFUNC_OK : CURL_TRAILERFUNC_ABORT;
}

void check_upload(const std::string &http) {
  const std::string_view payload{"a\0b", 3};
  std::string received;
  upload_stream upload{payload};
  unsigned trailers = 0;
  const std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers{
      curl_slist_append(nullptr, "Trailer: X-Checksum"), curl_slist_free_all};
  require(headers != nullptr, "allocate Trailer header");
  easy transfer;
  configure(transfer, http + "/redirect");
  record_body(transfer, received);
  configure_upload(transfer, upload, static_cast<curl_off_t>(payload.size()));
  require_ok(transfer.set_follow_redirects(true), "follow 307 redirect");
  require_ok(transfer.set_seek_callback(upload_stream::seek),
             "set seek callback");
  require_ok(transfer.set_seek_data(&upload), "set seek context");
  require_ok(transfer.perform(), "replay upload after 307");
  require(upload.rewinds == 1 && received == "PUT|||" + std::string{payload},
          "Seek did not replay the streaming upload");

  upload.position = 0;
  received.clear();
  require_ok(transfer.set_url((http + "/trailer").c_str()), "set trailer URL");
  require_ok(transfer.set_upload_size(-1), "use chunked upload");
  require_ok(transfer.set_http_version(CURL_HTTP_VERSION_1_1),
             "select HTTP/1.1");
  require_ok(transfer.set_headers(headers.get()), "declare request trailer");
  require_ok(transfer.set_trailer_callback(checksum_trailer),
             "set trailer callback");
  require_ok(transfer.set_trailer_data(&trailers), "set trailer context");
  require_ok(transfer.perform(), "send chunked upload with trailer");
  require(trailers == 1 && received == "fixture-value|" + std::string{payload},
          "Request trailer or body did not reach the server");
}

struct paused_transfer {
  upload_stream upload{"paused payload"};
  std::string response;
  easy *transfer{nullptr};
  CURLcode resume_error{CURLE_OK};
  unsigned resumes{0};
  bool reader_paused{false};
  bool header_paused{false};
  bool writer_paused{false};
  bool waiting_to_resume{false};

  static std::size_t read(char *buffer, std::size_t size, std::size_t count,
                          void *context) noexcept {
    auto &self = *static_cast<paused_transfer *>(context);
    if (!self.reader_paused) {
      self.reader_paused = true;
      self.waiting_to_resume = true;
      return CURL_READFUNC_PAUSE;
    }
    return upload_stream::read(buffer, size, count, &self.upload);
  }

  static std::size_t header(char *, std::size_t size, std::size_t count,
                            void *context) noexcept {
    auto &self = *static_cast<paused_transfer *>(context);
    if (!self.header_paused) {
      self.header_paused = true;
      self.waiting_to_resume = true;
      return CURL_WRITEFUNC_PAUSE;
    }
    return size * count;
  }

  static std::size_t write(char *data, std::size_t size, std::size_t count,
                           void *context) noexcept {
    auto &self = *static_cast<paused_transfer *>(context);
    if (!self.writer_paused) {
      self.writer_paused = true;
      self.waiting_to_resume = true;
      return CURL_WRITEFUNC_PAUSE;
    }
    return append_chunk(data, size, count, &self.response);
  }

  static int progress(void *context, curl_off_t, curl_off_t, curl_off_t,
                      curl_off_t) noexcept {
    auto &self = *static_cast<paused_transfer *>(context);
    if (self.waiting_to_resume) {
      self.waiting_to_resume = false;
      ++self.resumes;
      self.resume_error = self.transfer->pause(CURLPAUSE_CONT);
    }
    return self.resume_error == CURLE_OK ? 0 : 1;
  }
};

void check_pause(const std::string &http) {
  paused_transfer paused;
  easy transfer;
  configure(transfer, http + "/probe");
  paused.transfer = &transfer;
  require_ok(transfer.set_method(method::put), "select PUT for pause");
  require_ok(transfer.set_upload_size(paused.upload.payload.size()),
             "set paused upload size");
  require_ok(transfer.set_read_callback(paused_transfer::read),
             "set pausing reader");
  require_ok(transfer.set_read_data(&paused), "set pausing reader context");
  require_ok(transfer.set_header_callback(paused_transfer::header),
             "set pausing header");
  require_ok(transfer.set_header_data(&paused), "set pausing header context");
  require_ok(transfer.set_write_callback(paused_transfer::write),
             "set pausing writer");
  require_ok(transfer.set_write_data(&paused), "set pausing writer context");
  require_ok(transfer.set_progress_callback(paused_transfer::progress),
             "set resume callback");
  require_ok(transfer.set_progress_data(&paused), "set resume context");
  require_ok(transfer.set_progress_enabled(true), "enable resume callback");
  const auto result = transfer.perform();
  require_ok(paused.resume_error, "resume paused transfer");
  require_ok(result, "perform pausing transfer");
  require(paused.resumes == 3 && paused.response == "PUT|||paused payload",
          "Paused reader, header or body did not resume with intact data");
}

int abort_progress(void *context, curl_off_t, curl_off_t, curl_off_t,
                   curl_off_t) noexcept {
  ++*static_cast<unsigned *>(context);
  return 1;
}

int reject_connection(void *context, char *primary_ip, char *local_ip,
                      int primary_port, int local_port) noexcept {
  auto &observed = *static_cast<bool *>(context);
  observed = primary_ip != nullptr && local_ip != nullptr &&
             std::string_view{primary_ip} == "127.0.0.1" &&
             std::string_view{local_ip} == "127.0.0.1" && primary_port > 0 &&
             local_port > 0;
  return CURL_PREREQFUNC_ABORT;
}

int trace_request(CURL *, curl_infotype type, char *, std::size_t,
                  void *context) noexcept {
  if (type == CURLINFO_HEADER_OUT) {
    ++*static_cast<unsigned *>(context);
  }
  return 0;
}

void check_diagnostics(const std::string &http) {
  std::string received;
  unsigned progress = 0;
  unsigned traced = 0;
  bool connected = false;
  easy transfer;
  configure(transfer, http + "/probe");
  record_body(transfer, received);
  require_ok(transfer.set_progress_callback(abort_progress),
             "set progress callback");
  require_ok(transfer.set_progress_data(&progress), "set progress context");
  require_ok(transfer.set_debug_callback(trace_request), "set debug callback");
  require_ok(transfer.set_debug_data(&traced), "set debug context");
  require_ok(transfer.perform(), "transfer with native defaults");
  require(progress == 0 && traced == 0,
          "Registering callbacks changed native defaults");

  require_ok(transfer.init(), "repeat init with callbacks configured");
  require_ok(transfer.set_verbose(true), "enable debug callback");
  require_ok(transfer.perform(), "transfer with debug callback");
  require(traced == 1, "Debug callback did not see an outgoing request");

  require_ok(transfer.set_progress_enabled(true), "enable progress callback");
  require_code(transfer.perform(), CURLE_ABORTED_BY_CALLBACK,
               "progress cancels transfer");
  require(progress == 1, "Progress callback did not receive its context");
  require_ok(transfer.set_progress_callback(nullptr),
             "clear progress callback");
  require_ok(transfer.set_progress_data(nullptr), "clear progress context");
  require_ok(transfer.set_progress_enabled(false), "restore progress default");

  require_ok(transfer.set_prereq_callback(reject_connection),
             "set prerequisite callback");
  require_ok(transfer.set_prereq_data(&connected), "set prerequisite context");
  require_code(transfer.perform(), CURLE_ABORTED_BY_CALLBACK,
               "prerequisite cancels transfer");
  require(connected && traced == 1,
          "Prerequisite callback ran outside the connection/request boundary");

  require_ok(transfer.reset(), "reset native options");
  configure(transfer, http + "/probe");
  record_body(transfer, received);
  require_ok(transfer.perform(), "request after resetting native callbacks");
  require(traced == 1, "Reset left the debug callback active");
}

struct socket_counts {
  unsigned opened{0};
  unsigned configured{0};
  unsigned closed{0};

  static curl_socket_t open(void *context, curlsocktype purpose,
                            curl_sockaddr *address) noexcept {
    if (purpose != CURLSOCKTYPE_IPCXN) {
      return CURL_SOCKET_BAD;
    }
    const auto socket =
        ::socket(address->family, address->socktype, address->protocol);
    if (socket != CURL_SOCKET_BAD) {
      ++static_cast<socket_counts *>(context)->opened;
    }
    return socket;
  }

  static int configure(void *context, curl_socket_t, curlsocktype) noexcept {
    ++static_cast<socket_counts *>(context)->configured;
    return CURL_SOCKOPT_OK;
  }

  static int close(void *context, curl_socket_t socket) noexcept {
    ++static_cast<socket_counts *>(context)->closed;
#ifdef _WIN32
    return ::closesocket(socket) == 0 ? 0 : 1;
#else
    return ::close(socket) == 0 ? 0 : 1;
#endif
  }
};

void check_socket_lifetime(const std::string &http) {
  std::string received;
  socket_counts sockets;
  {
    easy transfer;
    configure(transfer, http + "/keep-alive");
    record_body(transfer, received);
    require_ok(transfer.set_open_socket_callback(socket_counts::open),
               "set open socket");
    require_ok(transfer.set_open_socket_data(&sockets),
               "set open socket context");
    require_ok(transfer.set_socket_option_callback(socket_counts::configure),
               "set socket option");
    require_ok(transfer.set_socket_option_data(&sockets),
               "set socket option context");
    require_ok(transfer.set_close_socket_callback(socket_counts::close),
               "set close socket");
    require_ok(transfer.set_close_socket_data(&sockets),
               "set close socket context");
    require_ok(transfer.perform(), "open reusable socket");
    require(received == "cached socket" && sockets.opened == 1 &&
                sockets.configured == 1 && sockets.closed == 0,
            "Socket was not created, configured and cached");
    require_ok(transfer.reset(), "reset handle with cached socket");
    require(sockets.closed == 0, "Reset closed a cached socket");
  }
  require(sockets.closed == 1,
          "Cleanup did not close the cached socket after reset");
}

int stop_resolver(void *, void *, void *context) noexcept {
  ++*static_cast<unsigned *>(context);
  return 1;
}

void check_resolver(const std::string &http) {
  unsigned started = 0;
  easy transfer;
  // The new name forces a lookup. The callback aborts before issuing it.
  configure(transfer,
            "http://curl-callback-test.invalid" + http.substr(http.rfind(':')));
  require_ok(transfer.set_resolver_start_callback(stop_resolver),
             "set resolver callback");
  require_ok(transfer.set_resolver_start_data(&started),
             "set resolver context");
  const auto error = transfer.perform();
  // Older libcurl releases report the callback stop as a resolution failure.
  const auto expected = error == CURLE_COULDNT_RESOLVE_HOST
                            ? CURLE_COULDNT_RESOLVE_HOST
                            : CURLE_ABORTED_BY_CALLBACK;
  require_code(error, expected, "stop DNS resolution");
  require(started != 0, "Resolver start callback did not run");
}

struct hsts_cache {
  static constexpr std::string_view host{"hsts.fixture.invalid"};
  bool supplied{false};
  bool saved{false};

  static CURLSTScode read(CURL *, curl_hstsentry *entry,
                          void *context) noexcept {
    auto &self = *static_cast<hsts_cache *>(context);
    if (self.supplied) {
      return CURLSTS_DONE;
    }
    if (entry->namelen < host.size() + 1) {
      return CURLSTS_FAIL;
    }
    std::memcpy(entry->name, host.data(), host.size());
    entry->name[host.size()] = '\0';
    entry->expire[0] = '\0';
    entry->includeSubDomains = 1;
    self.supplied = true;
    return CURLSTS_OK;
  }

  static CURLSTScode write(CURL *, curl_hstsentry *entry, curl_index *,
                           void *context) noexcept {
    auto &self = *static_cast<hsts_cache *>(context);
    self.saved = host == entry->name && entry->includeSubDomains;
    return CURLSTS_OK;
  }
};

struct ssl_ticket {
  std::vector<unsigned char> hash;
  std::vector<unsigned char> data;

  static CURLcode capture(CURL *, void *context, const char *,
                          const unsigned char *hash, std::size_t hash_size,
                          const unsigned char *data, std::size_t data_size,
                          curl_off_t, int, const char *, std::size_t) noexcept {
    if (hash == nullptr || hash_size == 0 || data == nullptr ||
        data_size == 0) {
      return CURLE_BAD_FUNCTION_ARGUMENT;
    }
    try {
      auto &self = *static_cast<ssl_ticket *>(context);
      self.hash.assign(hash, hash + hash_size);
      self.data.assign(data, data + data_size);
      return CURLE_OK;
    } catch (...) {
      return CURLE_OUT_OF_MEMORY;
    }
  }
};

CURLcode observe_ssl_context(CURL *, void *ssl_context,
                             void *context) noexcept {
  *static_cast<bool *>(context) = ssl_context != nullptr;
  return CURLE_OK;
}

bool contains(const char *const *values, std::string_view value) {
  if (values == nullptr) {
    return false;
  }
  for (; *values != nullptr; ++values) {
    if (*values == value) {
      return true;
    }
  }
  return false;
}

using ssl_share = std::unique_ptr<CURLSH, decltype(&curl_share_cleanup)>;

ssl_share create_session_cache() {
  ssl_share cache{curl_share_init(), curl_share_cleanup};
  require(cache != nullptr, "init native share");
  require(curl_share_setopt(cache.get(), CURLSHOPT_SHARE,
                            CURL_LOCK_DATA_SSL_SESSION) == CURLSHE_OK,
          "enable native shared TLS session cache");
  return cache;
}

void check_tls(const std::string &https, const char *ca) {
  hsts_cache cache;
  ssl_ticket ticket;
  std::string received;
  bool ssl_context = false;
  const auto *version = curl_version_info(CURLVERSION_NOW);
  const bool exports_sessions = contains(version->feature_names, "SSLS-EXPORT");
  const auto source_cache = create_session_cache();
  {
    easy transfer;
    configure(transfer, https + "/tls");
    require_ok(transfer.set_ca_file(ca), "trust fixture CA");
    record_body(transfer, received);
    require_ok(transfer.set_share(source_cache.get()),
               "attach TLS session cache");
    require_ok(transfer.set_ssl_ctx_callback(observe_ssl_context),
               "set TLS context callback");
    require_ok(transfer.set_ssl_ctx_data(&ssl_context), "set TLS context data");
    require_ok(transfer.set_hsts_control(CURLHSTS_ENABLE), "enable HSTS");
    require_ok(transfer.set_hsts_read_callback(hsts_cache::read),
               "set HSTS reader");
    require_ok(transfer.set_hsts_read_data(&cache), "set HSTS read context");
    require_ok(transfer.set_hsts_write_callback(hsts_cache::write),
               "set HSTS writer");
    require_ok(transfer.set_hsts_write_data(&cache), "set HSTS write context");
    require_ok(transfer.perform(), "perform TLS and HSTS transfer");
    require(received == "no-client-cert" && ssl_context && cache.supplied,
            "TLS context or HSTS read callback did not run");
    require_code(transfer.export_ssl_sessions(ssl_ticket::capture, &ticket),
                 exports_sessions ? CURLE_OK : CURLE_NOT_BUILT_IN,
                 "export TLS session ticket");
  }
  require(cache.saved, "HSTS was not written at handle cleanup");
  const auto destination_cache = create_session_cache();
  easy imported;
  require_ok(imported.init(), "init TLS session import handle");
  require_ok(imported.set_share(destination_cache.get()),
             "attach empty TLS session cache");
  if (!exports_sessions) {
    constexpr std::array<unsigned char, 1> fixture_ticket{0};
    require_code(imported.import_ssl_session("fixture", {}, fixture_ticket),
                 CURLE_NOT_BUILT_IN, "import with session support disabled");
    std::cout << "TLS session import/export: native feature disabled\n";
    return;
  }
  require(!ticket.hash.empty() && !ticket.data.empty(),
          "No TLS session ticket exported");
  require_ok(imported.import_ssl_session(nullptr, ticket.hash, ticket.data),
             "import TLS session ticket");
  ssl_ticket round_trip;
  require_ok(imported.export_ssl_sessions(ssl_ticket::capture, &round_trip),
             "export imported TLS session ticket");
  require(!round_trip.data.empty(),
          "Imported TLS ticket was absent from the cache");
}

struct ftp_match {
  unsigned names{0};
  unsigned begins{0};
  unsigned ends{0};

  static int match(void *context, const char *pattern,
                   const char *name) noexcept {
    auto &self = *static_cast<ftp_match *>(context);
    if (std::string_view{pattern} != "*.txt") {
      return CURL_FNMATCHFUNC_FAIL;
    }
    ++self.names;
    return std::string_view{name}.ends_with(".txt") ? CURL_FNMATCHFUNC_MATCH
                                                    : CURL_FNMATCHFUNC_NOMATCH;
  }

  static long begin(const void *info, void *context, int) noexcept {
    auto &self = *static_cast<ftp_match *>(context);
    ++self.begins;
    const auto &file = *static_cast<const curl_fileinfo *>(info);
    return std::string_view{file.filename} == "wanted.txt"
               ? CURL_CHUNK_BGN_FUNC_OK
               : CURL_CHUNK_BGN_FUNC_SKIP;
  }

  static long end(void *context) noexcept {
    ++static_cast<ftp_match *>(context)->ends;
    return CURL_CHUNK_END_FUNC_OK;
  }
};

void check_ftp(const std::string &ftp) {
  ftp_match match;
  std::string received;
  easy transfer;
  configure(transfer, ftp + "/*.txt");
  record_body(transfer, received);
  require_ok(transfer.set_wildcard_match(true), "enable FTP wildcard matching");
  require_ok(transfer.set_fnmatch_callback(ftp_match::match),
             "set FTP filename matcher");
  require_ok(transfer.set_fnmatch_data(&match),
             "set FTP filename matcher context");
  require_ok(transfer.set_chunk_begin_callback(ftp_match::begin),
             "set FTP chunk begin");
  require_ok(transfer.set_chunk_end_callback(ftp_match::end),
             "set FTP chunk end");
  require_ok(transfer.set_chunk_data(&match), "set shared FTP chunk context");
  require_ok(transfer.perform(), "perform FTP wildcard download");
  require(received == "wanted" && match.names == 3 && match.begins == 2 &&
              match.ends == 2,
          "FTP wildcard matching or per-file callbacks did not run");
}

void check_rtsp(const std::string &rtsp) {
  std::string packet;
  easy transfer;
  configure(transfer, rtsp);
  const auto stream = rtsp + "/stream";
  require_ok(transfer.set_rtsp_stream_uri(stream.c_str()),
             "set RTSP stream URI");
  require_ok(transfer.set_rtsp_transport("RTP/AVP/TCP;unicast;interleaved=0-1"),
             "set RTSP transport");
  require_ok(transfer.set_interleave_callback(append_chunk),
             "set RTP receiver");
  require_ok(transfer.set_interleave_data(&packet), "set RTP receiver context");

  require_ok(transfer.set_rtsp_request(CURL_RTSPREQ_SETUP),
             "select RTSP SETUP");
  require_ok(transfer.perform(), "RTSP SETUP");
  require_ok(transfer.set_rtsp_request(CURL_RTSPREQ_PLAY), "select RTSP PLAY");
  require_ok(transfer.perform(), "RTSP PLAY");
  if (packet.empty()) {
    require_ok(transfer.set_rtsp_request(CURL_RTSPREQ_RECEIVE),
               "select RTSP RECEIVE");
    require_ok(transfer.perform(), "receive interleaved RTP");
  }
  constexpr std::string_view expected{
      "$\x00\x00\x0f\x80\x60\x00\x01\x00\x00\x00\x01\x00\x00\x00\x01rtp", 19};
  require(packet == expected, "Unexpected RTSP interleaved packet");
}

} // namespace

int main(int argc, char **argv) {
  try {
    require(argc == 6, "Expected HTTP, HTTPS, CA, FTP and RTSP fixtures");
    const z::web::curl::global environment;
    check_registrations();
    const std::string http = argv[1];
    check_upload(http);
    check_pause(http);
    check_diagnostics(http);
    check_socket_lifetime(http);
    check_resolver(http);
    check_tls(argv[2], argv[3]);
    const auto *version = curl_version_info(CURLVERSION_NOW);
    if (contains(version->protocols, "ftp")) {
      check_ftp(argv[4]);
    }
    if (contains(version->protocols, "rtsp")) {
      check_rtsp(argv[5]);
    }
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
