#!/bin/bash
# О3.6 o3sd2: the media of the two-disk test. SD2 cards as cards are: an MBR, one FAT32 partition from 1 MiB.
#   mksd2.sh <dir>: sd2a.img (label SD2A, a.txt), sd2b.img (SD2B, b.txt), sd2c.img (exFAT SD2C, empty),
#   diskb.img (FAT16 O3FSB, other.txt)
set -e
D=$1
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC
card() {   # $1 image, $2 label, $3 file name, $4 contents
	rm -f -- "$1"
	truncate -s 40M "$1"
	printf 'label: dos\nstart=2048, type=c\n' | sfdisk -q "$1"
	rm -f -- "$T/p.img"
	mkfs.fat -C -F 32 -s 1 -n "$2" "$T/p.img" $(( (40 * 1024 - 1024) )) >/dev/null
	printf '%s' "$4" > "$T/f"
	mcopy -i "$T/p.img" "$T/f" "::$3"
	dd if="$T/p.img" of="$1" bs=1M seek=1 conv=notrunc status=none
	fsck.fat -n "$T/p.img" >/dev/null
}
card "$D/sd2a.img" SD2A a.txt "card A"
card "$D/sd2b.img" SD2B b.txt "card B"
# card C: exFAT (big cards come so); the host has no exFAT copy tool, Malvina writes on it, fsck.exfat reads
rm -f -- "$D/sd2c.img" "$T/p.img"
truncate -s 40M "$D/sd2c.img"
printf 'label: dos\nstart=2048, type=7\n' | sfdisk -q "$D/sd2c.img"
truncate -s 39M "$T/p.img"
mkfs.exfat -q -L SD2C "$T/p.img" > /dev/null
dd if="$T/p.img" of="$D/sd2c.img" bs=1M seek=1 conv=notrunc status=none
rm -f -- "$D/diskb.img"
mkfs.fat -C -F 16 -n O3FSB "$D/diskb.img" 16384 >/dev/null
printf 'the other image' > "$T/f"
mcopy -i "$D/diskb.img" "$T/f" ::other.txt
