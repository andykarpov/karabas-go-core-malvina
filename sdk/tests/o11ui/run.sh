#!/bin/bash
# О11.4 o11ui: windows from Lua in the emulator (tests/o11ui/uimain.c): the sketches through lua.mvx and the library
# script, frames against ref/ (check.py; O11UI_UPDATE=1 make o11ui: the references written, after a look).
# О11.5: then broken copies of apps/term/term.c (-quiet: the Terminal hidden until the program writes), the test's
# term --run part alone (term.only on the disk), each must fail.
#   run.sh <build dir> <emulator> <kernel test .mvx> <lua.mvx> <font.img> <term.mvx> <basic.mvx> "<make: TERM_SRC= TERM_OUT=>"
set -e
. "$(dirname "$0")/../mutgate.sh"
O=$1; EMU=$2; TEST=$3; LUA=$4; FONT=$5; TERMX=$6; BAS=$7; MKMUT=$8
UPDATE=${O11UI_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
o=$O/o11ui_out.txt
"$HERE/mkimg.sh" "$T/disk.img" "$FONT" "$LUA" "$TERMX" "$BAS"
(cd "$T" && timeout "${O11_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --rtc "2026-12-16 12:00:00" --frames 30000 --quiet --debug-fifo 8 > "$o" 2>&1) || true
if grep -aq 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" || [ "$(grep -ac '^O11UI END' "$o")" != 1 ] \
	|| ! grep -aqx 'O11UI END 0 WRONG' "$o" || ! grep -aqx 'KERNEL HALT 0' "$o" \
	|| ! python3 "$HERE/check.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O/o11ui_check.txt" 2>&1; then
	grep -av ' ok$' "$o" | grep -av '^EMU ' | tail -30; cat "$O/o11ui_check.txt" 2>/dev/null || true
	rm -rf -- "${O:?}/o11ui_fail"; mkdir -p "$O/o11ui_fail"; cp "$T"/*.png "$O/o11ui_fail/" 2>/dev/null || true
	echo "o11ui: FAILED (frames: $O/o11ui_fail)"; exit 1
fi
echo "o11ui: $(grep -ac ' ok$' "$o") checks ok"
for k in 0 1 2 3 4; do cp "$T/l${k}_000.png" "$O/o11ui_l$k.png"; done
echo "o11ui: frames to look at: $O/o11ui_l0.png .. l4.png"
grep -a '^cost:' "$o" | sed 's/^/o11ui: /'
sed 's/^o11uicheck/o11ui/' "$O/o11ui_check.txt"

n=0
SRC=$HERE/../../apps/term/term.c
mutant() {   # $1 = what, $2 = sed script on term.c
	mut_gate "$SRC" || return 0
	sed "$2" "$SRC" > "$T/term.c"
	cmp -s "$SRC" "$T/term.c" && { echo "o11ui: mutation '$1' changed nothing"; exit 1; }
	$MKMUT TERM_SRC="$T/term.c" TERM_OUT="$T/mterm" > "$T/mk.txt" 2>&1 || { cat "$T/mk.txt"; echo "o11ui: mutation '$1' not built"; exit 1; }
	O11UI_TERM_ONLY=1 "$HERE/mkimg.sh" "$T/disk.img" "$FONT" "$LUA" "$T/mterm.mvx" "$BAS"
	(cd "$T" && timeout "${O11_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --rtc "2026-12-16 12:00:00" --frames 30000 --quiet --debug-fifo 8 > "$T/m.txt" 2>&1) || true
	grep -aq '^win.lua:' "$T/m.txt" || { echo "o11ui: mutation '$1': the term part did not run"; exit 1; }
	if grep -aqx 'O11UI END 0 WRONG' "$T/m.txt" && ! grep -aq '  WRONG$' "$T/m.txt"; then echo "o11ui: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "-quiet not hidden"                 's/ | (quiet ? MV_WIN_HIDDEN : 0)//'
mutant "the first word does not show it"   's/^\t\tshow();                         \/\* -quiet: the first word shows it \*\//\t\t;/'
mutant "a silent code 0 shown anyway"      's/				if (code == 0) break;   \/\* unseen/				if (code == 99) break;   \/* unseen/'
mutant "a silent code 3 unseen"            's/				if (code == 0) break;   \/\* unseen/				break;   \/* unseen/'
mutant "--run of a .lua held, not quiet"   's/argv\[1\]\[2\] == .r. \&\& (lua || bas) ? "-quiet" : "-hold"/"-hold"/'
echo "o11ui: $n mutants caught"
