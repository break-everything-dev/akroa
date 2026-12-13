# SPDX-License-Identifier: MIT
# Akroa.MockSupport: C++ helpers for the mock backend (a QAbstractListModel
# with JavaScript rows). Separate from Akroa.Backend so the mock's QML files
# can import it without importing their own module.

qt_add_library(akroa_mock_support STATIC)
qt_add_qml_module(akroa_mock_support
    URI Akroa.MockSupport
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${AKROA_MOCK_QML_DIR}/Akroa/MockSupport"
    DEPENDENCIES QtQml QtQml.Models
    SOURCES
        MockListModel.h
        MockListModel.cpp
        MockPalette.h
        MockPalette.cpp)
# Public: uishot uses MockPalette directly for --palette.
target_include_directories(akroa_mock_support PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(akroa_mock_support PRIVATE Qt6::Quick)
akroa_target_defaults(akroa_mock_support)
