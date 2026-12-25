#!/bin/bash
# О59.3: a real site in «Норка» on the emulator, by hand (no test): through a gateway that runs already on 127.0.0.1.
#   real.sh <gateway port> <script: see burmain.c, script_run> <folder of the frames>     (from the root; after make -C sdk o37burrow)
set -e
P=$1; SCRIPT=$2; OUT=$3; O4=$(realpath build/sdk/o4); T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC
cp "$O4/font.img" "$T/disk.img"; mmd -i "$T/disk.img" ::Programs ::System/Settings 2>/dev/null || true
echo script > "$T/mode.txt"; echo 1 1 1 1 "$P" > "$T/ports.txt"; cp "$SCRIPT" "$T/script.txt"
mcopy -o -i "$T/disk.img" "$T/mode.txt" "$T/ports.txt" "$T/script.txt" ::
mcopy -o -i "$T/disk.img" "$O4/burrow.mvx" ::Programs/Burrow.mvx
sdk/tests/l10n/add_ru.sh "$T/disk.img" > /dev/null 2>&1 || true
(cd "$T" && timeout "${REAL_TIMEOUT:-200}" "$EMU" --load "$O4/o37burrow.mvx" --disk "$T/disk.img" --frames 900000 --quiet --debug-fifo 8 --esp-net simnet > out.txt 2>&1) || true
grep 'PANIC\|CRASH\|DEBUG FIFO\|WRONG\|mv_free:\|^script:\|HALT' "$T/out.txt" || tail -5 "$T/out.txt"
mkdir -p "$OUT"
for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$OUT/$(basename "$f" _000.png).png"; done
