#!/bin/bash
# Runs the real Bluetooth plugin against a fake iPhone. No argument: everything; "show N": tells the story of test N.
cd "$(dirname "$0")"
B=${TMPDIR:-/tmp}/vitaplay-bluetooth; mkdir -p "$B"
cp vitaplaybt-upstream.c.txt "$B/original.c"
O=(-O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-unused-variable -Wno-int-to-pointer-cast
   -Wno-pointer-to-int-cast -Wno-missing-field-initializers -Wno-unused-but-set-variable -Wno-misleading-indentation -Inoyau "-I$B")
clang "${O[@]}" -fsanitize=address,undefined -fno-sanitize=alignment -o "$B/new" essai_bt.c || exit 1
clang "${O[@]}" -DORIGINAL -o "$B/old" essai_bt.c || exit 1
one() { perl -e 'alarm 50; exec @ARGV' "$1" "$2" > "$3" 2>&1; c=$?; [ $c -gt 1 ] && echo "FAIL  test $2: crashed (code $c)" >> "$3"; }
if [ "$1" = show ]; then "$B/${3:-new}" "$2" x; exit; fi
echo "== this plugin"; for i in $(seq 1 24); do one "$B/new" $i "$B/n$i.txt" & done; wait
for i in $(seq 1 24); do cat "$B/n$i.txt"; done
echo "== at random (15 incidents per seed)"; for l in 0 1 2 3 4; do for i in $(seq $((100+l*8)) $((107+l*8))); do one "$B/new" $i "$B/h$i.txt" & done; wait; done
cat "$B"/h1*.txt | sort | awk '/^ok/{n++; split($0,a,"longest "); if(a[2]+0>p)p=a[2]+0} !/^ok/{print} END{print n " seeds out of 40 without a failure, longest reconnection: " p " s"}'
echo "== upstream plugin, same situations"; for i in $(seq 1 15); do one "$B/old" $i "$B/a$i.txt" & done; wait
for i in $(seq 1 15); do cat "$B/a$i.txt"; done
