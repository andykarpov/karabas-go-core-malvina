#!/bin/bash
# Ф2.3: mv_gpu with its three clocks (bridges, line scheduler, 800 x 600 display) vs the emulator.
# Usage: run_disp.sh [scenes] [seed] [heavy]   (no arguments: 2 random scenes + the heavy scene)
set -e
cd "$(dirname "$0")"
E=$PWD/../../emu
G=$PWD/../../rtl/gpu
mkdir -p build
gcc -O2 -c -I$E -I$E/musashi $E/gpu.c -o build/gpu_c.o
verilator --cc --exe --build -j 3 -O3 -Wno-fatal -Wno-WIDTH -Wno-UNUSED -Wno-BLKSEQ --top-module mv_gpu --public-flat-rw --Mdir build/disp \
	-CFLAGS "-O2 -I$E -I$E/musashi" -LDFLAGS "$PWD/build/gpu_c.o -lpng" \
	$G/mv_gpu.v $G/mv_comp.v $G/mv_blit.v $G/mv_sdram.v $PWD/tb_disp.cpp -o tb_disp >build/verilate_disp.log 2>&1 || { tail -30 build/verilate_disp.log; exit 1; }
[ -n "$NORUN" ] && exit 0
if [ $# -gt 0 ]; then nice -n 10 build/disp/tb_disp "$@"; exit; fi
nice -n 10 build/disp/tb_disp 2 1
nice -n 10 build/disp/tb_disp 1 3 heavy
