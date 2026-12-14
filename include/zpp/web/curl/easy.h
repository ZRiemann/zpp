#pragma once

#include <zpp/web/curl/defs.h>
#include <zpp/web/http/defs.h>

#include <curl/curl.h>

#include <chrono>
#include <cstdint>
#include <span>
#include <string_view>

NSB_CURL

class slist;

/**
 * Owns one libcurl easy handle for synchronous transfers.
 * @pre A global instance must outlive any initialized handle.
 * @note Serialize operations on this object. Callbacks must not reenter it
 * except where the operation explicitly allows it. Keep exceptions within
 * callbacks and observe the native lifetime of each borrowed resource.
 * @note On failure, a setter that applies multiple options may leave some
 * applied. Reconfigure or reset before performing another transfer.
 * @note Calls returning CURLcode log success at trace level and failure at
 * error level with the same argument formatting. URLs may appear in error logs.
 */
class easy {
public:
#pragma region Handle lifecycle and transfer control
  /// Constructs an empty owner.
  easy() noexcept = default;

  /// Releases the owned handle, if any.
  ~easy() noexcept;

  easy(const easy &) = delete;
  easy &operator=(const easy &) = delete;
  easy(easy &&) = delete;
  easy &operator=(easy &&) = delete;

  /// Acquires the handle. A repeated call preserves its configuration.
  [[nodiscard]] CURLcode init() noexcept;

  /// Restores native option defaults while retaining libcurl's caches.
  [[nodiscard]] CURLcode reset() noexcept;

  /// Performs a synchronous transfer with the current native options.
  [[nodiscard]] CURLcode perform() noexcept;

  /**
   * Applies a CURLPAUSE_* action to the transfer on its driving thread.
   * @note This operation may be called from the progress callback. Resuming
   * reception can invoke the write callback before this call returns.
   */
  [[nodiscard]] CURLcode pause(int action) noexcept;

  /**
   * Attaches a caller-owned native share, or detaches it with null.
   * @note Keep the share alive until detached or until handle cleanup finishes.
   * Reset preserves the association. Enable CURL_LOCK_DATA_SSL_SESSION on the
   * share to use it as a cache for session ticket import and export.
   */
  [[nodiscard]] CURLcode set_share(CURLSH *share) noexcept;
#pragma endregion
#pragma region HTTP request and response options
  /// Sets the URL for subsequent transfers.
  [[nodiscard]] CURLcode set_url(const char *url) noexcept;

  /// Sets the native HTTP transfer behavior. GET is the default.
  [[nodiscard]] CURLcode set_method(http::method method) noexcept;

  /// Overrides the method token. Null or empty clears the override.
  [[nodiscard]] CURLcode set_custom_method(const char *method) noexcept;

  /// Sets a binary POST body copied by libcurl.
  [[nodiscard]] CURLcode set_post_body_copy(std::string_view body) noexcept;

  /// Sets a borrowed binary POST body whose bytes must stay valid and
  /// unchanged.
  [[nodiscard]] CURLcode set_post_body_view(std::string_view body) noexcept;

  /// Sets the size of a PUT upload. Pass -1 for an unknown size.
  [[nodiscard]] CURLcode set_upload_size(curl_off_t size) noexcept;

  /// Borrows the request header list. Null detaches the current list.
  [[nodiscard]] CURLcode set_headers(curl_slist *headers) noexcept;

  /// Borrows the list until detached, replaced, reset or handle cleanup.
  /// Keep it alive and unchanged while borrowed. An empty list detaches.
  [[nodiscard]] CURLcode set_headers(const slist &headers) noexcept;

  /// Rejects temporary owners to prevent dangling header lists.
  CURLcode set_headers(const slist &&) noexcept = delete;

  /// Sets the User-Agent header. Null or empty clears it.
  [[nodiscard]] CURLcode set_user_agent(const char *user_agent) noexcept;

  /// Selects the requested HTTP version using a CURL_HTTP_VERSION_* value.
  [[nodiscard]] CURLcode set_http_version(long version) noexcept;

  /// Enables native status-code based redirect handling.
  [[nodiscard]] CURLcode set_follow_redirects(bool enabled) noexcept;

  /// Sets the maximum redirects. Pass -1 for no limit.
  [[nodiscard]] CURLcode set_max_redirects(long limit) noexcept;

  /// Makes HTTP error responses report a native transfer error.
  [[nodiscard]] CURLcode set_fail_on_http_error(bool enabled) noexcept;

  /// Enables automatic decoding. An empty string requests all supported
  /// encodings. Pass nullptr to disable automatic decoding.
  [[nodiscard]] CURLcode
  set_accept_encoding(const char *encodings = "") noexcept;

  /// Sets the HTTP request trailer callback (CURLOPT_TRAILERFUNCTION).
  [[nodiscard]] CURLcode
  set_trailer_callback(curl_trailer_callback fn) noexcept;

  /// Sets the borrowed context for the HTTP request trailer callback.
  [[nodiscard]] CURLcode set_trailer_data(void *context) noexcept;
#pragma endregion
#pragma region Transfer callbacks and diagnostics
  /// Sets the native upload callback. Null restores libcurl's default reader.
  [[nodiscard]] CURLcode set_read_callback(curl_read_callback fn) noexcept;

  /// Sets the context passed to the reader. The default reader expects FILE*.
  [[nodiscard]] CURLcode set_read_data(void *context) noexcept;

  /// Sets the native body writer. Null restores libcurl's default writer.
  [[nodiscard]] CURLcode set_write_callback(curl_write_callback fn) noexcept;

  /// Sets the context passed to the writer. The default writer expects FILE*.
  [[nodiscard]] CURLcode set_write_data(void *context) noexcept;

  /// Sets the native response header callback.
  [[nodiscard]] CURLcode set_header_callback(curl_write_callback fn) noexcept;

  /// Sets the header callback context. See libcurl's CURLOPT_HEADERDATA
  /// contract.
  [[nodiscard]] CURLcode set_header_data(void *context) noexcept;

  /// Sets the Seek callback (CURLOPT_SEEKFUNCTION).
  [[nodiscard]] CURLcode set_seek_callback(curl_seek_callback fn) noexcept;

  /// Sets the borrowed context for the Seek callback.
  [[nodiscard]] CURLcode set_seek_data(void *context) noexcept;

  /// Sets the Progress callback (CURLOPT_XFERINFOFUNCTION).
  [[nodiscard]] CURLcode
  set_progress_callback(curl_xferinfo_callback fn) noexcept;

  /// Sets the borrowed context for the Progress callback.
  [[nodiscard]] CURLcode set_progress_data(void *context) noexcept;

  /// Enables progress updates (the inverse of CURLOPT_NOPROGRESS).
  [[nodiscard]] CURLcode set_progress_enabled(bool enabled) noexcept;

  /// Enables or disables native diagnostic output.
  [[nodiscard]] CURLcode set_verbose(bool enabled) noexcept;

  /**
   * Sets libcurl's borrowed error buffer. An empty span detaches it.
   * @pre A nonempty buffer must provide at least CURL_ERROR_SIZE bytes.
   */
  [[nodiscard]] CURLcode set_error_buffer(std::span<char> buffer) noexcept;

  /// Sets the Debug callback (CURLOPT_DEBUGFUNCTION).
  [[nodiscard]] CURLcode set_debug_callback(curl_debug_callback fn) noexcept;

  /// Sets the borrowed context for the Debug callback.
  [[nodiscard]] CURLcode set_debug_data(void *context) noexcept;
#pragma endregion
#pragma region Connection and proxy options
  /// Sets the Prerequisite callback (CURLOPT_PREREQFUNCTION).
  [[nodiscard]] CURLcode set_prereq_callback(curl_prereq_callback fn) noexcept;

  /// Sets the borrowed context for the Prerequisite callback.
  [[nodiscard]] CURLcode set_prereq_data(void *context) noexcept;

  /// Sets the Socket creation callback (CURLOPT_OPENSOCKETFUNCTION).
  [[nodiscard]] CURLcode
  set_open_socket_callback(curl_opensocket_callback fn) noexcept;

  /// Sets the borrowed context for the Socket creation callback.
  [[nodiscard]] CURLcode set_open_socket_data(void *context) noexcept;

  /// Sets the Socket closure callback (CURLOPT_CLOSESOCKETFUNCTION).
  [[nodiscard]] CURLcode
  set_close_socket_callback(curl_closesocket_callback fn) noexcept;

  /// Sets the borrowed context for the Socket closure callback.
  /// The context must outlive all connections created with it, through close.
  [[nodiscard]] CURLcode set_close_socket_data(void *context) noexcept;

  /// Sets the Socket configuration callback (CURLOPT_SOCKOPTFUNCTION).
  [[nodiscard]] CURLcode
  set_socket_option_callback(curl_sockopt_callback fn) noexcept;

  /// Sets the borrowed context for the Socket configuration callback.
  [[nodiscard]] CURLcode set_socket_option_data(void *context) noexcept;

  /// Sets the Resolver start callback (CURLOPT_RESOLVER_START_FUNCTION).
  [[nodiscard]] CURLcode
  set_resolver_start_callback(curl_resolver_start_callback fn) noexcept;

  /// Sets the borrowed context for the Resolver start callback.
  [[nodiscard]] CURLcode set_resolver_start_data(void *context) noexcept;

  /// Sets the proxy URL. Empty disables environment proxies.
  [[nodiscard]] CURLcode set_proxy(const char *proxy) noexcept;

  /// Sets the proxy bypass list. Empty clears all bypass rules.
  [[nodiscard]] CURLcode set_no_proxy(const char *hosts) noexcept;
#pragma endregion
#pragma region Authentication and TLS
  /// Sets HTTP Basic credentials. Pass nullptr for both to clear them.
  [[nodiscard]] CURLcode set_http_basic_auth(const char *username,
                                             const char *password) noexcept;

  /// Sets the CA bundle path. Null or empty restores the native default.
  [[nodiscard]] CURLcode set_ca_file(const char *path) noexcept;

  /// Sets the PEM client certificate path. Null or empty clears it.
  [[nodiscard]] CURLcode set_client_certificate(const char *path) noexcept;

  /// Sets the PEM client private key path. Null or empty clears it.
  [[nodiscard]] CURLcode set_client_key(const char *path) noexcept;

  /// Sets the TLS context callback (CURLOPT_SSL_CTX_FUNCTION).
  [[nodiscard]] CURLcode
  set_ssl_ctx_callback(curl_ssl_ctx_callback fn) noexcept;

  /// Sets the borrowed context for the TLS context callback.
  [[nodiscard]] CURLcode set_ssl_ctx_data(void *context) noexcept;

  /// Enumerates cached TLS sessions. Requires libcurl's SSLS-EXPORT feature.
  [[nodiscard]] CURLcode export_ssl_sessions(curl_ssls_export_cb *fn,
                                             void *context) noexcept;

  /**
   * Imports cached TLS session data. When session_key is null, provide the
   * salted hash received at export. Requires libcurl's SSLS-EXPORT feature.
   * Each input need only live through the call.
   */
  [[nodiscard]] CURLcode
  import_ssl_session(const char *session_key,
                     std::span<const unsigned char> hash,
                     std::span<const unsigned char> data) noexcept;
#pragma endregion
#pragma region HSTS, SSH, RTSP and FTP options
  /// Sets the CURLHSTS_* bitmask (CURLOPT_HSTS_CTRL).
  [[nodiscard]] CURLcode set_hsts_control(long flags) noexcept;

  /// Sets the HSTS cache read callback (CURLOPT_HSTSREADFUNCTION).
  [[nodiscard]] CURLcode
  set_hsts_read_callback(curl_hstsread_callback fn) noexcept;

  /// Sets the borrowed context for the HSTS cache read callback.
  [[nodiscard]] CURLcode set_hsts_read_data(void *context) noexcept;

  /// Sets the HSTS cache write callback (CURLOPT_HSTSWRITEFUNCTION).
  [[nodiscard]] CURLcode
  set_hsts_write_callback(curl_hstswrite_callback fn) noexcept;

  /// Sets the borrowed context for the HSTS cache write callback.
  /// The context must remain valid while libcurl writes the cache at cleanup.
  [[nodiscard]] CURLcode set_hsts_write_data(void *context) noexcept;

  /// Sets the SSH known-hosts file path (CURLOPT_SSH_KNOWNHOSTS).
  [[nodiscard]] CURLcode set_ssh_known_hosts(const char *path) noexcept;

  /// Sets the SSH host key callback (CURLOPT_SSH_HOSTKEYFUNCTION).
  [[nodiscard]] CURLcode
  set_ssh_host_key_callback(curl_sshhostkeycallback fn) noexcept;

  /// Sets the borrowed context for the SSH host key callback.
  [[nodiscard]] CURLcode set_ssh_host_key_data(void *context) noexcept;

  /// Sets the SSH known-hosts callback (CURLOPT_SSH_KEYFUNCTION).
  [[nodiscard]] CURLcode set_ssh_key_callback(curl_sshkeycallback fn) noexcept;

  /// Sets the borrowed context for the SSH known-hosts callback.
  [[nodiscard]] CURLcode set_ssh_key_data(void *context) noexcept;

  /// Selects an RTSP operation using a CURL_RTSPREQ_* value.
  [[nodiscard]] CURLcode set_rtsp_request(long request) noexcept;

  /// Sets the RTSP stream URI.
  [[nodiscard]] CURLcode set_rtsp_stream_uri(const char *uri) noexcept;

  /// Sets the RTSP Transport header value.
  [[nodiscard]] CURLcode set_rtsp_transport(const char *transport) noexcept;

  /// Sets the RTSP interleaved data callback (CURLOPT_INTERLEAVEFUNCTION).
  [[nodiscard]] CURLcode
  set_interleave_callback(curl_write_callback fn) noexcept;

  /// Sets the borrowed context for the RTSP interleaved data callback.
  [[nodiscard]] CURLcode set_interleave_data(void *context) noexcept;

  /// Enables FTP wildcard downloads.
  [[nodiscard]] CURLcode set_wildcard_match(bool enabled) noexcept;

  /// Sets the FTP wildcard file start callback (CURLOPT_CHUNK_BGN_FUNCTION).
  [[nodiscard]] CURLcode
  set_chunk_begin_callback(curl_chunk_bgn_callback fn) noexcept;

  /// Sets the FTP wildcard file end callback (CURLOPT_CHUNK_END_FUNCTION).
  [[nodiscard]] CURLcode
  set_chunk_end_callback(curl_chunk_end_callback fn) noexcept;

  /// Sets the borrowed context shared by both FTP wildcard chunk callbacks.
  [[nodiscard]] CURLcode set_chunk_data(void *context) noexcept;

  /// Sets the FTP wildcard filename matching callback
  /// (CURLOPT_FNMATCH_FUNCTION).
  [[nodiscard]] CURLcode
  set_fnmatch_callback(curl_fnmatch_callback fn) noexcept;

  /// Sets the borrowed context for the FTP wildcard filename matching callback.
  [[nodiscard]] CURLcode set_fnmatch_data(void *context) noexcept;
#pragma endregion
#pragma region Timeouts and transfer limits
  /// Sets the connection timeout. Zero restores the libcurl default.
  [[nodiscard]] CURLcode
  set_connect_timeout(std::chrono::milliseconds timeout) noexcept;

  /// Sets the total transfer timeout. Zero disables it.
  [[nodiscard]] CURLcode
  set_timeout(std::chrono::milliseconds timeout) noexcept;

  /// Aborts below the byte rate for the given duration. Zero disables the
  /// limit.
  [[nodiscard]] CURLcode
  set_low_speed_limit(long bytes_per_second,
                      std::chrono::seconds duration) noexcept;
#pragma endregion
#pragma region Response and transfer info
  /**
   * Reads the native response code. Queries leave the output untouched on
   * failure. Successful queries return libcurl's values, including defaults.
   */
  [[nodiscard]] CURLcode response_code(long &value) const noexcept;

  /// Borrows the effective URL under libcurl's CURLINFO_EFFECTIVE_URL contract.
  [[nodiscard]] CURLcode effective_url(const char *&value) const noexcept;

  /// Borrows the native protocol scheme.
  [[nodiscard]] CURLcode scheme(const char *&value) const noexcept;

  /// Borrows the native response Content-Type.
  [[nodiscard]] CURLcode content_type(const char *&value) const noexcept;

  /// Reads the native CURL_HTTP_VERSION_* value.
  [[nodiscard]] CURLcode http_version(long &value) const noexcept;

  /// Reads the native redirect count.
  [[nodiscard]] CURLcode redirect_count(long &value) const noexcept;

  /// Reads the uploaded payload size in bytes.
  [[nodiscard]] CURLcode uploaded_bytes(std::int64_t &value) const noexcept;

  /// Reads the downloaded payload size in bytes.
  [[nodiscard]] CURLcode downloaded_bytes(std::int64_t &value) const noexcept;

  /// Borrows the primary IP address, which can be a proxy's address.
  [[nodiscard]] CURLcode primary_ip(const char *&value) const noexcept;

  /// Reads the primary port.
  [[nodiscard]] CURLcode primary_port(long &value) const noexcept;

  /// Borrows the local IP address.
  [[nodiscard]] CURLcode local_ip(const char *&value) const noexcept;

  /// Reads the local port.
  [[nodiscard]] CURLcode local_port(long &value) const noexcept;

  /// Reads the native proxy CONNECT status.
  [[nodiscard]] CURLcode proxy_connect_code(long &value) const noexcept;

  /// Reads the native TLS verification result.
  [[nodiscard]] CURLcode tls_verify_result(long &value) const noexcept;

  /// Reads the name lookup time in microseconds.
  [[nodiscard]] CURLcode name_lookup_time(std::int64_t &value) const noexcept;

  /// Reads the connection time in microseconds.
  [[nodiscard]] CURLcode connect_time(std::int64_t &value) const noexcept;

  /// Reads the TLS handshake time in microseconds.
  [[nodiscard]] CURLcode app_connect_time(std::int64_t &value) const noexcept;

  /// Reads the pretransfer time in microseconds.
  [[nodiscard]] CURLcode pretransfer_time(std::int64_t &value) const noexcept;

  /// Reads the time to first byte in microseconds.
  [[nodiscard]] CURLcode
  start_transfer_time(std::int64_t &value) const noexcept;

  /// Reads the redirect time in microseconds.
  [[nodiscard]] CURLcode redirect_time(std::int64_t &value) const noexcept;

  /// Reads the total transfer time in microseconds.
  [[nodiscard]] CURLcode total_time(std::int64_t &value) const noexcept;
#pragma endregion

private:
  CURL *h_{nullptr};
};
NSE_CURL
