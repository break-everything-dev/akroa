# SPDX-License-Identifier: MIT
# Starts the program and checks its options (README, "Your data").
#   cmake -DAKROA=<program> -DWORK=<folder> -P startup.cmake

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/home")
set(ENV{HOME} "${WORK}/home")
foreach(variable XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME XDG_STATE_HOME)
    unset(ENV{${variable}})
endforeach()

function(expect what)   # expect(<message> <condition...>)
    if(NOT (${ARGN}))
        message(FATAL_ERROR "${what}\n${output}")
    endif()
endfunction()

function(start picture)
    execute_process(
        COMMAND "${AKROA}" ${ARGN} --route settings --settle 200
                --screenshot "${WORK}/${picture}.png"
        RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE output)
    expect("${picture}: exit code ${code}" code EQUAL 0)
    file(SHA256 "${WORK}/${picture}.png" hash)
    set(${picture} "${hash}" PARENT_SCOPE)
endfunction()

# --data-dir keeps everything in one folder: nothing goes into the home
# folder, and the settings are read from there (a dark page looks different).
start(light --data-dir "${WORK}/portable")
expect("no database in the folder" EXISTS "${WORK}/portable/akroa.sqlite")
file(WRITE "${WORK}/portable/Akroa.conf" "[settings]\nappearance\\theme=dark\n")
start(dark --data-dir "${WORK}/portable")
expect("the settings in the folder were not used" NOT light STREQUAL dark)
file(GLOB_RECURSE stray RELATIVE "${WORK}/home" "${WORK}/home/*kroa*")
expect("written outside the folder: ${stray}" NOT stray)

# Without it, the places the README names are used.
file(WRITE "${WORK}/home/.config/Akroa/Akroa.conf" "[settings]\nappearance\\theme=dark\n")
start(standard)
expect("no database in the standard place"
    EXISTS "${WORK}/home/.local/share/Akroa/Akroa/akroa.sqlite")
expect("the settings in the standard place were not used" standard STREQUAL dark)

execute_process(COMMAND "${AKROA}" --no-such-option
    RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE output)
expect("an unknown option was accepted" NOT code EQUAL 0)
