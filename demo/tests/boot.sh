#!/bin/bash
# The whole way in the emulator: the ROM's loader -> AUTORUN.MVX (the demo, full length) -> Esc in part 2 -> the ROM as
# after a reset -> AUTORUN.MVX again. (The emulator's clocks are not TG68K's: the picture is judged by shots.sh.)
set -e
cd "$(dirname "$0")/.."
make -s >/dev/null; make -s disk >/dev/null
make -s -C ../sdk ../build/sdk/loader.rom >/dev/null 2>&1 || make -s -C ../sdk "$(cd ..; pwd)/build/sdk/loader.rom" >/dev/null
printf '2400 key down 41\n2402 key up 41\n' > build/esc.script
out=$(../src/emu/build/malvina-emu --rom ../build/sdk/loader.rom --disk build/disk.img --no-eot --frames 2700 --script build/esc.script --shot 2390:build/boot-bars.png --shot 1200:build/boot-tape.png --shot 2690:build/boot-again.png --quiet)
echo "$out"
# the crash between parts 1 and 2 plays in the build without TEST: pieces of the screen move for ~75 frames
S=""; for f in $(seq 1100 5 1300); do S="$S --shot $f:build/crash/$f.png"; done; mkdir -p build/crash
../src/emu/build/malvina-emu --load build/malvdemo.mvx --frames 1301 --quiet $S >/dev/null
python3 - <<'P' || { echo "boot: the crash FAILED"; exit 1; }
from PIL import Image
# only the portrait's frames count: its cyan is there (part 2 moves as well, but has no such colour)
im = [Image.open('build/crash/%d.png' % f).convert('RGB').crop((160, 110, 640, 520)) for f in range(1100, 1301, 5)]
cy = [sum(1 for p in a.getdata() if p[0] < 40 and p[1] > 180 and abs(p[1] - p[2]) < 12) for a in im]
n = sum(a.tobytes() != b.tobytes() and c > 1000 and d > 1000 for a, b, c, d in zip(im, im[1:], cy, cy[1:]))
print('boot: the crash: pieces of the portrait move in %d steps of 5 frames' % n)
raise SystemExit(n < 8)
P
[ "$(echo "$out" | grep -c AUTORUN)" -ge 2 ] && grep -q 'demo: lines lost' <<<"$out" && echo "boot: Esc -> the ROM -> AUTORUN again: OK" || { echo "boot: FAILED"; exit 1; }
