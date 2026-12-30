#!/bin/bash
# О70: sharecore.c on the PC under the sanitizers (corehost.c): its own checks, then the real server (host.cpp) and smbclient.
#   core.sh <sharecore.c> <host>
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
P1= P2=
trap 'for p in $P1 $P2; do kill "$p" 2>/dev/null; done; chmod -R u+w "$T"; rm -r -- "${T:?}"' EXIT
gcc -std=gnu99 -O1 ${CORE_W:--Wall -Wextra -Werror} -fsanitize=address,undefined -fno-sanitize-recover=undefined -I"$HERE/shim" -I"$SDK/apps/share" -idirafter "$SDK/os/include" \
	-o "$T/h" "$HERE/corehost.c" "$1" || exit 1
mkdir "$T/self"
"$T/h" -t "$T/self" > "$T/o" 2>&1 || { echo "core: names: FAILED"; head -30 "$T/o"; exit 1; }
port=$((20000 + $$ % 12000))          # under the ports the PC gives out itself
"$2" "$T/s" $port "$T/host.log" > "$T/ready" &
P1=$!
for i in $(seq 100); do [ -s "$T/ready" ] && break; sleep 0.05; done
n=0
for m in rw ro; do
	z=0; [ $m = ro ] || z=-12600                    # the card 3:30 behind UTC: the PC sees the same times
	mkdir "$T/card_$m" "$T/w_$m"
	python3 "$HERE/mkcard.py" "$T/card_$m" $z
	SH_ZONE=$z "$T/h" "$T/s" "$T/card_$m" ${m#rw} > "$T/o" 2>&1 &
	P2=$!
	for i in $(seq 100); do grep -q READY "$T/o" && break; sleep 0.05; done
	sleep 0.3
	SH_ZONE=$z timeout 120 python3 "$HERE/client.py" $port "$T/w_$m" "$T/card_$m" ${m#rw} > "$T/c" 2>&1; r=$?
	kill $P2; wait $P2; q=$?
	P2=
	if [ $r != 0 ] || [ $q != 0 ] || ! grep -q '^OPEN 0$' "$T/o" || grep -q '^BAD\|^TIMEOUT\|^BUSY' "$T/host.log"; then
		echo "core: $m: FAILED (client $r, core $q)"; head -40 "$T/c"; tail -30 "$T/o"; grep '^BAD\|^TIMEOUT\|^BUSY' "$T/host.log" | head; [ -z "$CORE_LOG" ] || cp "$T/host.log" "$CORE_LOG"; exit 1
	fi
	n=$((n + $(sed -n 's/^CLIENT \([0-9]*\) checks.*/\1/p' "$T/c")))
	sleep 0.3
done
echo "$n checks of smbclient ok"
