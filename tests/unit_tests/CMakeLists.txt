add_executable(gtest_tsc
    timestamp_counter_test.cpp
    timestamp_stc_test.cpp
    timestamp_chorno_test.cpp
    timer_test.cpp
    wall_time_test.cpp
    wall_time_legacy_test.cpp
    json_hpp_test.cpp
    hpx_server_lifecycle_test.cpp
    lifecycle_test.cpp
    logging_test.cpp
    logging_active_level_test.cpp
    stl_queue_test.cpp
    wire_msg_header_test.cpp
    wire_fixed_reader_test.cpp
    wire_fixed_writer_test.cpp
    wire_reader_test.cpp
    wire_size_counter_test.cpp
    wire_writer_test.cpp
)

set_source_files_properties(wall_time_legacy_test.cpp PROPERTIES
    COMPILE_DEFINITIONS ZPP_WALL_TIME_FORCE_LEGACY=1
)

target_link_libraries(gtest_tsc PRIVATE
    cxx_options
    zpp::zpp
    GTest::gtest_main
)

target_include_directories(gtest_tsc PRIVATE
    ${PROJECT_SOURCE_DIR}/include
)

include(GoogleTest)

gtest_discover_tests(gtest_tsc
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    DISCOVERY_TIMEOUT 30
)

# Add run target for the test
add_run_target(gtest_tsc)

if(TARGET zpp::zpp_nng)
    add_executable(gtest_nng
        nng_endpoint_test.cpp
        nng_lifecycle_test.cpp
        nng_protocol_test.cpp
        nng_task_test.cpp
        nng_runtime_test.cpp
        nng_url_test.cpp
    )

    target_link_libraries(gtest_nng PRIVATE
        cxx_options
        zpp::zpp_nng
        GTest::gtest_main
    )

    target_include_directories(gtest_nng PRIVATE
        ${PROJECT_SOURCE_DIR}/include
    )

    gtest_discover_tests(gtest_nng
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        DISCOVERY_TIMEOUT 30
    )

    add_run_target(gtest_nng)
endif()

if(TARGET zpp::sse)
    add_executable(zpp_sse_smoke sse_smoke.cpp)
    target_link_libraries(zpp_sse_smoke PRIVATE zpp::sse)
    add_test(NAME zpp_sse_smoke COMMAND zpp_sse_smoke)

    add_executable(zpp_sse_zero_copy sse_zero_copy.cpp sse_allocations.cpp)
    target_link_libraries(zpp_sse_zero_copy PRIVATE zpp::sse)
    add_test(NAME zpp_sse_zero_copy COMMAND zpp_sse_zero_copy)

    add_executable(zpp_sse_benchmark EXCLUDE_FROM_ALL sse_benchmark.cpp sse_allocations.cpp)
    target_link_libraries(zpp_sse_benchmark PRIVATE zpp::sse)
endif()

if(TARGET zpp::curl)
    add_executable(zpp_curl_global_smoke curl_global_smoke.cpp)
    target_link_libraries(zpp_curl_global_smoke PRIVATE zpp::curl)
    add_test(NAME zpp_curl_global_smoke COMMAND zpp_curl_global_smoke)

    add_executable(zpp_curl_slist_smoke curl_slist_smoke.cpp)
    target_link_libraries(zpp_curl_slist_smoke PRIVATE zpp::curl)
    add_test(NAME zpp_curl_slist_smoke COMMAND zpp_curl_slist_smoke)

    add_executable(zpp_curl_easy_smoke curl_easy_smoke.cpp)
    target_link_libraries(zpp_curl_easy_smoke PRIVATE zpp::curl zpp::zpp)
    add_test(NAME zpp_curl_easy_smoke COMMAND zpp_curl_easy_smoke
        "${CMAKE_CURRENT_SOURCE_DIR}/curl_easy_smoke.cpp")

    find_package(Python3 3.7 QUIET COMPONENTS Interpreter)
    find_program(ZPP_CURL_TEST_OPENSSL NAMES openssl)
    if(Python3_Interpreter_FOUND AND ZPP_CURL_TEST_OPENSSL)
        add_executable(zpp_curl_easy_http_smoke curl_easy_http_smoke.cpp)
        target_link_libraries(zpp_curl_easy_http_smoke PRIVATE zpp::curl)
        add_test(NAME zpp_curl_easy_http_smoke COMMAND
            "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/curl_easy_http_fixture.py"
            $<TARGET_FILE:zpp_curl_easy_http_smoke> "${ZPP_CURL_TEST_OPENSSL}")
        set_tests_properties(zpp_curl_easy_http_smoke PROPERTIES TIMEOUT 45)

        add_executable(zpp_curl_easy_callbacks_smoke curl_easy_callbacks_smoke.cpp)
        target_link_libraries(zpp_curl_easy_callbacks_smoke PRIVATE zpp::curl)
        add_test(NAME zpp_curl_easy_callbacks_smoke COMMAND
            "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/curl_easy_callbacks_fixture.py"
            $<TARGET_FILE:zpp_curl_easy_callbacks_smoke> "${ZPP_CURL_TEST_OPENSSL}")
        set_tests_properties(zpp_curl_easy_callbacks_smoke PROPERTIES TIMEOUT 45)
    else()
        message(STATUS "Skipping CURL HTTP smoke test (requires Python 3.7+ and openssl)")
    endif()
endif()

if(ZPP_BUILD_FOLLY_MODULE)
    add_executable(gtest_folly
        TestMain.cpp
        benchmark_cpu_executor.cpp
        folly_coro_test.cpp
        folly_coro_AsyncScope.cpp
    )

    target_link_libraries(gtest_folly PRIVATE
        cxx_options
        zpp::folly
        GTest::gtest
    )

    gtest_discover_tests(gtest_folly
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        DISCOVERY_TIMEOUT 30
    )

    add_run_target(gtest_folly ARGS --folly_global_cpu_executor_threads=16 --folly_global_io_executor_threads=4)
endif()

if(TARGET zpp::hpx)
    add_executable(gtest_hpx_exec
        hpx_exec_test.cpp
        hpx_exec_header_adapters.cpp
        hpx_exec_header_algorithms.cpp
        hpx_exec_header_consumers.cpp
        hpx_exec_header_core.cpp
        hpx_exec_header_exec.cpp
        hpx_exec_header_factories.cpp
        hpx_exec_header_schedulers.cpp
    )

    target_link_libraries(gtest_hpx_exec PRIVATE
        cxx_options
        zpp::hpx
        GTest::gtest_main
    )

    gtest_discover_tests(gtest_hpx_exec
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        DISCOVERY_TIMEOUT 30
        PROPERTIES TIMEOUT 10
    )

    add_executable(gtest_hpx_exec_runtime
        hpx_exec_runtime_test.cpp
    )

    target_link_libraries(gtest_hpx_exec_runtime PRIVATE
        cxx_options
        zpp::hpx
        GTest::gtest
    )

    add_test(
        NAME hpx_exec_runtime
        COMMAND gtest_hpx_exec_runtime
    )
    set_tests_properties(hpx_exec_runtime PROPERTIES TIMEOUT 15)

    add_test(
        NAME hpx_exec_runtime_single_worker
        COMMAND gtest_hpx_exec_runtime --hpx:threads=1
    )
    set_tests_properties(hpx_exec_runtime_single_worker PROPERTIES TIMEOUT 15)

    add_run_target(gtest_hpx_exec)
    add_run_target(gtest_hpx_exec_runtime)
endif()
