#!/bin/bash
# О5.3 o5term: the terminal in the emulator (tests/o5term/termmain.c): the frame against the sketch's session
# (termcheck.py), the program's end closing the window, nothing left.
#   run.sh <build dir> <emulator>
set -e
O5=$1; EMU=$2
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
cp "$O5/disk.img" "$T/disk.img"
(cd "$T" && timeout "${O5_TIMEOUT:-120}" "$EMU" --load "$O5/o5term.mvx" --disk "$T/disk.img" --frames 3600 --quiet --debug-fifo 8 > "$O5/term_out.txt" 2>&1) || true
o=$O5/term_out.txt
cp "$T/t1_000.png" "$O5/term_look.png" 2>/dev/null || true
cp "$T/t2_000.png" "$O5/term_look_hist.png" 2>/dev/null || true
cp "$T/t3_000.png" "$O5/term_look_lua.png" 2>/dev/null || true
cp "$T/t4_000.png" "$O5/term_look_sh.png" 2>/dev/null || true
cp "$T/t5_000.png" "$O5/term_look_cmd.png" 2>/dev/null || true
cp "$T/t6_000.png" "$O5/term_look_ru.png" 2>/dev/null || true
cp "$T/t7_000.png" "$O5/term_look_hold.png" 2>/dev/null || true
if ! { ! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|CRASH' "$o" && [ "$(grep -c '^O5TERM END' "$o")" = 1 ] \
	&& grep -qx 'O5TERM END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
	&& python3 "$HERE/termcheck.py" "$T/t1_000.png" "$HERE/../../fonts" "$HERE/../../../docs/sketches" "$O5" > "$O5/term_frame.txt" 2>&1 \
	&& python3 "$HERE/termcheck.py" "$T/t2_000.png" "$HERE/../../fonts" "$HERE/../../../docs/sketches" "$O5" hist3 >> "$O5/term_frame.txt" 2>&1; }; then
	grep -v ' ok$' "$o" | grep -v '^EMU '; cat "$O5/term_frame.txt" 2>/dev/null; echo "o5term: FAILED (the frame: $O5/term_look.png, the reference: $O5/term_ref.png)"; exit 1
fi
grep -c ' ok$' "$o" | sed 's/^/o5term: /; s/$/ checks ok/'
grep '^cost:\|^memory:' "$o" | sed 's/^/o5term: /'
sed 's/^termcheck/o5term/' "$O5/term_frame.txt"
echo "o5term: the frames to look at: $O5/term_look.png, term_look_hist.png, term_look_lua.png, term_look_sh.png, term_look_cmd.png, term_look_ru.png, term_look_hold.png"
