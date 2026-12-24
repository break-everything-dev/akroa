# SPDX-License-Identifier: MIT
# Tests of the application layer: settings, the composition root with real
# modules on fixture media (label multimedia: real playback on GStreamer),
# and Main.qml loaded on the real backend (label ui: any QML warning fails).

akroa_add_test(tst_app_settings
    SOURCES tst_settings.cpp
    LIBRARIES akroa_app)
if(TARGET tst_app_settings)
    # Reads the schema and the sources: every setting must be used somewhere.
    target_compile_definitions(tst_app_settings PRIVATE
        AKROA_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
endif()

akroa_add_test(tst_app_backend
    SOURCES tst_backend.cpp
    LIBRARIES akroa_app
    LABELS multimedia)
set_property(TEST tst_app_backend APPEND PROPERTY ENVIRONMENT "QT_MEDIA_BACKEND=gstreamer")
set_tests_properties(tst_app_backend PROPERTIES TIMEOUT 300)

akroa_add_test(tst_app_backup
    SOURCES tst_backup.cpp
    LIBRARIES akroa_app)
set_property(TEST tst_app_backup APPEND PROPERTY ENVIRONMENT "QT_MEDIA_BACKEND=gstreamer")
set_tests_properties(tst_app_backup PROPERTIES TIMEOUT 300)

if(AKROA_APP_HAS_UI)
akroa_add_test(tst_app_qml
    SOURCES tst_qml.cpp
    LIBRARIES akroa_app akroa_appplugin akroa_ui akroa_uiplugin Qt6::Quick
    LABELS ui)
set_property(TEST tst_app_qml APPEND PROPERTY ENVIRONMENT "QT_MEDIA_BACKEND=gstreamer")
set_tests_properties(tst_app_qml PROPERTIES TIMEOUT 300)
endif()

akroa_add_test(tst_app_catalog
    SOURCES tst_catalog.cpp
    LIBRARIES akroa_app
    LABELS multimedia)
set_property(TEST tst_app_catalog APPEND PROPERTY ENVIRONMENT "QT_MEDIA_BACKEND=gstreamer")
set_tests_properties(tst_app_catalog PROPERTIES TIMEOUT 300)

akroa_add_test(tst_app_recommend
    SOURCES tst_recommend.cpp
    LIBRARIES akroa_app
    LABELS multimedia)
set_property(TEST tst_app_recommend APPEND PROPERTY ENVIRONMENT "QT_MEDIA_BACKEND=gstreamer")
set_tests_properties(tst_app_recommend PROPERTIES TIMEOUT 300)
