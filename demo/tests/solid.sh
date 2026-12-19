#!/bin/bash
# Part 5 at its full length in the emulator (looks, not clocks): build/solid/<frame>.png
set -e
cd "$(dirname "$0")/.."; DEMO=$PWD; SDK=$(cd ../sdk && pwd); W=$DEMO/build/wv
mkdir -p "$W/build/art" build/solid
for f in *.c *.h *.S Makefile art tests; do ln -sfn "$DEMO/$f" "$W/$f"; done
make -s -C "$W" SDK="$SDK" DEFS="-DTEST -DPART=${PART:-7} -DTOR_T=720 -DLOGO_T=900 -DLN=40" 2>&1 | grep -E 'warning|error' || true
S=; for f in "$@"; do S="$S --shot $f:$DEMO/build/solid/$f.png"; done
../src/emu/build/malvina-emu --load "$W/build/malvdemo.mvx" --frames 2300 --quiet $S
