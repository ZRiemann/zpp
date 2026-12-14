#pragma once

#include <zpp/error.h>
#include <zpp/web/sse/event.h>
#include <zpp/web/sse/metrics.h>

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

NSB_SSE

/// Incremental UTF-8 event stream decoder. Serialize calls on one instance.
class parser {
public:
  /// The event is borrowed for this synchronous call. Do not reenter the
  /// parser.
  using event_callback = err_t (*)(const event_view &ev, void *context);

  /// Maximum bytes per raw or decoded line and per assembled data payload.
  struct limits {
    std::size_t line = 1024 * 1024;
    std::size_t data = 4 * 1024 * 1024;
    std::size_t id = 4096;
  };

  /// Starts a new stream with default limits.
  parser() = default;
  /// Starts a new stream with caller-selected limits.
  explicit parser(limits bounds) : bounds_(bounds) {}

  /// Borrows context until replaced. A null callback discards dispatched
  /// events.
  void set_event_callback(event_callback fn, void *context) noexcept;

  /// Borrows non-atomic counters until replaced or detached with nullptr.
  /// Neither finish() nor reset() detaches or clears the counters.
  void set_metrics(metrics *stats) noexcept;

  /**
   * Consumes arbitrary byte fragments and dispatches zero or more events.
   * Keep the input alive and unchanged until this call returns.
   * Limit violations return ERR_OUT_OF_RANGE. Callback errors propagate.
   * After an error or exception, discard the remaining input and call reset().
   * Exceptions propagate to the caller, which must catch them at C boundaries.
   */
  [[nodiscard]] err_t feed(std::string_view bytes);

  /// Drops unfinished input. A subsequent stream retains committed ID and
  /// retry.
  void finish() noexcept;
  /// Starts an independent stream, retaining callback, context and limits.
  void reset() noexcept;
  /// Last committed event ID. View valid until the next mutating call.
  [[nodiscard]] std::string_view last_event_id() const noexcept;
  /// Latest valid server retry hint, if any. Does not schedule a reconnect.
  [[nodiscard]] std::optional<std::chrono::milliseconds> retry() const noexcept;

private:
  struct borrowed_fields;
  err_t consume_line(std::string_view line, borrowed_fields &fields);
  err_t dispatch_event(borrowed_fields &fields);
  void save_data(borrowed_fields &fields);
  void clear_event() noexcept;

  limits bounds_;
  std::string partial_line_;
  event storage_{{}, {}, {}};
  metrics *stats_{nullptr};
  std::string last_event_id_;
  std::optional<std::chrono::milliseconds> retry_;
  event_callback callback_{nullptr};
  void *context_{nullptr};
  err_t error_{ERR_OK};
  bool first_line_{true};
  bool has_data_{false};
  bool has_id_{false};
  bool copied_metadata_{false};
  bool fragmented_{false};
  bool multiline_{false};
  bool skip_lf_{false};
};

NSE_SSE
