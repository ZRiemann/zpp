#pragma once

#include <zpp/web/curl/defs.h>

NSB_CURL
struct version_info;

/**
 * Owns one successful initialization of the process-wide libcurl environment.
 * Construct before starting libcurl users and destroy after they have stopped.
 * @note Future startup extensions include TLS backend selection before the
 * first initialization and custom memory callbacks supplied at that
 * initialization. Memory callbacks must be thread-safe when libcurl uses a
 * threaded resolver or is used from multiple threads.
 */
class global {
public:
  /**
   * Initializes libcurl with its default flags.
   * @throws std::runtime_error With the libcurl code and description on
   * failure.
   */
  global();

  /**
   * Initializes libcurl and configures process-wide trace components.
   *
   * Trace names recognized by upstream libcurl include the following groups
   * and components.
   *
   * - Groups (`all`, `network`, `protocol`, `proxy`)
   * - Name resolution (`dns`, `doh`)
   * - Connections (`tcp`, `tcp-accept`, `udp`, `unix`, `happy-eyeballs`,
   *   `setup`)
   * - TLS (`ssl`, `ssls`)
   * - HTTP (`http/2`, `http/3`, `https-connect`)
   * - Proxies (`http-proxy`, `h1-proxy`, `h2-proxy`, `h3-proxy`,
   *   `ssl-proxy`, `haproxy`, `socks`)
   * - Other protocols (`ftp`, `smtp`, `ssh`, `ws`)
   * - Transfer internals (`read`, `write`, `recvbuf`, `multi`, `timer`,
   *   `threads`, `lib-ids`)
   *
   * @param trace_config Comma-separated component names. Null or empty skips
   * trace configuration. Names are case-insensitive. Use an optional `+` to
   * enable a name or `-` to disable it, as in `"all,-read,-write"`.
   * @note Available names depend on the linked libcurl version and build
   * features. Unknown names are ignored. Enable easy::set_verbose(true) on
   * each transfer handle that should emit trace output.
   * @see https://curl.se/libcurl/c/curl_global_trace.html
   * @pre Configure tracing before the first transfer starts in the process.
   * @throws std::runtime_error With the libcurl code and description if
   * initialization or trace configuration fails.
   */
  explicit global(const char *trace_config);

  /// Releases the initialization owned by this object.
  ~global() noexcept;

  /// Returns an owning snapshot of the linked libcurl runtime.
  /// Include <zpp/web/curl/version.h> for the result type.
  [[nodiscard]] z::web::curl::version_info version_info() const;

  global(const global &) = delete;
  global &operator=(const global &) = delete;
  global(global &&) = delete;
  global &operator=(global &&) = delete;
};
NSE_CURL
