# SPDX-License-Identifier: MIT
# Project-wide options and identity. Change the application identity here and
# nowhere else.

set(DOGEAR_APP_NAME "Dogear" CACHE STRING "Human readable application name")
set(DOGEAR_APP_ID "io.github.break_everything_dev.dogear" CACHE STRING
    "Reverse-DNS application id (Android package, desktop file id, D-Bus name)")
set(DOGEAR_ORG_NAME "Dogear" CACHE STRING "Organisation name used for settings paths")
set(DOGEAR_ORG_DOMAIN "dogear.invalid" CACHE STRING "Organisation domain used by QSettings")

option(DOGEAR_BUILD_TESTS "Build unit and integration tests" ON)
option(DOGEAR_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
set(DOGEAR_SANITIZE "" CACHE STRING
    "Sanitizers for test builds, e.g. 'address,undefined' (GCC/Clang only)")

# Lets one module be configured and built on its own:
#   cmake -S . -B build-storage -DDOGEAR_MODULES="storage"
# 'core' is always included. Dependencies must be listed explicitly.
set(DOGEAR_MODULES "all" CACHE STRING
    "Semicolon separated list of modules to configure, or 'all'")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "Build type" FORCE)
endif()

# Start-up hooks for automated device tests (the Android emulator smoke test
# in CI): e.g. --play starts playback without a tap. Off in every build that
# is shipped; the hooks are not compiled in then.
option(DOGEAR_TEST_HOOKS "Compile start-up hooks for automated device tests" OFF)
