# SPDX-License-Identifier: GPL-3.0-or-later
# dogear::library — turns library roots into books: scanning, content
# fingerprints, reconciliation with storage, missing books and the cover
# store (OB-1, OB-10 to OB-14, OB-16).

# containers links zlib and libarchive privately. Imported targets are
# directory scoped, so the link step of executables defined here needs them
# visible in this directory too.
if(NOT TARGET ZLIB::ZLIB)
    find_package(ZLIB QUIET)
endif()
if(DOGEAR_WITH_LIBARCHIVE AND NOT TARGET LibArchive::LibArchive)
    find_package(LibArchive 3.3 QUIET)
endif()

dogear_add_module(library
    PUBLIC_HEADERS
        include/dogear/library/CoverStore.h
        include/dogear/library/Fingerprinter.h
        include/dogear/library/LibraryConfig.h
        include/dogear/library/LibraryScanner.h
        include/dogear/library/Logging.h
        include/dogear/library/ScanRequest.h
        include/dogear/library/ScanSummary.h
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
        dogear::core
        dogear::containers
        dogear::metadata
        dogear::storage
        Qt6::Gui)

dogear_add_test(tst_library_fingerprinter
    SOURCES tests/tst_fingerprinter.cpp tests/LibraryTestSupport.h
    LIBRARIES dogear::library)
dogear_add_test(tst_library_scanner
    SOURCES tests/tst_scanner.cpp tests/LibraryTestSupport.h
    LIBRARIES dogear::library)
