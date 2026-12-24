#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Starts the AppImage the way someone without Qt would, and checks that it
# keeps running, writes only into the folder it is given and has no
# development options.
#
# Usage: tools/ci/check-appimage.sh <AppImage>

set -uo pipefail

app="$(realpath "${1:?AppImage}")"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/home"

run() { # run <seconds> <options...>
    env -i PATH=/usr/bin:/bin HOME="$work/home" APPIMAGE_EXTRACT_AND_RUN=1 \
        xvfb-run -a timeout "$1" "$app" "${@:2}" > "$work/log" 2>&1
}
fail() {
    echo "::error::$1"
    tail -n 40 "$work/log"
    exit 1
}

run 20 --data-dir "$work/data"
code=$?
[[ "$code" -eq 124 ]] || fail "the AppImage stopped by itself with code $code"
[[ -s "$work/data/akroa.sqlite" ]] || fail "no library database in the data folder"
stray="$(find "$work/home" -iname '*akroa*')"
[[ -z "$stray" ]] || fail "written outside the data folder: $stray"
run 20 --screenshot "$work/picture.png"
code=$?
[[ "$code" -ne 124 && "$code" -ne 0 && ! -e "$work/picture.png" ]] \
    || fail "a development option was accepted (code $code)"
echo "The AppImage starts, keeps its data in one folder and has no development options."
