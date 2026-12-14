#pragma once

#include <zpp/error.h>
#include <zpp/web/sse/event.h>

#include <chrono>
#include <string>
#include <string_view>

NSB_SSE

/**
 * Appends UTF-8 records using LF endings. Invalid input returns
 * ERR_PARAM_INVALID without modifying output. CRLF and CR in multiline text
 * normalize to LF.
 */
class encoder {
public:
  /// Emits one event. Empty ID omits the field. Type and ID must be
  /// single-line.
  [[nodiscard]] static err_t encode(const event &ev, std::string &output);
  /// Emits comment lines, for example a heartbeat.
  [[nodiscard]] static err_t comment(std::string_view text,
                                     std::string &output);
  /// Emits a nonnegative reconnection delay in milliseconds.
  [[nodiscard]] static err_t retry(std::chrono::milliseconds interval,
                                   std::string &output);
  /// Emits an explicit empty ID block to clear an inherited event ID.
  static void reset_id(std::string &output);
};

NSE_SSE
