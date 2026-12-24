#!/bin/bash
# О8.5 o8boot: the start with the boot screen by the boot ROM (tests/o8boot/bootmain.c as AUTORUN.MVX), then without
# the pictures; the frames against ref/ (bootcheck.py; O8BOOT_UPDATE=1 O4_NO_MUTANTS=1 make o8boot: written, after a
# look), then the same against broken sources of the kernel and wm (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>" <loader.rom>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7; ROM=$8
UPDATE=${O8BOOT_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

run() {   # $1 = .mvx, $2 = with the pictures (1 / 0), $3 = output
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::System 2>/dev/null || true
	mcopy -o -i "$T/disk.img" "$1" ::AUTORUN.MVX
	if [ "$2" = 1 ]; then
		mcopy -o -i "$T/disk.img" "$OS/pics/Boot.mvp" ::System/Boot.mvp
		mcopy -o -i "$T/disk.img" "$OS/pics/Wallpaper.mvp" ::System/Wallpaper.mvp
	fi
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --rom "$ROM" --disk "$T/disk.img" --frames 1500 --quiet --debug-fifo 8 > "$3" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$3" && [ "$(grep -c '^O8BOOT END' "$3")" = 1 ] \
		&& grep -qx 'O8BOOT END 0 WRONG' "$3" && grep -qx 'KERNEL HALT 0' "$3"
}
passes() {   # $1 = .mvx
	rm -f -- "$T"/*_000.png "$O4/boot_check.txt"
	run "$1" 1 "$O4/boot_out.txt" && grep -q '^loader: the boot screen handed over' "$O4/boot_out.txt" \
		&& grep -q '^boot screen: 975 KB of video memory' "$O4/boot_out.txt" \
		&& run "$1" 0 "$O4/boot_out0.txt" && ! grep -q '^boot screen:' "$O4/boot_out0.txt" \
		&& cat "$O4/boot_out.txt" "$O4/boot_out0.txt" > "$O4/boot_both.txt" \
		&& python3 "$HERE/bootcheck.py" "$O4/boot_both.txt" "$T" "$HERE/ref" 7 $UPDATE > "$O4/boot_check.txt" 2>&1
}

mkdir -p "$HERE/ref"
passes "$O4/o8boot.mvx" || { cat "$O4/boot_out.txt" "$O4/boot_out0.txt" 2>/dev/null | grep -v ' ok$' | grep -v '^EMU ' | tail -30; cat "$O4/boot_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/boot_fail"; mkdir -p "$O4/boot_fail"; cp "$T"/*.png "$O4/boot_fail/" 2>/dev/null || true; echo "o8boot: FAILED (frames: $O4/boot_fail)"; exit 1; }
cat "$O4/boot_out.txt" "$O4/boot_out0.txt" | grep -c ' ok$' | sed 's/^/o8boot: /; s/$/ checks ok/'
for k in b1 b2 b3 b4 b5 n2 n5; do cp "$T/${k}_000.png" "$O4/boot_$k.png"; done
echo "o8boot: frames to look at: $O4/boot_b1.png .. b5, n2, n5"
sed 's/^bootcheck/o8boot/' "$O4/boot_check.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o8boot: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o8boot: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o8boot: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the kernel keeps no boot block"          kernel/obj.c 's/	if (MV_BOOT_PICM == MV_BOOT_PICOK) {    \/\* О8: before any block: the screen shown stays whole \*\//	if (0) {/'
mutant "K_BOOTPIC gives nothing"                 kernel/obj.c 's/if (vb\[i\].owner == VBOOT) { vb\[i\].owner = c->process; return (int32_t)vb\[i\].addr; }/(void)c;/'
mutant "K_BOOTPIC gives it twice"                kernel/obj.c 's/if (vb\[i\].owner == VBOOT) { vb\[i\].owner = c->process; return/if (vb[i].owner == VBOOT || vb[i].owner == c->process) { vb[i].owner = c->process; return/'
mutant "wm: the boot screen not the desktop"     wm/wm.c 's/	else if (bootpic) mv_copy(d, r.x0, r.y0, bootpic, \&rr);   \/\* О8: the start \*\//	else if (0) { }/'
mutant "wm: the desktop's buffers plain"         wm/wm.c 's/		mv_copy(desk\[0\], 0, 0, bootpic, \&(mv_rect_t){ 0, 0, SW, SH });/		mv_fill(desk[0], 0, desk_bg);/'
mutant "wm: the pointer on the boot screen"      wm/wm.c 's/	    || (bootpic \&\& !desk_on) || downpic) {/	    || downpic) {/'
mutant "wm: the step's strip not cleaned"        wm/wm.c 's/	mv_copy(bootpic, 0, BOOT_STRIP_Y, bootpic, \&(mv_rect_t){ 0, SH, SW, BOOT_STRIP_H });/	(void)0;/'
mutant "wm: the bar not to 80 %"                 wm/wm.c 's/	boot_bar(k == WM_BOOT_SOUND ? 80 : 100);/	boot_bar(k == WM_BOOT_SOUND ? 70 : 100);/'
mutant "wm: the steps' texts swapped"            wm/wm.c 's/const char \*t = k == WM_BOOT_SOUND ? /const char *t = k != WM_BOOT_SOUND ? /'
mutant "wm: a step past the last taken"          wm/wm.c 's/	if (k < WM_BOOT_SOUND || k > WM_BOOT_DESKTOP) return MV_EINVAL;//'
mutant "wm: no wallpaper"                        wm/wm.c 's/		wall_load();/		(void)0;/'
mutant "wm: the wallpaper not under the bar"     wm/wm.c 's/	if (wall) mv_copy(base, 0, TOPH, wall, \&(mv_rect_t){ 0, TOPH, SW, SH - TOPH });/	if (wall) mv_copy(base, 0, TOPH, wall, \&(mv_rect_t){ 0, 0, SW, SH - TOPH });/'
mutant "wm: no version"                          wm/wm.c 's/^	boot_version();$/	(void)0;/'
mutant "wm: the version not shown at once"       wm/wm.c 's/^	rect_add(\&dmg, \&(struct brect){ 0, BOOT_VER_Y - 16, SW, BOOT_VER_Y + 8 });/	(void)0;/'
mutant "wm: the version drawn at every step"     wm/wm.c 's/	if (__mv_wm_boot_ver\[0\] || !f_r14) return;/	if (!f_r14) return;/'
mutant "wm: the version without the patch"       wm/wm.c 's/k < (oi.patch ? 3 : 2)/k < 2/'
echo "o8boot: $n mutants caught"
