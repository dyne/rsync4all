# Copyright (C) 2026 by Plan-B Foundation
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.21)
project(rsync4all LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(RSYNC4ALL_VERSION "" CACHE STRING "Project version for versioned builds")
if(NOT RSYNC4ALL_VERSION STREQUAL "" AND NOT RSYNC4ALL_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "RSYNC4ALL_VERSION must have the form MAJOR.MINOR.PATCH.")
endif()

set(RSYNC_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(RSYNC_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${RSYNC_GENERATED_DIR}")

set(RSYNC_PLATFORM_INCLUDES "")
set(RSYNC_PLATFORM_DEFINITIONS "")
if(WIN32)
    if(NOT MSVC OR NOT CMAKE_C_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
        message(FATAL_ERROR "The Windows build requires an x64 MSVC toolchain.")
    endif()
    enable_language(RC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    set(RSYNC_PLATFORM_INCLUDES "${RSYNC_SOURCE_DIR}/win32/include")
    set(RSYNC_PLATFORM_DEFINITIONS WIN32_LEAN_AND_MEAN NOMINMAX)
    configure_file(cmake/config-windows.h "${RSYNC_GENERATED_DIR}/config.h" COPYONLY)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR APPLE)
    include(cmake/UnixConfig.cmake)
else()
    message(FATAL_ERROR "rsync4all supports Windows, Linux, and macOS builds.")
endif()

include(cmake/GenerateHeaders.cmake)
add_subdirectory(src)

option(RSYNC4ALL_BUILD_GUI "Build the desktop application" OFF)
if(RSYNC4ALL_BUILD_GUI)
    enable_language(CXX)
    if(APPLE)
        # SDL's Cocoa sources enter the link from a FetchContent subdirectory.
        enable_language(OBJC OBJCXX)
    endif()
    add_subdirectory(src/gui)
endif()

if(WIN32)
    enable_testing()
    add_test(NAME windows-smoke
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/windows_smoke.py"
                $<TARGET_FILE:rsync4all> "${RSYNC4ALL_VERSION}")
    set_tests_properties(windows-smoke PROPERTIES TIMEOUT 90)
endif()
