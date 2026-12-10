#pragma once

#include <zpp/web/defs.h>

#ifndef NSB_HTTP
#define NSB_HTTP NSB_WEB namespace http {
#define NSE_HTTP NSE_WEB }
#define USE_HTTP using namespace z::web::http;
#endif

NSB_HTTP
enum class method { get, head, post, put };
NSE_HTTP