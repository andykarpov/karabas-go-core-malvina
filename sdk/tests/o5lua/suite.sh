#!/bin/bash
# О5.4 o5lua: files of the official Lua tests in the emulator (tests/o5lua/suitemain.c), one process each
#   suite.sh <build dir> <emulator> <list> <name>
set -e
O5=$1; EMU=$2; LIST=$3; NAME=$4
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
mkfs.fat -C -F 16 -n SUITE "$T/disk.img" 16384 >/dev/null
mcopy -i "$T/disk.img" "$O5/lua.mvx" ::lua.mvx
mcopy -i "$T/disk.img" "$LIST" ::suite.txt
mmd -i "$T/disk.img" ::t
mcopy -i "$T/disk.img" "$HERE"/lua-5.4.9-tests/*.lua ::t
(cd "$T" && timeout "${O5_TIMEOUT:-900}" "$EMU" --load "$O5/suite.mvx" --disk "$T/disk.img" --frames 1000000 --quiet --debug-fifo 8 > "$O5/$NAME.txt" 2>&1) || true
o=$O5/$NAME.txt
n=$(grep -cv '^#\|^$' "$LIST")
if ! { grep -qx 'O5LUA SUITE END 0 WRONG' "$o" && [ "$(grep -c 'SUITE .*\.lua 0 ' "$o")" = "$n" ] && grep -qx 'KERNEL HALT 0' "$o"; }; then
	grep '^SUITE\|^lua:\|CRASH\|PANIC' "$o"; echo "$NAME: FAILED ($o)"; exit 1
fi
echo "$NAME: $n files of lua-5.4.9-tests ok ($(awk '/SUITE .*\.lua 0 / { s += $4 } END { printf "%.0f", s / 1000 }' "$o") s emulated, the most stack $(awk '/SUITE .*\.lua 0 / { if ($7 > m) m = $7 } END { print m }' "$o") bytes)"
