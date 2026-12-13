# SPDX-License-Identifier: GPL-3.0-or-later
# Helpers that give every module the same shape:
#
#   modules/<name>/
#     CMakeLists.txt             calls dogear_add_module() and dogear_add_test()
#     include/dogear/<name>/     public headers  (#include <dogear/<name>/X.h>)
#     src/                       private sources and headers
#     tests/                     Qt Test sources
#
# Each module is a static library `dogear_<name>` with the alias
# `dogear::<name>`.

function(_dogear_module_enabled name out_var)
    if("all" IN_LIST DOGEAR_MODULES OR "${name}" IN_LIST DOGEAR_MODULES
       OR "${name}" STREQUAL "core")
        set(${out_var} TRUE PARENT_SCOPE)
    else()
        set(${out_var} FALSE PARENT_SCOPE)
    endif()
endfunction()

# Adds modules/<name> when it exists and is enabled through DOGEAR_MODULES.
function(dogear_add_module_directory name)
    _dogear_module_enabled(${name} enabled)
    if(enabled AND EXISTS "${PROJECT_SOURCE_DIR}/modules/${name}/CMakeLists.txt")
        add_subdirectory("${PROJECT_SOURCE_DIR}/modules/${name}")
    endif()
endfunction()

# Adds a top-level directory (ui, app, tests/integration ...) when it exists
# and either everything is being built or the directory was asked for by name
# (slashes become dashes: -DDOGEAR_MODULES="ui" or "tests-integration").
function(dogear_add_optional_subdirectory dir)
    string(REPLACE "/" "-" key "${dir}")
    if(("all" IN_LIST DOGEAR_MODULES OR "${key}" IN_LIST DOGEAR_MODULES)
       AND EXISTS "${PROJECT_SOURCE_DIR}/${dir}/CMakeLists.txt")
        add_subdirectory("${PROJECT_SOURCE_DIR}/${dir}")
    endif()
endfunction()

# dogear_add_module(<name>
#     SOURCES <files...>            sources and private headers
#     PUBLIC_HEADERS <files...>     headers under include/ (listed so AUTOMOC and IDEs see them)
#     PUBLIC_LIBRARIES <targets...> usage requirements of the public headers
#     PRIVATE_LIBRARIES <targets...>)
function(dogear_add_module name)
    cmake_parse_arguments(ARG "" ""
        "SOURCES;PUBLIC_HEADERS;PUBLIC_LIBRARIES;PRIVATE_LIBRARIES" ${ARGN})
    if(ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "dogear_add_module(${name}): unknown arguments: ${ARG_UNPARSED_ARGUMENTS}")
    endif()

    set(target dogear_${name})
    qt_add_library(${target} STATIC ${ARG_SOURCES} ${ARG_PUBLIC_HEADERS})
    add_library(dogear::${name} ALIAS ${target})

    target_include_directories(${target}
        PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(${target}
        PUBLIC ${ARG_PUBLIC_LIBRARIES}
        PRIVATE ${ARG_PRIVATE_LIBRARIES})
    dogear_target_defaults(${target})
endfunction()

# Sets <out_var> to the environment every Dogear test runs with: headless Qt
# and, in sanitizer builds, the shared suppression list. Use it for any test
# not created through dogear_add_test().
function(dogear_test_environment out_var)
    set(environment "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1")
    if(DOGEAR_SANITIZE)
        list(APPEND environment
            "LSAN_OPTIONS=suppressions=${PROJECT_SOURCE_DIR}/tests/lsan-suppressions.txt:print_suppressions=0"
            "UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1")
    endif()
    set(${out_var} "${environment}" PARENT_SCOPE)
endfunction()

# dogear_add_test(<name>
#     SOURCES <files...>
#     LIBRARIES <targets...>
#     [LABELS <labels...>])        e.g. LABELS network slow
#
# Creates a Qt Test executable registered with CTest. Tests run headless and
# may read fixtures through the DOGEAR_FIXTURES_DIR compile definition.
function(dogear_add_test name)
    if(NOT DOGEAR_BUILD_TESTS)
        return()
    endif()
    cmake_parse_arguments(ARG "" "" "SOURCES;LIBRARIES;LABELS" ${ARGN})
    if(ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "dogear_add_test(${name}): unknown arguments: ${ARG_UNPARSED_ARGUMENTS}")
    endif()

    qt_add_executable(${name} ${ARG_SOURCES})
    target_link_libraries(${name} PRIVATE Qt6::Test ${ARG_LIBRARIES})
    target_compile_definitions(${name} PRIVATE
        DOGEAR_FIXTURES_DIR="${PROJECT_SOURCE_DIR}/tests/fixtures")
    dogear_target_defaults(${name})

    add_test(NAME ${name} COMMAND ${name})
    dogear_test_environment(test_environment)
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "${test_environment}" TIMEOUT 120)
    if(ARG_LABELS)
        set_tests_properties(${name} PROPERTIES LABELS "${ARG_LABELS}")
    endif()
endfunction()
