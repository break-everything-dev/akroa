# SPDX-License-Identifier: MIT
# akroa::metadata — evidence gathering for one book: embedded tags, chapters
# and pictures read through TagLib from any QIODevice; sidecar parsers; the
# folder/file name parser; track ordering and book grouping; cover candidates;
# LibriVox recognition; the confidence-scored metadata merger. Depends on core
# and TagLib only. No database, no network, no settings.

# TagLib::tag comes from cmake/AkroaDependencies.cmake (system or pinned 2.x).

akroa_add_module(metadata
    PUBLIC_HEADERS
        include/akroa/metadata/BookGrouping.h
        include/akroa/metadata/CoverSelector.h
        include/akroa/metadata/Evidence.h
        include/akroa/metadata/FileTags.h
        include/akroa/metadata/LibriVoxRecognizer.h
        include/akroa/metadata/MetadataMerger.h
        include/akroa/metadata/Normalize.h
        include/akroa/metadata/PathParser.h
        include/akroa/metadata/SidecarParser.h
        include/akroa/metadata/TagReader.h
        include/akroa/metadata/TrackOrdering.h
    SOURCES
        src/BookGrouping.cpp
        src/CoverSelector.cpp
        src/Evidence.cpp
        src/FileTags.cpp
        src/LibriVoxRecognizer.cpp
        src/Logging.cpp
        src/Logging.h
        src/MetadataMerger.cpp
        src/Mp4Chapters.cpp
        src/Mp4Chapters.h
        src/Normalize.cpp
        src/PathParser.cpp
        src/QIODeviceStream.cpp
        src/QIODeviceStream.h
        src/SidecarParser.cpp
        src/TagReader.cpp
        src/TrackOrdering.cpp
    PUBLIC_LIBRARIES
        akroa::core
    PRIVATE_LIBRARIES
        TagLib::tag)

akroa_add_test(tst_metadata_tagreader SOURCES tests/tst_tagreader.cpp LIBRARIES akroa::metadata)
akroa_add_test(tst_metadata_sidecars SOURCES tests/tst_sidecars.cpp LIBRARIES akroa::metadata)
akroa_add_test(tst_metadata_pathparser SOURCES tests/tst_pathparser.cpp LIBRARIES akroa::metadata)
akroa_add_test(tst_metadata_ordering SOURCES tests/tst_ordering.cpp LIBRARIES akroa::metadata)
akroa_add_test(tst_metadata_cover_librivox SOURCES tests/tst_cover_librivox.cpp LIBRARIES akroa::metadata)
akroa_add_test(tst_metadata_merger SOURCES tests/tst_merger.cpp LIBRARIES akroa::metadata)
