#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Says in the summary of a CI run which files it made, from which commit and
# with which SHA-256 (docs/BUILDING.md, "Where a build came from").
#
# Usage: tools/ci/build-info.sh <file or folder>...

set -euo pipefail

{
    echo "| File | SHA-256 |"
    echo "|---|---|"
    for item in "$@"; do
        find "$item" -maxdepth 1 -type f \( -name '*.AppImage' -o -name '*.apk' -o -name '*.exe' \) |
            sort | while read -r file; do
                echo "| $(basename "$file") | \`$(sha256sum "$file" | cut -d ' ' -f 1)\` |"
            done
    done
    echo
    echo "Built from commit \`${GITHUB_SHA:-unknown}\`."
} | tee -a "${GITHUB_STEP_SUMMARY:-/dev/null}"
