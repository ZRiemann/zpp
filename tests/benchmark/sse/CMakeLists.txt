add_library(zpp_sse_test_support STATIC scenario.cpp generator.cpp allocations.cpp)
target_include_directories(zpp_sse_test_support PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(zpp_sse_test_support PUBLIC
    SSE_DATA_DIR="${PROJECT_SOURCE_DIR}/doc/benchmark/sse")
target_link_libraries(zpp_sse_test_support PUBLIC zpp::sse)

add_executable(zpp_sse_zero_copy ../../unit_tests/sse_zero_copy.cpp)
target_link_libraries(zpp_sse_zero_copy PRIVATE zpp_sse_test_support)
add_test(NAME zpp_sse_zero_copy COMMAND zpp_sse_zero_copy)

add_executable(zpp_sse_scenarios scenarios_test.cpp)
target_link_libraries(zpp_sse_scenarios PRIVATE zpp_sse_test_support)
add_test(NAME zpp_sse_scenarios COMMAND zpp_sse_scenarios)

# Refresh provenance on each benchmark build, even without a CMake reconfigure.
add_custom_target(zpp_sse_provenance
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_CURRENT_SOURCE_DIR}/provenance.cmake"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/provenance.h"
    VERBATIM)
add_library(zpp_sse_report STATIC report.cpp)
add_dependencies(zpp_sse_report zpp_sse_provenance)
target_include_directories(zpp_sse_report PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(zpp_sse_report PRIVATE
    SSE_VERSION="${ZPP_VERSION_RAW}" SSE_BUILD="$<CONFIG>"
    SSE_CPU="${CMAKE_SYSTEM_PROCESSOR}"
    SSE_COMPILER="${CMAKE_CXX_COMPILER_ID}-${CMAKE_CXX_COMPILER_VERSION}")
target_link_libraries(zpp_sse_report PRIVATE zpp_sse_test_support)
target_link_libraries(zpp_sse_scenarios PRIVATE zpp_sse_report)

add_executable(zpp_sse_benchmark EXCLUDE_FROM_ALL benchmark.cpp)
target_link_libraries(zpp_sse_benchmark PRIVATE zpp_sse_report zpp_sse_test_support)
