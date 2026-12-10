#!/bin/bash
# О7.4 o7vol: the volume in wm's top bar (OS-API 67 E; tests/o7vol/volmain.c) with snd running; the frames compared
# against ref/ (volcheck.py; O7VOL_UPDATE=1 O4_NO_MUTANTS=1 make o7vol: written, after a look), then the same test
# against broken sources of wm (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
UPDATE=${O7VOL_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
printf 'master = 192\nmidi = 60\n' > "$T/sound.cfg"

passes() {   # $1 = .mvx
	rm -f -- "$T"/*_000.png "$O4/vol_check.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::System 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mcopy -o -i "$T/disk.img" "$T/sound.cfg" ::System/Settings/sound.cfg
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 3000 --quiet --debug-fifo 8 > "$O4/vol7_out.txt" 2>&1) || true
	local o=$O4/vol7_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O7VOL END' "$o")" = 1 ] \
		&& grep -qx 'O7VOL END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/volcheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/vol_check.txt" 2>&1
}

passes "$O4/o7vol.mvx" || { grep -v ' ok$' "$O4/vol7_out.txt" | grep -v '^EMU ' | tail -30; cat "$O4/vol_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/vol_fail"; mkdir -p "$O4/vol_fail"; cp "$T"/*.png "$O4/vol_fail/" 2>/dev/null || true; echo "o7vol: FAILED (frames: $O4/vol_fail)"; exit 1; }
grep -c ' ok$' "$O4/vol7_out.txt" | sed 's/^/o7vol: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6; do cp "$T/v${k}_000.png" "$O4/vol_v$k.png"; done
echo "o7vol: frames to look at: $O4/vol_v1.png .. v6.png"
sed 's/^volcheck/o7vol/' "$O4/vol_check.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o7vol: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o7vol: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o7vol: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "no speaker in the bar"                  wm/wm.c 's/	if (vol_on \&\& vol_marks) {              \/\* О7.4: the volume \*\//	if (0) {/'
mutant "muted: not crossed out"                  wm/wm.c 's/int quiet = vcfg.mute || !vol_pct();/int quiet = !vol_pct();/'
mutant "the wheel over the icon ignored"         wm/wm.c 's/vol_hit(cx, cy)) vol_wheel(m->wheel);   \/\* О7.4 \*\//0) vol_wheel(m->wheel);/'
mutant "the wheel's change never written"        wm/wm.c 's/if (vol_dirty \&\& !vol_drag \&\& mopen != 4 \&\& mv_time_us() >= vol_due) vol_commit();/(void)0;/'
mutant "the wheel's change written at once"      wm/wm.c 's/	vol_due = mv_time_us() + 1000000;/	vol_due = 0;/'
mutant "a press on the icon opens nothing"       wm/wm.c 's/if (b == 0 \&\& vol_hit(cx, cy)) vol_open();/if (0) vol_open();/'
mutant "«Без звука» does nothing"               wm/wm.c 's/				vcfg.mute = !vcfg.mute;/				(void)0;/'
mutant "the slider does not unmute"              wm/wm.c 's/	if (vcfg.mute) { vcfg.mute = 0; vol_dirty = 1; vol_commit(); }   \/\* the mute: at once \*\//	if (0) { }/'
mutant "the slider's drag written while held"    wm/wm.c 's/	else { mv_snd_master(m); vol_dirty = 1; }/	else { mv_snd_master(m); vol_dirty = 1; vol_commit(); }/'
mutant "the release writes nothing"              wm/wm.c 's/if (b == 0 \&\& vol_drag) { vol_drag = 0; vol_commit(); }/if (b == 0 \&\& vol_drag) vol_drag = 0;/'
mutant "the close writes nothing"                wm/wm.c 's/if (was == 4) { vol_drag = 0; vol_commit(); }/if (was == 4) vol_drag = 0;/'
mutant "Esc does not close it"                   wm/wm.c 's/if (k == 0x29 || k == 0x28) menu_close();/if (k == 0x28) menu_close();/'
mutant "a press outside keeps it"                wm/wm.c 's/if (!in) { if (!vol_hit(cx, cy) || !mfresh) menu_close(); continue; }/if (!in) { if (vol_hit(cx, cy) \&\& !mfresh) menu_close(); continue; }/'
mutant "the icon setting not followed"           wm/wm.c 's/	on = on \&\& c.icon;/	(void)0;/'
mutant "snd gone: the popover kept"              wm/wm.c 's/	if (!on \&\& mopen == 4) menu_close();/	(void)0;/'
mutant "muted: the percent shown"                wm/wm.c 's/	if (vcfg.mute) { strncpy(b, T(40, "muted"), sizeof b - 1); b\[sizeof b - 1\] = 0; }/	if (0) { }/'
mutant "the knob not at the level"               wm/wm.c 's/int32_t k = VOL_SB - p \* (VOL_SB - VOL_SA) \/ 100;/int32_t k = VOL_SB - p * (VOL_SB - VOL_SA) \/ 101;/'
echo "o7vol: $n mutants caught"
