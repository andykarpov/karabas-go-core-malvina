#!/bin/bash
# Ф2.1: bench.S on the Verilog netlist of TG68K (Verilator) vs the Ф0 GHDL numbers. Usage: ./run_cpu_v.sh (seconds)
set -e
cd "$(dirname "$0")"
mkdir -p build
m68k-linux-gnu-as -m68000 -o build/bench.o bench.S
m68k-linux-gnu-ld -e 0 -Ttext 0 --oformat binary -o build/bench.bin build/bench.o
python3 -c "
d=open('build/bench.bin','rb').read(); d+=b'\0'*(len(d)%2)
open('build/bench.hex','w').write(''.join('%04x\n'%(d[i]<<8|d[i+1]) for i in range(0,len(d),2)))"
../../rtl/tg68k/gen_verilog.sh build/tg68k.v
verilator --cc --exe --build -j 3 -O2 -Wno-fatal -Wno-WIDTH -Wno-UNUSED -Wno-UNOPTFLAT --top-module TG68KdotC_Kernel \
	--Mdir build/vobj $PWD/build/tg68k.v $PWD/tb_cpu_v.cpp -o tb_cpu_v >build/verilate.log 2>&1 || { tail -20 build/verilate.log; exit 1; }
for w in 1 2 3; do
  echo "== WAIT=$w"
  build/vobj/tb_cpu_v build/bench.hex $w | grep MARK | awk 'BEGIN{p=0} {c=$NF; if (p) printf "t%d %.1f clk/iter\n", prev, (c-p)/200.0; prev=$3; p=c}'
done
