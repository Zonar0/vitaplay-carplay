#!/bin/bash
# Makes ../vitaplay-tutorial.mp4 and .srt on a Mac. "frames <folder>" saves one picture per sentence instead.
# FONTS=<folder> with the Vita's ltn0.pvf and ltn4.pvf gives the exact look of the app (see run-screens.sh).
cd "$(dirname "$0")"
B=${TMPDIR:-/tmp}/vitaplay-video; mkdir -p "$B/voice"
export POLICES=${FONTS:-$PWD/fonts}
clang -DANGLAIS -O2 -std=gnu11 -Wall -Wno-unused-function -Wno-deprecated-declarations -fobjc-arc -o "$B/make_video" make_video.m \
  ../../vitaplay/src/diag.c ../../vitaplay/src/ecran.c -framework Foundation -framework CoreText -framework CoreGraphics \
  -framework ImageIO -framework AVFoundation -framework CoreMedia -framework CoreVideo || exit 1
if [ "$1" = frames ]; then mkdir -p "$2"; "$B/make_video" "$B/voice" frames "$2"; else "$B/make_video" "$B/voice" ../vitaplay-tutorial.mp4 ../vitaplay-tutorial.srt "$@"; fi
