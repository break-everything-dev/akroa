# SPDX-License-Identifier: MIT
# akroa::recommend — taste profile, recommendations, series navigation and
# the automatic-download policy (OB-17, OB-18, OB-19). Pure logic on values:
# depends on akroa::core only, does no I/O and reads no settings.

akroa_add_module(recommend
    PUBLIC_HEADERS
        include/akroa/recommend/AutoDownloadPlanner.h
        include/akroa/recommend/Candidate.h
        include/akroa/recommend/CatalogQuery.h
        include/akroa/recommend/CompositeRecommender.h
        include/akroa/recommend/ContentBasedRecommender.h
        include/akroa/recommend/Evaluation.h
        include/akroa/recommend/Features.h
        include/akroa/recommend/ListeningRecord.h
        include/akroa/recommend/Ranking.h
        include/akroa/recommend/Recommender.h
        include/akroa/recommend/Scorer.h
        include/akroa/recommend/ScorerRecommender.h
        include/akroa/recommend/SeriesNavigator.h
        include/akroa/recommend/TasteProfile.h
        include/akroa/recommend/TasteProfileBuilder.h
    SOURCES
        src/AutoDownloadPlanner.cpp
        src/Candidate.cpp
        src/CatalogQuery.cpp
        src/CompositeRecommender.cpp
        src/ContentBasedRecommender.cpp
        src/Evaluation.cpp
        src/Features.cpp
        src/ListeningRecord.cpp
        src/RankingPipeline.cpp
        src/RankingPipeline.h
        src/Recommender.cpp
        src/ScorerRecommender.cpp
        src/SeriesNavigator.cpp
        src/TasteProfile.cpp
        src/TasteProfileBuilder.cpp
    PUBLIC_LIBRARIES
        akroa::core)

foreach(test features tasteprofile contentbased seriesnavigator autodownload composite evaluation)
    akroa_add_test(tst_recommend_${test}
        SOURCES tests/tst_${test}.cpp tests/TestLibrary.h
        LIBRARIES akroa::recommend)
endforeach()

# Ranks 20,000 synthetic candidates against a time bound.
akroa_add_test(tst_recommend_scale
    SOURCES tests/tst_scale.cpp tests/TestLibrary.h
    LIBRARIES akroa::recommend
    LABELS slow)
