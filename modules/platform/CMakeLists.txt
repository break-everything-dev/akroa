# SPDX-License-Identifier: MIT
# dogear::platform — operating-system integration behind core's ports
# (docs/ARCHITECTURE.md §1, docs/handoff/platform.md): media controls and
# background playback, Storage Access Framework, folder picker, network
# metering. The Android code (JNI here, Java under android/src) is compiled
# only for Android; elsewhere the factories return desktop behaviour.
# Depends on core only.

find_package(Qt6 REQUIRED COMPONENTS Core Gui)

set(dogear_platform_android_sources)
if(ANDROID)
    set(dogear_platform_android_sources
        src/android/AndroidFolderPicker.cpp
        src/android/AndroidFolderPicker.h
        src/android/AndroidMediaSession.cpp
        src/android/AndroidMediaSession.h
        src/android/AndroidNetworkMonitor.cpp
        src/android/AndroidNetworkMonitor.h
        src/android/ContentFileAccess.cpp
        src/android/ContentFileAccess.h
        src/android/Jni.cpp
        src/android/Jni.h
        src/android/SafDocuments.cpp
        src/android/SafDocuments.h)
endif()

dogear_add_module(platform
    PUBLIC_HEADERS
        include/dogear/platform/DocumentExport.h
        include/dogear/platform/FolderPicker.h
        include/dogear/platform/NetworkMonitor.h
        include/dogear/platform/Platform.h
    SOURCES
        src/ContentUrls.cpp
        src/ContentUrls.h
        src/DocumentExport.cpp
        src/FolderPicker.cpp
        src/Logging.cpp
        src/Logging.h
        src/MediaCommand.cpp
        src/MediaCommand.h
        src/NetworkMonitor.cpp
        src/Platform.cpp
        src/SessionStatePolicy.cpp
        src/SessionStatePolicy.h
        ${dogear_platform_android_sources}
    PUBLIC_LIBRARIES
        dogear::core
        Qt6::Core)

dogear_add_test(tst_platform
    SOURCES tests/tst_platform.cpp
    LIBRARIES dogear::platform)
if(TARGET tst_platform)
    # The test also covers the module's private, platform-independent parts.
    target_include_directories(tst_platform PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
endif()
