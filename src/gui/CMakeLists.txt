# Copyright (C) 2026 by Plan-B Foundation
# SPDX-License-Identifier: GPL-3.0-or-later

include("${PROJECT_SOURCE_DIR}/cmake/WindowsGui.cmake")

configure_file(fonts.rc.in fonts.rc @ONLY)
add_executable(rsync4all-gui WIN32 app.cpp browse.cpp preferences.cpp process.cpp winmain.cpp clay.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/fonts.rc")
set_target_properties(rsync4all-gui PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/src")
target_compile_features(rsync4all-gui PRIVATE cxx_std_20)
target_compile_definitions(rsync4all-gui PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_compile_options(rsync4all-gui PRIVATE /utf-8)
target_include_directories(rsync4all-gui PRIVATE "${RSYNC_SOURCE_DIR}" "${RSYNC_GENERATED_DIR}")
target_include_directories(rsync4all-gui SYSTEM PRIVATE "${clay_SOURCE_DIR}")
target_link_libraries(rsync4all-gui PRIVATE imkit::imkit d3d11 dxgi dwmapi shell32 ole32 runtimeobject)
add_dependencies(rsync4all-gui rsync4all)
install(TARGETS rsync4all-gui RUNTIME DESTINATION bin)
install(FILES "${dear_imgui_SOURCE_DIR}/LICENSE.txt"
    DESTINATION share/doc/rsync4all RENAME LICENSE-imgui.txt)
install(FILES "${clay_SOURCE_DIR}/LICENSE.md"
    DESTINATION share/doc/rsync4all RENAME LICENSE-clay.md)
install(FILES "${imkit_SOURCE_DIR}/LICENSE" "${imkit_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION share/doc/rsync4all)
install(FILES "${imkit_SOURCE_DIR}/assets/fonts/Inter-OFL.txt" DESTINATION share/doc/rsync4all)
