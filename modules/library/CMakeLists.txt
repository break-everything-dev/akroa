# SPDX-License-Identifier: MIT
# akroa::library — turns library roots into books: scanning, content
# fingerprints, reconciliation with storage, missing books and the cover
# store (OB-1, OB-10 to OB-14, OB-16).

# containers links zlib and libarchive privately. Imported targets are
# directory scoped, so the link step of executables defined here needs them
# visible in this directory too.
if(NOT TARGET ZLIB::ZLIB)
    find_package(ZLIB QUIET)
endif()
if(AKROA_WITH_LIBARCHIVE AND NOT TARGET LibArchive::LibArchive)
    find_package(LibArchive 3.3 QUIET)
endif()

akroa_add_module(library
    PUBLIC_HEADERS
        include/akroa/library/CoverStore.h
        include/akroa/library/Fingerprinter.h
        include/akroa/library/LibraryConfig.h
        include/akroa/library/LibraryScanner.h
        include/akroa/library/Logging.h
        include/akroa/library/ScanRequest.h
        include/akroa/library/ScanSummary.h
    SOURCES
        src/BookSource.cpp
        src/BookSource.h
        src/CoverStore.cpp
        src/EvidenceGatherer.cpp
        src/EvidenceGatherer.h
        src/Fingerprinter.cpp
        src/LibraryScanner.cpp
        src/Logging.cpp
        src/Manifest.cpp
        src/Manifest.h
        src/ScanJob.cpp
        src/ScanJob.h
        src/ScanState.h
        src/Walker.cpp
        src/Walker.h
    PUBLIC_LIBRARIES
        akroa::core
        akroa::containers
        akroa::metadata
        akroa::storage
        Qt6::Gui)

akroa_add_test(tst_library_fingerprinter
    SOURCES tests/tst_fingerprinter.cpp tests/LibraryTestSupport.h
    LIBRARIES akroa::library)
akroa_add_test(tst_library_scanner
    SOURCES tests/tst_scanner.cpp tests/LibraryTestSupport.h
    LIBRARIES akroa::library)
