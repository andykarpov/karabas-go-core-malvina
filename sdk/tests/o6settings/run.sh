#!/bin/bash
# О6.3 o6settings: Settings.mvx («Настройки») on the fonts' disk with RU and UA keymaps (tests/o6settings/setmain.c);
# its frames compared pixel by pixel (setcheck.py), then the same test against broken sources of Settings (each must fail).
#   run.sh <build dir> <emulator> <kernel test .mvx> <Settings.mvx> <settings rebuild> <cross> "<cflags>" "<ld>" "<objects>" "<libraries>"
# <settings rebuild>: builds Settings.mvx from SET_SRC=<source> into SET_OUT=<path without .mvx> (make settings-mut)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; CROSS=$6; KCFLAGS=$7; LDCMD=$8; OBJS=$9; LIBS=${10}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

passes() {   # $1 = Settings.mvx: exactly one "O6SETTINGS END 0 WRONG", the kernel halts, no panic; the frames right
	rm -f -- "$T"/*_000.png "$O4/settings_frame.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::System 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Keymaps ::Programs
	mcopy -i "$T/disk.img" "$SDK/os/locale/keymaps/RU.kmap" "$SDK/os/locale/keymaps/UA.kmap" ::System/Keymaps/
	mcopy -i "$T/disk.img" "$1" ::Programs/Settings.mvx
	L10N_LANGS="uk ol zm" "$SDK/tests/l10n/add_ru.sh" "$T/disk.img" --no-cfg
	(cd "$T" && timeout "${O4_TIMEOUT:-180}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 6000 --quiet --debug-fifo 8 > "$O4/settings_out.txt" 2>&1) || true
	local o=$O4/settings_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O6SETTINGS END' "$o")" = 1 ] \
		&& grep -qx 'O6SETTINGS END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" && fsck.fat -n "$T/disk.img" > /dev/null 2>&1 \
		&& { [ -n "$NO_FRAMES" ] || python3 "$HERE/setcheck.py" "$T" "$o" "$SDK/os/ui/look.h" "$SDK/apps/settings/sicons.h" "$SDK/fonts" > "$O4/settings_frame.txt" 2>&1; }
}

passes "$APP" || { grep -v ' ok$' "$O4/settings_out.txt" | grep -v '^EMU '; cat "$O4/settings_frame.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/settings_fail"; mkdir -p "$O4/settings_fail"; cp "$T"/*.png "$O4/settings_fail/" 2>/dev/null || true; echo "o6settings: FAILED (frames: $O4/settings_fail)"; exit 1; }
grep -c ' ok$' "$O4/settings_out.txt" | sed 's/^/o6settings: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6; do cp "$T/s${k}_000.png" "$O4/settings_s$k.png"; done
echo "o6settings: frames to look at: $O4/settings_s1.png .. s6.png"
grep '^cost:' "$O4/settings_out.txt" | sed 's/^/o6settings: /'
[ -n "$NO_FRAMES" ] || sed 's/^setcheck/o6settings/' "$O4/settings_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on apps/settings/settings.c: Settings.mvx rebuilt
	mut_gate "$SDK/apps/settings/settings.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$SDK/apps/settings/settings.c" > "$T/settings.c"
	cmp -s "$SDK/apps/settings/settings.c" "$T/settings.c" && { echo "o6settings: mutation '$1' changed nothing"; exit 1; }
	$REBUILD SET_SRC="$T/settings.c" SET_OUT="$T/m" > /dev/null 2>&1 || { echo "o6settings: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "o6settings: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "EN not grey"                          's/k ? 0 : MV_UI_OFF, PX + 140/0, PX + 140/'
mutant "a keymap's bit one over"              's/cfg.keymaps | 1u << k : cfg.keymaps \& ~(1u << k)/cfg.keymaps | 1u << (k + 1) : cfg.keymaps \& ~(1u << (k + 1))/'
mutant "the switch always Ctrl + Shift"       's/{ cfg.keysw = (uint32_t)k; apply(); }/{ cfg.keysw = 0; apply(); }/'
mutant "the languages swapped"                's/lang_id\[\] = { "ru", "en",/lang_id[] = { "en", "ru",/'
mutant "the joke languages swapped"           's/"uk", "ol", "zm" }/"uk", "zm", "ol" }/'
mutant "the zone not taken"                   's/cfg.tz = zone\[a.value\];/(void)0;/'
mutant "Установить: the offset added"         's/mv_clock_set(t - mv_tz_offset(t))/mv_clock_set(t + mv_tz_offset(t))/'
mutant "the fields edited still run"          's/			editing = 1;/			(void)0;/'
mutant "31 февраля kept"                      's/if (mv_ui_get(u, day_n) > n) mv_ui_set/if (0) mv_ui_set/'
mutant "the fields in UTC"                    's/return t + mv_tz_offset(t); }/return t; }/'
mutant "a zone's city an hour off"            's/city\[s \/ 3600 + 12\]/city[s \/ 3600 + 11]/'
mutant "the clock always UTC"                 's/cfg.rtc = k ? MV_RTC_UTC : MV_RTC_LOCAL;/cfg.rtc = MV_RTC_UTC;/'
mutant "the zone's note in UTC too"           's/mv_ui_show(u, tz_note, !utc);/mv_ui_show(u, tz_note, 1);/'
mutant "no network: the button on"            's/mv_ui_enable(u, nt_b, st == 1 || st == 3);/mv_ui_enable(u, nt_b, 1);/'
mutant "no page title"                        's/	mv_text(s, b13, PX, 30, TT(ptitle\[page\])/	if (0) mv_text(s, b13, PX, 30, TT(ptitle[page])/'
mutant "no catalog (English)"                 's/l10n_cat = mv_cat_open("settings");/l10n_cat = 0;/'
mutant "EN's title the keymap's own"         's/if (k) mv_keymap_title(/if (1) mv_keymap_title(/'
mutant "the side list does not switch"        's/{ if (a.value >= 0 \&\& a.value < npg) show(pg\[a.value\]); continue; }/{ continue; }/'
mutant "the clock fields never run"           's/{ shown_t = mv_clock(); time_show(); }/{ shown_t = mv_clock(); }/'
mutant "Звук shown without snd"                's/int has_snd = mv_snd_get(\&sc) == 0;/int has_snd = 1; (void)mv_snd_get(\&sc);/'
mutant "about: the first page"                   's/	int p0 = argc > 1 \&\& !strcmp(argv\[1\], "about") ? P_ABOUT/	int p0 = 0 ? P_ABOUT/'
n_os=0
os_mutant() {   # $1 = what, $2 = sed script on os/wm/wm.c: the kernel test relinked with it
	mut_gate "$SDK/os/wm/wm.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$SDK/os/wm/wm.c" > "$T/wm.c"
	cmp -s "$SDK/os/wm/wm.c" "$T/wm.c" && { echo "o6settings: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$SDK/os/wm" $KCFLAGS -Wno-error -w -I"$SDK/os/kernel" -c -o "$T/wm.o" "$T/wm.c" || { echo "o6settings: mutation '$1' does not build"; exit 1; }
	local objs="" o
	for o in $OBJS; do if [ "$(basename "$o")" = wm.o ]; then objs="$objs $T/wm.o"; else objs="$objs $o"; fi; done
	$LDCMD -o "$T/k.elf" $objs $LIBS
	python3 "$SDK/tools/mkmvx.py" "$T/k.elf" "$T/k.mvx" --cross "$CROSS" > /dev/null
	local keep=$TEST; TEST=$T/k.mvx
	if passes "$APP"; then TEST=$keep; echo "o6settings: mutation '$1' NOT caught"; exit 1; fi
	TEST=$keep; n=$((n + 1))
}
os_mutant "wm: its catalog never read again"   's/if (l10n_ok \&\& __mv_locale_gen == l10n_gen) return;/if (l10n_ok) return;/'
os_mutant "wm: the names not in the language" 's/if (mv_proc_path(p, path, sizeof path) >= 0) mvx2_local_name(path, out, n);/(void)path;/'
os_mutant "wm: the names' ring not emptied"   's/nln = lnext = 0;/nln = 0;/'
os_mutant "wm's clock without the zone"       's/return t + mv_tz_offset(t); }   \/\* local: the zone/return t; }   \/* local: the zone/'
echo "o6settings: $n mutants caught"
