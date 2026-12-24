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
        include/akroa/platform/SystemPreferences.h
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
        src/SystemPreferences.cpp
        ${akroa_platform_android_sources}
    PUBLIC_LIBRARIES
        akroa::core
        Qt6::Core
        Qt6::Gui)

# The desktop settings portal (Linux): contrast, motion and text size.
set(akroa_platform_dbus 0)
if(UNIX AND NOT APPLE AND NOT ANDROID)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    target_link_libraries(akroa_platform PRIVATE Qt6::DBus)
    set(akroa_platform_dbus 1)
endif()
target_compile_definitions(akroa_platform PRIVATE AKROA_HAS_DBUS=${akroa_platform_dbus})

akroa_add_test(tst_platform
    SOURCES tests/tst_platform.cpp
    LIBRARIES akroa::platform)
if(TARGET tst_platform)
    # The test also covers the module's private, platform-independent parts.
    target_include_directories(tst_platform PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_compile_definitions(tst_platform PRIVATE AKROA_HAS_DBUS=${akroa_platform_dbus})
    if(akroa_platform_dbus)
        target_link_libraries(tst_platform PRIVATE Qt6::DBus)
        find_program(AKROA_DBUS_RUN_SESSION dbus-run-session)
        mark_as_advanced(AKROA_DBUS_RUN_SESSION)
        if(AKROA_DBUS_RUN_SESSION)
            # A private bus, where the test can play the desktop portal.
            add_test(NAME tst_platform_portal
                COMMAND "${AKROA_DBUS_RUN_SESSION}" -- $<TARGET_FILE:tst_platform>
                        theDesktopPortalIsAskedAndFollowed)
            akroa_test_environment(_akroa_platform_test_env)
            set_tests_properties(tst_platform_portal PROPERTIES
                ENVIRONMENT "${_akroa_platform_test_env}" TIMEOUT 60)
        endif()
    endif()
endif()
