#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Runs a command up to three times, for steps that download from servers that
# are now and then busy (Gradle and Maven).
#
# Usage: tools/ci/retry.sh <command> [arguments...]

set -uo pipefail

for wait in 20 60 0; do
    "$@" && exit 0
    code=$?
    [[ "$wait" -gt 0 ]] || exit "$code"
    echo "::warning::'$1' failed with code $code; trying again in $wait s"
    sleep "$wait"
done
