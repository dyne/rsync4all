# Copyright (C) 2026 by Plan-B Foundation
# SPDX-License-Identifier: GPL-3.0-or-later

include(CheckCSourceCompiles)
include(CheckIncludeFile)
include(CheckSymbolExists)
include(CheckTypeSize)
include(CMakePushCheckState)

# Linux targets use the same large-file and timestamp ABI in probes and code.
set(RSYNC_PLATFORM_DEFINITIONS _GNU_SOURCE _FILE_OFFSET_BITS=64 _TIME_BITS=64)
cmake_push_check_state(RESET)
set(CMAKE_REQUIRED_DEFINITIONS -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64)

set(CMAKE_EXTRA_INCLUDE_FILES sys/types.h time.h)
check_type_size(off_t SIZEOF_OFF_T LANGUAGE C)
check_type_size(time_t SIZEOF_TIME_T LANGUAGE C)
unset(CMAKE_EXTRA_INCLUDE_FILES)
if(NOT SIZEOF_OFF_T EQUAL 8 OR NOT SIZEOF_TIME_T EQUAL 8)
    message(FATAL_ERROR "The Linux build requires 64-bit file offsets and timestamps.")
endif()

check_symbol_exists(lchmod "sys/stat.h" HAVE_LCHMOD)
check_symbol_exists(strlcat "string.h" HAVE_STRLCAT)
check_symbol_exists(strlcpy "string.h" HAVE_STRLCPY)
check_include_file(linux/ioprio.h HAVE_LINUX_IOPRIO_H)
check_include_file(sys/xattr.h HAVE_SYS_XATTR_H)
check_c_source_compiles([=[
    #include <linux/openat2.h>
    #include <sys/syscall.h>
    int main(void) {
        struct open_how how = { .resolve = RESOLVE_BENEATH };
        return (int)(how.resolve + SYS_openat2);
    }
]=] HAVE_OPENAT2)

cmake_pop_check_state()
if(CMAKE_C_BYTE_ORDER STREQUAL "BIG_ENDIAN")
    set(WORDS_BIGENDIAN 1)
endif()
if(HAVE_SYS_XATTR_H)
    set(SUPPORT_XATTRS 1)
endif()

configure_file("${CMAKE_CURRENT_LIST_DIR}/config-linux.h.in"
               "${RSYNC_GENERATED_DIR}/config.h" @ONLY)
