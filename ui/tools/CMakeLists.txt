# SPDX-License-Identifier: GPL-3.0-or-later
# uishot: loads the real Main.qml with the mock backend and saves a PNG
# (or, without --out, opens the window for interactive use).

qt_add_executable(uishot uishot.cpp)
target_link_libraries(uishot PRIVATE
    Qt6::Gui Qt6::Qml Qt6::Quick
    dogear_ui dogear_uiplugin
    dogear_mock_backend dogear_mock_backendplugin
    dogear_mock_support dogear_mock_supportplugin)
dogear_target_defaults(uishot)
