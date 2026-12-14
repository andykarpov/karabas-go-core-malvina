#!/bin/bash
# Н3.3 n33audius: Audius.mvx in the emulator against srv.py (a made-up Audius API on this PC): modes main (the
# popular, a track played, the search, the genres, the artist, full screen), nonet (not joined), none (no ZiFi32);
# the whole screen's frames to look at in <build dir>/n33_*.png.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Audius.mvx> <fonts image>
set -e
O4=$1; EMU=$2; TEST=$3; APP=$4; FONTS=$5
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC
python3 "$HERE/srv.py" "$T/port.txt" "$T/srv.log" &
SRV=$!
for k in $(seq 100); do [ -s "$T/port.txt" ] && break; sleep 0.05; done
[ -s "$T/port.txt" ] || { echo "n33audius: FAILED (srv.py did not start)"; exit 1; }
cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System ::System/Settings 2>/dev/null || true
mcopy -i "$T/base.img" "$T/port.txt" ::api.txt
mcopy -i "$T/base.img" "$APP" ::Programs/Audius.mvx
for m in main nonet none; do
	o=$O4/n33_out_$m.txt
	case $m in main) z="--zifi --zifi-state 1";; nonet) z="--zifi --zifi-state 2";; *) z="";; esac
	cp "$T/base.img" "$T/disk.img"
	echo "$m" > "$T/mode.txt"
	mcopy -i "$T/disk.img" "$T/mode.txt" ::
	rm -f -- "$T"/*_000.png
	s=$SECONDS
	(cd "$T" && timeout "${N33_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 40000 --quiet --debug-fifo 8 \
		$z --zifi-log "$O4/n33_zifi_$m.log" > "$o" 2>&1) || true
	if grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" || ! grep -qx 'N33AUDIUS END 0 WRONG' "$o"; then
		grep -v ' ok$' "$o" | grep -v '^EMU ' | tail -30
		echo "n33audius: FAILED ($m)"; exit 1
	fi
	for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/n33_$(basename "$f" _000.png).png"; done
	echo "n33audius: $m: $(grep -c ' ok$' "$o") checks ok ($((SECONDS - s)) s)"
done
cp "$T/srv.log" "$O4/n33_srv.log"
echo "n33audius: frames to look at: $O4/n33_*.png"
