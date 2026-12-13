#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Renders packaging/icons/dogear.svg into the Android launcher icons.
# Needs rsvg-convert (librsvg2-bin). The PNGs are committed.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
res="$here/../../android/res"
for density in mdpi:48 hdpi:72 xhdpi:96 xxhdpi:144 xxxhdpi:192; do
    name=${density%%:*}
    size=${density##*:}
    mkdir -p "$res/mipmap-$name"
    rsvg-convert -w "$size" -h "$size" "$here/dogear.svg" -o "$res/mipmap-$name/ic_launcher.png"
done
