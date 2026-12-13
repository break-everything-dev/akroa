# SPDX-License-Identifier: GPL-3.0-or-later
# dogear::recommend — taste profile, recommendations, series navigation and
# the automatic-download policy (OB-17, OB-18, OB-19). Pure logic on values:
# depends on dogear::core only, does no I/O and reads no settings.

# Gui is located only because dogear::core links it publicly and imported
# targets are visible per directory, not globally. This module uses Qt Core.
find_package(Qt6 REQUIRED COMPONENTS Core Gui)

dogear_add_module(recommend
    PUBLIC_HEADERS
        include/dogear/recommend/Candidate.h
        include/dogear/recommend/Features.h
        include/dogear/recommend/ListeningRecord.h
        include/dogear/recommend/TasteProfile.h
        include/dogear/recommend/TasteProfileBuilder.h
    SOURCES
        src/Candidate.cpp
        src/Features.cpp
        src/ListeningRecord.cpp
        src/TasteProfile.cpp
        src/TasteProfileBuilder.cpp
    PUBLIC_LIBRARIES
        dogear::core)

dogear_add_test(tst_recommend_features
    SOURCES tests/tst_features.cpp tests/TestLibrary.h
    LIBRARIES dogear::recommend)
dogear_add_test(tst_recommend_tasteprofile
    SOURCES tests/tst_tasteprofile.cpp tests/TestLibrary.h
    LIBRARIES dogear::recommend)
