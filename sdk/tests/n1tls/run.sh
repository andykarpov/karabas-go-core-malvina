#!/bin/bash
# Н1.0: BearSSL (build/third/bearssl, git clone https://www.bearssl.org/git/BearSSL) on the 68000: its parts timed
# on the emulator at --mhz 52 (TG68K 25 MHz; N1_MHZ another), and every result checked against the PC.
#   run.sh [bearssl dir]       three builds, their SUM lines compared:
#     ref   the PC, BearSSL as it is: the expected results
#     host  the PC, MUL15 with the mulu.w semantics of the 16 build (prints the sites given wider operands)
#     ct    68000, BearSSL as it is: MUL15 = 32x32 with the top bits set (__mulsi3, constant time)
#     16    68000, MUL15 = one mulu.w (inline asm: gcc 13 calls __mulsi3 for (uint16)*(uint16)), but by a constant
#           (x25519 reduction: (w >> 8) * 19, the first operand up to 24 bits) the plain C product (shifts and adds);
#           mulu takes 38+2n clocks on a 68000 (n = ones in the operand): no constant time
# Not in make check: a measurement. The emulator charges mulu.w 38 cycles (Musashi, 68000), much more than
# TG68K takes (docs/PLAN.md Ф0.2 t5): times of multiply-heavy parts are upper bounds; N1_ONLY=ct|16|host one build.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
BS=${1:-$ROOT/build/third/bearssl}
MHZ=${N1_MHZ:-52}
CROSS=m68k-linux-gnu-
OUT=$ROOT/build/n1tls
mkdir -p "$OUT"

build() {	# build <variant>
	local v=$1 B=$OUT/$1 cc cf
	mkdir -p "$B/o" "$B/inc"
	case $v in
	host)	cc=gcc; cf="-O2 -I$B/inc -I$BS/inc -I$BS/src -DHOST"
		# mulu.w semantics (the low 16 bits of each operand); a site that gives it a wider operand prints WIDE file:line once
		sed 's/^#if BR_CT_MUL15$/#if 0/; s/^#define MUL15(x, y)   ((uint32_t)(x) \* (uint32_t)(y))$/#include <stdio.h>\nstatic inline uint32_t br_mul15_chk(uint32_t a, uint32_t b, const char *f, int l, int *seen) { if ((a > 0xFFFF || b > 0xFFFF) \&\& !*seen) { *seen = 1; fprintf(stderr, "WIDE %s:%d %x %x\\n", f, l, a, b); } return (a \& 0xFFFF) * (b \& 0xFFFF); }\n#define MUL15(x, y)   (__builtin_constant_p(y) ? (uint32_t)(x) * (uint32_t)(y) : ({ static int seen_; br_mul15_chk((uint32_t)(x), (uint32_t)(y), __FILE__, __LINE__, \&seen_); }))/' "$BS/src/inner.h" > "$B/inc/inner.h"
		grep -q 'br_mul15_chk((uint32_t)(x)' "$B/inc/inner.h" ;;
	ref)	cc=gcc; cf="-O2 -I$B/inc -I$BS/inc -I$BS/src -DHOST"; cp "$BS/src/inner.h" "$B/inc/inner.h" ;;
	ct)	cc=${CROSS}gcc; cp "$BS/src/inner.h" "$B/inc/inner.h" ;;
	16)	cc=${CROSS}gcc
		sed 's/^#if BR_CT_MUL15$/#if 0/; s/^#define MUL15(x, y)   ((uint32_t)(x) \* (uint32_t)(y))$/static inline uint32_t br_mulu16(uint32_t a, uint32_t b) { __asm__("mulu.w %1,%0" : "+d"(a) : "d"(b)); return a; }\n#define MUL15(x, y)   (__builtin_constant_p(y) ? (uint32_t)(x) * (uint32_t)(y) : br_mulu16((uint32_t)(x), (uint32_t)(y)))/' "$BS/src/inner.h" > "$B/inc/inner.h"
		grep -q 'br_mulu16((uint32_t)(x)' "$B/inc/inner.h" ;;
	esac
	case $v in host|ref) ;; *) cf="-m68000 -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -ffreestanding -fno-pic -fomit-frame-pointer -ffunction-sections -fdata-sections -I$B/inc -I$BS/inc -I$BS/src" ;; esac
	ls "$BS"/src/*/*.c | grep -v '/x509/\|/ssl/\|/rand/sysrng' > "$B/srcs.txt"
	CC=$cc CF=$cf O=$B/o xargs -a "$B/srcs.txt" -P 3 -I{} sh -c 'o=$O/$(basename {} .c).o; [ "$o" -nt {} ] || nice -n 19 $CC $CF -c -o "$o" {}'
	nice -n 19 $cc $cf -I"$HERE" -c -o "$B/tlsbench.o" "$HERE/tlsbench.c" 2>&1 | grep -v Wattributes || true
	if [ "$v" = host ] || [ "$v" = ref ]; then
		$cc -o "$B/tlsbench" "$B/tlsbench.o" "$B"/o/*.o
		"$B/tlsbench" > "$B/out.txt" 2> "$B/wide.txt"
		[ -s "$B/wide.txt" ] && { echo "n1tls $v: mulu.w sites given a wider operand (each must use only the low 16 bits of the product):"; sed 's|^|  |' "$B/wide.txt"; }
	else
		${CROSS}gcc -m68000 -nostdlib -static -T "$ROOT/sdk/ld/mvx.ld" -Wl,--gc-sections -o "$B/tlsbench.elf" "$B/tlsbench.o" "$B"/o/*.o -L"$ROOT/build/sdk/lib" -lgcc 2>&1 | grep -v 'RWX\|build-id\|GNU-stack\|deprecated' || true
		python3 "$ROOT/sdk/tools/mkmvx.py" "$B/tlsbench.elf" "$B/tlsbench.mvx" --cross $CROSS >/dev/null
		timeout 600 "${N1_EMU:-$ROOT/src/emu/build/malvina-emu}" --load "$B/tlsbench.mvx" --mhz "$MHZ" --frames 100000 --quiet 2>&1 | grep -v '^EMU' > "$B/out.txt"
	fi
	grep -q 'TLSBENCH END' "$B/out.txt" || { echo "n1tls $v: no END"; cat "$B/out.txt"; exit 1; }
	! grep WRONG "$B/out.txt" || exit 1
}

VARS=${N1_ONLY:-ref host ct 16}
for v in $VARS; do build $v; done
rc=0
for v in $VARS; do
	[ "$v" = ref ] && continue
	if [ -f "$OUT/ref/out.txt" ] && ! diff <(grep ^SUM "$OUT/ref/out.txt") <(grep ^SUM "$OUT/$v/out.txt") > "$OUT/$v/sumdiff.txt"; then
		echo "n1tls $v: results differ from the PC:"; cat "$OUT/$v/sumdiff.txt"; rc=1
	fi
done
echo "n1tls: $(grep -c ^SUM "$OUT/ref/out.txt" 2>/dev/null || echo 0) results; time in us at --mhz $MHZ (${VARS// / | }):"
python3 - "$OUT" $VARS <<'EOF'
import sys, re
out, vs = sys.argv[1], [v for v in sys.argv[2:] if v not in ('host', 'ref')]
t = {}
for v in vs:
	for l in open(f'{out}/{v}/out.txt'):
		m = re.match(r'(TIME|RATE) (.*) (\d+) (us|KB/s)$', l.strip())
		if m: t.setdefault((m.group(1), m.group(2)), {})[v] = m.group(3) + ' ' + m.group(4)
for (k, n), d in t.items():
	print(f'  {n:34s} ' + '  '.join(f'{d.get(v, "-"):>14s}' for v in vs))
EOF
[ $rc = 0 ] && echo "n1tls: all results as BearSSL's on the PC"
exit $rc
