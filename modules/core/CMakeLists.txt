# SPDX-License-Identifier: GPL-3.0-or-later
# dogear::core — domain model and ports. Depends on QtCore and QtGui (QImage)
# only. Everything else in the project depends on it; it depends on nothing.

find_package(Qt6 REQUIRED COMPONENTS Core Gui)

dogear_add_module(core
    PUBLIC_HEADERS
        include/dogear/core/Book.h
        include/dogear/core/BookTimeline.h
        include/dogear/core/Ids.h
        include/dogear/core/MediaLocator.h
        include/dogear/core/Metadata.h
        include/dogear/core/Progress.h
        include/dogear/core/Result.h
        include/dogear/core/Text.h
        include/dogear/core/ports/Clock.h
        include/dogear/core/ports/FileAccess.h
        include/dogear/core/ports/MediaOpener.h
        include/dogear/core/ports/MediaSession.h
        include/dogear/core/ports/ProgressStore.h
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

dogear_add_test(tst_core_result SOURCES tests/tst_result.cpp LIBRARIES dogear::core)
dogear_add_test(tst_core_booktimeline SOURCES tests/tst_booktimeline.cpp LIBRARIES dogear::core)
dogear_add_test(tst_core_book SOURCES tests/tst_book.cpp LIBRARIES dogear::core)
dogear_add_test(tst_core_text SOURCES tests/tst_text.cpp LIBRARIES dogear::core)
