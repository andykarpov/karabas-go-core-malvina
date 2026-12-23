#!/bin/bash
# О6.1 o6sys: the menu at the sign (the programs of /disk/Programs); two frames compared pixel by pixel (syscheck.py),
# then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>" <disk image> <card image>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7; IMG=$8; CARD=$9
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir "$T/progs"
MTOOLS_SKIP_CHECK=1 mcopy -i "$IMG" ::Programs/Paint.mvx ::Programs/Clock.mvx ::Programs/Terminal.mvx "$T/progs/"

passes() {   # $1 = .mvx: exactly one "O6SYS END 0 WRONG", no WRONG line, the kernel halts, no panic; the frames right
	cp "$IMG" "$T/disk.img"; cp "$CARD" "$T/card.img"
	rm -f -- "$T"/t[1-5]_000.png
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --sd2 none --sd2-alt "$T/card.img" --frames 3500 --quiet --debug-fifo 8 > "$O4/sys_out.txt" 2>&1) || true
	local o=$O4/sys_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O6SYS END' "$o")" = 1 ] \
		&& grep -qx 'O6SYS END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/syscheck.py" "$T" "$o" "$OS/wm/desk.h" "$OS/wm/frame.h" "$OS/wm/menu.h" "$HERE/../../fonts" "$T/progs" > "$O4/sys_frame.txt" 2>&1
}

passes "$O4/o6sys.mvx" || { grep -v ' ok$' "$O4/sys_out.txt" | grep -v '^EMU \|^MENUITEM '; cat "$O4/sys_frame.txt"; for k in 1 2 3 4 5; do cp "$T/t${k}_000.png" "$O4/sys_look$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o6sys: FAILED"; exit 1; }
grep -c ' ok$' "$O4/sys_out.txt" | sed 's/^/o6sys: /; s/$/ checks ok/'
for k in 1 2 3 4 5; do cp "$T/t${k}_000.png" "$O4/sys_look$k.png"; done; echo "o6sys: frames to look at: $O4/sys_look1.png .. 5"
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
mutant "the sign not lit"                  wm/wm.c 's/if (mopen == 3 \&\& sys_lit == 1) mv_fill(base,/if (0) mv_fill(base,/'
mutant "the entries not compared"           wm/wm.c 's/if (!sys_busy \&\& sig != sys_sig) sys_kick();/if (!sys_busy) sys_kick();/'
mutant "a new program not seen"            wm/wm.c 's/sig += h ^ (uint32_t)de.bytes \* 2654435761u ^ (uint32_t)de.mtime;/(void)h;/'
mutant "the programs read only when the menu opens" wm/wm.c 's/^\t\tsys_kick();                     \/\* the sign/\t\t(void)0;  \/* the sign/'
mutant "the menu not put off while read"   wm/wm.c 's/if (sys_busy) { sys_want = 1;/if (0) { sys_want = 1;/'
mutant "О29: no hourglass while put off"    wm/wm.c 's/if (sys_want \&\& (uint32_t)/if (0 \&\& (uint32_t)/'
mutant "a changed list read with wm stopped" wm/wm.c 's/if (!sys_busy \&\& sig != sys_sig) sys_kick();/(void)0;/'
mutant "the menu put off never opened"      wm/wm.c 's/if (sys_want \&\& !sys_busy) {/if (0) {/'
mutant "О29: wm's ended tasks not reaped"   wm/wm.c 's/for (int i = 0; i < nd; i++) __mv_reap(done\[i\], 0);/(void)nd;/'
mutant "О29: no pointer \"starting\""        wm/wm.c 's/else if (starting()) shape = CURSOR_START;/else if (0) shape = CURSOR_START;/'
mutant "О29: \"starting\" past the window"   wm/wm.c 's/if (wins\[i\].owner == p \&\& wins\[i\].shown) on = 0;/(void)i;/'
mutant "О29: not marked before the reading" exec/proc.c 's/__mv_start_pid = -1; }/__mv_start_pid = 0; }/'
mutant "О23.4: the card's not listed"      wm/wm.c 's/^\tsys_card = 1;/\tsys_card = 0;/'
mutant "О23.4: on both: twice"             wm/wm.c 's/^\t\tif (had) continue;/\t\t(void)had;/'
mutant "О23.4: Games twice"                wm/wm.c 's/if (!strcasecmp(sys_gdir\[i\], sub\[j\])) gi = i;/if (0) gi = i;/'
mutant "the programs not sorted"           wm/wm.c 's/while (k > 0 \&\& strcmp(sys_name\[k - 1\], sys_name\[k\]) > 0) {/while (0) {/'
mutant "a missing program not grey"        wm/wm.c 's/static int sys_have(const char \*p) { struct mv_stat st = { sizeof st }; return mv_stat(p, \&st) == 0; }/static int sys_have(const char *p) { (void)p; return 1; }/'
mutant "the programs' icons kept"          wm/wm.c 's/if (mopen != 3 \&\& sysm.isurf) { free_later(sysm.isurf); sysm.isurf = 0; }/(void)0;/'
mutant "the sign's choice not started"     wm/wm.c 's/if (was == 3) { update(); sys_do(id); }/if (0) { update(); sys_do(id); }/'
mutant "no icons in the menu"              wm/wm.c 's/if (menu_icons(\&sysm, mv_task_self()))/if (1)/'
mutant "not an MVX2 file listed"           exec/mvx2info.c 's/h.magic != MVX2_MAGIC || //'
mutant "the icon not averaged by alpha"    exec/mvx2info.c 's/sr += a \* (p >> 8 \& 15)/sr += 15 * (p >> 8 \& 15)/'
mutant "the header's name not read"        exec/mvx2info.c 's/if (!e \&\& name \&\& size) {               \/\* the strings/if (0) { \/* the strings/'
mutant "no common icon"                    wm/wm.c 's/memcpy(sys_ic\[sys_n\], sys_def, sizeof sys_def); }   \/\* no icon of its own/}   \/* no icon of its own/'
# Б1.9: the directories of /disk/Programs (submenus, a level down)
mutant "the directories not read"          wm/wm.c 's/if (g < 0 \&\& de.name\[0\] != /if (0 \&\& de.name[0] != /'
mutant "a directory's directories read"    wm/wm.c 's/if (g < 0 \&\& de.name\[0\] != /if (g < SYS_GROUPS \&\& de.name[0] != /'
mutant "a directory's programs not read"   wm/wm.c 's/sys_entries(p, gi < 0 ? SYS_GROUPS : gi, list \&\& gi >= 0)/sys_entries(p, gi < 0 ? SYS_GROUPS : gi, 0)/'
mutant "an empty directory shown"          wm/wm.c 's/		if (!any) continue;\n//; /for (int k = 0; k < sys_n \&\& !any; k++) any = sys_grp\[k\] == g + 1;/s/$/ any = 1;/'
mutant "the directories not sorted"        wm/wm.c 's/for (int b = a; b > 0 \&\& strcmp(sys_gname\[b - 1\], sys_gname\[b\]) > 0; b--) {/for (int b = a; 0; b--) {/'
mutant "the programs keep their directory" wm/wm.c 's/sys_grp\[k\] = (uint8_t)(sys_grp\[k\] == b + 1 ? b : sys_grp\[k\] == b ? b + 1 : sys_grp\[k\]);/(void)k;/'
mutant "a directory sorted, not its items" wm/wm.c 's/sys_grp\[k\] = sys_grp\[k - 1\]; sys_grp\[k - 1\] = tg;/(void)tg;/'
mutant "Games not in the catalog's words"  wm/wm.c 's/nm = T(44, "Games");/(void)0;/'
mutant "a submenu with the deeper items"   wm/wm.c 's/if (mm->it\[k\].level == l + 1) mrow\[mrows++\]/if (1) mrow[mrows++]/'
mutant "back from a level 3 to the top"    wm/wm.c 's/if (l > 1) for (int j = b - 1;/if (0) for (int j = b - 1;/'
mutant "the folder without its icon"       wm/wm.c 's/desk_group16\[sys_gic\[g\] - 1\] : desk_folder16);/desk_group16[sys_gic[g] - 1] : 0);/'
# О44: the groups written in the programs
mutant "О44: the programs' groups not read" wm/wm.c 's/int own = MVX2_INFO_GROUP(info);/int own = 0;/'
mutant "О44: the group before the directory" wm/wm.c 's/g < 0 \&\& own <= SYS_OWN ? own : g + 1/own \&\& own <= SYS_OWN ? own : g + 1/'
mutant "О44: an unknown group: lost"       wm/wm.c 's/g < 0 \&\& own <= SYS_OWN ? own : g + 1/g < 0 ? own : g + 1/'
mutant "О44: the groups with the folder"   wm/wm.c 's/sys_gic\[i\] = (uint8_t)(i + 2);/sys_gic[i] = 0;/'
mutant "О44: Games with the folder"        wm/wm.c 's/nm = T(44, "Games"); sys_gic\[gi\] = 1;/nm = T(44, "Games");/'
mutant "О44: the icons not sorted"         wm/wm.c 's/uint8_t ti = sys_gic\[b\]; sys_gic\[b\] = sys_gic\[b - 1\]; sys_gic\[b - 1\] = ti;//'
mutant "О44: the groups not in the catalog's words" wm/wm.c 's/T(162, "Internet")/"Internet"/'
mutant "О44: the group not given back"     exec/mvx2info.c 's/(uint32_t)h.group << 16 | h.flags/h.flags/'
echo "o6sys: $n mutations of the menu at the sign caught"
