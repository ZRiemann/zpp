add_library(zpp_http STATIC client.cpp server.cpp)
add_library(zpp::http ALIAS zpp_http)

target_include_directories(zpp_http PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
)
target_link_libraries(zpp_http PRIVATE zpp::zpp)
