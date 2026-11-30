add_executable(rsync4all
    access.c acls.c authenticate.c backup.c batch.c checksum.c chmod.c cleanup.c
    clientname.c clientserver.c compat.c connection.c delete.c exclude.c fileio.c
    flist.c generator.c hashtable.c hlink.c io.c loadparm.c log.c main.c match.c
    niceness.c options.c params.c progress.c receiver.c rsync.c sender.c socket.c
    syscall.c token.c uidlist.c usage.c util1.c util2.c xattrs.c
    lib/acl.c lib/compat.c lib/mdfour.c lib/md5.c lib/permstring.c lib/pool_alloc.c
    lib/snprintf.c lib/sysacls.c lib/sysxattrs.c lib/wildmatch.c
    popt/popt.c popt/poptconfig.c popt/popthelp.c popt/poptint.c popt/poptparse.c
    zlib/adler32.c zlib/compress.c zlib/crc32.c zlib/deflate.c zlib/inffast.c
    zlib/inflate.c zlib/inftrees.c zlib/trees.c zlib/zutil.c
    win32/win32args.c win32/win32compat.c win32/win32dir.c win32/win32fork.c
    win32/win32io.c win32/win32pipe.c win32/win32proc.c
    win32/rsync.rc)

target_include_directories(rsync4all PRIVATE
    "${RSYNC_GENERATED_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}"
    win32/include popt zlib)
target_compile_definitions(rsync4all PRIVATE
    HAVE_CONFIG_H RSYNC_NAME="rsync4all" _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS
    _WINSOCK_DEPRECATED_NO_WARNINGS WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(rsync4all PRIVATE "$<$<COMPILE_LANGUAGE:C>:/utf-8>")
target_link_libraries(rsync4all PRIVATE ws2_32 advapi32 shell32 userenv)
target_link_options(rsync4all PRIVATE /MANIFEST:NO)

install(TARGETS rsync4all RUNTIME DESTINATION bin)
install(FILES "${PROJECT_SOURCE_DIR}/COPYING" DESTINATION share/doc/rsync4all)
