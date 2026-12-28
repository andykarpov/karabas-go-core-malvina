#!/bin/bash
# О70.3 o70ftp: common/ftpcore.c and mc/fjob.c on the PC (ftphost.c) against ftpsrv.py in its modes. Seconds.
#   core.sh [ftpcore.c [fjob.c]]     CORE_W=-w: a mutant's warnings are nobody's business
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=${1:-$SDK/apps/common/ftpcore.c} JOB=${2:-$SDK/apps/mc/fjob.c}
. "$HERE/tree.sh"
T=$(mktemp -d)
SRV=
trap '[ -z "$SRV" ] || kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
gcc -O1 -g -D_GNU_SOURCE -Wall -Wextra -Werror ${CORE_W:-} -fsanitize=address,undefined -fno-sanitize-recover=all -iquote "$SDK/apps/common" -iquote "$SDK/apps/mc" \
	-I"$HERE/shim" -idirafter "$SDK/os/include" -o "$T/ftphost" "$HERE/ftphost.c" "$CORE" "$JOB" || { echo "o70ftp: not built"; exit 2; }
"$T/ftphost" -t > "$T/self.txt" 2>&1 || { tail -20 "$T/self.txt"; echo "o70ftp: FAILED (lines)"; exit 1; }
n=$(sed -n 's/ checks, 0 WRONG$//p' "$T/self.txt")
for m in ${CORE_MODES:-unix mlsd dos unix+1251 mlsd+nosize liar unix+evil}; do
	rm -rf -- "${T:?}/srv" "${T:?}/our"
	mkdir -p "$T/our"
	ftp_tree "$T/srv"
	python3 "$HERE/ftpsrv.py" "$T/srv" "$m" "$T/log" > "$T/port" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/port" ] && break; sleep 0.05; done
	timeout 60 "$T/ftphost" "$(cat "$T/port")" "$T/srv" "$T/our" "$m" > "$T/out.txt" 2>&1 || { grep -v ' ok$' "$T/out.txt" | tail -20; echo "o70ftp: FAILED ($m)"; exit 1; }
	n=$((n + $(sed -n 's/ checks, 0 WRONG$//p' "$T/out.txt")))
	kill "$SRV"; wait "$SRV" 2>/dev/null || true
	SRV=
done
echo "$n checks ok"
