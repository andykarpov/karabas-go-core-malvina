#!/bin/bash
# Ф6.6 boot ROM loader in the emulator (--no-eot: a program's end returns to the ROM):
#  1. no disk: the message; 2. a disk without FAT: the message;
#  3. FAT16 image with AUTORUN.MVX (= hello) + timer.mvx + clock.mvx: AUTORUN runs by itself, returns,
#     the menu lists the programs sorted; key 3 runs timer.mvx, it returns, Down + Enter... (script);
#  4. Esc during the AUTORUN second: the menu, AUTORUN not run; 5. a file that is not .mvx: an error, the menu stays.
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
B=$R/build/sdk
EMU=$R/src/emu/build/malvina-emu
ROM=$B/loader.rom
T=$B/loadertest
mkdir -p "$T"
fail=0
check() { if [[ $2 == *"$3"* ]]; then echo "ok   $1"; else echo "FAIL $1: no '$3'"; echo "$2" | head -40; fail=1; fi; }
nocheck() { if [[ $2 != *"$3"* ]]; then echo "ok   $1"; else echo "FAIL $1: '$3' found"; fail=1; fi; }
export MTOOLS_SKIP_CHECK=1

out=$($EMU --rom "$ROM" --frames 30 --quiet --final-shot "$T/nodisk.png")
check "no disk" "$out" "loader: no disk"

head -c 1048576 /dev/zero > "$T/raw.img"
out=$($EMU --rom "$ROM" --disk "$T/raw.img" --frames 30 --quiet)
check "no FAT" "$out" "loader: no FAT on the disk"

mk() { rm -f "$T/fat.img"; mkfs.fat -C -F 16 "$T/fat.img" 32768 >/dev/null; for f in "$@"; do mcopy -i "$T/fat.img" "${f%%=*}" "::${f##*=}"; done; }
mk "$B/hello.mvx=AUTORUN.MVX" "$B/timer.mvx=timer.mvx" "$B/clock.mvx=Clock.MVX"
printf 'not a program\n' > "$T/bad.mvx"; mcopy -i "$T/fat.img" "$T/bad.mvx" ::bad.mvx
mcopy -i "$T/fat.img" "$B/files.mvx" ::readme.txt                    # not .mvx: not listed
# frame 200: key 4 (timer.mvx: sorted AUTORUN, bad, Clock, timer); frame 600: key 2 (bad.mvx)
printf '200 key down 33\n201 key up 33\n600 key down 31\n601 key up 31\n' > "$T/keys.script"
out=$($EMU --rom "$ROM" --disk "$T/fat.img" --no-eot --frames 700 --quiet --script "$T/keys.script" --final-shot "$T/menu.png")
check "autorun runs" "$out" "loader: AUTORUN.MVX"
check "hello output" "$out" "Hello from Malvina!"
check "returned" "$out" "loader: the program returned, status 00000000"
check "menu sorted" "$out" $'1 AUTORUN.MVX\n2 bad.mvx\n3 Clock.MVX\n4 timer.mvx\nloader'
nocheck "readme not listed" "$out" "readme.txt"
check "key 4 runs timer" "$out" "loader: timer.mvx"
check "timer output" "$out" "$(head -1 "$R/sdk/examples/timer/expect.txt")"
n=$(grep -c "loader: AUTORUN.MVX" <<<"$out" || true)
[ "$n" = 1 ] && echo "ok   autorun only once ($n)" || { echo "FAIL autorun ran $n times"; fail=1; }
check "bad.mvx refused" "$out" $'loader: bad.mvx\nloader: failed'

printf '5 key down 41\n6 key up 41\n' > "$T/esc.script"
out=$($EMU --rom "$ROM" --disk "$T/fat.img" --no-eot --frames 120 --quiet --script "$T/esc.script")
nocheck "Esc: autorun skipped" "$out" "Hello from Malvina!"
check "Esc: menu" "$out" "loader: programs"

# FAT32, 14 programs + one with a Cyrillic name longer than the 63 bytes shown (it opens by its short
# name), the list scrolls: 14 x Down + Enter runs the last one, it ends with status 7
LONG="Очень длинное имя программы для проверки обрезки по символу UTF-8.mvx"
rm -f "$T/fat.img"; mkfs.fat -C -F 32 "$T/fat.img" 65536 >/dev/null
for i in $(seq -w 1 14); do mcopy -i "$T/fat.img" "$B/hello.mvx" "::prog$i.mvx"; done
mcopy -i "$T/fat.img" "$B/exit7.mvx" "::$LONG"
: > "$T/scroll.script"
for k in $(seq 0 13); do echo "$((40 + 4 * k)) key down 81" >> "$T/scroll.script"; echo "$((41 + 4 * k)) key up 81" >> "$T/scroll.script"; done
printf '120 key down 40\n121 key up 40\n' >> "$T/scroll.script"
out=$($EMU --rom "$ROM" --disk "$T/fat.img" --no-eot --frames 200 --quiet --script "$T/scroll.script" --shot 100:"$T/scroll.png" --final-shot "$T/back.png")
check "FAT32: listed last, cut at 63 bytes" "$out" $'  prog14.mvx\n  Очень длинное имя программы для пр\n'
check "long name runs" "$out" "exit7 runs"
check "status 7" "$out" "loader: the program returned, status 00000007"
nocheck "no autorun" "$out" "Hello from Malvina!"

# F5: the disk read again, the menu again with the same list
printf '60 key down 62\n61 key up 62\n' > "$T/f5.script"
out=$($EMU --rom "$ROM" --disk "$T/fat.img" --no-eot --frames 120 --quiet --script "$T/f5.script")
n=$(grep -c "^loader: programs" <<<"$out" || true)
[ "$n" = 2 ] && echo "ok   F5 reads the disk again" || { echo "FAIL F5: menu shown $n times"; fail=1; }

[ $fail = 0 ] && echo "loader OK" || exit 1
