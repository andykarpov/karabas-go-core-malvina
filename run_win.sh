#!/bin/bash
# Malvina: a program of the SDK in the emulator's window (builds what is missing).
#   ./run_win.sh             the list of programs
#   ./run_win.sh window      build/sdk/window.mvx in the window (--scale 2 etc. after the name)
# Keyboard goes to the machine; a click captures the mouse, Ctrl+Alt lets it go; close the window to end.
set -e
R=$(cd "$(dirname "$0")" && pwd)
nice -n 19 make -s -C "$R/src/emu" all win >/dev/null
nice -n 19 make -s -C "$R/sdk" -j 3 all >/dev/null 2>&1
if [ -z "$1" ]; then
	echo "programs (./run_win.sh <name>):"
	for f in "$R"/sdk/examples/*/; do n=$(basename "$f"); [ -f "$R/build/sdk/$n.mvx" ] && echo "  $n"; done
	exit 0
fi
P=$1; shift
M=$R/build/sdk/$P.mvx
[ -f "$M" ] || M=$P
exec "$R/src/emu/build/malvina-emu-win" --load "$M" --window "$@"
