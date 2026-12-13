#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Renders the UI screenshot matrix with uishot (real Main.qml + mock backend)
# into build/ui-shots/. Fails if any shot logs a QML warning.
#
# Usage: tools/ui-screenshots.sh [--full] [output-dir]
#   default  phone 412x915 and laptop 1440x900, light and dark, the five main
#            screens and three sheets, plus the empty scenario
#   --full   adds phone landscape, tablets, Black/Sepia/High contrast, 200 %
#            text, RTL and the missing scenario
#
# Environment: DOGEAR_UI_BUILD (default build/agent-ui).
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
full=0
if [[ "${1:-}" == "--full" ]]; then full=1; shift; fi
out="${1:-$root/build/ui-shots}"
build="${DOGEAR_UI_BUILD:-$root/build/agent-ui}"
uishot="$build/ui/tools/uishot"

if [[ ! -x "$uishot" ]]; then
    echo "uishot not found at $uishot; build the UI first" >&2
    exit 2
fi
# Headless: re-run under one Xvfb server (llvmpipe renders everything).
if [[ -z "${DISPLAY:-}" ]]; then
    exec xvfb-run -a -s "-screen 0 1920x1200x24" "$0" "$@"
fi

mkdir -p "$out"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-$(mktemp -d)}"
chmod 700 "$XDG_RUNTIME_DIR"
failures=0
count=0

shot() { # name, then uishot arguments
    local name="$1"; shift
    count=$((count + 1))
    if ! "$uishot" "$@" --out "$out/$name.png" >"$out/$name.log" 2>&1; then
        echo "FAIL $name (see $out/$name.log)" >&2
        failures=$((failures + 1))
    else
        rm -f "$out/$name.log"
    fi
}

routes=(home library book:7 player settings sheet:speed sheet:sleep sheet:chapters
        discover catalog:treasure-island downloads person series folders filters sheet:shortcuts)
name_of() { echo "${1//:/-}"; }

declare -A sizes=([phone]=412x915 [laptop]=1440x900)
if (( full )); then
    sizes+=([phone-landscape]=915x412 [tablet]=800x1280 [tablet-landscape]=1280x800)
fi

for size in "${!sizes[@]}"; do
    input=pointer
    [[ "$size" == phone* || "$size" == tablet* ]] && input=touch
    for theme in light dark; do
        for route in "${routes[@]}"; do
            shot "$size-$theme-$(name_of "$route")" --size "${sizes[$size]}" --theme "$theme" --input "$input" --route "$route"
        done
    done
    shot "$size-light-empty-home" --size "${sizes[$size]}" --theme light --input "$input" --scenario empty --route home
done

shot "phone-light-problems-library" --size 412x915 --theme light --input touch --scenario problems --route library
shot "phone-light-problems-player" --size 412x915 --theme light --input touch --scenario problems --route player
shot "laptop-dark-problems-home" --size 1440x900 --theme dark --scenario problems --route home
shot "small-light-200pct-player" --size 360x640 --theme light --input touch --text-scale 2 --route player
shot "phone-light-metered-download" --size 412x915 --theme light --input touch --metered --route catalog:jane-eyre:download
shot "phone-dark-offline-discover" --size 412x915 --theme dark --input touch --offline --route discover

if (( full )); then
    for theme in black sepia highContrast; do
        for route in home player; do
            shot "phone-$theme-$(name_of "$route")" --size 412x915 --theme "$theme" --input touch --route "$route"
            shot "laptop-$theme-$(name_of "$route")" --size 1440x900 --theme "$theme" --route "$route"
        done
    done
    for route in home player settings; do
        shot "phone-light-200pct-$(name_of "$route")" --size 412x915 --theme light --input touch --text-scale 2 --route "$route"
    done
    shot "phone-light-rtl-library" --size 412x915 --theme light --input touch --rtl --route library
    shot "laptop-light-rtl-library" --size 1440x900 --theme light --rtl --route library
    shot "phone-light-missing-home" --size 412x915 --theme light --input touch --scenario missing --route home
fi

echo "$((count - failures)) of $count screenshots written to $out"
exit $(( failures > 0 ))
