/* rsync feature configuration for native x64 Windows with MSVC.
 *
 * Copyright (C) 2026 Max Vilimpoc, rsync CMake/Windows port.
 * Distributed under the same GPL-3.0-or-later terms as the rest of rsync.
 */

#ifndef RSYNC_CONFIG_H
#define RSYNC_CONFIG_H

/* ---- package identification ------------------------------------------ */
#define PACKAGE "rsync4all"
#define PACKAGE_NAME "rsync4all"
#define PACKAGE_TARNAME "rsync4all"
#define PACKAGE_STRING "rsync4all"
#define PACKAGE_VERSION ""
#define PACKAGE_URL ""
#define PACKAGE_BUGREPORT "https://rsync.samba.org/bug-tracking.html"

/* ---- installation-dependent strings ---------------------------------- */
#define RSYNC_PATH "rsync"
#define RSYNC_RSH "ssh"
/* Note: RSYNCD_USERCONF is defined by rsync.h, not here. */
#define RSYNCD_SYSCONF "rsyncd.conf"
#define POPT_SYSCONFDIR "."
#define NOBODY_USER "nobody"
#define NOBODY_GROUP "nogroup"
#define UTF8_CHARSET "UTF-8"

/* ---- headers --------------------------------------------------------- */
#define STDC_HEADERS 1
#define HAVE_CTYPE_H 1
#define HAVE_DIRENT_H 1
#define HAVE_FCNTL_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_LIMITS_H 1
#define HAVE_LOCALE_H 1
#define HAVE_MALLOC_H 1
#define HAVE_MEMORY_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1

/* ---- functions ------------------------------------------------------- */
#define HAVE_CHMOD 1
#define HAVE_FTRUNCATE 1
#define HAVE_GETADDRINFO 1
#define HAVE_GETCWD 1
#define HAVE_GETPASS 1
#define HAVE_INET_NTOP 1
#define HAVE_INET_PTON 1
#define HAVE_LSEEK64 1
#define HAVE_MEMMOVE 1
#define HAVE_MKSTEMP64 1
#define HAVE_MKTIME 1
#define HAVE_OPEN64 1
#define HAVE_PUTENV 1
#define HAVE_SETLOCALE 1
#define HAVE_SETVBUF 1
#define HAVE_SNPRINTF 1
#define HAVE_SOCKETPAIR 1
#define HAVE_STRCHR 1
#define HAVE_STRERROR 1
#define HAVE_STRPBRK 1
#define HAVE_STRTOL 1
#define HAVE_USLEEP 1
#define HAVE_UTIME 1
#define HAVE_UTIMES 1
#define HAVE_VSNPRINTF 1
#define HAVE_C99_VSNPRINTF 1
#define HAVE_WAITPID 1
#define HAVE_SECURE_MKSTEMP 1
#define HAVE_GETTIMEOFDAY_TZ 1
#define HAVE_ERRNO_DECL 1

/* ---- types ----------------------------------------------------------- */
#define HAVE_ID_T 1
#define HAVE_MODE_T 1
#define HAVE_OFF_T 1
#define HAVE_PID_T 1
#define HAVE_SIZE_T 1
#define HAVE_LONG_LONG 1
#define HAVE_LONG_DOUBLE 1
#define HAVE_STRUCT_ADDRINFO 1
#define HAVE_STRUCT_SOCKADDR_STORAGE 1
#define HAVE_STRUCT_STAT64 1
#define HAVE_STRUCT_UTIMBUF 1
#define HAVE_SOCKADDR_IN6_SCOPE_ID 1
#define HAVE_STRUCT_STAT_ST_RDEV 1
#define HAVE_VA_COPY 1

/* ---- sizes ----------------------------------------------------------- */
#define SIZEOF_INT 4
#define SIZEOF_SHORT 2
#define SIZEOF_LONG 4
#define SIZEOF_LONG_LONG 8
#define SIZEOF_CHARP 8
#define SIZEOF_OFF_T 4
#define SIZEOF_OFF64_T 8
#define SIZEOF_TIME_T 8
#define SIZEOF_INT16_T 2
#define SIZEOF_UINT16_T 2
#define SIZEOF_INT32_T 4
#define SIZEOF_UINT32_T 4
#define SIZEOF_INT64_T 8

/* ---- behavioural quirks ---------------------------------------------- */
#define SIGNED_CHAR_OK 1
#define GETPGRP_VOID 1
#define CONFIG_LOCALE 1
#define INET6 1
#define USE_FLEXIBLE_ARRAY 1

#define GETGROUPS_T int

/* Expose the Windows adapter before rsync includes system headers. */
#include "win32/win32compat.h"

#endif /* RSYNC_CONFIG_H */
