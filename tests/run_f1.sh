#!/bin/bash
# Ф1 checks (about a second): builds the emulator and the 68000 software, then
#   divtest  - 68000 mul / div helpers against host-made cases
#   iotest   - timer, keyboard / mouse, disk, blitter ops vs the HW.md integer formulas, 640x480 frame
#   latency  - a mouse move in frame N is on screen in frame N+1
#   demo     - scripted drag; frames compared by pixel hash with tests/f1.sha256
#   tests/run_f1.sh            check
#   tests/run_f1.sh --update   accept the current frames (look at build/*.png first)
set -e
cd "$(dirname "$0")/.."
make -s -C src/emu >/dev/null
make -s -C src/sw >/dev/null
EMU=src/emu/build/malvina-emu
SW=src/sw/build
mkdir -p build
fail() { echo "FAIL: $*"; exit 1; }

out=$($EMU --rom $SW/divtest.rom --frames 50 --quiet)
echo "$out"; [[ $out == *"DIVTEST OK"* ]] || fail divtest

python3 -I -c "open('build/iotest.img','wb').write(bytes(((i*7 + j) & 255) for i in range(64) for j in range(512)))"
out=$($EMU --rom $SW/iotest.rom --disk build/iotest.img --script tests/iotest.script --frames 100 --final-shot build/iotest.png --quiet)
echo "$out"; [[ $out == *"IOTEST OK"* ]] || fail iotest

$EMU --rom $SW/demo.rom --frames 73 --script tests/latency.script --quiet >/dev/null
python3 -I -c '
from PIL import Image, ImageChops
a, b, c = (Image.open(f"build/lat{n}.png").convert("RGB") for n in (70, 71, 72))
ok = ImageChops.difference(a, b).getbbox() and not ImageChops.difference(b, c).getbbox()
print("latency: move shown in the next frame" if ok else "latency: WRONG"); raise SystemExit(0 if ok else 1)' || fail latency

$EMU --rom $SW/demo.rom --frames 91 --script tests/f1_demo.script --quiet >/dev/null
sums=$(python3 -I -c '
import hashlib, sys
from PIL import Image
for f in sys.argv[1:]:
    print(hashlib.sha256(Image.open(f).convert("RGB").tobytes()).hexdigest(), f)' \
	build/f1-start.png build/f1-drag.png build/f1-end.png build/iotest.png)
if [[ $1 == --update ]]; then
	echo "$sums" > tests/f1.sha256
	echo "updated tests/f1.sha256"
elif diff <(echo "$sums") tests/f1.sha256 >/dev/null; then
	echo "OK: frames match"
else
	diff <(echo "$sums") tests/f1.sha256; fail "frames differ (build/*.png)"
fi
