#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Regenerates the tiny audio fixtures under tests/fixtures/media.
#
# The outputs are committed so that tests need neither ffmpeg nor network.
# Everything is synthetic (sine tones) and tagged with public-domain titles.
# Requires: ffmpeg (libmp3lame, aac, libvorbis, libopus, flac), ImageMagick,
# zip, 7z, tar.
#
# Usage: tools/make-test-media.sh [output-dir]

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
out="${1:-$root/tests/fixtures/media}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

ff() { ffmpeg -hide_banner -loglevel error -y -nostdin "$@"; }
tone() { # tone <frequency> <seconds>
    printf 'sine=frequency=%s:duration=%s:sample_rate=22050' "$1" "$2"
}
bitexact=(-fflags +bitexact -flags:a +bitexact -map_metadata -1)

rm -rf "$out"
mkdir -p "$out"/{folder-book,single,formats,archives,librivox}

# --- cover art -------------------------------------------------------------
convert -size 240x240 gradient:'#2b3a67'-'#e0a458' -gravity center \
    -fill white -pointsize 28 -annotate 0 'P & P' -strip -quality 70 "$work/cover.jpg"
convert -size 240x240 gradient:'#14342b'-'#8fc0a9' -strip -quality 70 "$work/time.jpg"

# --- a folder of MP3s that is one book (OB-1) --------------------------------
book="$out/folder-book/Jane Austen - Pride and Prejudice"
mkdir -p "$book"
durations=(2 3 4)
for i in 1 2 3; do
    ff -f lavfi -i "$(tone $((330 + i * 110)) "${durations[$((i - 1))]}")" -ac 1 \
        -c:a libmp3lame -b:a 16k "${bitexact[@]}" \
        -id3v2_version 3 -write_id3v1 1 \
        -metadata title="Chapter $i" \
        -metadata album="Pride and Prejudice" \
        -metadata artist="Jane Austen" \
        -metadata album_artist="Jane Austen" \
        -metadata composer="Karen Savage" \
        -metadata genre="Audiobook" \
        -metadata date="1813" \
        -metadata track="$i/3" \
        "$book/0$i - Chapter $i.mp3"
done
cp "$work/cover.jpg" "$book/cover.jpg"
printf 'Pride and Prejudice by Jane Austen.\nA synthetic test fixture: the audio is sine tones.\n' > "$book/desc.txt"

# --- a single-file M4B with chapters and an embedded cover -------------------
cat > "$work/chapters.ffmeta" <<'META'
;FFMETADATA1
title=The Time Machine
artist=H. G. Wells
album=The Time Machine
album_artist=H. G. Wells
composer=Mark Nelson
genre=Science Fiction
date=1895
comment=Synthetic test fixture
[CHAPTER]
TIMEBASE=1/1000
START=0
END=2000
title=Introduction
[CHAPTER]
TIMEBASE=1/1000
START=2000
END=4500
title=The Machine
[CHAPTER]
TIMEBASE=1/1000
START=4500
END=6000
title=The Time Traveller Returns
META
ff -f lavfi -i "$(tone 440 6)" -i "$work/chapters.ffmeta" -i "$work/time.jpg" \
    -map 0:a -map 2:v -map_metadata 1 -map_chapters 1 \
    -ac 1 -c:a aac -b:a 24k -c:v mjpeg -disposition:v attached_pic \
    -fflags +bitexact -flags:a +bitexact -f ipod "$out/single/The Time Machine.m4b"

# MP3 with ID3v2 CHAP frames and an embedded cover.
ff -f lavfi -i "$(tone 523 6)" -i "$work/chapters.ffmeta" -i "$work/time.jpg" \
    -map 0:a -map 2:v -map_metadata 1 -map_chapters 1 \
    -ac 1 -c:a libmp3lame -b:a 16k -c:v copy -id3v2_version 3 \
    -metadata:s:v title="Album cover" -metadata:s:v comment="Cover (front)" \
    -fflags +bitexact -flags:a +bitexact "$out/single/The Time Machine (chapters).mp3"

# --- one short file per container format (OB-2) ------------------------------
# The artist predates the rename to Akroa (ADR-030); kept so the samples stay byte-identical.
common=(-metadata title="Format sample" -metadata album="Format Samples" -metadata artist="Dogear Tests")
ff -f lavfi -i "$(tone 440 1)" -ac 1 -c:a libmp3lame -b:a 16k "${bitexact[@]}" "${common[@]}" "$out/formats/sample.mp3"
ff -f lavfi -i "$(tone 440 1)" -ac 1 -c:a aac -b:a 24k "${bitexact[@]}" "${common[@]}" "$out/formats/sample.m4a"
ff -f lavfi -i "$(tone 440 1)" -ac 1 -c:a libvorbis -q:a 0 "${bitexact[@]}" "${common[@]}" "$out/formats/sample.ogg"
ff -f lavfi -i "$(tone 440 1)" -ac 1 -ar 16000 -c:a libopus -b:a 12k "${bitexact[@]}" "${common[@]}" "$out/formats/sample.opus"
ff -f lavfi -i "$(tone 440 1)" -ac 1 -ar 8000 -c:a flac "${bitexact[@]}" "${common[@]}" "$out/formats/sample.flac"
ff -f lavfi -i "$(tone 440 1)" -ac 1 -ar 8000 -c:a pcm_s16le "${bitexact[@]}" "${common[@]}" "$out/formats/sample.wav"
ff -f lavfi -i "$(tone 440 1)" -ac 1 -c:a wmav2 -b:a 24k "${bitexact[@]}" "${common[@]}" "$out/formats/sample.wma"
ff -f lavfi -i "$(tone 440 1)" -ac 1 -c:a libopus -b:a 12k -ar 16000 "${bitexact[@]}" "${common[@]}" "$out/formats/sample.mka"

# --- the same book inside archives (OB-13) -----------------------------------
# Fixed timestamps keep the archives reproducible.
stage="$work/stage"
mkdir -p "$stage"
cp -r "$book" "$stage/"
find "$stage" -exec touch -d '2020-01-01T00:00:00Z' {} +
name="$(basename "$book")"
(cd "$stage" && zip -q -0 -X -r "$out/archives/pride-stored.zip" "$name")
(cd "$stage" && zip -q -9 -X -r "$out/archives/pride-deflated.zip" "$name")
(cd "$stage" && 7z a -bso0 -bsp0 -mx=5 "$out/archives/pride.7z" "$name")
(cd "$stage" && tar --sort=name --owner=0 --group=0 --numeric-owner -cf "$out/archives/pride.tar" "$name")
(cd "$stage" && tar --sort=name --owner=0 --group=0 --numeric-owner -czf "$out/archives/pride.tar.gz" "$name")

# An archive holding two books in two folders.
mkdir -p "$stage/two/H. G. Wells - The Time Machine"
cp -r "$stage/$name" "$stage/two/"
cp "$out/single/The Time Machine.m4b" "$stage/two/H. G. Wells - The Time Machine/"
find "$stage/two" -exec touch -d '2020-01-01T00:00:00Z' {} +
(cd "$stage/two" && zip -q -0 -X -r "$out/archives/two-books.zip" .)

# Audio at the archive root, no wrapping folder (how LibriVox zips look).
mkdir -p "$stage/flat"
cp "$book"/*.mp3 "$stage/flat/"
find "$stage/flat" -exec touch -d '2020-01-01T00:00:00Z' {} +
(cd "$stage/flat" && zip -q -0 -X "$out/archives/flat-stored.zip" ./*.mp3)

# Not an archive at all, despite the name.
printf 'this is not a zip file' > "$out/archives/corrupt.zip"

# --- LibriVox-style naming and tagging ---------------------------------------
lv="$work/lv"
mkdir -p "$lv"
for i in 1 2; do
    ff -f lavfi -i "$(tone $((600 + i * 50)) 2)" -ac 1 -c:a libmp3lame -b:a 16k "${bitexact[@]}" \
        -id3v2_version 3 \
        -metadata title="0$i - Chapter 0$i" \
        -metadata album="Pride and Prejudice (version 3)" \
        -metadata artist="Jane Austen" \
        -metadata genre="Speech" \
        -metadata track="$i" \
        -metadata comment="Recorded for LibriVox.org by volunteers; this fixture is synthetic." \
        "$lv/prideandprejudice_0${i}_austen_64kb.mp3"
done
find "$lv" -exec touch -d '2020-01-01T00:00:00Z' {} +
(cd "$lv" && zip -q -0 -X "$out/librivox/prideandprejudice_1005_librivox_64kb_mp3.zip" ./*.mp3)

echo "Fixtures written to $out"
du -sh "$out"
