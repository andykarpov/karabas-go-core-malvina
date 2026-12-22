#!/bin/bash
# О41 o41weather: apps/weather/wxcore.h on the PC (wxhost.c), then the top bar's weather (wxmain.c) in the emulator on the
# fonts' disk in Russian, the dark theme, with weather.mvx, its pictures and Settings.mvx, against wxsrv.py on this PC (the
# ESP8266's sockets); the frames against ref/ (wxcheck.py; O41_UPDATE=1 MUTANTS=0 make o41weather: written, after a look),
# the requests wxsrv.py got; then the same against broken sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>" <settings.mvx> <weather.mvx> "<settings rebuild>"
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7; SET=$8; WXC=$9; SETRE=${10}
UPDATE=${O41_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
OS=$SDK/os
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

host() {   # $1 = wxcore.h's folder
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$1" -o "$T/wxhost" "$HERE/wxhost.c" 2> "$T/cc.log" \
		&& timeout 30 "$T/wxhost" > "$T/host.txt" 2>&1
}
host "$SDK/apps/weather" || { cat "$T/cc.log" "$T/host.txt"; echo "o41weather: FAILED (wxhost)"; exit 1; }
echo "o41weather: wxcore: $(grep -c ' ok$' "$T/host.txt") checks ok"

D=$T/disk0.img
cp "$O4/font.img" "$D"
L10N_LANGS="ru" "$SDK/tests/l10n/add_ru.sh" "$D"
mmd -i "$D" ::Programs ::System/Bin ::System/Weather 2>/dev/null || true
mcopy -o -i "$D" "$SET" ::Programs/Settings.mvx
python3 "$SDK/tools/mkicons.py" "$OS/wm/wxicons.png" --raw "$T/icons.wxi"
mcopy -o -i "$D" "$T/icons.wxi" ::System/Weather/icons.wxi
printf 'theme = dark\n' | mcopy -o -i "$D" - ::System/Settings/look.cfg

passes() {   # $1 = the kernel test .mvx, $2 = weather.mvx, $3 = Settings.mvx
	local o=$O4/wx41_out.txt
	[ -n "$SRV" ] && kill "$SRV" 2>/dev/null && wait "$SRV" 2>/dev/null || true
	rm -f -- "$T"/*_000.png "$T/port.txt" "$O4/wx41_check.txt"
	python3 -u "$HERE/wxsrv.py" "$O4/wx41_srv.log" > "$T/port.txt" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/port.txt" ] && break; sleep 0.05; done
	cp "$D" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/port.txt" ::port.txt
	mcopy -o -i "$T/disk.img" "$2" ::System/Bin/weather.mvx
	mcopy -o -i "$T/disk.img" "$3" ::Programs/Settings.mvx
	(cd "$T" && timeout "${O41_TIMEOUT:-300}" "$EMU" --load "$1" --disk "$T/disk.img" --rtc "2026-12-22 18:01:15" --esp-net simnet \
		--frames 12000 --quiet --debug-fifo 8 > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O41WEATHER END' "$o")" = 1 ] \
		&& grep -qx 'O41WEATHER END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& grep -qx '> /api/malvina/weather?l=ru' "$O4/wx41_srv.log" \
		&& grep -qx '> /api/malvina/weather?l=ru&lat=12.3456&lon=65.4321' "$O4/wx41_srv.log" \
		&& grep -qx '> /api/malvina/place?l=ru&q=tri' "$O4/wx41_srv.log" \
		&& python3 "$HERE/wxcheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/wx41_check.txt" 2>&1
}
passes "$O4/o41weather.mvx" "$WXC" "$SET" || { grep -v ' ok$' "$O4/wx41_out.txt" | grep -v '^EMU ' | tail -30; cat "$O4/wx41_srv.log" "$O4/wx41_check.txt" 2>/dev/null || true
	rm -rf -- "${O4:?}/wx41_fail"; mkdir -p "$O4/wx41_fail"; cp "$T"/*.png "$O4/wx41_fail/" 2>/dev/null || true; echo "o41weather: FAILED (frames: $O4/wx41_fail)"; exit 1; }
echo "o41weather: $(grep -c ' ok$' "$O4/wx41_out.txt") checks ok; $(sed 's/^wxcheck: //' "$O4/wx41_check.txt")"
for k in w1 w2 s1 s2 s3; do cp "$T/${k}_000.png" "$O4/wx41_$k.png"; done
echo "o41weather: frames to look at: $O4/wx41_w1.png .. wx41_s3.png"

[ -n "$O41_NO_MUTANTS" ] && exit 0
n=0
hmutant() {   # $1 = what, $2 = sed script on apps/weather/wxcore.h: wxhost must fail
	mut_gate "$SDK/apps/weather/wxcore.h" || return 0
	mkdir -p "$T/h"
	sed "$2" "$SDK/apps/weather/wxcore.h" > "$T/h/wxcore.h"
	cmp -s "$SDK/apps/weather/wxcore.h" "$T/h/wxcore.h" && { echo "o41weather: mutation '$1' changed nothing"; exit 1; }
	if host "$T/h"; then echo "o41weather: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
wmutant() {   # $1 = what, $2 = sed script on os/wm/wxbar.h (wm.c built again with it)
	mut_gate "$OS/wm/wxbar.h" || return 0
	sed "$2" "$OS/wm/wxbar.h" > "$T/wxbar.h"
	cmp -s "$OS/wm/wxbar.h" "$T/wxbar.h" && { echo "o41weather: mutation '$1' changed nothing"; exit 1; }
	cp "$OS/wm/wm.c" "$T/wm.c"
	${CROSS}gcc -I"$OS/wm" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/wm.o" "$T/wm.c"
	local objs="" o
	for o in $OBJS; do if [ "$(basename "$o")" = wm.o ]; then objs="$objs $T/wm.o"; else objs="$objs $o"; fi; done
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$SDK/tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if MALVINA_EMU_STOP_WRONG=1 O41_TIMEOUT=200 passes "$T/m.mvx" "$WXC" "$SET"; then echo "o41weather: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
smutant() {   # $1 = what, $2 = sed script on apps/settings/settings.c
	mut_gate "$SDK/apps/settings/settings.c" || return 0
	sed "$2" "$SDK/apps/settings/settings.c" > "$T/settings.c"
	cmp -s "$SDK/apps/settings/settings.c" "$T/settings.c" && { echo "o41weather: mutation '$1' changed nothing"; exit 1; }
	$SETRE SET_SRC="$T/settings.c" SET_OUT="$T/s" > /dev/null 2>&1 || { echo "o41weather: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 O41_TIMEOUT=200 passes "$O4/o41weather.mvx" "$WXC" "$T/s.mvx"; then echo "o41weather: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
hmutant "a day's month not checked"           's/if (d->m < 1 || d->m > 12 || d->d < 1 || d->d > 31) { p = e + 1; continue; }/(void)0;/'
hmutant "°F without the 32"                   's/t10 = t10 \* 9 \/ 5 + 320;/t10 = t10 * 9 \/ 5;/'
hmutant "the minus lost"                      's/if (d < 0) { \*o++ = (char)0xE2;/if (0) { *o++ = (char)0xE2;/'
hmutant "a place without its detail dropped"  's/if (nf == 4 || nf == 5) {/if (nf == 5) {/'
hmutant "a chosen place without lon kept"     's/\t\tc->set = 0;             \/\* a chosen place/\t\t(void)0;             \/* a chosen place/'
hmutant "night icons by day"                  's/if (code <= 1) return day ? WX_CLEAR : WX_CLEAR_N;/if (code <= 1) return WX_CLEAR_N;/'
hmutant "control bytes kept"                  "s/d\[k\] = (uint8_t)s\[k\] < 32 || s\[k\] == 127 ? ' ' : s\[k\];/d[k] = s[k];/"
wmutant "the mark never shown"                's/wx_ok = wxc.show \&\& wxd.ok/wx_ok = 0 \&\& wxd.ok/'
wmutant "a click on the mark opens nothing"   's/if (mopen || sw_on || !wx_ok) return;/return;/'
wmutant "the mark again keeps it open"        's/if (!in \&\& (!wx_hit(cx, cy) || !mfresh)) menu_close();/if (!in \&\& !wx_hit(cx, cy)) menu_close();/'
wmutant "a broken weather.txt clears it"      's/if (n \&\& wx_parse(b, (size_t)n, \&w)) wxd = w;/if (n) wx_parse(b, (size_t)n, \&wxd);/'
wmutant "none while renamed: cleared"         's/if (n \&\& wx_parse(b, (size_t)n, \&w)) wxd = w;/if (n \&\& wx_parse(b, (size_t)n, \&w)) wxd = w; else if (!n) memset(\&wxd, 0, sizeof wxd);/'
wmutant "the pictures never shown"            's/\t\t\twx_pics_st = 2;/\t\t\twx_pics_st = 3;/'
wmutant "an old forecast stays"               's/if (now - tick >= 1000000) { tick = now; wx_layout(); }/(void)tick;/'
wmutant "a new place not asked for"           's/if (s != wx_sig) { wx_sig = s; force = 1;/if (s != wx_sig) { wx_sig = s;/'
wmutant "°F not followed"                     's/wx_deg_str(wx_temp, wxd.t10, wxc.units_f, 0);/wx_deg_str(wx_temp, wxd.t10, 0, 0);/'
wmutant "asked again and again"               's/if (!force \&\& wxd.fetched > 0 \&\& age >= 0 \&\& age < __mv_wm_wx_again_s) { next = now + 1000000; return; }/(void)age;/'
smutant "the place's point not written"       's/snprintf(wxs.lat, sizeof wxs.lat, "%s", p->lat);/(void)0;/'
smutant "the server line dropped"             's/wxs.lat, wxs.lon, wxs.name, wxs.units_f ? "f" : "c", wx_server_line);/wxs.lat, wxs.lon, wxs.name, wxs.units_f ? "f" : "c", "");/'
smutant "°F not saved"                        's/wxs.units_f = a->id == wx_f_r; wx_save();/wxs.units_f = a->id == wx_f_r;/'
echo "o41weather: $n mutants caught"
