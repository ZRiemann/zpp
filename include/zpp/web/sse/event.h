#pragma once

#include <zpp/web/sse/defs.h>

#include <string>
#include <string_view>

NSB_SSE

/// An owning event. The decoder supplies the effective ID, including inherited
/// IDs.
struct event {
  std::string type{default_event_type};
  std::string data;
  std::string id;
};

/// Borrowed fields valid only during the synchronous parser callback.
/// Views need not be null-terminated.
struct event_view {
  std::string_view type{default_event_type};
  std::string_view data;
  std::string_view id;
};

NSE_SSE
