# SPDX-License-Identifier: MIT
# Project-wide options and identity. Change the application identity here and
# nowhere else.

set(AKROA_APP_NAME "Akroa" CACHE STRING "Human readable application name")
set(AKROA_APP_ID "io.github.break_everything_dev.akroa" CACHE STRING
    "Reverse-DNS application id (Android package, desktop file id, D-Bus name)")
set(AKROA_ORG_NAME "Akroa" CACHE STRING "Organisation name used for settings paths")
set(AKROA_ORG_DOMAIN "akroa.invalid" CACHE STRING "Organisation domain used by QSettings")

option(AKROA_BUILD_TESTS "Build unit and integration tests" ON)
option(AKROA_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
set(AKROA_SANITIZE "" CACHE STRING
    "Sanitizers for test builds, e.g. 'address,undefined' (GCC/Clang only)")

# Lets one module be configured and built on its own:
#   cmake -S . -B build-storage -DAKROA_MODULES="storage"
# 'core' is always included. Dependencies must be listed explicitly.
set(AKROA_MODULES "all" CACHE STRING
    "Semicolon separated list of modules to configure, or 'all'")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "Build type" FORCE)
endif()

# Start-up options for development and device tests: open a page, load and
# play a book, save a picture and quit (app/main.cpp). On in the dev and asan
# presets and in CI's emulator test. Off, and not compiled in, everywhere
# else, so in every build that is shipped.
option(AKROA_TEST_HOOKS "Compile start-up options for development and device tests" OFF)
