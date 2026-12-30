#!/bin/bash
# О70 o70share: sharecore.c on the PC (core.sh), then Share.mvx in the emulator (sharemain.c) with the real server's source as the ZiFi32's
# module (host.cpp) and smbclient (client.py); then what is on the card, by fsck.fat and mtools. Frames against ref/ (o65news/newscheck.py's
# way; O70_UPDATE=1 make o70share: written, after a look).
#   run.sh <build dir> <emulator> "<share rebuild>" <fonts image> <SD2 image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1 EMU=$2 REBUILD=$3 FONTS=$4 SD2=$5
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/share/sharecore.c PROG=$SDK/apps/share/share.c HOST=$O4/o70smbhost
UPDATE=${O70_UPDATE:+--update}
export MTOOLS_SKIP_CHECK=1 TZ=UTC LC_ALL=C.UTF-8
T=$(mktemp -d)
SRV= EM=
trap 'for p in $SRV $EM; do kill "$p" 2>/dev/null; done; rm -r -- "${T:?}"' EXIT
echo "o70share: core: $("$HERE/core.sh" "$CORE" "$HOST")" || exit 1
cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true
mcopy -o -i "$T/base.img" "$SDK/apps/share/ru.cat" ::System/Locale/ru/share.cat
mkdir "$T/card"
python3 "$HERE/mkcard.py" "$T/card" 19800       # the board's clock in local time, UTC+5:30
printf 'lang = ru\nrtc = local\ntz = +05:30\n' > "$T/locale.cfg"
mcopy -o -i "$T/base.img" "$T/locale.cfg" ::System/Settings/locale.cfg
cp "$SD2" "$T/sd2base.img"
mdel -i "$T/sd2base.img@@1M" '::*' 2>/dev/null || true
mdeltree -i "$T/sd2base.img@@1M" '::*' 2>/dev/null || true
mcopy -s -m -i "$T/sd2base.img@@1M" "$T/card/"* ::
mmd -i "$T/sd2base.img@@1M" ::malvina ::malvina/Settings
passes() {   # $1 = Share.mvx, $2 = mode
	local m=$2 o=$O4/o70_out_$2.txt net="--zifi --zifi-state 2 --zifi-module $T/sock" port=$((20000 + $$ % 12000)) c=0
	rm -rf -- "$T"/*_000.png "$O4/o70_check_$m.txt" "$T/sock" "$T/ready" "$T/work" "$T/done.flg"
	cp "$T/base.img" "$T/disk.img"
	cp "$T/sd2base.img" "$T/sd2.img"
	echo "$m" > "$T/mode.txt"
	mcopy -o -i "$T/disk.img" "$T/mode.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Share.mvx
	[ $m != none ] || net="--esp-net simnet"
	[ $m != left ] || net="--zifi --zifi-net nowhere"
	"$HOST" "$T/sock" $port "$O4/o70_host.log" > "$T/ready" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ready" ] && break; sleep 0.05; done
	(cd "$T" && exec timeout "${O70_TIMEOUT:-400}" "$EMU" --load "$O4/o70share.mvx" --disk "$T/disk.img" --sd2 "$T/sd2.img" --frames 120000 --quiet --debug-fifo 8 \
		--rtc "2026-12-28 12:00:00" $net > "$o" 2>&1) &
	EM=$!
	if [ $m = ok ]; then
		while kill -0 $EM 2>/dev/null && ! grep -q '^O70 READY' "$o"; do sleep 0.1; done
		mkdir "$T/work"
		timeout 300 python3 "$HERE/client.py" $port "$T/work" - > "$O4/o70_client.txt" 2>&1 || c=1
		(cd "$T/work" && echo ok > done.flg && smbclient //127.0.0.1/SD2 -p $port -N -m SMB3 -t 60 -s smb.conf -c 'put done.flg' > /dev/null 2>&1) || c=1
		[ $c = 0 ] || [ -z "$MUTANT" ] || kill $EM 2>/dev/null || true
	fi
	wait $EM 2>/dev/null || true
	EM=
	kill "$SRV"; wait "$SRV" 2>/dev/null || true
	SRV=
	[ $c = 0 ] || return 1
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx "O70SHARE $m END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o" || return 1
	if [ $m = ok ]; then
		! grep -q '^BAD\|^TIMEOUT\|^BUSY' "$O4/o70_host.log" || { echo "o70share: the server waited too long" >> "$o"; return 1; }
		[ "$(grep -c '^STOP$' "$O4/o70_host.log") $(grep -c '^END ' "$O4/o70_host.log")" = "3 3" ] || return 1
		python3 "$HERE/lookcard.py" "$T/sd2.img" "$T/card" >> "$o" 2>&1 || return 1
	fi
	grep -v '^O70SHOT x' "$o" | sed 's/^O70SHOT/O65SHOT/' > "$T/shots.txt"
	python3 "$HERE/../o65news/newscheck.py" "$T/shots.txt" "$T" "$HERE/ref" $UPDATE > "$O4/o70_check_$m.txt" 2>&1
}
for m in none left ok; do
	s=$SECONDS
	passes "$O4/share.mvx" $m && r=0 || r=1
	rm -rf -- "${O4:?}/o70_shots_$m"; mkdir -p "$O4/o70_shots_$m"; cp "$T"/*_000.png "$O4/o70_shots_$m/" 2>/dev/null || true
	[ $r = 0 ] || { grep -v ' ok$' "$O4/o70_out_$m.txt" | grep -v '^EMU ' | tail -30; [ $m != ok ] || cat "$O4/o70_client.txt"; cat "$O4/o70_check_$m.txt" 2>/dev/null || true
		echo "o70share: FAILED ($m; frames: $O4/o70_shots_$m)"; exit 1; }
	echo "o70share: $m: $(grep -c ' ok$' "$O4/o70_out_$m.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^newscheck: //' "$O4/o70_check_$m.txt")"
done

n=0
broken() {   # $1 = what, $2 = sed script, $3 = the source: into $T/m.c
	sed "$2" "$3" > "$T/m.c"
	cmp -s "$3" "$T/m.c" && { echo "o70share: mutation '$1' changed nothing"; exit 1; }
	n=$((n + 1))
}
cmutant() {
	mut_gate "$CORE" || return 0
	broken "$1" "$2" "$CORE"
	CORE_W=-w "$HERE/core.sh" "$T/m.c" "$HOST" > "$T/m.txt" 2>&1 && { echo "o70share: mutation '$1' NOT caught"; exit 1; }
	grep -q 'FAILED' "$T/m.txt" || { cat "$T/m.txt"; echo "o70share: mutation '$1' does not build"; exit 1; }
	return 0
}
mutant() {   # of share.c, in the emulator
	mut_gate "$PROG" || return 0
	broken "$1" "$2" "$PROG"
	$REBUILD SHARE_SRC="$T/m.c" SHARE_OUT="$T/m" > "$T/m.txt" 2>&1 || { cat "$T/m.txt"; echo "o70share: mutation '$1' does not build"; exit 1; }
	MUTANT=1 UPDATE= MALVINA_EMU_STOP_WRONG=1 O70_TIMEOUT=120 passes "$T/m.mvx" ok && { echo "o70share: mutation '$1' NOT caught"; exit 1; }
	return 0
}
. "$HERE/mutants.sh"
[ $n = 0 ] || echo "o70share: $n mutations caught"
