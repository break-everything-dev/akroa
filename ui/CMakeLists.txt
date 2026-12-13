# SPDX-License-Identifier: MIT
# The QML user interface:
#   Akroa/Ui              module Akroa.Ui — design system, shell, screens
#   mock/Akroa/Backend    module Akroa.Backend (mock) — sample data, no I/O
#   tools/                 uishot: renders Main.qml with the mock to a PNG
#   tests/                 Qt Quick Test suite (tst_ui)
#
# Both QML modules are static libraries with static plugins. An executable
# links <target> and <target>plugin and uses Q_IMPORT_QML_PLUGIN; the
# resources live under qrc:/qt/qml so the same layout works on Qt 6.4 and
# newer (add "qrc:/qt/qml" to the engine's import path).

find_package(Qt6 6.4 REQUIRED COMPONENTS Gui Qml Quick)

set(AKROA_UI_QML_DIR "${CMAKE_BINARY_DIR}/qml")
set(AKROA_MOCK_QML_DIR "${CMAKE_BINARY_DIR}/qml-mock")

add_subdirectory(mock/Akroa/MockSupport)
add_subdirectory(mock/Akroa/Backend)
add_subdirectory(Akroa/Ui)
add_subdirectory(tools)
if(AKROA_BUILD_TESTS)
    add_subdirectory(tests)
endif()
