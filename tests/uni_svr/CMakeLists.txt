file(GLOB_RECURSE SVR_SOURCES CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    "*.cpp" "*.c")

# curl-backed sources require the zpp::curl module target.
set(CURL_SOURCES test_libcurl.cpp test_zpp_curl.cpp test_openai_api.cpp)
if(TARGET zpp::curl)
    find_package(CURL CONFIG REQUIRED)
else()
    list(REMOVE_ITEM SVR_SOURCES ${CURL_SOURCES})
endif()

add_executable(uni_svr
    ${SVR_SOURCES}
)

set(UNI_SVR_LIBS
    zpp
    Threads::Threads
    cxx_options
)
if(TARGET zpp::curl)
    list(APPEND UNI_SVR_LIBS zpp::curl CURL::libcurl)
    target_compile_definitions(uni_svr PRIVATE UNI_SVR_HAS_CURL=1)
endif()

target_link_libraries(uni_svr PRIVATE ${UNI_SVR_LIBS})

target_include_directories(uni_svr PRIVATE
    ${PROJECT_SOURCE_DIR}/include
)

add_run_target(uni_svr ARGS ${PROJECT_SOURCE_DIR}/doc/server.json uni_svr)
