#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include <zpp/web/curl/defs.h>

NSB_CURL

/// HTTP version used for the transfer.
enum class http_protocol_version { v1_0, v1_1, v2, v3 };

/// Address of an endpoint on the most recent connection.
struct connection_endpoint {
  /// Numeric IPv4 or IPv6 address.
  std::string ip;

  /// TCP or UDP port in host byte order.
  std::uint16_t port;
};

/// libcurl timing measurements, reported in microseconds.
struct transfer_timings {
  /// Time from the start until name resolution finished.
  std::optional<std::chrono::microseconds> dns;
  /// Time from the start until the connection to the remote host or proxy
  /// completed.
  std::optional<std::chrono::microseconds> connect;
  /// Time from the start until the TLS handshake completed.
  std::optional<std::chrono::microseconds> tls_handshake;
  /// Time from the start until the transfer was ready to begin.
  std::optional<std::chrono::microseconds> pretransfer;
  /// Time from the start until the first byte was received.
  std::optional<std::chrono::microseconds> first_byte;
  /// Time spent on redirects before the final request.
  std::optional<std::chrono::microseconds> redirect;
  /// Total time for the transfer, including redirects.
  std::optional<std::chrono::microseconds> total;
};

/// Owning snapshot of diagnostics from the latest attempted transfer.
struct transfer_info {
  /// Server response code, or zero when unavailable.
  long response_code{};
  /// Effective URL after redirects. May contain sensitive query parameters.
  std::optional<std::string> effective_url;
  /// Protocol scheme used for the transfer.
  std::optional<std::string> scheme;
  /// Response Content-Type when supplied by the server.
  std::optional<std::string> content_type;
  /// HTTP version, when known.
  std::optional<http_protocol_version> http_version;
  /// Number of redirects followed.
  std::optional<std::uint64_t> redirect_count;
  /// Uploaded payload size in bytes.
  std::optional<std::uint64_t> uploaded_bytes;
  /// Downloaded payload size in bytes.
  std::optional<std::uint64_t> downloaded_bytes;
  /// Remote endpoint, which can be a proxy.
  std::optional<connection_endpoint> primary_endpoint;
  /// Local endpoint of the connection.
  std::optional<connection_endpoint> local_endpoint;
  /// Status returned by an HTTP proxy in response to CONNECT.
  std::optional<long> proxy_connect_code;
  /// Native certificate verification result. Zero alone does not imply TLS was
  /// used.
  std::optional<long> tls_verify_result;
  /// Timing measurements from the transfer.
  std::optional<transfer_timings> timings;
};

NSE_CURL
