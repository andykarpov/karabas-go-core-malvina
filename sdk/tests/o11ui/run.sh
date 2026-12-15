#!/bin/bash
# О11.4 o11ui: windows from Lua in the emulator (tests/o11ui/uimain.c): the sketches through lua.mvx and the library
# script, frames against ref/ (check.py; O11UI_UPDATE=1 make o11ui: the references written, after a look).
#   run.sh <build dir> <emulator> <kernel test .mvx> <lua.mvx> <font.img>
set -e
O=$1; EMU=$2; TEST=$3; LUA=$4; FONT=$5
UPDATE=${O11UI_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
o=$O/o11ui_out.txt
"$HERE/mkimg.sh" "$T/disk.img" "$FONT" "$LUA"
(cd "$T" && timeout "${O11_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --rtc "2026-12-16 12:00:00" --frames 30000 --quiet --debug-fifo 8 > "$o" 2>&1) || true
if grep -aq 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" || [ "$(grep -ac '^O11UI END' "$o")" != 1 ] \
	|| ! grep -aqx 'O11UI END 0 WRONG' "$o" || ! grep -aqx 'KERNEL HALT 0' "$o" \
	|| ! python3 "$HERE/check.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O/o11ui_check.txt" 2>&1; then
	grep -av ' ok$' "$o" | grep -av '^EMU ' | tail -30; cat "$O/o11ui_check.txt" 2>/dev/null || true
	rm -rf -- "${O:?}/o11ui_fail"; mkdir -p "$O/o11ui_fail"; cp "$T"/*.png "$O/o11ui_fail/" 2>/dev/null || true
	echo "o11ui: FAILED (frames: $O/o11ui_fail)"; exit 1
fi
echo "o11ui: $(grep -ac ' ok$' "$o") checks ok"
for k in 0 1 2 3; do cp "$T/l${k}_000.png" "$O/o11ui_l$k.png"; done
echo "o11ui: frames to look at: $O/o11ui_l0.png .. l3.png"
grep -a '^cost:' "$o" | sed 's/^/o11ui: /'
sed 's/^o11uicheck/o11ui/' "$O/o11ui_check.txt"
