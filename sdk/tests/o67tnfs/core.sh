#!/bin/bash
# О67: tnfscore.c (corehost.c) against tnfssrv.py in each of its modes. core.sh <tnfscore.c>
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$HERE/../../apps/tnfs
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
gcc -std=gnu99 -O1 ${CORE_W:--Wall -Wextra -Werror} -fsanitize=address,undefined -I"$APP" -o "$T/h" "$HERE/corehost.c" "$1" || exit 1
want=$(python3 -c "import random
h=5381
for c in random.Random(1).randbytes(43000): h=(h*33+c)&0xffffffff
print('sum',h)")
n=0
for m in ok slow lossy deaf norepeat twice forget plain nosys busy short bad cut mute; do
	python3 -u "$HERE/tnfssrv.py" $m "$T/log" > "$T/port" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/port" ] && break; sleep 0.05; done
	timeout 60 "$T/h" "$(cut -d' ' -f2 "$T/port")" $m > "$T/o" 2>&1
	r=$?
	kill "$SRV"; wait "$SRV" 2>/dev/null; SRV=
	case $m in short|bad|cut|mute) ;; *) grep -qx "$want" "$T/o" || r=99 ;; esac
	[ $r = 0 ] || { echo "core: $m: FAILED ($r)"; grep -v ' ok$' "$T/o" | head -20; exit 1; }
	n=$((n + $(grep -c ' ok$' "$T/o")))
done
echo "$n checks ok in 14 modes"
