#!/bin/bash
# Н1.0: a copy of the emulator in build/n1tls/emu that charges mulu.w / muls.w 6 cycles of the 68000 (TG68K: 3-4
# of its clocks, docs/PLAN.md Ф0.2 t5) instead of 38+2n; and tg68k_mvx (the TG68K netlist, Verilator) to check it.
#   mkemu.sh; then N1_EMU=build/n1tls/emu/build/malvina-emu run.sh
#   build/n1tls/vobj/tg68k_mvx prog.mvx 2 25   (~170 times slower than the board: short programs only)
set -e
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
E=$ROOT/build/n1tls/emu
mkdir -p "$E"
cp -r "$ROOT"/src/emu/*.c "$ROOT"/src/emu/*.h "$ROOT"/src/emu/Makefile "$ROOT"/src/emu/musashi "$E"/
sed -i -E 's/^(mul[us] +16 .* U U U U U  )38/\1 6/' "$E/musashi/m68k_in.c"
python3 - "$E/musashi/m68k_in.c" <<'PY'
import re, sys
p = sys.argv[1]; s = open(p).read()
s = re.sub(r'M68KMAKE_OP\(mul[us], 16,.*?\n}\n', lambda m: m.group(0).replace('if(CPU_TYPE_IS_010_LESS(CPU_TYPE))', 'if(0)'), s, flags=re.S)
open(p, 'w').write(s)
PY
sed -i 's|\.\./\.\./sdk/os/include/os/kabi.h|../../../sdk/os/include/os/kabi.h|' "$E/Makefile" "$E"/*.c
(cd "$E" && rm -rf build && nice -n 19 make -j3 >/dev/null)
"$ROOT/src/rtl/tg68k/gen_verilog.sh" "$ROOT/build/n1tls/tg68k.v"
nice -n 19 verilator --cc --exe --build -j 3 -O2 -Wno-fatal -Wno-WIDTH -Wno-UNUSED -Wno-UNOPTFLAT --top-module TG68KdotC_Kernel \
	--Mdir "$ROOT/build/n1tls/vobj" "$ROOT/build/n1tls/tg68k.v" "$ROOT/sdk/tests/n1tls/tg68k_mvx.cpp" -o tg68k_mvx >"$ROOT/build/n1tls/verilate.log" 2>&1
echo "n1tls: $E/build/malvina-emu, build/n1tls/vobj/tg68k_mvx"
