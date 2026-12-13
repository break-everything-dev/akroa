# SPDX-License-Identifier: GPL-3.0-or-later
# Tests of the application layer: settings, the composition root with real
# modules on fixture media (label multimedia: real playback on GStreamer),
# and Main.qml loaded on the real backend (label ui: any QML warning fails).

dogear_add_test(tst_app_settings
    SOURCES tst_settings.cpp
    LIBRARIES dogear_app)

dogear_add_test(tst_app_backend
    SOURCES tst_backend.cpp
    LIBRARIES dogear_app
    LABELS multimedia)
set_property(TEST tst_app_backend APPEND PROPERTY ENVIRONMENT "QT_MEDIA_BACKEND=gstreamer")
set_tests_properties(tst_app_backend PROPERTIES TIMEOUT 300)

if(DOGEAR_APP_HAS_UI)
dogear_add_test(tst_app_qml
    SOURCES tst_qml.cpp
    LIBRARIES dogear_app dogear_appplugin dogear_ui dogear_uiplugin Qt6::Quick
    LABELS ui)
set_property(TEST tst_app_qml APPEND PROPERTY ENVIRONMENT "QT_MEDIA_BACKEND=gstreamer")
set_tests_properties(tst_app_qml PROPERTIES TIMEOUT 300)
endif()

dogear_add_test(tst_app_catalog
    SOURCES tst_catalog.cpp
    LIBRARIES dogear_app
    LABELS multimedia)
set_property(TEST tst_app_catalog APPEND PROPERTY ENVIRONMENT "QT_MEDIA_BACKEND=gstreamer")
set_tests_properties(tst_app_catalog PROPERTIES TIMEOUT 300)

dogear_add_test(tst_app_recommend
    SOURCES tst_recommend.cpp
    LIBRARIES dogear_app
    LABELS multimedia)
set_property(TEST tst_app_recommend APPEND PROPERTY ENVIRONMENT "QT_MEDIA_BACKEND=gstreamer")
set_tests_properties(tst_app_recommend PROPERTIES TIMEOUT 300)
