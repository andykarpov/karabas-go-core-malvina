#!/bin/bash
# О7.4 o7set: «Настройки» — Звук (OS-API 67) with snd running (tests/o7set/setsndmain.c); the tone on --wav and the
# frames (setsndcheck.py; O7SET_UPDATE=1 O4_NO_MUTANTS=1 make o7set: the references written, after a look), then the
# same against broken sources of Settings (each must fail).
#   run.sh <build dir> <emulator> <kernel test .mvx> <Settings.mvx> <settings rebuild>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5
UPDATE=${O7SET_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
printf 'master = 207\nmidi = 60\n' > "$T/sound.cfg"

passes() {   # $1 = Settings.mvx
	rm -f -- "$T"/*_000.png "$T/out.wav" "$O4/setsnd_check.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mcopy -o -i "$T/disk.img" "$T/sound.cfg" ::System/Settings/sound.cfg
	mcopy -i "$T/disk.img" "$1" ::Programs/Settings.mvx
	(cd "$T" && timeout "${O4_TIMEOUT:-180}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 6000 --quiet --debug-fifo 8 \
		--wav "$T/out.wav" > "$O4/setsnd_out.txt" 2>&1) || true
	local o=$O4/setsnd_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O7SET END' "$o")" = 1 ] \
		&& grep -qx 'O7SET END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/setsndcheck.py" "$T/out.wav" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/setsnd_check.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/setsnd_out.txt" | grep -v '^EMU ' | tail -30; cat "$O4/setsnd_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/setsnd_fail"; mkdir -p "$O4/setsnd_fail"; cp "$T"/*.png "$T/out.wav" "$O4/setsnd_fail/" 2>/dev/null || true; echo "o7set: FAILED (frames, sound: $O4/setsnd_fail)"; exit 1; }
grep -c ' ok$' "$O4/setsnd_out.txt" | sed 's/^/o7set: /; s/$/ checks ok/'
for k in 1 2 3; do cp "$T/s${k}_000.png" "$O4/setsnd_s$k.png"; done
echo "o7set: frames to look at: $O4/setsnd_s1.png .. s3.png"
sed 's/^setsndcheck/o7set/' "$O4/setsnd_check.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on apps/settings/settings.c
	mut_gate "$SDK/apps/settings/settings.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$SDK/apps/settings/settings.c" > "$T/settings.c"
	cmp -s "$SDK/apps/settings/settings.c" "$T/settings.c" && { echo "o7set: mutation '$1' changed nothing"; exit 1; }
	$REBUILD SET_SRC="$T/settings.c" SET_OUT="$T/m" > /dev/null 2>&1 || { echo "o7set: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "o7set: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the page's controls not from snd"      's/	if (mv_snd_get(\&sc)) return;/	return;/'
mutant "percent not rounded"                   's|return (int32_t)((master \* 100 + 128) / 256);|return (int32_t)(master * 100 / 256);|'
mutant "the master not heard at once"           's/				if (a.id == vol_s) mv_snd_master(sc.master);   \/\* heard at once \*\//				(void)0;/'
mutant "the file never written after a slide"  's/if (sc_dirty \&\& mv_time_us() - sc_at >= 300000) sound_apply();/(void)0;/'
mutant "a check: not at once"                  '/if (a.id == beep_c) sc.beep/{n;s/sound_apply();/sc_dirty = 1; sc_at = mv_time_us();/}'
mutant "thru not kept"                         's/if (a.id == thru_c) sc.thru = a.value != 0;/if (a.id == thru_c) (void)0;/'
mutant "beep and icon swapped"                 's/if (a.id == beep_c) sc.beep = a.value != 0; else sc.icon = a.value != 0;/if (a.id == icon_c) sc.beep = a.value != 0; else sc.icon = a.value != 0;/'
mutant "the tone not at the master"            's/ph = (ph + 660 \* 65536 \/ 48000) \& 0xFFFF;/ph = (ph + 661 * 65536 \/ 48000) \& 0xFFFF;/'
mutant "changed elsewhere: not followed"       's/if (mv_snd_get(\&k) == 0 \&\& memcmp(\&k, \&sc, sizeof k)) sound_show();/(void)k;/'
mutant "muted: not said"                        's/if (sc.mute) snprintf(b, sizeof b, "%s", T(126, "muted"));/if (0) (void)0;/'
mutant "the side list: Звук not 3rd"            's/static const int picon\[NPAGES\] = { 0, 1, 3, 4, 5, 2, 6 };/static const int picon[NPAGES] = { 0, 1, 2, 4, 5, 3, 6 };/'
mutant "muted, the slider moved: still muted"   's/if (a.id == vol_s \&\& sc.mute) { sc.mute = 0; sound_apply(); }/if (0) { }/'
echo "o7set: $n mutants caught"
