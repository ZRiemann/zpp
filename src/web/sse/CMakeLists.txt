add_library(zpp_sse STATIC parser.cpp encoder.cpp)
add_library(zpp::sse ALIAS zpp_sse)

target_include_directories(zpp_sse PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
)
target_compile_features(zpp_sse PUBLIC cxx_std_20)
target_link_libraries(zpp_sse PRIVATE cxx_options)
