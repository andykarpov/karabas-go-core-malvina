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
[ "$(echo "$out" | grep -c AUTORUN)" -ge 2 ] && grep -q 'demo: lines lost' <<<"$out" && echo "boot: Esc -> the ROM -> AUTORUN again: OK" || { echo "boot: FAILED"; exit 1; }
