#!/bin/bash
# TG68K (VHDL) -> Verilog netlist for Verilator: the 68000 configuration of Malvina (all generics 0,
# hardware multiplier as in Ф0). Usage: gen_verilog.sh <out.v>   (about a second; the output is not in git)
set -e
R=$(dirname "$(realpath "$0")")
out=$(realpath -m "$1")
d=$(dirname "$out")/tg68k_ghdl
mkdir -p "$d"
cd "$d"
ghdl -a --std=08 -fsynopsys --workdir=. $R/TG68K_Pack.vhd $R/TG68K_ALU.vhd $R/TG68KdotC_Kernel.vhd
ghdl --synth --std=08 -fsynopsys --workdir=. --out=verilog \
	-gSR_Read=0 -gVBR_Stackframe=0 -gextAddr_Mode=0 -gMUL_Mode=0 -gDIV_Mode=0 -gBitField=0 -gBarrelShifter=0 -gMUL_Hardware=1 \
	TG68KdotC_Kernel > "$out" 2> synth.log
