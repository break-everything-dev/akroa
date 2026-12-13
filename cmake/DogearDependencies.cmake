# SPDX-License-Identifier: GPL-3.0-or-later
# Third-party libraries (ADR-025). Included once from the top-level
# CMakeLists.txt, so every target below is visible to the whole build tree:
#
#   ZLIB::ZLIB              always (containers)
#   TagLib::tag             when the metadata module is configured
#   LibArchive::LibArchive  when DOGEAR_WITH_LIBARCHIVE is on and it was found
#
# DOGEAR_USE_SYSTEM_DEPS=ON (default on Linux) uses installed packages; OFF
# (default elsewhere) builds the pinned sources below with FetchContent.
# zlib is only built on Windows: Linux always has it and the Android NDK
# ships it as a stable system library.
#
# Vendored libarchive is built with zlib and xz (liblzma): ZIP, RAR v4/v5,
# 7z (LZMA/LZMA2/Deflate/PPMd), tar, .tar.gz and .tar.xz. On Windows and
# Android .tar.zst, .tar.bz2 and zipx with zstd/bzip2 are not readable
# (TODO: vendor zstd); on Linux libarchive also uses the system's libzstd
# and libbz2 when the build machine has them.

include_guard(GLOBAL)
include(FetchContent)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
    set(_dogear_system_deps_default ON)
else()
    set(_dogear_system_deps_default OFF)
endif()
option(DOGEAR_USE_SYSTEM_DEPS
    "Use installed TagLib, libarchive and zlib instead of building pinned sources"
    ${_dogear_system_deps_default})
option(DOGEAR_WITH_LIBARCHIVE "Read 7z, RAR and tar archives through libarchive" ON)
if(WIN32 AND NOT DOGEAR_USE_SYSTEM_DEPS)
    set(_dogear_fetch_zlib_default ON)
else()
    set(_dogear_fetch_zlib_default OFF)
endif()
option(DOGEAR_FETCH_ZLIB "Build zlib from pinned sources" ${_dogear_fetch_zlib_default})
mark_as_advanced(DOGEAR_FETCH_ZLIB)
set(DOGEAR_DEPS_DOWNLOAD_DIR "${CMAKE_BINARY_DIR}/_deps/downloads" CACHE PATH
    "Where the pinned source archives are downloaded (CI caches this directory)")

# Pins. Bump URL and hash together; the release tarballs are used because
# TagLib's includes its utfcpp submodule.
set(DOGEAR_ZLIB_URL "https://github.com/madler/zlib/releases/download/v1.4/zlib-1.4.tar.gz")
set(DOGEAR_ZLIB_SHA256 "02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584")
set(DOGEAR_TAGLIB_URL "https://github.com/taglib/taglib/releases/download/v2.3.2/taglib-2.3.2.tar.gz")
set(DOGEAR_TAGLIB_SHA256 "3ca2d8afaa7f1cf7f6ed10e511ebc368bfacd6dcaa3dbfa690b89e502e8963dc")
set(DOGEAR_XZ_URL "https://github.com/tukaani-project/xz/releases/download/v5.8.5/xz-5.8.5.tar.gz")
set(DOGEAR_XZ_SHA256 "7393bd41ebac79c9817547f27b599a55db5574978f5902453f5a9e6665fec789")
set(DOGEAR_LIBARCHIVE_URL
    "https://github.com/libarchive/libarchive/releases/download/v3.8.11/libarchive-3.8.11.tar.xz")
set(DOGEAR_LIBARCHIVE_SHA256 "a3dc0872b1b39da34dc18ef1b944f0f11ffd37425d70ae04be679279f1cf43d2")

# Functions keep the dependencies' option variables out of our own scope.

function(_dogear_provide_zlib)
    if(TARGET ZLIB::ZLIB)
        return()
    endif()
    if(NOT DOGEAR_FETCH_ZLIB)
        find_package(ZLIB REQUIRED)
        return()
    endif()
    set(ZLIB_BUILD_SHARED OFF)
    set(ZLIB_BUILD_TESTING OFF)
    set(ZLIB_INSTALL OFF)
    FetchContent_Declare(zlib
        URL "${DOGEAR_ZLIB_URL}" URL_HASH SHA256=${DOGEAR_ZLIB_SHA256}
        DOWNLOAD_DIR "${DOGEAR_DEPS_DOWNLOAD_DIR}")
    FetchContent_MakeAvailable(zlib)
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
    # libarchive runs FindZLIB; point it at this build instead of the system.
    set(ZLIB_INCLUDE_DIR "${zlib_SOURCE_DIR}" CACHE PATH "zlib headers (vendored)" FORCE)
    set(ZLIB_LIBRARY zlibstatic CACHE STRING "zlib library (vendored target)" FORCE)
    message(STATUS "Dogear: zlib 1.4 built from source")
endfunction()

function(_dogear_provide_taglib)
    if(TARGET TagLib::tag)
        return()
    endif()
    if(DOGEAR_USE_SYSTEM_DEPS)
        # TagLib 2.x installs a CMake package; 1.x (Ubuntu 24.04) only taglib.pc.
        find_package(TagLib 2 CONFIG QUIET)
        if(TARGET TagLib::tag)
            message(STATUS "Dogear: system TagLib ${TagLib_VERSION}")
            return()
        endif()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(TAGLIB REQUIRED IMPORTED_TARGET GLOBAL taglib>=1.13)
        add_library(TagLib::tag ALIAS PkgConfig::TAGLIB)
        message(STATUS "Dogear: system TagLib ${TAGLIB_VERSION} (pkg-config)")
        return()
    endif()
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    set(BUILD_EXAMPLES OFF)
    set(BUILD_BINDINGS OFF)
    set(VISIBILITY_HIDDEN ON)
    # A vendored zlib is not in TagLib's install export set, which CMake
    # rejects; compressed ID3v2 frames are rare enough to go without there.
    if(DOGEAR_FETCH_ZLIB)
        set(WITH_ZLIB OFF)
    endif()
    FetchContent_Declare(taglib
        URL "${DOGEAR_TAGLIB_URL}" URL_HASH SHA256=${DOGEAR_TAGLIB_SHA256}
        DOWNLOAD_DIR "${DOGEAR_DEPS_DOWNLOAD_DIR}")
    FetchContent_MakeAvailable(taglib)
    # In a source tree TagLib's target carries no include directories (they
    # are directory properties there); export the same set to our code.
    get_directory_property(taglib_dirs DIRECTORY "${taglib_SOURCE_DIR}/taglib"
        INCLUDE_DIRECTORIES)
    add_library(dogear_taglib INTERFACE)
    target_link_libraries(dogear_taglib INTERFACE tag)
    target_include_directories(dogear_taglib SYSTEM INTERFACE
        "${taglib_SOURCE_DIR}/taglib" ${taglib_dirs})
    add_library(TagLib::tag ALIAS dogear_taglib)
    message(STATUS "Dogear: TagLib 2.3.2 built from source")
endfunction()

function(_dogear_provide_xz)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    foreach(feature NLS DOC TOOL_XZ TOOL_XZDEC TOOL_LZMADEC TOOL_LZMAINFO TOOL_SCRIPTS
                    TOOL_SYMLINKS TOOL_SYMLINKS_LZMA)
        set(XZ_${feature} OFF)
    endforeach()
    FetchContent_Declare(xz
        URL "${DOGEAR_XZ_URL}" URL_HASH SHA256=${DOGEAR_XZ_SHA256}
        DOWNLOAD_DIR "${DOGEAR_DEPS_DOWNLOAD_DIR}")
    FetchContent_MakeAvailable(xz)
    # libarchive runs FindLibLZMA; point it at this build. Its link checks
    # cannot see a target that is not built yet, so record their answers.
    set(LIBLZMA_INCLUDE_DIR "${xz_SOURCE_DIR}/src/liblzma/api" CACHE PATH
        "liblzma headers (vendored)" FORCE)
    set(LIBLZMA_LIBRARY liblzma CACHE STRING "liblzma library (vendored target)" FORCE)
    foreach(check AUTO_DECODER EASY_ENCODER LZMA_PRESET)
        set(LIBLZMA_HAS_${check} TRUE CACHE INTERNAL "vendored xz provides it")
    endforeach()
    if(NOT TARGET LibLZMA::LibLZMA)
        add_library(LibLZMA::LibLZMA ALIAS liblzma)
    endif()
    message(STATUS "Dogear: xz (liblzma) 5.8.5 built from source")
endfunction()

function(_dogear_provide_libarchive)
    if(NOT DOGEAR_WITH_LIBARCHIVE OR TARGET LibArchive::LibArchive)
        return()
    endif()
    if(DOGEAR_USE_SYSTEM_DEPS)
        find_package(LibArchive 3.3 QUIET)
        if(TARGET LibArchive::LibArchive)
            message(STATUS "Dogear: system libarchive ${LibArchive_VERSION}")
        else()
            message(WARNING "libarchive not found. Only ZIP archives will be readable; "
                            "7z, RAR and tar archives are skipped with a warning.")
        endif()
        return()
    endif()
    _dogear_provide_xz()
    set(BUILD_SHARED_LIBS OFF)
    foreach(feature TAR CPIO CAT UNZIP TEST INSTALL WERROR COVERAGE CLANG_TIDY
                    OPENSSL MBEDTLS NETTLE MD CNG LIBB2 LZ4 LZO LIBXML2 BSDXML EXPAT
                    WIN32_XMLLITE PCREPOSIX PCRE2POSIX LIBGCC ACL XATTR)
        set(ENABLE_${feature} OFF)
    endforeach()
    # Regular expressions only serve bsdtar's -s option, which we do not build;
    # without this, libarchive insists on a POSIX regex library on Windows.
    set(POSIX_REGEX_LIB NONE CACHE STRING "libarchive: no regex library (unused by Dogear)")
    if(WIN32 OR ANDROID)
        # Nothing trustworthy to find there; see the format list at the top.
        foreach(feature ZSTD BZip2 ICONV)
            set(ENABLE_${feature} OFF)
        endforeach()
    endif()
    FetchContent_Declare(libarchive
        URL "${DOGEAR_LIBARCHIVE_URL}" URL_HASH SHA256=${DOGEAR_LIBARCHIVE_SHA256}
        DOWNLOAD_DIR "${DOGEAR_DEPS_DOWNLOAD_DIR}")
    FetchContent_MakeAvailable(libarchive)
    add_library(dogear_libarchive INTERFACE)
    target_link_libraries(dogear_libarchive INTERFACE archive_static)
    # libarchive sets this only on its own sources; without it archive.h
    # declares dllimport functions on Windows.
    target_compile_definitions(dogear_libarchive INTERFACE LIBARCHIVE_STATIC)
    add_library(LibArchive::LibArchive ALIAS dogear_libarchive)
    message(STATUS "Dogear: libarchive 3.8.11 built from source")
endfunction()

_dogear_module_enabled(containers _dogear_need_containers)
_dogear_module_enabled(metadata _dogear_need_metadata)
if(_dogear_need_containers OR _dogear_need_metadata)
    _dogear_provide_zlib()
endif()
if(_dogear_need_metadata)
    _dogear_provide_taglib()
endif()
if(_dogear_need_containers)
    _dogear_provide_libarchive()
endif()
