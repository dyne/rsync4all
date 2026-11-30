cmake_minimum_required(VERSION 3.21)
project(rsync4all LANGUAGES C)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "rsync4all currently builds with the native Windows MSVC toolchain.")
endif()
if(NOT CMAKE_C_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "The Windows receiver adapter currently supports x64.")
endif()

enable_language(RC)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(RSYNC_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(RSYNC_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${RSYNC_GENERATED_DIR}")

configure_file(cmake/config-windows.h "${RSYNC_GENERATED_DIR}/config.h" COPYONLY)
include(cmake/GenerateHeaders.cmake)
add_subdirectory(src)

enable_testing()
add_test(NAME windows-smoke
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/windows_smoke.py"
            $<TARGET_FILE:rsync4all>)
set_tests_properties(windows-smoke PROPERTIES TIMEOUT 90)
