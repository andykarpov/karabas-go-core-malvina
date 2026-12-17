#!/bin/bash
# О18 o18shots: Malvina Code's frames (tests/o18mcode/shotmain.c) on the board's image (tests/o6demo/mk_o6_img.sh), in
# Russian (the image as it is) and in English (no locale.cfg) -> <build dir>/<lang>/*.png, cut to the Terminal's window.
# The frames against ref/<lang>/ (the emulator is deterministic: the seed, the frames' times; O18SHOTS_UPDATE=1 make
# o18shots: written, after a look). Not in make check (it makes the board's image again).
#   shots.sh <build dir> <emulator> <o18shots.mvx> <board image>
# О18.2: the online frames (c8, c9) ask fakesrv.py on this PC through the emulated ZiFi32 (its URL in /disk/url.txt);
# a third pass, ru-esp: without the ZiFi32, through the ESP8266's sockets: the same frames as ru (О19: but the local
# ones, c10-c12: their times differ, the emulated ESP8266 takes clocks).
set -e
OUT=$1; EMU=$2; TEST=$3; IMG=$4
export MTOOLS_SKIP_CHECK=1
HERE=$(cd "$(dirname "$0")" && pwd)
for P in ru en ru-esp; do
	L=${P%-esp}
	T=$(mktemp -d)
	coproc SRV { exec python3 "$HERE/fakesrv.py" "$T/srv.log" 18018; }   # a port of its own: the same frames
	read -r PORT <&"${SRV[0]}"
	cp "$IMG" "$T/disk.img"
	[ "$L" = en ] && mdel -i "$T/disk.img" ::System/Settings/locale.cfg
	printf 'http://127.0.0.1:%s/api/malvina/code' "$PORT" > "$T/url.txt"
	mcopy -i "$T/disk.img" "$T/url.txt" ::
	mcopy -i "$T/disk.img" "$HERE/../../llm/code.mvl" ::System/Bin/code.mvl   # О19: its own model (as mkrelease.sh)
	(cd "$T" && timeout "${O18_TIMEOUT:-600}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 30000 --quiet --debug-fifo 8 \
		$([ "$P" = ru-esp ] && echo --esp-log "$OUT/esp.log" || echo --zifi --zifi-state 1 --zifi-log "$OUT/zifi_$L.log") > "$OUT/shots_$P.txt" 2>&1) || true
	kill "$SRV_PID"; wait "$SRV_PID" 2>/dev/null || true
	o=$OUT/shots_$P.txt
	n=$(grep -c '^MCODESHOT ' "$o" || true)
	if grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|not typed' "$o" || ! grep -qx 'O18SHOTS END 0 WRONG' "$o" \
		|| ! grep -qx "MCODELANG $L" "$o" || [ "$(ls "$T"/*_000.png 2>/dev/null | wc -l)" != "$n" ]; then
		grep -v ' ok$' "$o" | grep -v '^EMU ' | tail -30; rm -r -- "${T:?}"; echo "o18shots $P: FAILED"; exit 1
	fi
	mkdir -p "$OUT/$P"
	for f in "$T"/*_000.png; do cp "$f" "$OUT/$P/$(basename "${f%_000.png}").png"; done
	grep '^MCODECROP ' "$o" | while read -r _ nm x0 y0 x1 y1; do
		python3 -c 'import sys; from PIL import Image
p, a = sys.argv[1], [int(v) for v in sys.argv[2:]]
Image.open(p).crop((max(a[0], 0), max(a[1], 0), min(a[2], 800), min(a[3], 600))).save(p)' "$OUT/$P/$nm.png" $x0 $y0 $x1 $y1
	done
	REF=$(dirname "$0")/ref/$L
	mkdir -p "$REF"
	nb=0
	for f in "$OUT/$P"/*.png; do
		r=$REF/$(basename "$f")
		case "$P:$(basename "$f")" in ru-esp:c1[0-9]-local*) continue ;; esac   # О19: the emulated ESP8266 takes clocks: other seconds
		if [ -n "$O18SHOTS_UPDATE" ] && [ "$P" = "$L" ]; then cp "$f" "$r"
		elif ! cmp -s "$f" "$r" && ! python3 -c 'import sys; from PIL import Image
a, b = (Image.open(p).convert("RGB") for p in sys.argv[1:3]); sys.exit(a.size != b.size or a.tobytes() != b.tobytes())' "$f" "$r" 2>/dev/null; then
			echo "o18shots $P: $(basename "$f") not as $r"; nb=$((nb + 1))
		fi
	done
	[ "$nb" = 0 ] || { rm -r -- "${T:?}"; echo "o18shots $P: FAILED"; exit 1; }
	echo "o18shots $P: $(grep -c ' ok$' "$o") checks ok, $n frames $([ -n "$O18SHOTS_UPDATE" ] && echo written || echo as the references) -> $OUT/$P"
	rm -r -- "${T:?}"
done
