# SPDX-License-Identifier: GPL-3.0-or-later
# dogear::containers — read-only access to the user's files and to the
# inside of archives (OB-13, OB-14). Depends on core only; zlib and
# libarchive are private implementation details.

# zlib (required, inflating deflated ZIP entries) and libarchive (optional:
# 7z, RAR, tar) come from cmake/DogearDependencies.cmake. Without libarchive
# only ZIP archives are readable; other formats are skipped at runtime with
# one warning per format (see warnUnsupportedFormatOnce()).
if(NOT TARGET ZLIB::ZLIB)
    message(FATAL_ERROR "dogear::containers needs zlib (ZLIB::ZLIB), see cmake/DogearDependencies.cmake")
endif()
set(containers_libarchive "")
set(containers_libarchive_source src/LibarchiveBackendStub.cpp)
if(TARGET LibArchive::LibArchive)
    set(containers_libarchive LibArchive::LibArchive)
    set(containers_libarchive_source src/LibarchiveBackend.cpp)
endif()

set(containers_public_headers
    include/dogear/containers/ArchiveEntry.h
    include/dogear/containers/ArchiveEntryDevice.h
    include/dogear/containers/ArchiveFormat.h
    include/dogear/containers/ArchiveReader.h
    include/dogear/containers/CompositeFileAccess.h
    include/dogear/containers/Config.h
    include/dogear/containers/ContainerMediaOpener.h
    include/dogear/containers/LocalFileAccess.h)

set(containers_sources
    src/ArchiveDirectory.h
    src/ArchiveEntryDevice.cpp
    src/ArchiveFormat.cpp
    src/ArchiveReader.cpp
    src/ByteSource.cpp
    src/ByteSource.h
    src/CompositeFileAccess.cpp
    src/ContainerMediaOpener.cpp
    src/DecodeLimits.h
    src/DeflateDevice.cpp
    src/DeflateDevice.h
    src/EntryPath.cpp
    src/EntryPath.h
    src/FormatDetection.h
    src/LibarchiveBackend.h
    ${containers_libarchive_source}
    src/LocalFileAccess.cpp
    src/Logging.cpp
    src/Logging.h
    src/SubrangeDevice.cpp
    src/SubrangeDevice.h
    src/ZipArchive.cpp
    src/ZipArchive.h)

dogear_add_module(containers
    PUBLIC_HEADERS ${containers_public_headers}
    SOURCES ${containers_sources}
    PUBLIC_LIBRARIES dogear::core
    PRIVATE_LIBRARIES ZLIB::ZLIB ${containers_libarchive})

# dogear_containers_test(<name> [LABELS ...] [LIBRARIES ...])
# builds tests/tst_<name>.cpp as tst_containers_<name>.
function(dogear_containers_test name)
    cmake_parse_arguments(ARG "" "" "LABELS;LIBRARIES" ${ARGN})
    dogear_add_test(tst_containers_${name}
        SOURCES tests/tst_${name}.cpp tests/TestSupport.h
        LIBRARIES dogear::containers ${ARG_LIBRARIES}
        LABELS ${ARG_LABELS})
    if(TARGET tst_containers_${name})
        # Tests of internals may include private headers.
        target_include_directories(tst_containers_${name} PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src")
    endif()
endfunction()

dogear_containers_test(archivereader)
dogear_containers_test(localfileaccess)
dogear_containers_test(mediaopener)
