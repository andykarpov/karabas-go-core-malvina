#!/bin/bash
# Ф1 checks (a few seconds): builds the emulator and the 68000 software, runs the mul / div test ROM
# and the demo with a scripted mouse drag; frame pixels are compared with tests/f1_demo.sha256.
#   tests/run_f1.sh            check
#   tests/run_f1.sh --update   accept the current frames (look at build/f1-*.png first)
set -e
cd "$(dirname "$0")/.."
make -s -C src/emu >/dev/null
make -s -C src/sw >/dev/null
EMU=src/emu/build/malvina-emu
mkdir -p build
out=$($EMU --rom src/sw/build/divtest.rom --frames 50 --quiet)
echo "$out"
[[ $out == *"DIVTEST OK"* ]] || { echo "FAIL: divtest"; exit 1; }
$EMU --rom src/sw/build/demo.rom --frames 91 --script tests/f1_demo.script --quiet
sums=$(python3 -I -c '
import hashlib, sys
from PIL import Image
for f in sys.argv[1:]:
    print(hashlib.sha256(Image.open(f).convert("RGB").tobytes()).hexdigest(), f)' build/f1-start.png build/f1-drag.png build/f1-end.png)
if [[ $1 == --update ]]; then
	echo "$sums" > tests/f1_demo.sha256
	echo "updated tests/f1_demo.sha256"
elif diff <(echo "$sums") tests/f1_demo.sha256 >/dev/null; then
	echo "OK: demo frames match"
else
	echo "FAIL: demo frames differ (build/f1-*.png)"; diff <(echo "$sums") tests/f1_demo.sha256; exit 1
fi
