#pragma once

#include <string_view>
#include <zpp/web/defs.h>

#ifndef NSB_SSE
#define NSB_SSE NSB_WEB namespace sse {
#define NSE_SSE NSE_WEB }
#define USE_SSE using namespace z::web::sse;
#endif

NSB_SSE

inline constexpr std::string_view content_type = "text/event-stream";

inline constexpr std::string_view default_event_type = "message";

NSE_SSE
