#!/bin/bash
# О0 linktest: published slots cannot change. A copy of demo.def with slot 2 changed and with a slot
# 300 removed must fail against demo.lock; a new slot at the end must pass.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "$T"' EXIT
cp "$HERE/demo.lock" "$T/demo.lock"
sed 's/^2 const char \*demo_name(void)/2 char *demo_name(int which)/' "$HERE/demo.def" > "$T/demo.def"
if python3 "$HERE/../../tools/mklib.py" "$T/demo.def" "$T/out" 2>/dev/null; then echo "lockcheck: a changed slot passed"; exit 1; fi
grep -v '^300 ' "$HERE/demo.def" > "$T/demo.def"
if python3 "$HERE/../../tools/mklib.py" "$T/demo.def" "$T/out" 2>/dev/null; then echo "lockcheck: a removed slot passed"; exit 1; fi
sed 's/^7 data const char demo_big\[8192\]/7 reserved/' "$HERE/demo.def" > "$T/demo.def"
if python3 "$HERE/../../tools/mklib.py" "$T/demo.def" "$T/out" 2>/dev/null; then echo "lockcheck: a slot emptied passed"; exit 1; fi
{ cat "$HERE/demo.def"; echo '301 long demo_sub(long a, long b)'; } > "$T/demo.def"
python3 "$HERE/../../tools/mklib.py" "$T/demo.def" "$T/out" >/dev/null || { echo "lockcheck: a new slot failed"; exit 1; }
echo "lockcheck: changed / emptied / removed slots refused, a new slot accepted"
