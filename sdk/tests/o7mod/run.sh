#!/bin/bash
# О7.4 o7mod: micromod (third_party/micromod-20260303, its karabas: mix loop) on the 68000 against upstream micromod
# on the PC (modref.c, the same file: its #else), modules of mkmod.py (4, 6, 8 channels, the effects); every sample
# summed, the sums equal. The CPU time of the mixing (cost:). Then broken karabas: lines (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>" <micromod.c>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7; MM=$8
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
mkdir -p "$T/d"
python3 "$HERE/mkmod.py" "$T/d/t4.mod" 4 1
python3 "$HERE/mkmod.py" "$T/d/t6.mod" 6 3 3
python3 "$HERE/mkmod.py" "$T/d/t8.mod" 8 2
cat > "$T/d/cases.txt" <<'C'
t4.mod 24000 24
t4.mod 16000 4
t4.mod 8000 24
t6.mod 22050 6
t8.mod 16000 25
t8.mod 24000 4
C
gcc -O2 -w -I"$(dirname "$MM")" -o "$T/modref" "$HERE/modref.c" "$MM"
"$T/modref" "$T/d" "$T/d/cases.txt" > "$T/ref.txt"
truncate -s 8M "$T/base.img"
mkfs.fat -F 16 "$T/base.img" > /dev/null 2>&1 || mkfs.fat "$T/base.img" > /dev/null
mcopy -i "$T/base.img" "$T/d"/* ::/

passes() {   # $1 = .mvx: "O7MOD END 0 WRONG", the kernel halts, the sums the PC's
	cp "$T/base.img" "$T/disk.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 120000 --quiet > "$O4/o7mod_out.txt" 2>&1) || true
	local o=$O4/o7mod_out.txt
	! grep -q 'PANIC\|  WRONG$' "$o" && grep -qx 'O7MOD END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& diff -q "$T/ref.txt" <(grep '^MOD ' "$o" | cut -d' ' -f1-5) > /dev/null
}

passes "$O4/o7mod.mvx" || { grep -v ' ok$' "$O4/o7mod_out.txt" | grep -v '^EMU '; diff "$T/ref.txt" <(grep '^MOD ' "$O4/o7mod_out.txt" | cut -d' ' -f1-5); echo "o7mod: FAILED"; exit 1; }
echo "o7mod: $(wc -l < "$T/ref.txt") cases (4, 6, 8 channels; 8 .. 24 kHz; a whole song and its loop) sample by sample as upstream on the PC"
grep '^cost:' "$O4/o7mod_out.txt" | sed 's/^/o7mod: /'
if [ -f "$O4/o7mmod.mvx" ]; then   # О11.2: micromod with its state in struct mm (os/script/mmod.c)
	passes "$O4/o7mmod.mvx" || { diff "$T/ref.txt" <(grep '^MOD ' "$O4/o7mod_out.txt" | cut -d' ' -f1-5); echo "o7mod: mmod.c FAILED"; exit 1; }
	echo "o7mod: mmod.c (О11.2, the state in struct mm): the same $(wc -l < "$T/ref.txt") cases as upstream"
	grep '^cost:' "$O4/o7mod_out.txt" | sed 's/^/o7mod: mmod.c /'
fi

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on micromod.c
	mut_gate "$MM" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$MM" > "$T/micromod.c"
	cmp -s "$MM" "$T/micromod.c" && { echo "o7mod: mutation '$1' changed nothing"; exit 1; }
	cp "$(dirname "$MM")/micromod.h" "$T/"
	${CROSS}gcc $KCFLAGS -w -Wno-error -c -o "$T/micromod.o" "$T/micromod.c"
	local objs="" o
	for o in $OBJS; do [ "$(basename "$o")" = micromod.o ] && objs="$objs $T/micromod.o" || objs="$objs $o"; done
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o7mod: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the fraction's carry lost"         's/"	addx.l %5,%1\\n"/"	add.l %5,%1\\n"/'
mutant "the count rounded down"            's/unsigned long k = ( epos - sidx + step - 1 ) \/ step, n = k;/unsigned long k = ( epos - sidx ) \/ step, n = k;/'
mutant "the table halved"                  's/for( v = 0; v < 256; v++ ) vt\[ v \] = ( signed char ) v \* m;/for( v = 0; v < 256; v++ ) vt[ v ] = ( signed char ) v * m \/ 2;/'
mutant "the table of an old amplitude"     's/while( n \&\& \*va == m ) {/while( n ) {/'
mutant "a table with nothing to mix"       's/if( \*va != m \&\& ( buf_end - buf_idx ) >> 1 >= 256 ) {/if( *va != m \&\& ( buf_end - buf_idx ) >> 1 >= 256 ) { m++;/'
mutant "both sides: the left by the right" 's/buf\[ buf_idx++ \] += mul16( ampl, lamp ) >> 2;/buf[ buf_idx++ ] += mul16( ampl, ramp ) >> 2;/'
mutant "the fraction 13 bits"              's/fr = sidx << ( 32 - FP_SHIFT );/fr = sidx << ( 31 - FP_SHIFT );/'
mutant "the end index not put back"        's/sidx = ( ip << FP_SHIFT ) | ( fr >> ( 32 - FP_SHIFT ) );/sidx = ( ip << FP_SHIFT );/'
mutant "the output not moved on"           's/buf_idx += k << 1;/buf_idx += k;/'
mutant "muls's loop: the fraction's carry lost" 's/"	addx.l %6,%1\\n"/"	add.l %6,%1\\n"/'
echo "o7mod: $n mutants caught"
