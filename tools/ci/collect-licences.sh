#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Copies Akroa's licence, NOTICE and every third-party licence text into the
# folder of a build (ADR-033). The same texts are compiled into the app.
#
# Usage: tools/ci/collect-licences.sh <folder>
#   <folder>/LICENSE.txt, NOTICE.txt, licences/*.txt

set -euo pipefail

target="${1:?folder}"
source="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

mkdir -p "$target/licences"
cp "$source/LICENSE" "$target/LICENSE.txt"
cp "$source/NOTICE" "$target/NOTICE.txt"
cp "$source"/packaging/licences/*.txt "$source"/ui/Akroa/Ui/assets/fonts/LICENSE-*.txt \
    "$target/licences/"
echo "Licence texts in $target:"
ls "$target/licences"
