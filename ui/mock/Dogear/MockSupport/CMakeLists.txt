# SPDX-License-Identifier: GPL-3.0-or-later
# Dogear.MockSupport: C++ helpers for the mock backend (a QAbstractListModel
# with JavaScript rows). Separate from Dogear.Backend so the mock's QML files
# can import it without importing their own module.

qt_add_library(dogear_mock_support STATIC)
qt_add_qml_module(dogear_mock_support
    URI Dogear.MockSupport
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${DOGEAR_MOCK_QML_DIR}/Dogear/MockSupport"
    DEPENDENCIES QtQml QtQml.Models
    SOURCES
        MockListModel.h
        MockListModel.cpp
        MockPalette.h
        MockPalette.cpp)
# Public: uishot uses MockPalette directly for --palette.
target_include_directories(dogear_mock_support PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(dogear_mock_support PRIVATE Qt6::Quick)
dogear_target_defaults(dogear_mock_support)
