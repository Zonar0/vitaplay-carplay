#!/bin/bash
# Makes ../vitaplay-tutorial.mp4 and .srt on a Mac. "frames <folder>" saves one picture per sentence instead.
# The narrator, one of:
#   GEMINI=<recording.wav>: a Gemini voice (see narrate_gemini.py). If the file does not exist, it is made with your GEMINI_API_KEY.
#   nothing: Kokoro, which runs on the computer (see narrate.py). VOICE and SPEED change it.
# Both need KOKORO=<folder> with kokoro-v1.0.onnx and voices-v1.0.bin, and PYTHON=<python with kokoro-onnx>.
# FONTS=<folder> with the Vita's ltn0.pvf and ltn4.pvf gives the exact look of the app (see run-screens.sh).
cd "$(dirname "$0")"
B=${TMPDIR:-/tmp}/vitaplay-video; mkdir -p "$B/voice"
export POLICES=${FONTS:-$PWD/fonts}
clang -DANGLAIS -O2 -std=gnu11 -Wall -Wno-unused-function -Wno-deprecated-declarations -fobjc-arc -o "$B/make_video" make_video.m \
  ../../vitaplay/src/diag.c ../../vitaplay/src/ecran.c -framework Foundation -framework CoreText -framework CoreGraphics \
  -framework ImageIO -framework AVFoundation -framework CoreMedia -framework CoreVideo || exit 1
P=${PYTHON:-python3}; V=${VOICE:-af_heart}; R=${SPEED:-1.0}
"$B/make_video" "$B/voice" lines > "$B/lines.txt"
if [ -n "$GEMINI" ] && [ ! -f "$GEMINI" ]; then "$P" narrate_gemini.py ask "$B/lines.txt" "$GEMINI" || exit 1; fi
N=$(cat "$B/lines.txt" narrate*.py ${GEMINI:+"$GEMINI"} <(echo "$V $R") | shasum) # read again only when something has changed
if [ "$N" != "$(cat "$B/voice/key" 2>/dev/null)" ]; then
  : "${KOKORO:?folder with the Kokoro model}"
  if [ -n "$GEMINI" ]; then "$P" narrate_gemini.py cut "$B/lines.txt" "$GEMINI" "$KOKORO" "$B/voice"
  else "$P" narrate.py "$KOKORO" "$B/voice" "$V" "$R" < "$B/lines.txt"; fi || exit 1
  echo "$N" > "$B/voice/key"
fi
if [ "$1" = frames ]; then mkdir -p "$2"; "$B/make_video" "$B/voice" frames "$2"; else "$B/make_video" "$B/voice" ../vitaplay-tutorial.mp4 ../vitaplay-tutorial.srt; fi
