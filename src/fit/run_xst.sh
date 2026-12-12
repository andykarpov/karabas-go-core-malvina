#!/bin/bash
# Ф0 / Ф1.5: XST of TG68K variants and GPU blocks alone on xc6slx25-2 (-iobuf NO). Usage: ./run_xst.sh [variant...]
# Results: build/<variant>/fit.syr; summary line printed per variant.
set -e
cd "$(dirname "$0")"
ARGS="$*"; set --  # settings64.sh takes the positional args as its own
. /opt/Xilinx/14.7/ISE_DS/settings64.sh >/dev/null
declare -A GEN=(
  [k68000]="{CPU_T=0 SR_R=0 VBR_S=0 EXT_A=0 MUL_M=0 DIV_M=0 BF=0 BARREL=0}"
  [k68020]="{CPU_T=3 SR_R=1 VBR_S=1 EXT_A=1 MUL_M=1 DIV_M=1 BF=1 BARREL=1}"
  [k68020nobf]="{CPU_T=3 SR_R=1 VBR_S=1 EXT_A=1 MUL_M=1 DIV_M=1 BF=0 BARREL=1}"
  [comp]=""
  [blit]=""
  [soc]=""
  [sdram]=""
  [snd]=""
  [bare68000]="{SR_Read=0 VBR_Stackframe=0 extAddr_Mode=0 MUL_Mode=0 DIV_Mode=0 BitField=0 BarrelShifter=0}"
)
# bare* = the kernel itself as top (no I/O registers): its offset in / out paths = can one SRAM access fit one clock

VARS="${ARGS:-k68000 k68020 k68020nobf}"
for v in $VARS; do
  d=build/$v; mkdir -p $d/xst/tmp
  top=tg68_fit; [[ $v == bare* ]] && top=TG68KdotC_Kernel
  case $v in comp) top=mv_comp ;; blit) top=mv_blit ;; soc) top=mv_soc ;; sdram) top=mv_sdram ;; snd) top=mv_snd ;; esac
  GLINE="-read_cores YES"; [[ -n ${GEN[$v]} ]] && GLINE="-generics ${GEN[$v]}"
  ( cd $d
    if [[ $top == mv_soc ]]; then
      { for f in TG68K_Pack TG68K_ALU TG68KdotC_Kernel; do echo "vhdl work ../../../rtl/tg68k/$f.vhd"; done
        echo "verilog work ../../../rtl/mv_soc.v"; echo "verilog work ../../../rtl/mv_snd.v"; echo "verilog work ../../../rtl/mv_net.v"; } > fit.prj
    elif [[ $top == mv_snd ]]; then
      echo "verilog work ../../../rtl/mv_snd.v" > fit.prj
    elif [[ $top == mv_* ]]; then
      echo "verilog work ../../../rtl/gpu/$top.v" > fit.prj
    else
      { for f in TG68K_Pack TG68K_ALU TG68KdotC_Kernel; do echo "vhdl work ../../../rtl/tg68k/$f.vhd"; done
        echo "vhdl work ../../tg68_fit.vhd"; } > fit.prj
    fi
    cat > fit.xst <<X
set -tmpdir xst/tmp
set -xsthdpdir xst
run
-ifn fit.prj
-ifmt mixed
-ofn fit
-ofmt NGC
-p xc6slx25-2-ftg256
-top $top
$GLINE
-opt_mode Speed
-opt_level 1
-iobuf NO
-keep_hierarchy No
X
    nice -n 19 xst -intstyle silent -ifn fit.xst -ofn fit.syr >/dev/null )
  lut=$(grep -m1 "Number of Slice LUTs:" $d/fit.syr | awk '{print $5}')
  ff=$(grep -m1 "Number of Slice Registers:" $d/fit.syr | awk '{print $5}')
  dsp=$(grep -m1 "DSP48A1" $d/fit.syr | awk '{print $NF}')
  bram=$(grep -m1 "Block RAM/FIFO:" $d/fit.syr | awk '{print $NF}')
  fmax=$(grep -m1 "Maximum Frequency:" $d/fit.syr | sed 's/.*Frequency: *//')
  echo "$v: LUT $lut FF $ff DSP ${dsp:-0} BRAM ${bram:-0} Fmax $fmax"
done
