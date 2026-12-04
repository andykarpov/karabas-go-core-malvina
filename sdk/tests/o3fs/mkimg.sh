#!/bin/bash
# О3 o3fs: the FAT16 image the emulator mounts as BLK. FAT keeps local time: mtools writes it in UTC here
# (TZ=UTC), so a file's time reads back as 2026-12-04 12:34:56 while the RTC zone is not used (О3.5).
#   mkimg.sh <image> <args.mvx> <child.mvx>
set -e
IMG=$1; ARGS=$2; CHILD=$3
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC
printf 'hello from the fs task :)\n' > "$T/hello.txt"
printf 'Привет' > "$T/privet.txt"
printf 'deep\n' > "$T/deep.txt"
python3 -c "
import sys
x = 1; b = bytearray()
for i in range(100000):
    x = (x * 1103515245 + 12345) & 0xFFFFFFFF; b.append((x >> 16) & 0xFF)
open(sys.argv[1], 'wb').write(b)" "$T/big.bin"
touch -d '2026-12-04 12:34:56 UTC' "$T"/*
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O3FS "$IMG" 16384 >/dev/null
mcopy -m -i "$IMG" "$T/hello.txt" ::hello.txt
mcopy -m -i "$IMG" "$T/big.bin" ::big.bin
mcopy -m -i "$IMG" "$T/privet.txt" "::Привет, Мальвина.txt"
mmd -i "$IMG" ::dir ::dir/sub
mcopy -m -i "$IMG" "$T/deep.txt" ::dir/sub/deep.txt
mcopy -i "$IMG" "$ARGS" ::args.mvx
mcopy -i "$IMG" "$CHILD" ::dir/child.mvx
fsck.fat -n "$IMG" >/dev/null
