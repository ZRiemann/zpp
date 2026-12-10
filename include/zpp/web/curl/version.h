#pragma once

#include <string>
#include <vector>

#include <zpp/web/curl/defs.h>

NSB_CURL
/// Runtime version and capabilities of the linked libcurl library.
struct version_info {
  /// libcurl version string.
  std::string version;

  /// TLS library name and version. Empty when TLS support is unavailable.
  std::string tls_version;

  /// Names of the features reported by libcurl.
  std::vector<std::string> features;
};
NSE_CURL
