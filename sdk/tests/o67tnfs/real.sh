#!/bin/bash
# О67, by hand (not a check: it needs the Internet): TNFS.mvx in the emulator against a real server; frames r1 .. r3 into <out dir>.
#   real.sh <build dir> <emulator> <fonts image> <SD2 image> <server> <out dir>
set -e
O4=$1 EMU=$2 FONTS=$3 SD2=$4 HOST=$5 OUT=$6
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
export MTOOLS_SKIP_CHECK=1
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
cp "$FONTS" "$T/disk.img"
cp "$SD2" "$T/sd2.img"
mmd -i "$T/disk.img" ::Programs ::System/Settings 2>/dev/null || true
mcopy -o -i "$T/disk.img" "$SDK/apps/tnfs/ru.cat" ::System/Locale/ru/tnfs.cat
mcopy -o -i "$T/disk.img" "$O4/tnfs.mvx" ::Programs/TNFS.mvx
echo real > "$T/mode.txt"
mcopy -o -i "$T/disk.img" "$T/mode.txt" ::
mmd -i "$T/sd2.img@@1M" ::malvina ::malvina/Settings 2>/dev/null || true
echo "server $HOST $HOST" > "$T/cfg"
mcopy -o -i "$T/sd2.img@@1M" "$T/cfg" ::malvina/Settings/tnfs.cfg
(cd "$T" && timeout 300 "$EMU" --load "$O4/o67tnfs.mvx" --disk "$T/disk.img" --sd2 "$T/sd2.img" --frames 60000 --quiet --debug-fifo 8 --esp-net simnet) | grep -v '^EMU'
mkdir -p "$OUT"
cp "$T"/*_000.png "$OUT/"
mdir -/ -b -i "$T/sd2.img@@1M" ::malvina/TNFS
