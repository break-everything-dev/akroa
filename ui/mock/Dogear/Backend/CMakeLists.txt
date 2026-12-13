# SPDX-License-Identifier: GPL-3.0-or-later
# Mock implementation of the Dogear.Backend QML module
# (docs/ui-backend-contract.md). Pure QML/JS with public-domain sample data.
# The real implementation lives in app/backend and has the same URI.

set(schema_json "${PROJECT_SOURCE_DIR}/app/settings/settings-schema.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${schema_json}")
file(READ "${schema_json}" DOGEAR_SCHEMA_JSON)
configure_file(SchemaData.js.in "${CMAKE_CURRENT_BINARY_DIR}/SchemaData.js" @ONLY)
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/SchemaData.js"
    PROPERTIES QT_RESOURCE_ALIAS SchemaData.js)

set(mock_singletons
    App.qml Settings.qml Library.qml Player.qml Recommendations.qml MockScenario.qml
    Catalog.qml Downloads.qml)
set_source_files_properties(${mock_singletons} PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

set(mock_covers
    adventures-of-sherlock-holmes anne-of-avonlea anne-of-green-gables around-the-world
    christmas-carol dracula emma frankenstein great-expectations hound-of-the-baskervilles
    marvelous-land-of-oz persuasion pride-and-prejudice sign-of-the-four study-in-scarlet
    tale-of-two-cities time-machine twenty-thousand-leagues war-of-the-worlds
    wonderful-wizard-of-oz)
list(TRANSFORM mock_covers PREPEND "covers/")
list(TRANSFORM mock_covers APPEND ".jpg")

qt_add_library(dogear_mock_backend STATIC)
qt_add_qml_module(dogear_mock_backend
    URI Dogear.Backend
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${DOGEAR_MOCK_QML_DIR}/Dogear/Backend"
    QML_FILES
        ${mock_singletons}
        CatalogSearch.qml
        CatalogBrowse.qml
        CatalogGenres.qml
        CatalogBookDetails.qml
        PersonDetails.qml
        SeriesDetails.qml
        CatalogData.js
        Setting.qml
        BookListModel.qml
        BookDetails.qml
        FacetModel.qml
        LoadStatus.qml
        ReadingStatus.qml
        SourceKind.qml
        SleepMode.qml
        DownloadState.qml
        LinkKind.qml
        FacetKind.qml
        BookSort.qml
        NoticeKind.qml
        SampleData.js
        "${CMAKE_CURRENT_BINARY_DIR}/SchemaData.js"
    RESOURCES
        ${mock_covers})
target_link_libraries(dogear_mock_backend PRIVATE Qt6::Quick dogear_mock_support dogear_mock_supportplugin)
