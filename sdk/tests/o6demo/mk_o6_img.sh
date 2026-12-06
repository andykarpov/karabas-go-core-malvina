#!/bin/bash
# О6.1: the board's SD image /malvina_o6demo.img (FAT16 16 MB, AUTORUN.MVX = o6demo): o5term's disk (the fonts,
# /System/Bin: sh, the commands, lua) + /Programs (Terminal, Рисовалка, Часы) + /System/Settings/dock.cfg (Terminal
# and Рисовалка pinned; Часы not, to pin by the menu) + /System/Apps.mvx ("Все программы…"). Checked once on the emulator (boots, the terminal opens).
# -> build/o6board/
set -e
SDK=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$SDK/../build" && pwd)
OUT=$B/o6board
EMU=$SDK/../src/emu/build/malvina-emu
make -s -C "$SDK" "$B/o6board/o6demo.mvx" "$B/o5term/disk.img" "$B/sdk/o4/icon_paint.mvx" "$B/sdk/o4/icon_clock.mvx" "$B/o5term/term.mvx" "$B/sdk/o4/apps.mvx" >/dev/null
export MTOOLS_SKIP_CHECK=1
img=$OUT/malvina_o6demo.img
rm -f -- "$img"
cp "$B/o5term/disk.img" "$img"
mmd -i "$img" ::Programs ::System/Settings
mcopy -i "$img" "$B/o5term/term.mvx" ::Programs/Terminal.mvx
mcopy -i "$img" "$B/sdk/o4/icon_paint.mvx" ::Programs/Paint.mvx
mcopy -i "$img" "$B/sdk/o4/icon_clock.mvx" ::Programs/Clock.mvx
mcopy -i "$img" "$B/sdk/o4/apps.mvx" ::System/Apps.mvx
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
printf '# the programs pinned in the Dock, in order (wm writes it)\npin = /disk/Programs/Terminal.mvx\npin = /disk/Programs/Paint.mvx\n' > "$T/dock.cfg"
mcopy -i "$img" "$T/dock.cfg" ::System/Settings/dock.cfg
mcopy -i "$img" "$B/o6board/o6demo.mvx" ::AUTORUN.MVX
fsck.fat -n "$img" >/dev/null
cp "$img" "$T/run.img"
(cd "$T" && timeout 300 "$EMU" --load "$B/o6board/o6demo.mvx" --disk "$T/run.img" --frames 1500 --quiet --debug-fifo 8 > "$OUT/o6demo_emu.txt" 2>&1 && true) || true
grep -q '^o6demo: terminal [1-9]' "$OUT/o6demo_emu.txt" || { echo "mk_o6_img: o6demo does not start the terminal on the emulator"; cat "$OUT/o6demo_emu.txt"; exit 1; }
echo "mk_o6_img: $img"
