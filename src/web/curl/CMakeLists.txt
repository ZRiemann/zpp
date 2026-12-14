find_package(CURL 8.13 CONFIG REQUIRED
  PATHS "${ZETA_DEPS_CMAKE_DIR}" NO_DEFAULT_PATH)

add_library(zpp_curl STATIC easy.cpp error.cpp global.cpp http.cpp slist.cpp)
add_library(zpp::curl ALIAS zpp_curl)

target_include_directories(zpp_curl PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
)
target_link_libraries(zpp_curl
    PUBLIC zpp::http CURL::libcurl
    PRIVATE zpp::zpp
)
