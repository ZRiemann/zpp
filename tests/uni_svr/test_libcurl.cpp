#include "tests.h"

#include <zpp/spdlog.h>
#include <curl/curl.h>
#include <string_view>

namespace{
    std::size_t write_callback(
                               char* data,
                               std::size_t size,
                               std::size_t nmemb,
                               void* userdata) noexcept
    {
      auto* response =
        static_cast<std::string*>(userdata);

      const auto bytes = size * nmemb;

      try
        {
          response->append(data, bytes);
          return bytes;
        }
      catch (...)
        {
          return 0;
        }
    }


void easy_curl(std::string_view url){
    curl_global_init(CURL_GLOBAL_DEFAULT);

    CURL* curl = curl_easy_init();

    CURLcode const ret = curl_easy_setopt(curl, CURLOPT_URL, url.data());

    std::string response;

    curl_easy_setopt(curl,
                     CURLOPT_WRITEFUNCTION,
                     write_callback);

    curl_easy_setopt(curl,
                     CURLOPT_WRITEDATA,
                     static_cast<void*>(&response));

    if(curl_easy_perform(curl) != CURLE_OK){
        spd_err("perform err:{}", curl_easy_strerror(ret));
    }

    curl_easy_cleanup(curl);

    curl_global_cleanup();
}
}
void z::test_libcurl(){
    spd_inf("testing libcurl...");
    easy_curl("https://www.baidu.com");
}
