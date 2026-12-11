#!/bin/bash
# Б2.3: the program starts of b2load alone (b2apps.mvx: B2_APPS_ONLY) under --prof-cycles: the kernel test's functions
# (wm, fs, the kernel are linked into it) by CPU clocks; the programs' own code shows as "?" (loaded at run time).
#   prof.sh <build dir> <emulator> <b2apps without .mvx>      (make b2prof; B2PROF_CALLS=<function>: its callers too; B2PROF_TASK=wm: that task only)
set -e
O4=$1; EMU=$2; TEST=$3
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
CALLS=
[ -n "$B2PROF_CALLS" ] && CALLS="--prof-calls $(m68k-linux-gnu-nm "$TEST.elf" | awk -v f="$B2PROF_CALLS" '$3 == f { print $1 }')"
python3 "$HERE/mkfiles.py" "$T/snd" "$SDK/tests/o7mod/mkmod.py"
cp "$O4/font.img" "$T/disk.img"
mmd -i "$T/disk.img" ::Programs ::Snd 2>/dev/null || true
for a in play view paint notepad calc monitor; do mcopy -i "$T/disk.img" "$O4/$a.mvx" ::Programs/; done
mcopy -i "$T/disk.img" "$T/snd/long.mod" "$T/snd/pic.jpg" ::Snd/
(cd "$T" && timeout 600 "$EMU" --load "$TEST.mvx" --disk "$T/disk.img" --frames 6000 --mhz 52 --quiet --prof-cycles "$T/prof.txt" $CALLS ${B2PROF_TASK:+--prof-task $B2PROF_TASK} > "$O4/b2prof_out.txt" 2>&1) || true
grep '^B2 \|^B2CPU ' "$O4/b2prof_out.txt" | sed 's/^/b2prof: /'
grep -v '^calls ' "$T/prof.txt" > "$T/p.txt"
[ -n "$B2PROF_KEEP" ] && cp "$T/p.txt" "$B2PROF_KEEP"
python3 "$SDK/tools/prof.py" "$TEST.elf" "$T/p.txt" ${B2PROF_ROWS:-40}
[ -z "$CALLS" ] || grep '^calls ' "$T/prof.txt" | sort -k3 -n -r | head -12 | while read -r _ a n; do
	echo "b2prof: $B2PROF_CALLS from $(m68k-linux-gnu-addr2line -f -s -e "$TEST.elf" "$a" | paste -sd' ') x $n"; done
