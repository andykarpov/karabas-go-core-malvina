#!/bin/bash
# О5.8: the board's SD images (FAT16 16 MB, AUTORUN.MVX = the program, its files as in the emulator's test):
#   /malvina_o5pipe.img, o5pty, o5sh, o5cmd, o5lua - the tests that need no input: the DEBUG console = the
#   emulator's (build/o5board/*_emu.txt, made here), "... END 0 WRONG", "KERNEL HALT 0" (timings differ);
#   o5cmd is its board build: nothing under "/" (the board's /sd2 is the user's card);
#   /malvina_o5demo.img - the terminal to use (o5demo: sh, the commands, lua, EN / RU), runs until a reset.
# -> build/o5board/
set -e
SDK=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$SDK/../build" && pwd)
OUT=$B/o5board
EMU=$SDK/../src/emu/build/malvina-emu
make -s -C "$SDK" o5pipe o5pty O5_NO_MUTANTS=1 >/dev/null
make -s -C "$SDK" "$B/o5sh/o5sh.mvx" "$B/o5sh/disk.img" "$B/o5cmd/o5cmd_board.mvx" "$B/o5cmd/disk.img" \
	"$B/o5lua/o5lua.mvx" "$B/o5lua/disk.img" "$B/o5cmd/o5demo.mvx" "$B/o5term/disk.img" >/dev/null
mkdir -p "$OUT"
export MTOOLS_SKIP_CHECK=1
one() {   # name, program, image, END word, frames
	local img=$OUT/malvina_$1.img
	rm -f -- "$img"
	cp "$3" "$img"
	mcopy -i "$img" "$2" ::AUTORUN.MVX
	fsck.fat -n "$img" >/dev/null
	if [ "$1" != o5demo ]; then
		cp "$img" "$OUT/run.img"
		(cd "$OUT" && timeout 600 "$EMU" --load "$2" --disk "$OUT/run.img" --frames "$5" --quiet --debug-fifo 8 > "$OUT/${1}_emu.txt" 2>&1) || true
		rm -f -- "$OUT/run.img" "$OUT"/*_000.png
		grep -qx "$4 END 0 WRONG" "$OUT/${1}_emu.txt" && grep -qx 'KERNEL HALT 0' "$OUT/${1}_emu.txt" || { echo "mk_o5_img: $1 fails on the emulator"; exit 1; }
	fi
	echo "mk_o5_img: $img"
}
one o5pipe "$B/o5pipe/o5pipe.mvx" "$B/o5pipe/disk.img" O5PIPE 600
one o5pty "$B/o5pty/o5pty.mvx" "$B/o5pty/disk.img" O5PTY 600
one o5sh "$B/o5sh/o5sh.mvx" "$B/o5sh/disk.img" O5SH 20000
one o5cmd "$B/o5cmd/o5cmd_board.mvx" "$B/o5cmd/disk.img" O5CMD 20000
one o5lua "$B/o5lua/o5lua.mvx" "$B/o5lua/disk.img" O5LUA 20000
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
cp "$B/o5term/disk.img" "$T/demo.img"
printf 'print("Привет из Lua " .. _VERSION)\nfor i = 1, 5 do print(i, i * i) end\n' > "$T/hello.lua"
printf 'echo "Скрипт: $0, аргументы: $*"\nls -l /disk\ndf\n' > "$T/demo.sh"
mcopy -i "$T/demo.img" "$T/hello.lua" "$T/demo.sh" ::
one o5demo "$B/o5cmd/o5demo.mvx" "$T/demo.img" - 0
