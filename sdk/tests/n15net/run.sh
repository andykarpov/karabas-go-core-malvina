#!/bin/bash
# Н1.5 n15net: «Настройки» — Сеть (sketch n15-net.png) with the net task and the emulator's ESP8266 and ZiFi32
# (tests/n15net/netsetmain.c): mode main (the page, the dialog: scan, password dots, no copy, «показать», a wrong
# password, joined, «Отключить»), mode none (no ZiFi32). Frames against ref/ (n15check.py; N15_UPDATE=1
# N15_NO_MUTANTS=1 make n15net: written, after a look), then the same against broken sources of Settings and ui.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Settings.mvx> <settings rebuild> <cross> "<kernel cflags>" "<ld>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; CROSS=$6; KCFLAGS=$7; LDCMD=$8; OBJS=$9; LIBS=${10}
UPDATE=${N15_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC

passes() {   # $1 = Settings.mvx, $2 = mode, $3 = the kernel test (default: as built)
	rm -f -- "$T"/*_000.png "$O4/n15_check_$2.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	echo "$2" > "$T/mode.txt"
	mcopy -o -i "$T/disk.img" "$T/mode.txt" ::mode.txt
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Settings.mvx
	local z="--zifi --zifi-net simnet --zifi-log $O4/n15_zifi_$2.log"
	[ "$2" = none ] && z=""
	(cd "$T" && timeout "${O4_TIMEOUT:-180}" "$EMU" --load "${3:-$TEST}" --disk "$T/disk.img" --frames 9000 --quiet --debug-fifo 8 \
		--esp-net simnet $z --esp-log "$O4/n15_esp_$2.log" > "$O4/n15_out_$2.txt" 2>&1) || true
	local o=$O4/n15_out_$2.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^N15NET END' "$o")" = 1 ] \
		&& grep -qx 'N15NET END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/n15check.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/n15_check_$2.txt" 2>&1
}
for m in main none; do
	passes "$APP" $m || { grep -v ' ok$' "$O4/n15_out_$m.txt" | grep -v '^EMU ' | tail -30; cat "$O4/n15_check_$m.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/n15_fail"; mkdir -p "$O4/n15_fail"; cp "$T"/*.png "$O4/n15_fail/" 2>/dev/null || true; echo "n15net: FAILED ($m; frames: $O4/n15_fail)"; exit 1; }
	echo "n15net: $m: $(grep -c ' ok$' "$O4/n15_out_$m.txt") checks ok; $(sed 's/^n15check: //' "$O4/n15_check_$m.txt")"
	for f in "$T"/s*_000.png; do cp "$f" "$O4/n15_$(basename "$f" _000.png).png"; done
done
echo "n15net: frames to look at: $O4/n15_s1.png .. s6.png"

[ -n "$N15_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on apps/settings/settings.c, $3 = the mode that must fail
	mut_gate "$SDK/apps/settings/settings.c" || return 0
	sed "$2" "$SDK/apps/settings/settings.c" > "$T/settings.c"
	cmp -s "$SDK/apps/settings/settings.c" "$T/settings.c" && { echo "n15net: mutation '$1' changed nothing"; exit 1; }
	$REBUILD SET_SRC="$T/settings.c" SET_OUT="$T/m" > /dev/null 2>&1 || { echo "n15net: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx" "${3:-main}"; then echo "n15net: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "«показать» does nothing"                 's/mv_ui_secret(du, pwd, !a.value); continue;/continue;/' main
mutant "the password not sent"                    's/if (w_ap\[k\].secure) mv_ui_text_get(du, pwd, w_pwd, sizeof w_pwd);/(void)0;/' main
mutant "a wrong password: no error"               's/d_say(r == MV_EACCES || r == MV_ENOENT ? T(157/d_say(r == 12345 ? T(157/' main
mutant "joined: the dialog stays"                 's/if (r == 0) { joined = 1; break; }/if (r == 0) joined = 1;/' main
mutant "the page never refreshed"                 's/if (page == P_NET \&\& mv_time_us() - ns_at >= 2000000) net_show();/(void)0;/' main
mutant "Отключить does nothing"                   's/if (work(W_LEAVE, a.id == nm_leave\[1\]) == 0)/if (0)/' main
mutant "the modules swapped"                      's/choose(a.id == nm_pick\[1\]);/choose(a.id == nm_pick[0]);/' main
mutant "the signal bars wrong"                    's/int lv = w_ap\[k\].rssi >= -55 ? 4/int lv = w_ap[k].rssi >= -35 ? 4/' main
mutant "no lock on a secured network"             's/(w_ap\[k\].secure ? 5 : 0) + lv/lv/' main
mutant "no module: not said"                      's/if (!there) snprintf(b, sizeof b, "%s", ns_ok ? T(137, "Not on this board")/if (!there) snprintf(b, sizeof b, "%s", ns_ok ? T(140, "Not connected")/' none
mutant "no ZiFi32: no note"                       's/if (ns_ok \&\& !(ns.modules >> MV_NET_ESP32 \& 1)) snprintf(b, sizeof b, "%s", T(143/if (0) snprintf(b, sizeof b, "%s", T(143/' none
mutant "a secured network: the password field off"   's/mv_ui_enable(du, pwd, sel >= 0 \&\& w_ap\[sel\].secure);/mv_ui_enable(du, pwd, 0);/' main
mutant "«Взять время»: the zone not added"         's/r = mv_clock_set(t + (local ? cfg.tz : 0));/r = mv_clock_set(t);/' main
mutant "«Взять время» does nothing"               's/else if (work(W_TIME, 0) == 0) { nt_pending = 1; nt_show(2); }/else (void)0;/' main
mutant "«Взять время»: the answer dropped"        's/if (w_op == W_TIME \&\& nt_pending) { nt_pending = 0; nt_got(w_res, w_time); }/(void)0;/' main
mutant "«Взять время»: the line not set"          's/^\tnt_show(3);/\tnt_show(1);/' main
umutant() {   # $1 = what, $2 = sed script on os/ui/ui.c: the kernel test relinked with it
	local src=$SDK/os/ui/ui.c
	mut_gate "$src" || return 0
	sed "$2" "$src" > "$T/ui.c"
	cmp -s "$src" "$T/ui.c" && { echo "n15net: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$SDK/os/ui" $KCFLAGS -Wno-error -w -I"$SDK/os/kernel" -c -o "$T/ui.o" "$T/ui.c"
	local objs="" o
	for o in $OBJS; do [ "$(basename "$o")" = ui.o ] && objs="$objs $T/ui.o" || objs="$objs $o"; done
	$LDCMD -o "$T/k.elf" $objs $LIBS
	python3 "$SDK/tools/mkmvx.py" "$T/k.elf" "$T/k.mvx" --cross "$CROSS" > /dev/null
	if passes "$APP" main "$T/k.mvx"; then echo "n15net: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
umutant "the password shown as letters"          's|if (e->flags \& MV_UI_SECRET) {          /\* OS-API 78: a • per character \*/|if (0) {|'
umutant "the cursor after the letters' width"      's|#define FW(u, e, len) ((e)->flags \& MV_UI_SECRET ? |#define FW(u, e, len) (0 ? |'
umutant "a list without its icons"                's|int ic = e->ricon \&\& e->icons;          /\* OS-API 78|int ic = 0;          /* OS-API 78|'
echo "n15net: $n mutants caught"
