#!/bin/bash
# mv_comp vs the emulator compositor (Verilator, seconds). Usage: run_comp.sh [scenes] [seed] [gap%]
set -e
cd "$(dirname "$0")"
E=$PWD/../../emu
mkdir -p build
gcc -O2 -c -I$E -I$E/musashi $E/gpu.c -o build/gpu_c.o
verilator --cc --exe --build -j 3 -O2 -Wno-fatal -Wno-WIDTH -Wno-UNUSED --Mdir build/obj \
	-CFLAGS "-O2 -I$E -I$E/musashi" -LDFLAGS "$PWD/build/gpu_c.o -lpng" \
	$PWD/../../rtl/gpu/mv_comp.v $PWD/tb_comp.cpp -o tb_comp >build/verilate.log 2>&1 || { tail -30 build/verilate.log; exit 1; }
nice -n 10 build/obj/tb_comp "${@:-20}"
