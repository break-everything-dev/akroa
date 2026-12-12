# SPDX-License-Identifier: MIT
# akroa::core — domain model and ports. Depends on QtCore and QtGui (QImage)
# only. Everything else in the project depends on it; it depends on nothing.

find_package(Qt6 REQUIRED COMPONENTS Core Gui)

akroa_add_module(core
    PUBLIC_HEADERS
        include/akroa/core/Book.h
        include/akroa/core/BookTimeline.h
        include/akroa/core/Ids.h
        include/akroa/core/MediaLocator.h
        include/akroa/core/Metadata.h
        include/akroa/core/Progress.h
        include/akroa/core/Result.h
        include/akroa/core/Text.h
        include/akroa/core/ports/Clock.h
        include/akroa/core/ports/FileAccess.h
        include/akroa/core/ports/MediaOpener.h
        include/akroa/core/ports/MediaSession.h
        include/akroa/core/ports/ProgressStore.h
    SOURCES
        src/Book.cpp
        src/BookTimeline.cpp
        src/MediaLocator.cpp
        src/MediaSession.cpp
        src/Result.cpp
        src/Text.cpp
    PUBLIC_LIBRARIES
        Qt6::Core
        Qt6::Gui)

akroa_add_test(tst_core_result SOURCES tests/tst_result.cpp LIBRARIES akroa::core)
akroa_add_test(tst_core_booktimeline SOURCES tests/tst_booktimeline.cpp LIBRARIES akroa::core)
akroa_add_test(tst_core_book SOURCES tests/tst_book.cpp LIBRARIES akroa::core)
akroa_add_test(tst_core_text SOURCES tests/tst_text.cpp LIBRARIES akroa::core)
