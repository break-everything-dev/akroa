# SPDX-License-Identifier: MIT
# akroa::platform — operating-system integration behind core's ports
# (docs/ARCHITECTURE.md §1, docs/handoff/platform.md): media controls and
# background playback, Storage Access Framework, folder picker, network
# metering. The Android code (JNI here, Java under android/src) is compiled
# only for Android; elsewhere the factories return desktop behaviour.
# Depends on core only.

find_package(Qt6 REQUIRED COMPONENTS Core Gui)

set(akroa_platform_android_sources)
if(ANDROID)
    set(akroa_platform_android_sources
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

akroa_add_module(platform
    PUBLIC_HEADERS
        include/akroa/platform/DocumentExport.h
        include/akroa/platform/FolderAccess.h
        include/akroa/platform/FolderPicker.h
        include/akroa/platform/NetworkMonitor.h
        include/akroa/platform/Platform.h
    SOURCES
        src/ContentUrls.cpp
        src/ContentUrls.h
        src/DocumentExport.cpp
        src/FolderAccess.cpp
        src/FolderPicker.cpp
        src/Logging.cpp
        src/Logging.h
        src/MediaCommand.cpp
        src/MediaCommand.h
        src/NetworkMonitor.cpp
        src/Platform.cpp
        src/SessionStatePolicy.cpp
        src/SessionStatePolicy.h
        ${akroa_platform_android_sources}
    PUBLIC_LIBRARIES
        akroa::core
        Qt6::Core)

akroa_add_test(tst_platform
    SOURCES tests/tst_platform.cpp
    LIBRARIES akroa::platform)
if(TARGET tst_platform)
    # The test also covers the module's private, platform-independent parts.
    target_include_directories(tst_platform PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
endif()
