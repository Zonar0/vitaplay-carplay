#!/bin/bash
# Draws every screen of the app on the Mac and checks the message shown in each situation.
#   ./run-screens.sh ecrans out          PNG pictures go to out/ (LANGUE=fr for the French screens)
# Widths are only exact with the Vita's own fonts. They belong to Sony: copy ltn0.pvf and ltn4.pvf from
# sa0:data/font/pvf/ on your console into a folder, and give it with FONTS=<folder>.
cd "$(dirname "$0")"
L=${LANGUE:-en}; B=${TMPDIR:-/tmp}/vitaplay-screens-$L; mkdir -p "$B"
O=(); [ "$L" = en ] && O=(-DANGLAIS)
export POLICES=${FONTS:-$PWD/fonts}
[ "$1" = ecrans ] && mkdir -p "$2"
clang "${O[@]}" -O1 -g -std=gnu11 -Wall -Wextra -fobjc-arc -fsanitize=address,undefined -o "$B/essai" essai.c toile_mac.m \
  ../../src/diag.c ../../src/ecran.c -framework Foundation -framework CoreText -framework CoreGraphics -framework ImageIO || exit 1
"$B/essai" "$@"
