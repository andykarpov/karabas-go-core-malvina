#!/bin/bash
# mv_snd: SND FIFO / volume / threshold IRQ / underruns vs src/emu/snd.c, MIDI out (Verilator, seconds)
set -e
cd "$(dirname "$0")"
mkdir -p build
E=$PWD/../../emu
verilator --cc --exe --build -j 3 -Wno-fatal -Wno-WIDTH -Wno-UNUSED --top-module mv_snd --Mdir build/snd \
	-CFLAGS "-O2 -I$E" $PWD/../../rtl/mv_snd.v $PWD/tb_snd.cpp $E/snd.c -o tb_snd >build/verilate_snd.log 2>&1 || { tail -30 build/verilate_snd.log; exit 1; }
build/snd/tb_snd "$@"
