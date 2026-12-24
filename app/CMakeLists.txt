# SPDX-License-Identifier: MIT
# The application: composition root, settings, interim scanner and the real
# Akroa.Backend QML module (docs/ui-backend-contract.md), plus the `akroa`
# executable that loads Akroa.Ui's Main.qml on it.
#
#   akroa_app        static library + QML module Akroa.Backend (C++ types)
#   akroa_appplugin  its static QML plugin (Q_IMPORT_QML_PLUGIN(Akroa_BackendPlugin))
#   akroa            the executable
#
# The mock module (ui/mock) has the same URI; an executable links one of them.

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick Multimedia Sql)
if(NOT ANDROID)
    find_package(Qt6 6.4 QUIET COMPONENTS Widgets)
endif()

foreach(module core containers storage metadata playback catalog recommend platform library)
    if(NOT TARGET akroa::${module})
        message(FATAL_ERROR "app needs the '${module}' module (add it to AKROA_MODULES)")
    endif()
endforeach()
set(AKROA_APP_HAS_UI OFF)
if(TARGET akroa_ui)
    set(AKROA_APP_HAS_UI ON)
else()
    message(STATUS "app: 'ui' not configured; building the backend library and its C++ tests only")
endif()

qt_add_library(akroa_app STATIC)
qt_add_qml_module(akroa_app
    URI Akroa.Backend
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml-real/Akroa/Backend"
    SOURCES
        src/AppContext.h src/AppContext.cpp
        src/BackupService.h src/BackupService.cpp
        src/BookRows.h src/BookRows.cpp
        src/CatalogBooks.h src/CatalogBooks.cpp
        src/ConfigMapping.h src/ConfigMapping.cpp
        src/ImageNetwork.h
        src/LibraryScanner.h
        src/Licences.h src/Licences.cpp
        src/Logging.h src/Logging.cpp
        src/SettingsStore.h src/SettingsStore.cpp
        src/ModuleLibraryScanner.h src/ModuleLibraryScanner.cpp
        src/RecommendationService.h src/RecommendationService.cpp
        src/StreamGate.h src/StreamGate.cpp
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

qt_add_resources(akroa_app "akroa_settings_schema"
    PREFIX /akroa/app
    BASE settings
    FILES settings/settings-schema.json)

# The licences of everything a build contains, for Settings > About.
set(licence_folder "${PROJECT_SOURCE_DIR}/packaging/licences")
set(font_folder "${PROJECT_SOURCE_DIR}/ui/Akroa/Ui/assets/fonts")
set(licence_files
    "${licence_folder}/components.json"
    "${PROJECT_SOURCE_DIR}/LICENSE"
    "${PROJECT_SOURCE_DIR}/NOTICE"
    "${font_folder}/LICENSE-AkroaIcons-MIT.txt"
    "${font_folder}/LICENSE-AkroaSans-OFL.txt"
    "${font_folder}/LICENSE-AkroaSerif-OFL.txt")
foreach(text Apache-2.0 GPL-3.0 LGPL-2.1 LGPL-3.0 MPL-1.1 MPL-2.0 appimage-runtime icu
             libarchive llvm-libcxx qt-third-party xz zlib)
    list(APPEND licence_files "${licence_folder}/${text}.txt")
endforeach()
foreach(file IN LISTS licence_files)
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
qt_add_resources(akroa_app "akroa_licences"
    PREFIX /akroa/licences
    FILES ${licence_files})

target_include_directories(akroa_app PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/backend")
target_link_libraries(akroa_app PUBLIC
    akroa::core akroa::containers akroa::storage akroa::playback akroa::library
    akroa::catalog akroa::recommend akroa::platform
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick)
target_compile_definitions(akroa_app PUBLIC
    AKROA_APP_NAME="${AKROA_APP_NAME}"
    AKROA_APP_ID="${AKROA_APP_ID}"
    AKROA_ORG_NAME="${AKROA_ORG_NAME}"
    AKROA_ORG_DOMAIN="${AKROA_ORG_DOMAIN}"
    AKROA_VERSION="${PROJECT_VERSION}")
if(TARGET Qt6::Widgets)
    target_link_libraries(akroa_app PUBLIC Qt6::Widgets)
    target_compile_definitions(akroa_app PUBLIC AKROA_HAS_WIDGETS=1)
else()
    target_compile_definitions(akroa_app PUBLIC AKROA_HAS_WIDGETS=0)
endif()
akroa_target_defaults(akroa_app)

if(AKROA_APP_HAS_UI)
qt_add_executable(akroa main.cpp)
target_link_libraries(akroa PRIVATE
    akroa_app akroa_appplugin
    akroa_ui akroa_uiplugin
    # Named here, not only inside the static modules, so that androiddeployqt
    # bundles their plugins (SQLite driver, FFmpeg media backend).
    Qt6::Quick Qt6::Sql Qt6::Multimedia)
set_target_properties(akroa PROPERTIES WIN32_EXECUTABLE ON MACOSX_BUNDLE ON)
akroa_target_defaults(akroa)
if(AKROA_TEST_HOOKS)
    # CI-only start-up hooks (--play); never in a build that is shipped.
    target_compile_definitions(akroa PRIVATE AKROA_TEST_HOOKS=1)
endif()
if(ANDROID)
    # APK packaging (docs/BUILDING.md). SDK levels: ADR-023. The QML root is
    # where androiddeployqt looks for the imports whose Qt plugins it bundles.
    set(AKROA_ANDROID_TARGET_SDK 37 CACHE STRING "Android targetSdkVersion (ADR-023)")
    math(EXPR akroa_version_code
        "${PROJECT_VERSION_MAJOR} * 10000 + ${PROJECT_VERSION_MINOR} * 100 + ${PROJECT_VERSION_PATCH}")
    set_target_properties(akroa PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${PROJECT_SOURCE_DIR}/android"
        QT_ANDROID_PACKAGE_NAME "${AKROA_APP_ID}"
        QT_ANDROID_APP_NAME "${AKROA_APP_NAME}"
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_TARGET_SDK_VERSION ${AKROA_ANDROID_TARGET_SDK}
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
        QT_ANDROID_VERSION_CODE ${akroa_version_code}
        QT_QML_ROOT_PATH "${PROJECT_SOURCE_DIR}/ui/Akroa")
endif()
endif()

if(AKROA_BUILD_TESTS)
    add_subdirectory(tests)
endif()
