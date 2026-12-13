# SPDX-License-Identifier: GPL-3.0-or-later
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

# Imported targets are directory scoped: make the ones `containers` links
# visible here too, so executables in this directory can be finalized.
if(NOT TARGET ZLIB::ZLIB)
    find_package(ZLIB QUIET)
endif()
if(NOT TARGET LibArchive::LibArchive)
    find_package(LibArchive 3.3 QUIET)
endif()

foreach(module core containers storage playback)
    if(NOT TARGET dogear::${module})
        message(FATAL_ERROR "app needs the '${module}' module (add it to DOGEAR_MODULES)")
    endif()
endforeach()
if(NOT TARGET dogear_ui)
    message(FATAL_ERROR "app needs the 'ui' directory (add it to DOGEAR_MODULES)")
endif()

# Dogear.Ui is compiled against the mock backend's types. qmlcachegen's
# ahead-of-time C++ then expects the mock's concrete types (e.g. a ListModel
# where the real backend has a QAbstractListModel) and throws "TypeError" on
# the real one. Byte code only keeps the UI backend-agnostic: same behaviour,
# interpreted/JIT bindings. Request to the UI lead in docs/handoff/app.md.
option(DOGEAR_UI_BYTECODE_ONLY "Compile Dogear.Ui to byte code only (backend-agnostic)" ON)
if(DOGEAR_UI_BYTECODE_ONLY)
    set_property(TARGET dogear_ui APPEND PROPERTY QT_QMLCACHEGEN_ARGUMENTS --only-bytecode)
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
        src/ConfigMapping.h src/ConfigMapping.cpp
        src/LibraryScanner.h
        src/Logging.h src/Logging.cpp
        src/SettingsStore.h src/SettingsStore.cpp
        src/SimpleLibraryScanner.h src/SimpleLibraryScanner.cpp
        backend/AppBackend.h backend/AppBackend.cpp
        backend/BookDetails.h backend/BookDetails.cpp
        backend/BookListModel.h backend/BookListModel.cpp
        backend/Enums.h
        backend/LibraryBackend.h backend/LibraryBackend.cpp
        backend/PlaceholderBackends.h backend/PlaceholderBackends.cpp
        backend/PlayerBackend.h backend/PlayerBackend.cpp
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
    dogear::core dogear::containers dogear::storage dogear::playback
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

qt_add_executable(dogear main.cpp)
target_link_libraries(dogear PRIVATE
    dogear_app dogear_appplugin
    dogear_ui dogear_uiplugin
    Qt6::Quick)
set_target_properties(dogear PROPERTIES WIN32_EXECUTABLE ON MACOSX_BUNDLE ON)
dogear_target_defaults(dogear)

if(DOGEAR_BUILD_TESTS)
    add_subdirectory(tests)
endif()
