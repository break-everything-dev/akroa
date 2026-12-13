# SPDX-License-Identifier: MIT
# akroa::containers — read-only access to the user's files and to the
# inside of archives (OB-13, OB-14). Depends on core only; zlib and
# libarchive are private implementation details.

# --- zlib (required): inflating deflated ZIP entries ---------------------------
# Desktop Linux has it as a system package. Windows and Android builds
# provide a ZLIB::ZLIB target (vcpkg, FetchContent) before this file runs.
if(NOT TARGET ZLIB::ZLIB)
    find_package(ZLIB QUIET)
endif()
if(TARGET ZLIB::ZLIB)
    set(containers_zlib ZLIB::ZLIB)
else()
    message(FATAL_ERROR
        "akroa::containers needs zlib. Install its development package "
        "(zlib1g-dev, zlib-devel) or make a ZLIB::ZLIB target available, "
        "e.g. through vcpkg or FetchContent.")
endif()

# --- libarchive (optional): 7z, RAR, tar ------------------------------------------
# Without it only ZIP archives are readable; other formats are skipped at
# runtime with one warning per format (see warnUnsupportedFormatOnce()).
option(AKROA_WITH_LIBARCHIVE "Read 7z, RAR and tar archives through libarchive" ON)
set(containers_libarchive "")
set(containers_libarchive_source src/LibarchiveBackendStub.cpp)
if(AKROA_WITH_LIBARCHIVE)
    if(NOT TARGET LibArchive::LibArchive)
        find_package(LibArchive 3.3 QUIET)
    endif()
    if(TARGET LibArchive::LibArchive)
        set(containers_libarchive LibArchive::LibArchive)
        set(containers_libarchive_source src/LibarchiveBackend.cpp)
    else()
        message(WARNING "akroa::containers: libarchive not found. Only ZIP archives will be "
                        "readable; 7z, RAR and tar archives are skipped with a warning.")
    endif()
endif()

set(containers_public_headers
    include/akroa/containers/ArchiveEntry.h
    include/akroa/containers/ArchiveEntryDevice.h
    include/akroa/containers/ArchiveFormat.h
    include/akroa/containers/ArchiveReader.h
    include/akroa/containers/CompositeFileAccess.h
    include/akroa/containers/Config.h
    include/akroa/containers/ContainerMediaOpener.h
    include/akroa/containers/LocalFileAccess.h)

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

akroa_add_module(containers
    PUBLIC_HEADERS ${containers_public_headers}
    SOURCES ${containers_sources}
    PUBLIC_LIBRARIES akroa::core
    PRIVATE_LIBRARIES ${containers_zlib} ${containers_libarchive})

# akroa_containers_test(<name> [LABELS ...] [LIBRARIES ...])
# builds tests/tst_<name>.cpp as tst_containers_<name>.
function(akroa_containers_test name)
    cmake_parse_arguments(ARG "" "" "LABELS;LIBRARIES" ${ARGN})
    akroa_add_test(tst_containers_${name}
        SOURCES tests/tst_${name}.cpp tests/TestSupport.h
        LIBRARIES akroa::containers ${ARG_LIBRARIES}
        LABELS ${ARG_LABELS})
    if(TARGET tst_containers_${name})
        # Tests of internals may include private headers.
        target_include_directories(tst_containers_${name} PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src")
    endif()
endfunction()

akroa_containers_test(archivereader)
akroa_containers_test(localfileaccess)
akroa_containers_test(mediaopener)
