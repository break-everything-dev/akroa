# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.24)

project(Akroa
    VERSION 0.1.0
    DESCRIPTION "A cross-platform audiobook reader that always keeps your place"
    HOMEPAGE_URL "https://github.com/break-everything-dev/akroa"
    LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(AkroaOptions)
include(AkroaCompiler)
include(AkroaModule)
include(AkroaDependencies)   # TagLib, libarchive, zlib (ADR-025)

# Qt 6.4 is the floor (what Ubuntu 24.04 LTS ships). Release builds use a
# newer Qt; see docs/DECISIONS.md (ADR-002).
# Qt's imported targets are directory scoped, so every Qt component any
# module uses is found here, once, where all subdirectories can see it.
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui)
find_package(Qt6 6.4 OPTIONAL_COMPONENTS
    Concurrent DBus Multimedia Network Qml Quick QuickControls2 QuickTest Sql Svg)
qt_standard_project_setup()

if(AKROA_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
endif()

# Dependency order matters: a module may only depend on modules listed above
# it. See docs/ARCHITECTURE.md for the allowed edges.
akroa_add_module_directory(core)
akroa_add_module_directory(containers)
akroa_add_module_directory(storage)
akroa_add_module_directory(metadata)
akroa_add_module_directory(playback)
akroa_add_module_directory(catalog)
akroa_add_module_directory(recommend)
akroa_add_module_directory(platform)
akroa_add_module_directory(library)

# The QML user interface and the application (composition root + view models).
akroa_add_optional_subdirectory(ui)
akroa_add_optional_subdirectory(app)

if(AKROA_BUILD_TESTS)
    akroa_add_optional_subdirectory(tests/integration)
endif()
