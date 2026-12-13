# SPDX-License-Identifier: GPL-3.0-or-later
# dogear::metadata — evidence gathering for one book: embedded tags, chapters
# and pictures read through TagLib from any QIODevice; sidecar parsers; the
# folder/file name parser; track ordering and book grouping; cover candidates;
# LibriVox recognition; the confidence-scored metadata merger. Depends on core
# and TagLib only. No database, no network, no settings.

# TagLib::tag comes from cmake/DogearDependencies.cmake (system or pinned 2.x).

dogear_add_module(metadata
    PUBLIC_HEADERS
        include/dogear/metadata/BookGrouping.h
        include/dogear/metadata/CoverSelector.h
        include/dogear/metadata/Evidence.h
        include/dogear/metadata/FileTags.h
        include/dogear/metadata/LibriVoxRecognizer.h
        include/dogear/metadata/MetadataMerger.h
        include/dogear/metadata/Normalize.h
        include/dogear/metadata/PathParser.h
        include/dogear/metadata/SidecarParser.h
        include/dogear/metadata/TagReader.h
        include/dogear/metadata/TrackOrdering.h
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
        dogear::core
    PRIVATE_LIBRARIES
        TagLib::tag)

dogear_add_test(tst_metadata_tagreader SOURCES tests/tst_tagreader.cpp LIBRARIES dogear::metadata)
dogear_add_test(tst_metadata_sidecars SOURCES tests/tst_sidecars.cpp LIBRARIES dogear::metadata)
dogear_add_test(tst_metadata_pathparser SOURCES tests/tst_pathparser.cpp LIBRARIES dogear::metadata)
dogear_add_test(tst_metadata_ordering SOURCES tests/tst_ordering.cpp LIBRARIES dogear::metadata)
dogear_add_test(tst_metadata_cover_librivox SOURCES tests/tst_cover_librivox.cpp LIBRARIES dogear::metadata)
dogear_add_test(tst_metadata_merger SOURCES tests/tst_merger.cpp LIBRARIES dogear::metadata)
