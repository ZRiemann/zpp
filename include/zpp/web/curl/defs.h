#pragma once

#include <zpp/web/defs.h>

#ifndef NSB_CURL
#define NSB_CURL NSB_WEB namespace curl {
#define NSE_CURL NSE_WEB }
#define USE_CURL using namespace z::web::curl;
#endif
