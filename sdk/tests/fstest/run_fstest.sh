#!/bin/bash
# sdk make fstest: (run_fstest.sh [16|32]) a FAT image made by the host, fstest.mvx run on it in the emulator, then the image
# checked on the host with mtools (the files Malvina wrote, their bytes, the Cyrillic names).
set -e
SDK=$(cd "$(dirname "$0")/../.." && pwd)
B=$SDK/../build/sdk
IMG=$B/fstest.img
EMU=$SDK/../src/emu/build/malvina-emu
FAT=${1:-16}
rm -f "$IMG"
mkfs.fat -C -F $FAT -n MALVINA "$IMG" $([ $FAT = 32 ] && echo 65536 || echo 32768) >/dev/null   # FAT16 32 MB / FAT32 64 MB
printf 'written by the host\n' > "$B/host.txt"
MTOOLS_SKIP_CHECK=1 mcopy -i "$IMG" "$B/host.txt" ::HOST.TXT
out=$(timeout 300 "$EMU" --load "$B/fstest.mvx" --disk "$IMG" --frames 20000 --quiet)
echo "$out"
[[ $out == *"FSTEST OK"* ]] || { echo "fstest: FAIL on Malvina"; exit 1; }
SECTORS=$(( $(stat -c %s "$IMG") / 512 ))
[[ $out == *"disk: $SECTORS sectors"* ]] || { echo "fstest: mv_blk_sectors() is not the image's size"; exit 1; }
# again on the same disk (the board's AUTORUN runs it after every reset): what the first run left; BLK in the
# two-disk mode of the firmware (О3.6, no SD2 card): the image's size from the service sector
# --blk-latched: the write latch as an OS left it before a reset (armed, the image changed): FatFs's disk
# init must lift it (fs/diskio.c)
out=$(timeout 300 "$EMU" --load "$B/fstest.mvx" --disk "$IMG" --sd2 none --blk-latched --frames 20000 --quiet)
[[ $out == *"disk: $SECTORS sectors"* ]] || { echo "$out"; echo "fstest: two-disk mode: mv_blk_sectors() is not the image's size"; exit 1; }
[[ $out == *"FSTEST OK"* ]] || { echo "$out"; echo "fstest: a second run on the same disk FAILs"; exit 1; }
echo "fstest: a second run on the same disk: OK"
[[ $out == *"atexit ran"* ]] || { echo "fstest: atexit handler not run"; exit 1; }
export MTOOLS_SKIP_CHECK=1
fail=0
python3 -I - "$B" <<'PY' > "$B/big_expect.bin"
import sys
big = bytes((i * 7 + 3) & 255 for i in range(4097))
out, total, k = bytearray(), 0, 0
while total < 600000:
    n = 1 + (k * 977) % 4095
    n = min(n, 600000 - total)
    out += big[(k & 1):(k & 1) + n]
    total += n; k += 1
sys.stdout.buffer.write(out)
PY
mcopy -n -i "$IMG" ::big.bin "$B/big_got.bin"
cmp -s "$B/big_got.bin" "$B/big_expect.bin" && echo "host: big.bin = expected" || { echo "host: big.bin differs"; fail=1; }
mtype -i "$IMG" "::Документы/Привет.txt" | grep -q "Привет, Malvina!" && echo "host: Документы/Привет.txt ok" || { echo "host: cyrillic file missing"; fail=1; }
mtype -i "$IMG" "::Документы/notes2.txt" | head -1 | grep -qx "line XYZ even" && echo "host: notes2.txt ok" || { echo "host: notes2.txt wrong"; fail=1; }
mtype -i "$IMG" "::Документы/notes2.txt" | tail -1 | grep -qx "appended" && echo "host: append ok" || { echo "host: append missing"; fail=1; }
mdir -i "$IMG" ::tmp.del >/dev/null 2>&1 && { echo "host: tmp.del not removed"; fail=1; } || echo "host: tmp.del removed"
mtype -i "$IMG" ::unclosed.txt 2>/dev/null | grep -qx "not closed" && echo "host: unclosed.txt flushed + closed at exit" || { echo "host: unclosed.txt lost"; fail=1; }
fsck.fat -n "$IMG" >/dev/null 2>&1 && echo "host: fsck.fat clean" || { echo "host: fsck.fat found errors"; fsck.fat -n "$IMG" | head; fail=1; }
[ $fail = 0 ] && echo "fstest FAT$FAT OK (Malvina wrote, the host reads)" || exit 1
