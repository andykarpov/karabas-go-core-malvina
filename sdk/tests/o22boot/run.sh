#!/bin/bash
# О22 o22boot: a bare program (MVX1) started instead of the system (mv_boot, correction 91) finds the machine as the boot
# ROM leaves it: the probe's lines are the same from both; then the way back: the ROM, AUTORUN.MVX. Then mutants.
#   run.sh <build dir> <emulator> <loader.rom> <cross> "<cflags>" "<ld>" "<kernel objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"
O=$1; EMU=$2; ROM=$3; CROSS=$4; KCFLAGS=$5; LDCMD=$6; OBJS=$7; LIBS=$8
SDK=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
state() { sed -n "/^probe start $2/,/^probe end $2/p" "$1" | grep '^probe ' | grep -v 'start\|end\|pattern'; grep -m1 '^probe vectors' "$1"; }

# the ROM's own start of the same program: what is right
mkdir "$T/rom"
cp "$O/disk.img" "$T/rom/d.img"; mcopy -o -i "$T/rom/d.img" "$O/bare.mvx" ::AUTORUN.MVX
(cd "$T/rom" && "$EMU" --rom "$ROM" --disk d.img --frames 600 --quiet --debug-fifo 8 > out.txt 2>&1) || true
grep -q '^probe end B' "$T/rom/out.txt" || { cat "$T/rom/out.txt"; echo "o22boot: the ROM does not start the probe"; exit 1; }
state "$T/rom/out.txt" B | sort -u > "$T/want.txt"

try() {   # $1 the test .mvx, $2 the probe's letter, $3 its pattern's bytes, $4 a new directory
	local s D=$4
	mkdir "$D"
	cp "$O/disk.img" "$D/d.img"
	(cd "$D" && timeout 60 "$EMU" --rom "$ROM" --load "$1" --disk d.img --sd2 none --no-eot --frames 2500 --quiet --debug-fifo 8 > out.txt 2>&1) || true
	s=$(python3 -c "
k = 12345; s = 0
for i in range($3 // 4):
    s = ((s << 1 | s >> 31) & 0xFFFFFFFF) ^ k; k = (k * 1103515 + 12345) & 0x7FFFFFFF
print('%08X' % s)")
	if grep -q 'WRONG$\|PANIC\|DEBUG FIFO' "$D/out.txt" || ! grep -qx 'O22BOOT GO' "$D/out.txt"; then return 1; fi
	grep -qx "probe pattern $s" "$D/out.txt" || { echo "  the program came damaged"; return 1; }
	state "$D/out.txt" "$2" | sort -u > "$D/got.txt"
	diff "$T/want.txt" "$D/got.txt" || return 1
	cmp "$T/rom/B_000.png" "$D/$2_000.png" || return 1
	# the way back: the ROM, AUTORUN.MVX
	sed -n "/^probe end $2/,\$p" "$D/out.txt" > "$D/back.txt"
	grep -q '^loader: AUTORUN.MVX' "$D/back.txt" && grep -qx 'probe end A' "$D/back.txt" || { echo "  not back to AUTORUN"; return 1; }
	# the file another program had open: all of it, the disk whole
	fsck.fat -n "$D/d.img" > "$D/fsck.txt" 2>&1 || { cat "$D/fsck.txt"; return 1; }
	s=$(mtype -i "$D/d.img" ::open.txt | tr -cd w | wc -c)
	[ "$s" -ge 7000 ] && [ $((s % 700)) = 0 ] || { echo "  open.txt is not whole: $s"; return 1; }
}
R=
all() {   # the four at a time, into a new directory R
	local k ok=0 pids=""
	R=$(mktemp -d -p "$T")
	try "$1/direct.mvx" B 1572864 "$R/direct" & pids="$!"
	try "$1/high.mvx" H 1228800 "$R/high" & pids="$pids $!"
	try "$1/ask.mvx" B 1572864 "$R/ask" & pids="$pids $!"
	try "$1/term.mvx" B 1572864 "$R/term" & pids="$pids $!"
	for k in $pids; do wait "$k" || ok=1; done
	return $ok
}
all "$O" || { cat "$R"/*/out.txt; mkdir -p "$O/fail"; cp -r "$R"/. "$O/fail/"; echo "o22boot: FAILED"; exit 1; }
cp "$R/ask/ask_000.png" "$O/ask.png"; cp "$R/term/term_000.png" "$O/term.png"
echo "o22boot: the machine as the ROM leaves it ($(wc -l < "$T/want.txt") lines, the frame), the program whole (copied up, down), the disk synced, back through the ROM: ok"
echo "o22boot: to look at: $O/ask.png, $O/term.png (the Terminal's shell)"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 what, $2 a source under os/, $3 sed script: the kernel relinked with it
	local src=$SDK/os/$2 base obj o v objs
	base=$(basename "$2"); obj=${base%.*}.o
	mut_gate "$src" || return 0
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o22boot: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" -I"$SDK/os/exec" $KCFLAGS -w -Wno-error -c -o "$T/$obj" "$T/$base"
	mkdir -p "$T/m"
	for v in direct high ask term; do
		objs=""
		for o in $OBJS; do if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; else objs="$objs $o"; fi; done
		$LDCMD -o "$T/m.elf" $objs "$O/$v.o" "$O/blobs.o" $LIBS
		python3 "$SDK/tools/mkmvx.py" "$T/m.elf" "$T/m/$v.mvx" --cross "$CROSS" > /dev/null
	done
	if all "$T/m" > /dev/null 2>&1; then echo "o22boot: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
# "the open files not synced" (fs.c FS_QUIT): in o28power (О28), where it is caught for sure; here mv_boot's own mv_open of the
# program syncs as well, so the writer's last bytes depended on the timing
mutant "the length not checked"           kernel/boot.c 's/ || a\[1\] < 32 + size) return/) return/; s/load < 0x10000 || //'
mutant "the stack's end not checked"      kernel/boot.c 's/stack > 0x400000 || //'
mutant "loaded anywhere"                  kernel/boot.c 's/load < 0x10000 || //'
mutant "a short file taken"               exec/proc.c 's/ || st.bytes < n) r = MV_ENOEXEC;/) r = MV_ENOEXEC;/'
mutant "the voices go on"                 kernel/boot.c 's/SNDV_CTRL(v) = 0;/(void)v;/'
mutant "the ESP heard on"                 kernel/boot.c 's/SND_ESP = 0;//'
mutant "the kernel's vectors left"        kernel/boot.c 's/v\[i\] = rom\[i\];/(void)rom, (void)v;/'
mutant "the bank of video memory left"    kernel/boot.c 's/ VID_VRAM_BANK = 7;//'
mutant "the windows left"                 kernel/boot.c 's/VID_WIN\[i\].ctrl = 0;/(void)i;/'
mutant "the interrupts left on"           kernel/boot.c 's/SYS_IRQ_MASK = 0;//'
mutant "NET's threshold left"             kernel/boot.c 's/ NET_RX_THRESH = 0;//'
mutant "copied upwards only"              kernel/entry.S '/^k_boot_code:/,/^k_boot_end:/s/^\tbcc.s\t2f$/\tnop/'
mutant "copied downwards only"            kernel/entry.S '/^k_boot_code:/,/^k_boot_end:/s/^\tbcc.s\t2f$/\tbra.s\t2f/'
echo "o22boot: $n mutants caught"
