#!/bin/bash
# О64 o64mesh: meshcore.c (corehost.c) on the PC, then the same as a big-endian program under qemu-m68k; then broken sources of it.
# The same core on the 68000 (usbmain.c), over /dev/usb, against meshnode.py at --usb-net.
#   run.sh <cross prefix> <emulator> <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"
CROSS=$1 EMU=$2 O4=$3
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/mesh/meshcore.c
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
core() {   # $1 = meshcore.c
	gcc -std=c99 -O1 $W -fsanitize=address,undefined -I"$SDK/apps/mesh" -o "$T/corehost" "$HERE/corehost.c" "$1" 2> "$T/cc.log" \
		&& timeout 60 "$T/corehost" "$HERE/real.bin" > "$T/host.txt" 2>&1
}
W="-Wall -Wextra -Werror"
core "$CORE" || { cat "$T/cc.log"; grep -v ' ok$' "$T/host.txt" | head -40; echo "o64mesh: FAILED (corehost)"; exit 1; }
echo "o64mesh: core: $(grep -c ' ok$' "$T/host.txt") checks ok"
${CROSS}gcc -std=c99 -O1 -static -I"$SDK/apps/mesh" -o "$T/core68" "$HERE/corehost.c" "$CORE"
timeout 60 qemu-m68k "$T/core68" "$HERE/real.bin" > "$T/host68.txt" 2>&1 && cmp "$T/host.txt" "$T/host68.txt" \
	|| { grep -v ' ok$' "$T/host68.txt" | head -20; echo "o64mesh: FAILED (big-endian)"; exit 1; }
echo "o64mesh: the same on a big-endian machine"

python3 -u "$HERE/meshnode.py" --listen 0 --quick < /dev/null > "$T/node.txt" 2>&1 &
SRV=$!
for i in $(seq 100); do [ -s "$T/node.txt" ] && break; sleep 0.05; done
o=$O4/o64usb_out.txt
timeout 60 "$EMU" --load "$O4/o64usb.mvx" --frames 4000 --quiet --debug-fifo 8 --usb-net "127.0.0.1:$(head -1 "$T/node.txt" | cut -d' ' -f2)" > "$o" 2>&1 || true
kill "$SRV" && wait "$SRV" 2>/dev/null || true
SRV=
! grep -q 'PANIC\|  WRONG$\|DEBUG FIFO' "$o" && grep -qx 'O64USB END 0 WRONG' "$o" && ! grep -q rubbish "$T/node.txt" \
	|| { cat "$o" "$T/node.txt" | tail -30; echo "o64mesh: FAILED (/dev/usb)"; exit 1; }
echo "o64mesh: over /dev/usb: $(grep -c ' ok$' "$o") checks ok"

n=0
W=-w
cmutant() {   # $1 = what, $2 = sed script
	mut_gate "$CORE" || return 0
	sed "$2" "$CORE" > "$T/m.c"
	cmp -s "$CORE" "$T/m.c" && { echo "o64mesh: mutation '$1' changed nothing"; exit 1; }
	n=$((n + 1))
	core "$T/m.c" && { echo "o64mesh: mutation '$1' NOT caught"; exit 1; }
	grep -q 'error:' "$T/cc.log" && { cat "$T/cc.log"; echo "o64mesh: mutation '$1' does not build"; exit 1; }
	return 0
}
. "$HERE/mutants.sh"
[ $n = 0 ] || echo "o64mesh: $n mutations caught"
