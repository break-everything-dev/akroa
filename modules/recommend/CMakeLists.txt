# SPDX-License-Identifier: MIT
# akroa::recommend — taste profile, recommendations, series navigation and
# the automatic-download policy (OB-17, OB-18, OB-19). Pure logic on values:
# depends on akroa::core only, does no I/O and reads no settings.

# Gui is located only because akroa::core links it publicly and imported
# targets are visible per directory, not globally. This module uses Qt Core.
find_package(Qt6 REQUIRED COMPONENTS Core Gui)

akroa_add_module(recommend
    PUBLIC_HEADERS
        include/akroa/recommend/Candidate.h
        include/akroa/recommend/Features.h
        include/akroa/recommend/ListeningRecord.h
        include/akroa/recommend/TasteProfile.h
        include/akroa/recommend/TasteProfileBuilder.h
    SOURCES
        src/Candidate.cpp
        src/Features.cpp
        src/ListeningRecord.cpp
        src/TasteProfile.cpp
        src/TasteProfileBuilder.cpp
    PUBLIC_LIBRARIES
        akroa::core)

akroa_add_test(tst_recommend_features
    SOURCES tests/tst_features.cpp tests/TestLibrary.h
    LIBRARIES akroa::recommend)
akroa_add_test(tst_recommend_tasteprofile
    SOURCES tests/tst_tasteprofile.cpp tests/TestLibrary.h
    LIBRARIES akroa::recommend)
