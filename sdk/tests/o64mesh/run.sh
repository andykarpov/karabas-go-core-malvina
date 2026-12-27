#!/bin/bash
# О64 o64mesh: meshcore.c (corehost.c) on the PC, then the same as a big-endian program under qemu-m68k; then broken sources of it.
# The same core on the 68000 (usbmain.c), over /dev/usb, against meshnode.py at --usb-net.
# Then the program itself (winmain.c drives it, frames against ref/ by wincheck.py; O64_UPDATE=1 make o64mesh: written, after a look).
#   run.sh <cross prefix> <emulator> <build dir> "<mesh rebuild>" <fonts image> <SD2 image>
set -e
. "$(dirname "$0")/../mutgate.sh"
CROSS=$1 EMU=$2 O4=$3 REBUILD=$4 FONTS=$5 SD2=$6
UPDATE=${O64_UPDATE:+--update}
export MTOOLS_SKIP_CHECK=1 TZ=UTC
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/mesh/meshcore.c PROG=$SDK/apps/mesh/mesh.c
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

cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true
passes() {   # $1 = Mesh.mvx
	local o=$O4/o64win_out.txt log=$O4/o64win_node.txt
	rm -f -- "$T"/*_000.png "$T/pipe" "$T/mesh.cfg" "$O4/o64win_hist.txt" "$O4/o64win_check.txt"
	mkfifo "$T/pipe"
	python3 -u "$HERE/meshnode.py" --listen 0 --quick --cmds --time 1798362420 < "$T/pipe" > "$log" 2>&1 &
	SRV=$!
	exec 7> "$T/pipe"
	for i in $(seq 100); do [ -s "$log" ] && break; sleep 0.05; done
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Mesh.mvx
	cp "$SD2" "$T/sd2.img"
	mmd -i "$T/sd2.img@@1M" ::malvina 2>/dev/null || true
	mcopy -o -i "$T/disk.img" "$SDK/apps/mesh/ru.cat" ::System/Locale/ru/mesh.cat
	(cd "$T" && timeout "${O64_TIMEOUT:-300}" "$EMU" --load "$O4/o64win.mvx" --disk "$T/disk.img" --sd2 "$T/sd2.img" --frames 60000 --quiet \
		--usb-net "127.0.0.1:$(head -1 "$log" | cut -d' ' -f2)" 2>&1 | tee "$o" >&7) || true
	exec 7>&-
	kill "$SRV" 2>/dev/null && wait "$SRV" 2>/dev/null || true
	SRV=
	! grep -q 'PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx 'O64WIN END 0 WRONG' "$o" && ! grep -q 'rubbish\|^?\|Traceback' "$log" \
		&& grep -q '^got text to ffffffff chan 0 .*: vizhu vseh$' "$log" && grep -q '^got text to 0000da0a .*: polyu utrom$' "$log" \
		&& grep -q '^got text to 0000da0a .*: snova tut$' "$log" \
		&& [ "$(grep '^got name' "$log" | md5sum | cut -c1-32)" = "$(printf 'got name to 4d4c564e "Малина na dache" "mlda" licensed 0 unmessagable 1\ngot name to 4d4c564e "x" "" licensed 0 unmessagable 1\n' | md5sum | cut -c1-32)" ] \
		&& [ "$(grep -c '^got text to 00005257 .*: kak doroga$' "$log")" = 2 ] \
		&& mcopy -n -i "$T/sd2.img@@1M" ::malvina/Mesh/4d4c564e.txt "$O4/o64win_hist.txt" && [ "$(grep -c '^m ' "$O4/o64win_hist.txt")" = 23 ] \
		&& grep -q '^m 1798448820 da0a 4d4c564e [0-9a-f]* 0 0 ff - snova tut$' "$O4/o64win_hist.txt" && [ "$(tail -1 "$O4/o64win_hist.txt")" = "c 5257" ] \
		&& mcopy -n -i "$T/sd2.img@@1M" ::malvina/Settings/mesh.cfg "$T/mesh.cfg" \
		&& python3 "$HERE/wincheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/o64win_check.txt" 2>&1
}
s=$SECONDS
passes "$O4/mesh.mvx" || { grep -v ' ok$\|^EMU ' "$O4/o64win_out.txt" | tail -20; tail -30 "$O4/o64win_node.txt"; cat "$O4/o64win_check.txt" 2>/dev/null || true
	rm -rf -- "${O4:?}/o64_fail"; mkdir -p "$O4/o64_fail"; cp "$T"/*.png "$O4/o64_fail/" 2>/dev/null || true; echo "o64mesh: FAILED (the window; frames: $O4/o64_fail)"; exit 1; }
echo "o64mesh: the window: $(grep -c ' ok$' "$O4/o64win_out.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^wincheck: //' "$O4/o64win_check.txt")"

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
mutant() {    # of mesh.c, in the emulator
	mut_gate "$PROG" || return 0
	sed "$2" "$PROG" > "$T/m.c"
	cmp -s "$PROG" "$T/m.c" && { echo "o64mesh: mutation '$1' changed nothing"; exit 1; }
	n=$((n + 1))
	$REBUILD MESH_SRC="$T/m.c" MESH_OUT="$T/m" > /dev/null 2>&1 || { echo "o64mesh: mutation '$1' does not build"; exit 1; }
	UPDATE= MALVINA_EMU_STOP_WRONG=1 O64_TIMEOUT=90 passes "$T/m.mvx" && { echo "o64mesh: mutation '$1' NOT caught"; exit 1; }
	return 0
}
. "$HERE/mutants.sh"
[ $n = 0 ] || echo "o64mesh: $n mutations caught"
