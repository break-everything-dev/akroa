# SPDX-License-Identifier: GPL-3.0-or-later
# dogear::playback — the AudioEngine seam (ADR-009), the Qt Multimedia engine,
# PlayerController (one book = one timeline) and ProgressTracker (OB-5).
# Depends on core and Qt Multimedia only (docs/ARCHITECTURE.md).

find_package(Qt6 REQUIRED COMPONENTS Core Multimedia)

dogear_add_module(playback
    PUBLIC_HEADERS
        include/dogear/playback/AudioEngine.h
        include/dogear/playback/PlaybackConfig.h
        include/dogear/playback/PlayerController.h
        include/dogear/playback/ProgressTracker.h
        include/dogear/playback/QtMultimediaEngine.h
    SOURCES
        src/AudioEngine.cpp
        src/Logging.cpp
        src/Logging.h
        src/PlaybackConfig.cpp
        src/PlayerController.cpp
        src/ProgressTracker.cpp
        src/QtMultimediaEngine.cpp
    PUBLIC_LIBRARIES
        dogear::core
    PRIVATE_LIBRARIES
        Qt6::Multimedia)

if(NOT DOGEAR_BUILD_TESTS)
    return()
endif()

# Test support shared with the app's tests: a scriptable engine and port fakes.
dogear_add_module(playback_testing
    PUBLIC_HEADERS
        include/dogear/playback/testing/FakeAudioEngine.h
        include/dogear/playback/testing/TestDoubles.h
    SOURCES
        src/testing/FakeAudioEngine.cpp
    PUBLIC_LIBRARIES
        dogear::playback)

dogear_add_test(tst_playback_progresstracker
    SOURCES tests/tst_progresstracker.cpp
    LIBRARIES dogear::playback_testing)

dogear_add_test(tst_playback_playercontroller
    SOURCES tests/tst_playercontroller.cpp
    LIBRARIES dogear::playback_testing)

# Real playback on the fixtures, once per Qt Multimedia backend. Label
# "multimedia": needs the backend plugins; on Qt 6.4 the FFmpeg run also
# needs an audio output device and skips itself without one.
dogear_add_test(tst_playback_qtengine
    SOURCES tests/tst_qtmultimediaengine.cpp
    LIBRARIES dogear::playback_testing Qt6::Multimedia
    LABELS multimedia)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Run the same suite once per backend. APPEND keeps the environment set
    # by dogear_add_test (offscreen platform, sanitizer options).
    set_property(TEST tst_playback_qtengine APPEND PROPERTY ENVIRONMENT "QT_MEDIA_BACKEND=gstreamer")
    set_tests_properties(tst_playback_qtengine PROPERTIES TIMEOUT 300)
    add_test(NAME tst_playback_qtengine_ffmpeg COMMAND tst_playback_qtengine)
    get_test_property(tst_playback_qtengine ENVIRONMENT _dogear_qtengine_env)
    list(REMOVE_ITEM _dogear_qtengine_env "QT_MEDIA_BACKEND=gstreamer")
    set_tests_properties(tst_playback_qtengine_ffmpeg PROPERTIES
        ENVIRONMENT "${_dogear_qtengine_env};QT_MEDIA_BACKEND=ffmpeg"
        LABELS multimedia TIMEOUT 300)
endif()
