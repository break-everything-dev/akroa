#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Downloads the tools that assemble the AppImage: linuxdeploy, its Qt plugin
# and the runtime that becomes the first part of the AppImage. Each is a fixed
# release and is used only if its SHA-256 is the one below; change address and
# hash together (and NOTICE for the runtime).
#
# Usage: tools/ci/fetch-appimage-tools.sh <folder>

set -euo pipefail

folder="${1:?folder}"
mkdir -p "$folder"
cd "$folder"

fetch() { # fetch <sha256> <file> <address>
    curl --fail --silent --show-error --location --retry 5 --retry-all-errors \
        --output "$2" "$3"
    echo "$1  $2" | sha256sum --check --strict
}

github=https://github.com
fetch c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d \
    linuxdeploy-x86_64.AppImage \
    "$github/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage"
fetch 15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724 \
    linuxdeploy-plugin-qt-x86_64.AppImage \
    "$github/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage"
fetch 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d \
    runtime-x86_64 \
    "$github/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64"
chmod +x ./*.AppImage
