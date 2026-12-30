#!/bin/bash
# О70.3 o70ftp: the FTP core on the PC (core.sh), then Malvina Commander with a server in its panel in the emulator (ftpmain.c) against ftpsrv.py on
# this PC: its folder and its log after that. Frames against ref/ (o65news/newscheck.py; O70_UPDATE=1 make o70ftp: written, after a look).
#   run.sh <build dir> <emulator> <o5term disk.img> <mc.mvx> "<make for a mutant: MC_SRC=... MC_OUT=...>"
set -e
. "$(dirname "$0")/../mutgate.sh"
B=$1 EMU=$2 IMG=$3 MC=$4 MKMUT=$5
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
UPDATE=${O70_UPDATE:+--update}
. "$HERE/tree.sh"
export MTOOLS_SKIP_CHECK=1 TZ=UTC LC_ALL=C.UTF-8
T=$(mktemp -d)
SRV=
trap 'for p in $SRV; do kill "$p" 2>/dev/null; done; rm -r -- "${T:?}"' EXIT
FREE=14000000   # bytes of /disk free: in the frames
echo "o70ftp: core: $("$HERE/core.sh")" || exit 1
passes() {   # $1 = mc.mvx, $2 = the output
	local p m have
	rm -rf -- "${T:?}/a" "${T:?}/b" "${T:?}/c" "$T"/f*_000.png
	SRV=
	for p in a:47021:unix b:47022:mlsd+idle c:47023:unix+slow; do
		m=${p##*:}
		ftp_tree "$T/${p%%:*}"
		python3 "$HERE/ftpsrv.py" "$T/${p%%:*}" "$m" "$T/${p%%:*}.log" "$(echo "$p" | cut -d: -f2)" > "$T/port_${p%%:*}" &
		SRV="$SRV $!"
	done
	for p in a b c; do for i in $(seq 100); do [ -s "$T/port_$p" ] && break; sleep 0.05; done; done
	cp "$IMG" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$1" ::System/Bin/mc.mvx
	for c in ships durak chess checkers corners gomoku nardy tictac plasma videotex bbs news mesh telega tnfs mail burrow mcode catalog share; do mdel -i "$T/disk.img" "::System/Locale/ru/$c.cat" 2> /dev/null || true; done
	have=$(mdir -i "$T/disk.img" ::System | grep 'bytes free' | tr -cd 0-9)
	head -c $((have - FREE)) /dev/zero > "$T/pad.bin"; mcopy -o -i "$T/disk.img" "$T/pad.bin" ::System/pad.bin
	(cd "$T" && timeout "${O70_TIMEOUT:-300}" "$EMU" --load "$B/o70ftp.mvx" --disk "$T/disk.img" --sd2 none --frames 40000 --quiet --debug-fifo 8 \
		--rtc "2026-12-28 12:00:00" --esp-net simnet > "$2" 2>&1) || true
	for p in $SRV; do kill "$p" 2>/dev/null || true; wait "$p" 2>/dev/null || true; done
	SRV=
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$2" && grep -qx 'O70FTP END 0 WRONG' "$2" && grep -qx 'KERNEL HALT 0' "$2" || return 1
	# what is on the server: the tree sent, the file replaced; made, renamed, deleted; the password only where it goes
	{ [ "$(stat -c %s "$T/a/readme.txt" "$T/a/up/in/one.txt" | tr '\n' ' ')" = "4714 100 " ] && [ ! -e "$T/a/made" ] && [ ! -e "$T/a/ren" ] && [ -e "$T/a/big.bin" ] \
		&& grep -qx 'MKD /made' "$T/a.log" && grep -qx 'RNTO /ren' "$T/a.log" && grep -qx 'RMD /ren' "$T/a.log" && [ "$(grep -c '^USER anonymous' "$T/b.log")" = 2 ] \
		&& [ "$(grep -c '^STOR\|^DELE\|^RMD' "$T/b.log" "$T/c.log" | cut -d: -f2 | tr '\n' ' ')" = "0 0 " ]; } || { echo "the servers: a.log, b.log, c.log  WRONG" >> "$2"; cp "$T"/[abc].log "$B/"; return 1; }
	echo "the servers' folders and logs  ok" >> "$2"
	python3 "$HERE/../o65news/newscheck.py" "$2" "$T" "$HERE/ref" $UPDATE > "$B/o70ftp_check.txt" 2>&1
}
rm -f -- "$B/o70ftp_check.txt"
s=$SECONDS
passes "$MC" "$B/o70ftp_out.txt" && r=0 || r=1
rm -rf -- "${B:?}/o70ftp_shots"; mkdir -p "$B/o70ftp_shots"; cp "$T"/f*_000.png "$B/o70ftp_shots/" 2>/dev/null || true
[ $r = 0 ] || { grep -v ' ok$' "$B/o70ftp_out.txt" | grep -v '^EMU ' | tail -30; cat "$B/o70ftp_check.txt" 2>/dev/null || true; echo "o70ftp: FAILED (frames: $B/o70ftp_shots)"; exit 1; }
echo "o70ftp: mc: $(grep -c ' ok$' "$B/o70ftp_out.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^newscheck: //' "$B/o70ftp_check.txt")"
[ -z "$UPDATE" ] || exit 0
. "$HERE/mutants.sh"
