#pragma once

#include <zpp/web/curl/defs.h>

#include <curl/curl.h>

#include <system_error>

NSB_CURL

/// Converts a native result to an empty code on success or a curl error.
[[nodiscard]] std::error_code to_error_code(CURLcode code) noexcept;

NSE_CURL
