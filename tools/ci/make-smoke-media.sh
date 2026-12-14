#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Writes the book the Android emulator smoke test plays: one folder, two
# four-minute MP3 chapters (synthetic tones, tagged, with an embedded cover)
# and a folder cover. Long enough for a minute of screen-off playback; too
# big to commit (tests/fixtures stays tiny). Needs ffmpeg.
#
# Usage: tools/ci/make-smoke-media.sh <output-dir>

set -euo pipefail

out="${1:?usage: make-smoke-media.sh <output-dir>}"
book="$out/Smoke Test Book"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$book"

ff() { ffmpeg -hide_banner -loglevel error -y -nostdin "$@"; }

ff -f lavfi -i "testsrc2=size=320x320:duration=1" -frames:v 1 "$work/cover.png"
ff -i "$work/cover.png" "$book/cover.jpg"

chapter() { # chapter <number> <frequency>
    ff -f lavfi -i "sine=frequency=$2:duration=240:sample_rate=22050" \
       -i "$work/cover.png" -map 0:a -map 1:v \
       -c:a libmp3lame -b:a 32k -ac 1 -c:v png -disposition:v attached_pic \
       -id3v2_version 3 \
       -metadata title="Chapter $1" -metadata track="$1/2" \
       -metadata album="Smoke Test Book" -metadata artist="Dogear CI" \
       -metadata:s:v title="Album cover" -metadata:s:v comment="Cover (front)" \
       "$book/0$1 Chapter $1.mp3"
}
chapter 1 330
chapter 2 440
ls -l "$book"
