#!/bin/bash
# О65 o65news: newscore.c (corehost.c) and the FujiNet layer (fujihost.c) on the PC, then News.mvx in the emulator (newsmain.c), all
# against newssrv.py on this PC (made-up news): mode plain, mode tls (the test CA of n1tlsc), mode zifi (the ZiFi32 alone). Frames against ref/ (newscheck.py;
# O65_UPDATE=1 make o65news: written, after a look). Then the same against broken sources of newscore.c and network.c (on the PC), of
# news.c (in the emulator).
#   run.sh <build dir> <emulator> <kernel test .mvx> <News.mvx> "<news rebuild>" <fonts image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; FONTS=$6
UPDATE=${O65_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/news/newscore.c NEWS=$SDK/apps/news/news.c LAYER=$SDK/ext/fujinet/network.c
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC
SAN="-O1 -Wall -Wextra -Werror -fsanitize=address,undefined"

serve() {
	[ -n "$SRV" ] && kill "$SRV" 2>/dev/null && wait "$SRV" 2>/dev/null || true
	rm -f -- "$T/ports"
	python3 -u "$HERE/newssrv.py" "$1" > "$T/ports" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
}
core() {   # $1 = newscore.c
	gcc -std=c99 $SAN -I"$SDK/apps/news" -o "$T/corehost" "$HERE/corehost.c" "$1" 2> "$T/cc.log" && timeout 30 "$T/corehost" > "$T/host.txt" 2>&1
}
layer() {  # $1 = network.c
	gcc -std=gnu99 $SAN -DFN_WAIT_S=1 -DFN_KEYS="\"$T\"" -I"$SDK/ext/fujinet" -o "$T/fujihost" "$HERE/fujihost.c" "$1" "$SDK/ext/fujinet/appkey.c" -pthread 2> "$T/cc.log" || return 1
	rm -f -- "$T"/*.key
	serve "$O4/o65_srv_layer.log"
	timeout 40 "$T/fujihost" "$(cut -d' ' -f2 "$T/ports")" > "$T/host.txt" 2>&1 \
		&& [ "$(grep -c '^get /loop$' "$O4/o65_srv_layer.log")" = 4 ]           # an endless redirection: given up
}
core "$CORE" || { cat "$T/cc.log" "$T/host.txt"; echo "o65news: FAILED (corehost)"; exit 1; }
echo "o65news: core: $(grep -c ' ok$' "$T/host.txt") checks ok"
layer "$LAYER" || { cat "$T/cc.log"; grep -v ' ok$' "$T/host.txt"; echo "o65news: FAILED (fujihost)"; exit 1; }
echo "o65news: the FujiNet layer: $(grep -c ' ok$' "$T/host.txt") checks ok"

cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System/Certs ::System/Settings 2>/dev/null || true
python3 "$SDK/tools/mkta.py" "$T/roots.ta" --time 1780272000 "$SDK/tests/n1tlsc/certs/ca-rsa.pem" > /dev/null
mcopy -o -i "$T/base.img" "$T/roots.ta" ::System/Certs/roots.ta

passes() {   # $1 = News.mvx, $2 = mode
	local m=$2 o=$O4/o65_out_$2.txt
	rm -f -- "$T"/*_000.png "$O4/o65_check_$m.txt"
	serve "$O4/o65_srv_$m.log"
	cut -d' ' -f2- "$T/ports" > "$T/ports.txt"
	echo "$m" > "$T/mode.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" "$T/mode.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/News.mvx
	local net="--esp-net simnet"
	[ $m != zifi ] || net="--zifi --zifi-state 1 --esp-faults 2 --zifi-log $O4/o65_zifi.log"
	(cd "$T" && timeout "${O65_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 60000 --quiet --debug-fifo 8 \
		--rtc "2026-12-26 18:52:00" $net > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx "O65NEWS $m END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& { [ $m != zifi ] || grep -q '^get .*&a=1000$' "$O4/o65_srv_zifi.log"; } \
		&& python3 "$HERE/newscheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/o65_check_$m.txt" 2>&1
}
for m in plain tls zifi; do
	s=$SECONDS
	passes "$APP" $m || { grep -v ' ok$' "$O4/o65_out_$m.txt" | grep -v '^EMU ' | tail -30; cat "$O4/o65_check_$m.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/o65_fail"; mkdir -p "$O4/o65_fail"; cp "$T"/*.png "$O4/o65_fail/" 2>/dev/null || true; echo "o65news: FAILED ($m; frames: $O4/o65_fail)"; exit 1; }
	echo "o65news: $m: $(grep -c ' ok$' "$O4/o65_out_$m.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^newscheck: //' "$O4/o65_check_$m.txt")"
	for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/o65_$(basename "$f" _000.png).png"; done
done
echo "o65news: frames to look at: $O4/o65_n1.png .. n18.png, t1.png .. z2.png"

[ -n "$O65_NO_MUTANTS" ] && exit 0
n=0
broken() {   # $1 = what, $2 = sed script, $3 = the source: into $T/m.c
	sed "$2" "$3" > "$T/m.c"
	cmp -s "$3" "$T/m.c" && { echo "o65news: mutation '$1' changed nothing"; exit 1; }
	n=$((n + 1))
}
caught() { echo "o65news: mutation '$1' NOT caught"; exit 1; }
cmutant() { mut_gate "$CORE" || return 0; broken "$1" "$2" "$CORE"; core "$T/m.c" && caught "$1"; return 0; }
lmutant() { mut_gate "$LAYER" || return 0; broken "$1" "$2" "$LAYER"; layer "$T/m.c" && caught "$1"; return 0; }
mutant() {   # of news.c, in the emulator
	mut_gate "$NEWS" || return 0
	broken "$1" "$2" "$NEWS"
	$REBUILD NEWS_SRC="$T/m.c" NEWS_OUT="$T/m" > /dev/null 2>&1 || { echo "o65news: mutation '$1' does not build"; exit 1; }
	MALVINA_EMU_STOP_WRONG=1 O65_TIMEOUT=150 passes "$T/m.mvx" plain && caught "$1"
	return 0
}
. "$HERE/mutants.sh"
echo "o65news: $n mutations caught"
