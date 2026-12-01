# Copyright (C) 2026 by Plan-B Foundation
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)

set(generator "${CMAKE_CURRENT_LIST_DIR}/gen-headers.py")
set(manual "${PROJECT_SOURCE_DIR}/docs/upstream/rsync.1.md")
set(daemon_parameters "${RSYNC_SOURCE_DIR}/daemon-parm.txt")

# Prototypes must exist before the configure-time alignment check includes rsync.h.
function(generate_rsync_header header kind)
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${generator}" "${kind}"
                -o "${RSYNC_GENERATED_DIR}/${header}" ${ARGN}
        COMMAND_ERROR_IS_FATAL ANY)
endfunction()

generate_rsync_header(daemon-parm.h daemon-parm "${daemon_parameters}")
generate_rsync_header(help-rsync.h help "${manual}")
generate_rsync_header(help-rsyncd.h help "${manual}")
generate_rsync_header(default-cvsignore.h define "${manual}")
generate_rsync_header(default-dont-compress.h define "${manual}")

file(GLOB prototype_inputs CONFIGURE_DEPENDS "${RSYNC_SOURCE_DIR}/*.c")
list(APPEND prototype_inputs "${RSYNC_SOURCE_DIR}/lib/compat.c")
generate_rsync_header(proto.h proto ${prototype_inputs} "${RSYNC_GENERATED_DIR}/daemon-parm.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${generator}" "${manual}" "${daemon_parameters}" ${prototype_inputs})

# Local builds fall back to the upstream version in src/version.h.
set(RSYNC_GITVER "${RSYNC4ALL_VERSION}")
configure_file("${CMAKE_CURRENT_LIST_DIR}/git-version.h.in"
               "${RSYNC_GENERATED_DIR}/git-version.h" @ONLY)

set(rounding_definitions "")
foreach(definition IN LISTS RSYNC_PLATFORM_DEFINITIONS)
    list(APPEND rounding_definitions "-D${definition}")
endforeach()
foreach(extra_rounding IN ITEMS 0 1)
    try_compile(rounding_ok "${CMAKE_CURRENT_BINARY_DIR}/rounding-check"
        "${RSYNC_SOURCE_DIR}/rounding.c"
        CMAKE_FLAGS "-DINCLUDE_DIRECTORIES=${RSYNC_SOURCE_DIR};${RSYNC_GENERATED_DIR};${RSYNC_PLATFORM_INCLUDES}"
        COMPILE_DEFINITIONS "-DEXTRA_ROUNDING=${extra_rounding}" ${rounding_definitions}
        OUTPUT_VARIABLE rounding_output)
    if(rounding_ok)
        set(RSYNC_EXTRA_ROUNDING "${extra_rounding}")
        break()
    endif()
endforeach()
if(NOT rounding_ok)
    message(FATAL_ERROR "Could not determine rsync file-list alignment:\n${rounding_output}")
endif()
configure_file("${CMAKE_CURRENT_LIST_DIR}/rounding.h.in"
               "${RSYNC_GENERATED_DIR}/rounding.h" @ONLY)
