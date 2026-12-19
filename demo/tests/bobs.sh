#!/bin/bash
# Part 4 at its full length in the emulator (looks, not clocks): build/bobs/<frame>.png
set -e
cd "$(dirname "$0")/.."; DEMO=$PWD; SDK=$(cd ../sdk && pwd); W=$DEMO/build/wb
mkdir -p "$W/build/art" build/bobs
for f in *.c *.h *.S Makefile art tests; do ln -sfn "$DEMO/$f" "$W/$f"; done
make -s -C "$W" SDK="$SDK" DEFS="-DTEST -DPART=6 -DFIG_T=480" 2>&1 | grep -E 'warning|error' || true
S=; for f in "$@"; do S="$S --shot $f:$DEMO/build/bobs/$f.png"; done
../src/emu/build/malvina-emu --load "$W/build/malvdemo.mvx" --frames 2300 --quiet $S
