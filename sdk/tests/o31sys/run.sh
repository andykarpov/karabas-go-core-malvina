#!/bin/bash
# О31 o31sys: a system on the SD2 card, from the boot ROM to the desktop (syscheck.py), and the window after one that did not
# start. O31_UPDATE=1: the reference frames written, after a look. Then broken sources (each must fail).
#   run.sh <build/sdk> <emulator> <board image> <system.mvx> <make> <cross> "<cflags>" "<ld>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"
B=$(realpath "$1"); EMU=$(realpath "$2"); IMG=$3; SYS=$4; MAKE=$5; CROSS=$6; KCFLAGS=$7; LDCMD=$8; OBJS=$9; LIBS=${10}
HERE=$(cd "$(dirname "$0")" && pwd); SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
check() {   # system, starter, Power.mvx, a new directory
	mkdir "$4"
	python3 -B "$HERE/syscheck.py" "$IMG" "$1" "$2" "$B/start/probe.mvx" "$3" "$EMU" "$B/loader.rom" "$SDK/os/pics/Boot.mvp" "$4" > "$4/log" 2>&1
}
O=$B/start
check "$SYS" "$O/start.mvx" "$B/o4/power.mvx" "$T/ok" || { cat "$T/ok/log"; for f in "$T"/ok/*/out.txt; do echo "== $f"; tail -25 "$f"; done; echo "o31sys: FAILED"; exit 1; }
tail -1 "$T/ok/log"
for k in up/up on/on take/take on/on2; do
	n=$(basename "$k"); cp "$T/ok/$k.png" "$O/sys_$n.png"
	[ -n "$O31_UPDATE" ] && { mkdir -p "$HERE/ref"; cp "$O/sys_$n.png" "$HERE/ref/$n.png"; }
	cmp "$HERE/ref/$n.png" "$O/sys_$n.png" || { echo "o31sys: FAILED: the frame $n (O31_UPDATE=1 after a look: $O/sys_$n.png)"; exit 1; }
done
echo "o31sys: 4 frames as the references"
[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0; pids=()
mutant() {   # $1 = what, $2 = the source under sdk/, $3 = sed script; two at a time (each runs three emulators)
	local src=$SDK/$2 base d=$T/m$n o objs=""
	mut_gate "$src" || return 0
	base=$(basename "$src"); mkdir "$d"
	sed "$3" "$src" > "$d/$base"
	cmp -s "$src" "$d/$base" && { echo "o31sys: mutation '$1' changed nothing"; exit 1; }
	(
		k=$SYS; a=$B/o4/power.mvx
		case $2 in
		apps/*) $MAKE power-mut PW_SRC="$d/$base" PW_OUT="$d/p" CC="${CROSS}gcc -I$SDK/apps/power -I$SDK/os/dos" > "$d/log" 2>&1 || { cat "$d/log"; echo "o31sys: mutation '$1' does not build"; exit 1; }
			a=$d/p.mvx ;;
		*)	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$SDK/os/kernel" -I"$SDK/os/dos" -I"$SDK/third_party/fatfs-R0.16" -c -o "$d/m.o" "$d/$base" || exit 1
			for o in $OBJS; do [ "$(basename "$o")" = "${base%.c}.o" ] && objs="$objs $d/m.o" || objs="$objs $o"; done
			$LDCMD -o "$d/m.elf" $objs $LIBS || exit 1
			python3 "$SDK/tools/mkmvx.py" "$d/m.elf" "$d/k.mvx" --cross "$CROSS" > /dev/null
			k=$d/k.mvx ;;
		esac
		if [ "$base" = sysup.c ]; then          # in Power.mvx too
			$MAKE power-mut PW_SYSUP="$d/$base" PW_OUT="$d/p" CC="${CROSS}gcc -I$SDK/os/dos" > "$d/log" 2>&1 || { cat "$d/log"; exit 1; }
			a=$d/p.mvx
		fi
		if check "$k" "$O/start.mvx" "$a" "$d/w" && cmp -s "$d/w/up/up.png" "$HERE/ref/up.png" && cmp -s "$d/w/on/on2.png" "$HERE/ref/on2.png"; then echo "o31sys: mutation '$1' NOT caught"; exit 1; fi
	) & pids+=($!)
	n=$((n + 1))
	[ $((n % 2)) = 0 ] && join || true
}
join() { local p; for p in "${pids[@]}"; do wait "$p" || exit 1; done; pids=(); }
mutant "the kernel does not take the starter's word" os/kernel/task.c 's/oi.system = boot_sys/oi.system = 0/'
mutant "a system that came up not marked" os/dos/sysup.c 's/s.phase = SYS_GOOD;$/;/'
mutant "the card's files of the system not used" os/dos/fs.c 's/return sys_card \&\& /return 0 \&\& /'
mutant "taken away: the one before not chosen" os/dos/sysup.c 's/if (s.prev) {  /if (0) {  /'
mutant "taken away: the files stay" os/dos/sysup.c 's/k == now ? r : sys_drop(k)/1 ? r : 0/'
mutant "told again and again" apps/power/power.c 's/s.told = 1; e = /e = /'
mutant "tried again: not marked as new" apps/power/power.c 's/s.phase = SYS_NEW;/;/'
mutant "the window does not come" os/wm/wm.c 's/if (__mv_sys_fell() \&\&/if (0 \&\&/'
join
[ $n = 0 ] || echo "o31sys: $n mutants caught"
