# SPDX-License-Identifier: MIT
# The application: composition root, settings, interim scanner and the real
# Dogear.Backend QML module (docs/ui-backend-contract.md), plus the `dogear`
# executable that loads Dogear.Ui's Main.qml on it.
#
#   dogear_app        static library + QML module Dogear.Backend (C++ types)
#   dogear_appplugin  its static QML plugin (Q_IMPORT_QML_PLUGIN(Dogear_BackendPlugin))
#   dogear            the executable
#
# The mock module (ui/mock) has the same URI; an executable links one of them.

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick Multimedia Sql)
if(NOT ANDROID)
    find_package(Qt6 6.4 QUIET COMPONENTS Widgets)
endif()

foreach(module core containers storage metadata playback catalog recommend platform library)
    if(NOT TARGET dogear::${module})
        message(FATAL_ERROR "app needs the '${module}' module (add it to DOGEAR_MODULES)")
    endif()
endforeach()
set(DOGEAR_APP_HAS_UI OFF)
if(TARGET dogear_ui)
    set(DOGEAR_APP_HAS_UI ON)
else()
    message(STATUS "app: 'ui' not configured; building the backend library and its C++ tests only")
endif()

qt_add_library(dogear_app STATIC)
qt_add_qml_module(dogear_app
    URI Dogear.Backend
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml-real/Dogear/Backend"
    SOURCES
        src/AppContext.h src/AppContext.cpp
        src/BookRows.h src/BookRows.cpp
        src/CatalogBooks.h src/CatalogBooks.cpp
        src/ConfigMapping.h src/ConfigMapping.cpp
        src/LibraryScanner.h
        src/Logging.h src/Logging.cpp
        src/SettingsStore.h src/SettingsStore.cpp
        src/ModuleLibraryScanner.h src/ModuleLibraryScanner.cpp
        src/RecommendationService.h src/RecommendationService.cpp
        backend/AppBackend.h backend/AppBackend.cpp
        backend/BookDetails.h backend/BookDetails.cpp
        backend/BookListModel.h backend/BookListModel.cpp
        backend/CatalogBackend.h backend/CatalogBackend.cpp
        backend/CatalogModels.h backend/CatalogModels.cpp
        backend/DownloadsBackend.h backend/DownloadsBackend.cpp
        backend/Enums.h
        backend/LibraryBackend.h backend/LibraryBackend.cpp
        backend/FacetModel.h backend/FacetModel.cpp
        backend/PersonDetails.h backend/PersonDetails.cpp
        backend/PlayerBackend.h backend/PlayerBackend.cpp
        backend/RecommendationModels.h backend/RecommendationModels.cpp
        backend/RoleListModel.h backend/RoleListModel.cpp
        backend/SettingBinding.h backend/SettingBinding.cpp
        backend/SettingsBackend.h backend/SettingsBackend.cpp)

qt_add_resources(dogear_app "dogear_settings_schema"
    PREFIX /dogear/app
    BASE settings
    FILES settings/settings-schema.json)

target_include_directories(dogear_app PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/backend")
target_link_libraries(dogear_app PUBLIC
    dogear::core dogear::containers dogear::storage dogear::playback dogear::library
    dogear::catalog dogear::recommend dogear::platform
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick)
target_compile_definitions(dogear_app PUBLIC
    DOGEAR_APP_NAME="${DOGEAR_APP_NAME}"
    DOGEAR_APP_ID="${DOGEAR_APP_ID}"
    DOGEAR_ORG_NAME="${DOGEAR_ORG_NAME}"
    DOGEAR_ORG_DOMAIN="${DOGEAR_ORG_DOMAIN}"
    DOGEAR_VERSION="${PROJECT_VERSION}")
if(TARGET Qt6::Widgets)
    target_link_libraries(dogear_app PUBLIC Qt6::Widgets)
    target_compile_definitions(dogear_app PUBLIC DOGEAR_HAS_WIDGETS=1)
else()
    target_compile_definitions(dogear_app PUBLIC DOGEAR_HAS_WIDGETS=0)
endif()
dogear_target_defaults(dogear_app)

if(DOGEAR_APP_HAS_UI)
qt_add_executable(dogear main.cpp)
target_link_libraries(dogear PRIVATE
    dogear_app dogear_appplugin
    dogear_ui dogear_uiplugin
    # Named here, not only inside the static modules, so that androiddeployqt
    # bundles their plugins (SQLite driver, FFmpeg media backend).
    Qt6::Quick Qt6::Sql Qt6::Multimedia)
set_target_properties(dogear PROPERTIES WIN32_EXECUTABLE ON MACOSX_BUNDLE ON)
dogear_target_defaults(dogear)
if(DOGEAR_TEST_HOOKS)
    # CI-only start-up hooks (--play); never in a build that is shipped.
    target_compile_definitions(dogear PRIVATE DOGEAR_TEST_HOOKS=1)
endif()
if(ANDROID)
    # APK packaging (docs/BUILDING.md). SDK levels: ADR-023. The QML root is
    # where androiddeployqt looks for the imports whose Qt plugins it bundles.
    set(DOGEAR_ANDROID_TARGET_SDK 37 CACHE STRING "Android targetSdkVersion (ADR-023)")
    math(EXPR dogear_version_code
        "${PROJECT_VERSION_MAJOR} * 10000 + ${PROJECT_VERSION_MINOR} * 100 + ${PROJECT_VERSION_PATCH}")
    set_target_properties(dogear PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${PROJECT_SOURCE_DIR}/android"
        QT_ANDROID_PACKAGE_NAME "${DOGEAR_APP_ID}"
        QT_ANDROID_APP_NAME "${DOGEAR_APP_NAME}"
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_TARGET_SDK_VERSION ${DOGEAR_ANDROID_TARGET_SDK}
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
        QT_ANDROID_VERSION_CODE ${dogear_version_code}
        QT_QML_ROOT_PATH "${PROJECT_SOURCE_DIR}/ui/Dogear")
endif()
endif()

if(DOGEAR_BUILD_TESTS)
    add_subdirectory(tests)
endif()
