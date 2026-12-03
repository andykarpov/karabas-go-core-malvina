#!/bin/bash
# Ф0: clocks per benchmark loop of TG68K (GHDL). Usage: ./run_cpu.sh  (a few seconds)
set -e
cd "$(dirname "$0")"
m68k-linux-gnu-as -m68000 -o build/bench.o bench.S
m68k-linux-gnu-ld -e 0 -Ttext 0 --oformat binary -o build/bench.bin build/bench.o
python3 -c "
d=open('build/bench.bin','rb').read(); d+=b'\0'*(len(d)%2)
open('build/bench.hex','w').write(''.join('%04x\n'%(d[i]<<8|d[i+1]) for i in range(0,len(d),2)))"
cd build
G="ghdl -a --std=08 -fsynopsys -frelaxed --workdir=."
for f in TG68K_Pack TG68K_ALU TG68KdotC_Kernel; do $G ../../../rtl/tg68k/$f.vhd 2>/dev/null; done
$G ../tb_cpu.vhd
ghdl -e --std=08 -fsynopsys -frelaxed --workdir=. tb_cpu
for cpu in 0 3; do for w in 1 2 3; do
  echo "== CPU_T=$cpu WAIT=$w"
  ghdl -r --std=08 -fsynopsys -frelaxed --workdir=. tb_cpu -gWAIT_CLK=$w -gCPU_T=$cpu -gHEXFILE=bench.hex --ieee-asserts=disable 2>&1 \
    | grep MARK | awk 'BEGIN{p=0} {c=$NF; if (p) printf "t%d %.1f clk/iter\n", prev, (c-p)/200.0; prev=$3; p=c}'
done; done
