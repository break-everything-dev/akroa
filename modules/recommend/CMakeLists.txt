# SPDX-License-Identifier: GPL-3.0-or-later
# dogear::recommend — taste profile, recommendations, series navigation and
# the automatic-download policy (OB-17, OB-18, OB-19). Pure logic on values:
# depends on dogear::core only, does no I/O and reads no settings.

dogear_add_module(recommend
    PUBLIC_HEADERS
        include/dogear/recommend/AutoDownloadPlanner.h
        include/dogear/recommend/Candidate.h
        include/dogear/recommend/CatalogQuery.h
        include/dogear/recommend/CompositeRecommender.h
        include/dogear/recommend/ContentBasedRecommender.h
        include/dogear/recommend/Evaluation.h
        include/dogear/recommend/Features.h
        include/dogear/recommend/ListeningRecord.h
        include/dogear/recommend/Ranking.h
        include/dogear/recommend/Recommender.h
        include/dogear/recommend/Scorer.h
        include/dogear/recommend/ScorerRecommender.h
        include/dogear/recommend/SeriesNavigator.h
        include/dogear/recommend/TasteProfile.h
        include/dogear/recommend/TasteProfileBuilder.h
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
        dogear::core)

foreach(test features tasteprofile contentbased seriesnavigator autodownload composite evaluation)
    dogear_add_test(tst_recommend_${test}
        SOURCES tests/tst_${test}.cpp tests/TestLibrary.h
        LIBRARIES dogear::recommend)
endforeach()

# Ranks 20,000 synthetic candidates against a time bound.
dogear_add_test(tst_recommend_scale
    SOURCES tests/tst_scale.cpp tests/TestLibrary.h
    LIBRARIES dogear::recommend
    LABELS slow)
