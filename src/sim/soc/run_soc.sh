#!/bin/bash
# Ф2.1: the SoC (Verilator, TG68K netlist) with the ROMs of src/sw; checks like tests/run_f1.sh.
#   run_soc.sh            divtest + iotest_soc (output, disk image and frame vs the emulator); ~150k clocks/s
set -e
cd "$(dirname "$0")"
R=$PWD/../..
B=$PWD/build
mkdir -p $B
make -s -C $R/emu >/dev/null
make -s -C $R/sw >/dev/null
$R/rtl/tg68k/gen_verilog.sh $B/tg68k.v
E=$R/emu/build
verilator --cc --exe --build -j 3 -O2 -Wno-fatal -Wno-WIDTH -Wno-UNUSED -Wno-UNOPTFLAT -O3 --x-assign fast --x-initial fast -DTG68_NETLIST --top-module mv_soc \
	--Mdir $B/obj -CFLAGS "-O3 -I$R/emu -I$R/emu/musashi -I$E" \
	-LDFLAGS "$E/machine.o $E/gpu.o $E/snd.o $E/m68kcpu.o $E/m68kops.o $E/m68kdasm.o $E/softfloat.o -lpng -lm" \
	$B/tg68k.v $R/rtl/mv_soc.v $R/rtl/mv_snd.v $PWD/tb_soc.cpp -o tb_soc >$B/verilate.log 2>&1 || { grep -m20 -i "error" $B/verilate.log; exit 1; }
SOC=$B/obj/tb_soc
EMU=$E/malvina-emu
SW=$R/sw/build
fail() { echo "FAIL: $*"; exit 1; }

out=$(nice -n 10 $SOC --rom $SW/divtest.rom --frames 50)
echo "$out"; [[ $out == *"DIVTEST OK"* ]] || fail divtest
[[ $out == "$($EMU --rom $SW/divtest.rom --frames 50 --quiet)" ]] && echo "divtest: output = emulator" || fail "divtest output differs from the emulator"

python3 -I -c "open('$B/iotest.img','wb').write(bytes(((i*7 + j) & 255) for i in range(64) for j in range(512)))"
cp $B/iotest.img $B/iotest_emu.img
out=$(nice -n 10 $SOC --rom $SW/iotest_soc.rom --disk $B/iotest.img --script $R/../tests/iotest.script --frames 100 --frame-div 8 --final-shot $B/iotest.png)
echo "$out"; [[ $out == *"IOTEST OK"* ]] || fail iotest
$EMU --rom $SW/iotest_soc.rom --disk $B/iotest_emu.img --script $R/../tests/iotest.script --frames 100 --final-shot $B/iotest_emu.png --quiet >/dev/null
cmp -s $B/iotest.img $B/iotest_emu.img && echo "iotest: disk image = emulator" || fail "iotest disk image differs"
python3 -I -c "
from PIL import Image, ImageChops
a, b = (Image.open(f).convert('RGB') for f in ('$B/iotest.png', '$B/iotest_emu.png'))
raise SystemExit(0 if not ImageChops.difference(a, b).getbbox() else 1)" && echo "iotest: frame = emulator" || fail "iotest frame differs"
