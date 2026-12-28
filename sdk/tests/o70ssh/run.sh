#!/bin/bash
# О70.4 o70ssh: the SSH core on the PC (core.sh), then the command ssh in the emulator (sshmain.c) against sshsrv.py. Frames against ref/
# (o65news/newscheck.py; O70_UPDATE=1 make o70ssh: written, after a look). The real OpenSSH and Dropbear: real.sh, by hand.
#   run.sh <build dir> <emulator> <o5term disk.img> <ssh.mvx> <libbearssl.a of the PC> "<make>"
set -e
. "$(dirname "$0")/../mutgate.sh"
B=$1 EMU=$2 IMG=$3 SSH=$4 LIB=$5 MK=$6
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
UPDATE=${O70_UPDATE:+--update}
export MTOOLS_SKIP_CHECK=1 TZ=UTC LC_ALL=C.UTF-8
T=$(mktemp -d)
SRV=
trap 'for p in $SRV; do kill "$p" 2>/dev/null; done; rm -r -- "${T:?}"' EXIT
"$HERE/core.sh" "$LIB" > "$T/core.txt" || { cat "$T/core.txt"; exit 1; }
echo "o70ssh: core: $(cat "$T/core.txt")"
mkdir "$T/keys"
passes() {   # $1 = ssh.mvx, $2 = the output
	local p
	rm -f -- "$T"/s*_000.png
	SRV=
	for p in 47031:all 47032:ed 47033:rsa; do
		: > "$T/port"
		python3 "$HERE/sshsrv.py" "$T/keys" "${p#*:}" "${p%%:*}" > "$T/port" 2> "$T/log_${p#*:}" &
		SRV="$SRV $!"
		for i in $(seq 400); do [ -s "$T/port" ] && break; sleep 0.05; done
	done
	cp "$IMG" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$1" ::System/Bin/ssh.mvx
	(cd "$T" && timeout "${O70_TIMEOUT:-300}" "$EMU" --load "$B/o70ssh.mvx" --disk "$T/disk.img" --sd2 none --frames 60000 --quiet --debug-fifo 8 \
		--rtc "2026-12-28 12:00:00" --esp-net simnet > "$2" 2>&1) || true
	for p in $SRV; do kill "$p" 2>/dev/null || true; wait "$p" 2>/dev/null || true; done
	SRV=
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$2" && grep -qx 'O70SSH END 0 WRONG' "$2" && grep -qx 'KERNEL HALT 0' "$2" || return 1
	grep -q '^end: the client left: closed by the user$' "$T/log_all" || { echo "~.: the server was not told  WRONG" >> "$2"; return 1; }
	python3 "$HERE/../o65news/newscheck.py" "$2" "$T" "$HERE/ref" $UPDATE > "$B/check.txt" 2>&1
}
rm -f -- "$B/check.txt"
s=$SECONDS
passes "$SSH" "$B/out.txt" && r=0 || r=1
rm -rf -- "${B:?}/shots"; mkdir -p "$B/shots"; cp "$T"/s*_000.png "$B/shots/" 2>/dev/null || true
[ $r = 0 ] || { grep -v ' ok$' "$B/out.txt" | grep -v '^EMU ' | tail -30; cat "$B/check.txt" 2>/dev/null || true; tail -5 "$T/log_all"; echo "o70ssh: FAILED (frames: $B/shots)"; exit 1; }
echo "o70ssh: ssh: $(grep -c ' ok$' "$B/out.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^newscheck: //' "$B/check.txt")"
grep '^ssh .*hello world' "$B/out.txt" | sed 's/^/o70ssh: /'
[ -z "$UPDATE" ] || exit 0
. "$HERE/mutants.sh"
