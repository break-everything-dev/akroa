# SPDX-License-Identifier: MIT
# Qt Quick Test suite for Akroa.Ui against the mock backend. Every
# tst_*.qml file in this directory runs; the run fails if any QML warning
# is logged.

find_package(Qt6 6.4 REQUIRED COMPONENTS QuickTest)

qt_add_executable(tst_ui main.cpp)
target_compile_definitions(tst_ui PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(tst_ui PRIVATE
    Qt6::QuickTest Qt6::Quick
    akroa_ui akroa_uiplugin
    akroa_mock_backend akroa_mock_backendplugin
    akroa_mock_support akroa_mock_supportplugin)
akroa_target_defaults(tst_ui)

add_test(NAME tst_ui COMMAND tst_ui)
akroa_test_environment(_akroa_ui_test_env)
set_tests_properties(tst_ui PROPERTIES
    ENVIRONMENT "${_akroa_ui_test_env}"
    LABELS ui
    TIMEOUT 300)
