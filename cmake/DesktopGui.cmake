# Copyright (C) 2026 by Plan-B Foundation
# SPDX-License-Identifier: GPL-3.0-or-later

include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

# ImKit 4.1 requires this exact Dear ImGui docking revision.
FetchContent_Declare(dear_imgui
    URL https://codeload.github.com/ocornut/imgui/tar.gz/367b2c24f399988ddafc0bb4628da0106bcc09be
    URL_HASH SHA256=cdba129fe413cea6212a17980494cdd0e6a660b86a34fb00efb53567edf494b2
    SOURCE_SUBDIR rsync4all-sources-only)
FetchContent_Declare(clay
    URL https://codeload.github.com/nicbarker/clay/tar.gz/b25a31c1a152915cd7dd6796e6592273e5a10aac
    URL_HASH SHA256=1cba69296adf4efb57dbabc46076f0d50912319ed703d372c655e6a45c47129d
    SOURCE_SUBDIR rsync4all-sources-only)
FetchContent_Declare(imkit
    URL https://codeload.github.com/AokiMotohide/imgui-modern-kit/tar.gz/986d8d286a74fb7b2f724b9ef5d008af139aa887
    URL_HASH SHA256=ca875b23461d90b9401ce77b1aea923c2530e6f19efe68ec4d9d89c9dc0b0230
    SOURCE_SUBDIR rsync4all-sources-only)
FetchContent_MakeAvailable(dear_imgui clay imkit)

add_library(rsync4all-imgui STATIC)
foreach(filename imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp
        misc/cpp/imgui_stdlib.cpp)
    target_sources(rsync4all-imgui PRIVATE "${dear_imgui_SOURCE_DIR}/${filename}")
endforeach()
target_include_directories(rsync4all-imgui SYSTEM PUBLIC "${dear_imgui_SOURCE_DIR}")
if(WIN32)
    target_sources(rsync4all-imgui PRIVATE
        "${dear_imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp"
        "${dear_imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp")
    target_compile_definitions(rsync4all-imgui PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
else()
    if(APPLE)
        set(SDL_SHARED OFF)
        set(SDL_STATIC ON)
        set(SDL_TEST_LIBRARY OFF)
        set(SDL_TESTS OFF)
        set(SDL_INSTALL OFF)
        FetchContent_Declare(SDL3
            URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz
            URL_HASH SHA256=9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3)
        FetchContent_MakeAvailable(SDL3)
        install(FILES "${sdl3_SOURCE_DIR}/LICENSE.txt"
            DESTINATION share/doc/rsync4all RENAME LICENSE-SDL3.txt)
    else()
        find_package(SDL3 3.4 CONFIG REQUIRED COMPONENTS SDL3-static)
        # Dyne's SDL3-static target includes the static X.Org libraries.
        install(DIRECTORY "${TARGET_PREFIX}/share/X11/locale" DESTINATION share/X11)
        set(sdk_licenses "${TARGET_PREFIX}/share/licenses")
        file(GLOB x11_licenses "${sdk_licenses}/libX*" "${sdk_licenses}/libxcb-*"
            "${sdk_licenses}/xtrans-*")
        install(DIRECTORY "${sdk_licenses}/SDL3" ${x11_licenses}
            DESTINATION share/doc/rsync4all/sdk)
    endif()
    target_sources(rsync4all-imgui PRIVATE
        "${dear_imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
        "${dear_imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp")
    target_link_libraries(rsync4all-imgui PUBLIC SDL3::SDL3-static)
endif()

set(IMKIT_IMGUI_TARGET rsync4all-imgui)
set(IMKIT_BUILD_WINDOW_FRAME_WIN32 OFF)
add_subdirectory("${imkit_SOURCE_DIR}" "${imkit_BINARY_DIR}" EXCLUDE_FROM_ALL)
