# Copyright (C) 2026 by Plan-B Foundation
# SPDX-License-Identifier: GPL-3.0-or-later

include("${PROJECT_SOURCE_DIR}/cmake/DesktopGui.cmake")

add_executable(rsync4all-gui app.cpp browse.cpp operation.cpp clay.cpp)
set_target_properties(rsync4all-gui PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/src")
target_compile_features(rsync4all-gui PRIVATE cxx_std_20)
target_include_directories(rsync4all-gui PRIVATE "${RSYNC_SOURCE_DIR}" "${RSYNC_GENERATED_DIR}")
target_include_directories(rsync4all-gui SYSTEM PRIVATE "${clay_SOURCE_DIR}")
target_link_libraries(rsync4all-gui PRIVATE imkit::imkit)
if(WIN32)
    configure_file(fonts.rc.in fonts.rc @ONLY)
    set_target_properties(rsync4all-gui PROPERTIES WIN32_EXECUTABLE ON)
    target_sources(rsync4all-gui PRIVATE preferences.cpp process.cpp winmain.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/fonts.rc")
    target_compile_definitions(rsync4all-gui PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
    target_compile_options(rsync4all-gui PRIVATE /utf-8)
    target_link_libraries(rsync4all-gui PRIVATE d3d11 dxgi dwmapi shell32 ole32 runtimeobject)
else()
    find_package(Threads REQUIRED)
    set(fonts "${imkit_SOURCE_DIR}/assets/fonts")
    set(font_header "${CMAKE_CURRENT_BINARY_DIR}/embedded-fonts.h")
    add_custom_command(OUTPUT "${font_header}"
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/cmake/embed-fonts.py"
            "${fonts}/Inter-Regular.ttf" "${fonts}/Inter-SemiBold.ttf" "${font_header}"
        DEPENDS "${PROJECT_SOURCE_DIR}/cmake/embed-fonts.py"
            "${fonts}/Inter-Regular.ttf" "${fonts}/Inter-SemiBold.ttf"
        VERBATIM)
    target_sources(rsync4all-gui PRIVATE "${font_header}" posix-preferences.cpp posix-process.cpp sdlmain.cpp)
    target_include_directories(rsync4all-gui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(rsync4all-gui PRIVATE ${RSYNC_PLATFORM_DEFINITIONS})
    target_link_libraries(rsync4all-gui PRIVATE Threads::Threads)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_sources(rsync4all-gui PRIVATE framebuffer.cpp)
    endif()
endif()
add_dependencies(rsync4all-gui rsync4all)
install(TARGETS rsync4all-gui RUNTIME DESTINATION bin)
install(FILES "${dear_imgui_SOURCE_DIR}/LICENSE.txt"
    DESTINATION share/doc/rsync4all RENAME LICENSE-imgui.txt)
install(FILES "${clay_SOURCE_DIR}/LICENSE.md"
    DESTINATION share/doc/rsync4all RENAME LICENSE-clay.md)
install(FILES "${imkit_SOURCE_DIR}/LICENSE" "${imkit_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION share/doc/rsync4all)
install(FILES "${imkit_SOURCE_DIR}/assets/fonts/Inter-OFL.txt" DESTINATION share/doc/rsync4all)
