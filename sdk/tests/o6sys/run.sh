#!/bin/bash
# О6.1 o6sys: the menu at the sign (the programs of /disk/Programs); two frames compared pixel by pixel (syscheck.py),
# then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>" <disk image>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7; IMG=$8
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir "$T/progs"
MTOOLS_SKIP_CHECK=1 mcopy -i "$IMG" ::Programs/Paint.mvx ::Programs/Clock.mvx ::Programs/Terminal.mvx "$T/progs/"

passes() {   # $1 = .mvx: exactly one "O6SYS END 0 WRONG", no WRONG line, the kernel halts, no panic; the frames right
	cp "$IMG" "$T/disk.img"
	rm -f -- "$T"/t[12]_000.png
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 2500 --quiet --debug-fifo 8 > "$O4/sys_out.txt" 2>&1) || true
	local o=$O4/sys_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O6SYS END' "$o")" = 1 ] \
		&& grep -qx 'O6SYS END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/syscheck.py" "$T" "$o" "$OS/wm/desk.h" "$OS/wm/frame.h" "$OS/wm/menu.h" "$HERE/../../fonts" "$T/progs" > "$O4/sys_frame.txt" 2>&1
}

passes "$O4/o6sys.mvx" || { grep -v ' ok$' "$O4/sys_out.txt" | grep -v '^EMU \|^MENUITEM '; cat "$O4/sys_frame.txt"; for k in 1 2; do cp "$T/t${k}_000.png" "$O4/sys_look$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o6sys: FAILED"; exit 1; }
grep -c ' ok$' "$O4/sys_out.txt" | sed 's/^/o6sys: /; s/$/ checks ok/'
for k in 1 2; do cp "$T/t${k}_000.png" "$O4/sys_look$k.png"; done; echo "o6sys: frames to look at: $O4/sys_look1.png .. 2"
grep '^cost:' "$O4/sys_out.txt" | sed 's/^/o6sys: /'
sed 's/^syscheck/o6sys/' "$O4/sys_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o6sys: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o6sys: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o6sys: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the sign not lit"                  wm/wm.c 's/if (mopen == 3 \&\& sys_lit) mv_fill(base,/if (0) mv_fill(base,/'
mutant "the entries not compared"           wm/wm.c 's/if (sig == sys_sig) return;/(void)sig;/'
mutant "a new program not seen"            wm/wm.c 's/sig += h ^ (uint32_t)de.bytes \* 2654435761u ^ (uint32_t)de.mtime;/(void)h;/'
mutant "the programs not sorted"           wm/wm.c 's/while (k > 0 \&\& strcmp(sys_name\[k - 1\], sys_name\[k\]) > 0) {/while (0) {/'
mutant "a missing program not grey"        wm/wm.c 's/static int sys_have(const char \*p) { struct mv_stat st = { sizeof st }; return mv_stat(p, \&st) == 0; }/static int sys_have(const char *p) { (void)p; return 1; }/'
mutant "the programs' icons kept"          wm/wm.c 's/if (mopen != 3 \&\& sysm.isurf) { free_later(sysm.isurf); sysm.isurf = 0; }/(void)0;/'
mutant "the sign's choice not started"     wm/wm.c 's/if (was == 3) { update(); sys_do(id); }/if (0) { update(); sys_do(id); }/'
mutant "no icons in the menu"              wm/wm.c 's/if (menu_icons(\&sysm, mv_task_self()))/if (1)/'
mutant "not an MVX2 file listed"           exec/mvx2info.c 's/h.magic != MVX2_MAGIC || //'
mutant "the icon not averaged by alpha"    exec/mvx2info.c 's/sr += a \* (p >> 8 \& 15)/sr += 15 * (p >> 8 \& 15)/'
mutant "the header's name not read"        exec/mvx2info.c 's/if (!e \&\& name \&\& size) {               \/\* the strings/if (0) { \/* the strings/'
mutant "no common icon"                    wm/wm.c 's/memcpy(sys_ic\[sys_n\], sys_def, sizeof sys_def); }   \/\* no icon of its own/}   \/* no icon of its own/'
echo "o6sys: $n mutations of the menu at the sign caught"
