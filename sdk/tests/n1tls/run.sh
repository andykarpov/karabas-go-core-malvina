#!/bin/bash
# Н1.0: BearSSL (build/third/bearssl, git clone https://www.bearssl.org/git/BearSSL) built for the 68000, its parts
# timed on the emulator at --mhz $MHZ (TG68K 25 MHz). Not in make check: a measurement.
#   run.sh [bearssl dir]
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
BS=${1:-$ROOT/build/third/bearssl}
MHZ=${N1_MHZ:-52}
# N1_MUL=16: MUL15 as one 16x16 mulu.w (no constant time: mulu takes 38+2n clocks, n = ones in the operand)
# instead of BearSSL's 32x32 with the top bits set (__mulsi3, 3 mulu.w)
MUL=${N1_MUL:-ct}
B=$ROOT/build/n1tls/$MUL
CROSS=m68k-linux-gnu-
CF="-m68000 -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -ffreestanding -fno-pic -fomit-frame-pointer -ffunction-sections -fdata-sections -I$BS/inc -I$BS/src"
mkdir -p "$B/o" "$B/inc"
if [ "$MUL" = 16 ]; then
	# gcc 13 does not use mulu.w for (uint16)*(uint16) on the 68000 (calls __mulsi3): inline asm
	sed 's/^#if BR_CT_MUL15$/#if 0/; s/^#define MUL15(x, y)   ((uint32_t)(x) \* (uint32_t)(y))$/static inline uint32_t br_mulu16(uint32_t a, uint32_t b) { __asm__("mulu.w %1,%0" : "+d"(a) : "d"(b)); return a; }\n#define MUL15(x, y)   br_mulu16((uint32_t)(x), (uint32_t)(y))/' "$BS/src/inner.h" > "$B/inc/inner.h"
	grep -q 'br_mulu16((uint32_t)(x)' "$B/inc/inner.h"
fi
CF="$CF -I$B/inc"
CF="${CF/-I$BS\/src -I$B\/inc/-I$B/inc -I$BS/src}"
ls "$BS"/src/*/*.c | grep -v '/x509/\|/ssl/\|/rand/sysrng' > "$B/srcs.txt"
xargs -a "$B/srcs.txt" -P 3 -I{} sh -c 'o='"$B"'/o/$(basename {} .c).o; [ "$o" -nt {} ] || nice -n 19 '"$CROSS"'gcc '"$CF"' -c -o "$o" {}'
nice -n 19 ${CROSS}gcc $CF -I"$HERE" -c -o "$B/tlsbench.o" "$HERE/tlsbench.c"
${CROSS}gcc -m68000 -nostdlib -static -T "$ROOT/sdk/ld/mvx.ld" -Wl,--gc-sections -o "$B/tlsbench.elf" "$B/tlsbench.o" "$B"/o/*.o -L"$ROOT/build/sdk/lib" -lgcc
${CROSS}size "$B/tlsbench.elf"
python3 "$ROOT/sdk/tools/mkmvx.py" "$B/tlsbench.elf" "$B/tlsbench.mvx" --cross $CROSS
timeout 600 "$ROOT/src/emu/build/malvina-emu" --load "$B/tlsbench.mvx" --mhz $MHZ --frames 100000 --quiet 2>&1 | grep -v '^EMU'
