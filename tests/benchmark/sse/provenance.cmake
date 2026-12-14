execute_process(COMMAND git rev-parse HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}"
    OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
    RESULT_VARIABLE status)
if(NOT status EQUAL 0)
    set(revision unknown)
    set(state unknown)
else()
    execute_process(COMMAND git status --porcelain
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}"
        OUTPUT_VARIABLE changes RESULT_VARIABLE status ERROR_QUIET)
    if(NOT status EQUAL 0)
        set(state unknown)
    elseif(changes)
        set(state dirty)
    else()
        set(state clean)
    endif()
endif()
configure_file("${CMAKE_CURRENT_LIST_DIR}/provenance.h.in" provenance.h @ONLY)
