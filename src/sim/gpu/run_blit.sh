#!/bin/bash
# mv_blit vs the emulator blitter (Verilator, seconds). Usage: run_blit.sh [ops] [seed] [gap%]
set -e
cd "$(dirname "$0")"
E=$PWD/../../emu
mkdir -p build
gcc -O2 -c -I$E -I$E/musashi $E/gpu.c -o build/gpu_c.o
verilator --cc --exe --build -j 3 -O2 -Wno-fatal -Wno-WIDTH -Wno-UNUSED --Mdir build/blit \
	-CFLAGS "-O2 -I$E -I$E/musashi" -LDFLAGS "$PWD/build/gpu_c.o -lpng" \
	$PWD/../../rtl/gpu/mv_blit.v $PWD/tb_blit.cpp -o tb_blit >build/verilate_blit.log 2>&1 || { tail -30 build/verilate_blit.log; exit 1; }
nice -n 10 build/blit/tb_blit "${@:-20}"
