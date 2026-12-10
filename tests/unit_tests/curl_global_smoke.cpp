#include <zpp/web/curl/global.h>
#include <zpp/web/curl/version.h>

#ifdef LIBCURL_VERSION
#error "The zpp curl global or version headers include libcurl headers"
#endif

int main() {
  const z::web::curl::global curl_global;
  const z::web::curl::global curl_trace{"http/2,ssl"};
  return curl_global.version_info().version.empty() ? 1 : 0;
}
