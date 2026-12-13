# SPDX-License-Identifier: MIT
# uishot: loads the real Main.qml with the mock backend and saves a PNG
# (or, without --out, opens the window for interactive use).

qt_add_executable(uishot uishot.cpp)
target_link_libraries(uishot PRIVATE
    Qt6::Gui Qt6::Qml Qt6::Quick
    akroa_ui akroa_uiplugin
    akroa_mock_backend akroa_mock_backendplugin
    akroa_mock_support akroa_mock_supportplugin)
akroa_target_defaults(uishot)
