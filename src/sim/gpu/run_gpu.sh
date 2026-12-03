#!/bin/bash
# Ф2.2: mv_comp + mv_blit + CPU window on mv_sdram, SDRAM model with timing checks (Verilator, seconds).
# Usage: run_gpu.sh [scenes] [seed] [heavy]   (no arguments: 4 random scenes + the heavy scene)
set -e
cd "$(dirname "$0")"
E=$PWD/../../emu
G=$PWD/../../rtl/gpu
mkdir -p build
gcc -O2 -c -I$E -I$E/musashi $E/gpu.c -o build/gpu_c.o
verilator --cc --exe --build -j 3 -O3 -Wno-fatal -Wno-WIDTH -Wno-UNUSED -Wno-BLKSEQ --top-module mv_gpu_tb --public-flat-rw --Mdir build/gpu \
	-CFLAGS "-O2 -I$E -I$E/musashi" -LDFLAGS "$PWD/build/gpu_c.o -lpng" \
	$PWD/mv_gpu_tb.v $G/mv_comp.v $G/mv_blit.v $G/mv_sdram.v $PWD/tb_gpu.cpp -o tb_gpu >build/verilate_gpu.log 2>&1 || { tail -30 build/verilate_gpu.log; exit 1; }
[ -n "$NORUN" ] && exit 0
if [ $# -gt 0 ]; then nice -n 10 build/gpu/tb_gpu "$@"; exit; fi
nice -n 10 build/gpu/tb_gpu 4 1
nice -n 10 build/gpu/tb_gpu 1 3 heavy
