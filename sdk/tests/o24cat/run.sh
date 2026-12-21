#!/bin/bash
# О24 o24cat: Catalog.mvx in the emulator (catmain.c) with a made-up server (srv.py) and a card: the first catalogue, an
# install, updates, removals, a damaged file, a lost connection, a wrong signature, an older catalogue, a running
# program, the daily check; without a card; a newer system (О31); «Обновить всё» over failures (queue); another address (mirror). The whole screen against ref/ (O24_UPDATE=1 MUTANTS=0: written, after a look).
#   run.sh <build dir> <emulator> <kernel test> <Catalog.mvx> "<its rebuild>" <fonts image> <card image> <key.pem> <m1> <m2>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; FONTS=$6; CARD=$7; KEY=$8; M1=$9; M2=${10}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
PIDS=
trap 'for p in $PIDS; do kill "$p" 2>/dev/null; done; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC
python3 "$HERE/mkpk.py" "$T" "$KEY" "$SDK/apps" "$M1" "$M2"
cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System ::System/Settings 2>/dev/null || true
"$SDK/tests/l10n/add_ru.sh" "$T/base.img"
mcopy -o -i "$T/base.img" "$T/packages.txt" ::System/packages.txt
mcopy -i "$T/base.img" "$T/w.dat" ::w.dat
mcopy -i "$T/base.img" "$M1" ::m1.mvx; mcopy -i "$T/base.img" "$M2" ::m2.mvx
for f in Paint IRC Chess Nardy Audius; do mcopy -i "$T/base.img" "$M1" "::Programs/$f.mvx"; done
passes() {   # $1 = Catalog.mvx, $2 = the mode, $3 = the folder to work in
	local d=$3; mkdir "$d"
	python3 "$HERE/srv.py" "$T/www" "$d/port.txt" "$d/srv.log" & local s=$!; PIDS="$PIDS $s"
	for _ in $(seq 100); do [ -s "$d/port.txt" ] && break; sleep 0.05; done
	cp "$T/base.img" "$d/disk.img"; cp "$CARD" "$d/sd2.img"; echo "$2" > "$d/mode.txt"
	mcopy -i "$d/disk.img" "$d/mode.txt" "$d/port.txt" ::
	mcopy -i "$d/disk.img" "$1" ::Programs/Catalog.mvx
	[ "$2" != system ] || { mcopy -o -i "$d/disk.img" "$T/kernel.old" ::AUTORUN.MVX; mcopy -i "$d/disk.img" "$T/kernel.old" "$T/kernel.new" ::   # О31
		printf 'ver 26122108\nshow 0.10.1\n' | mcopy -o -i "$d/disk.img" - ::System/version.txt; }
	local card=$d/sd2.img; [ "$2" != nocard ] || card=none
	(cd "$d" && timeout "${O24_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk disk.img --sd2 "$card" --frames 40000 --quiet --debug-fifo 8 \
		--esp-net simnet --esp-log esp.log > out.txt 2>&1) || true
	kill $s 2>/dev/null || true; wait $s 2>/dev/null || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$d/out.txt" && grep -qx 'O24CAT END 0 WRONG' "$d/out.txt" || return 1
	[ "$2" != main ] || [ "$(grep -c '^/cut/files' "$d/srv.log")" = 3 ] || { echo "srv.log: not 3 files asked of /cut/" >> "$d/out.txt"; return 1; }   # the first of the three stayed from /bad/
	[ "$2" != main ] || [ "$(grep -c '^/next/files' "$d/srv.log")" = 2 ] || { echo "srv.log: not 2 files asked of /next/ (a changed one, a new one)" >> "$d/out.txt"; return 1; }   # О31
	[ "$2" != queue ] || { [ "$(grep -c '^/gone/files' "$d/srv.log")" = 3 ] && [ "$(grep -c '^/many/files' "$d/srv.log")" = 8 ]; } || { echo "srv.log: not the icons and 2 files asked of /gone/, not 8 of /many/ (three of them again)" >> "$d/out.txt"; return 1; }
	[ "$2" != mirror ] || [ "$(grep -c '^/behind/files' "$d/srv.log")" = 3 ] || { echo "srv.log: not 3 files asked of /behind/ (one, then two updates: none twice)" >> "$d/out.txt"; return 1; }
	[ -n "$LOOKLESS" ] || python3 "$HERE/shots.py" "$d/out.txt" "$d" "$HERE/ref" ${O24_UPDATE:+--update} > "$d/shots.txt" 2>&1
}
for m in main nocard system queue; do passes "$APP" $m "$T/$m" & eval "P_$m=\$!"; done
R_mirror=0; R_main=0; R_nocard=0; R_system=0; R_queue=0
wait $P_main || R_main=$?; wait $P_nocard || R_nocard=$?; wait $P_system || R_system=$?; wait $P_queue || R_queue=$?
passes "$APP" mirror "$T/mirror" & wait $! || R_mirror=$?       # О32: after them, not five at a time
for m in main nocard system queue mirror; do
	for f in "$T/$m"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/o24_$(basename "$f" _000.png).png"; done
	cp "$T/$m/out.txt" "$O4/o24_out_$m.txt"; cp "$T/$m/srv.log" "$O4/o24_srv_$m.log" 2>/dev/null || true
done
for m in main nocard system queue mirror; do
	eval "r=\$R_$m"
	[ $r = 0 ] || { grep 'WRONG\|PANIC\|CRASH\|srv.log' "$T/$m/out.txt" | head -30; tail -3 "$T/$m/out.txt"; cat "$T/$m/shots.txt" 2>/dev/null; echo "o24cat: FAILED ($m; frames: $O4/o24_*.png)"; exit 1; }
	echo "o24cat: $m: $(grep -c ' ok$' "$T/$m/out.txt") checks ok; $(cat "$T/$m/shots.txt")"
done
. "$HERE/mutants.sh"
