#!/bin/bash
# О3.6 o3sd2: the two-disk mode of BLK in the emulator (tests/o3fs/sd2main.c), the media checked on the host,
# then the same test against broken os/dos sources (each must fail).
#   sd2.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O3=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

passes() {   # $1 = .mvx: exactly one "O3SD2 END 0 WRONG", the kernel halts, no panic; the media as they must be
	local f
	for f in disk.img diskb.img sd2a.img sd2b.img sd2c.img; do cp "$O3/$f" "$T/$f"; done
	timeout 120 "$EMU" --load "$1" --disk "$T/disk.img" --disk-alt "$T/diskb.img" --sd2 none \
		--sd2-alt "$T/sd2a.img" --sd2-alt "$T/sd2b.img" --sd2-alt "$T/sd2c.img" --frames 1200 --quiet --debug-fifo 8 > "$O3/sd2_out.txt" 2>&1 || true
	local o=$O3/sd2_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|EMU MEDIA: cannot' "$o" && [ "$(grep -c '^O3SD2 END' "$o")" = 1 ] \
		&& grep -qx 'O3SD2 END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" && media_ok
}
media_ok() {
	# card B was taken out under open files: not one byte of it changed
	cmp -s "$O3/sd2b.img" "$T/sd2b.img" || { echo "card B changed"; return 1; }
	dd if="$T/sd2a.img" of="$T/pa.img" bs=1M skip=1 status=none
	fsck.fat -n "$T/pa.img" > /dev/null 2>&1 || { echo "card A: fsck"; return 1; }
	[ "$(mtype -i "$T/pa.img" ::new.txt)" = "written on A" ] || return 1
	mdir -b -i "$T/pa.img" ::d > /dev/null 2>&1 || { echo "card A: no d"; return 1; }
	fsck.fat -n "$T/disk.img" > /dev/null 2>&1 || { echo "disk: fsck"; return 1; }
	fsck.fat -n "$T/diskb.img" > /dev/null 2>&1 || { echo "diskb: fsck"; return 1; }
	[ "$(mtype -i "$T/diskb.img" ::o.txt)" = "on B" ] || return 1
	! mdir -b -i "$T/disk.img" ::o.txt > /dev/null 2>&1 || return 1
	dd if="$T/sd2c.img" of="$T/pc.img" bs=1M skip=1 status=none
	fsck.exfat -n "$T/pc.img" > /dev/null 2>&1 || { echo "card C: fsck.exfat"; return 1; }
}

passes "$O3/o3sd2.mvx" || { grep -v ' ok$' "$O3/sd2_out.txt"; echo "o3sd2: FAILED"; exit 1; }
grep -c ' ok$' "$O3/sd2_out.txt" | sed 's/^/o3sd2: /; s/$/ checks ok, the media as they must be/'

n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o3sd2: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o3sd2: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx" > /dev/null; then echo "o3sd2: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "SD2 sectors without their base"        dos/fs.c 's/{ .name = "sd2", .base = SD2SVC_SD2_BASE }/{ .name = "sd2" }/'
mutant "a changed medium's sectors stay cached" dos/fs.c 's/^\t\tcache_drop((uint32_t)d);/\t\t(void)0;/'
mutant "stale files flushed to the new medium"  dos/fs.c 's/^\t\t\tmv_free(o->f);          \/\* unflushed/\t\t\tif (o->f) { f_close(o->f); mv_free(o->f); } \/* unflushed/'
mutant "no stale mark"                          dos/fs.c 's/^\t\t\to->stale = 1;/\t\t\to->kind = o->kind;/'
mutant "no remount"                             dos/fs.c 's/^\t\tf_mount(&vols\[d\].fs, dr, 0);/\t\t(void)dr;/'
mutant "no periodic look at the service sector" dos/fs.c 's/if (!two_disks || mv_time_us() - media_at >= __mv_fs_media_poll_us) media_poll();/if (!two_disks) media_poll();/'
mutant "a BLK error is not looked into"         dos/fs.c 's/^\tmedia_poll();\n\treturn RES_ERROR;//; /^static DRESULT blk_failed/,/^}/ s/^\tmedia_poll();/\t(void)0;/'
mutant "a call on names not done again"         dos/fs.c 's/if (!named || pass) break;/break;/'
mutant "rename across volumes"                  dos/fs.c 's/if (path\[0\] != path2\[0\]) return MV_EXDEV;/(void)0;/'
mutant "the service sector's counters ignored"  dos/fs.c 's/if (cnt\[d\] != vols\[d\].seen || sec\[d\] != vols\[d\].sectors)/if (sec[d] != vols[d].sectors)/'
mutant "a stale write answers what it wrote"     dos/fs.c 's/if (o \&\& o->stale \&\& q.m.type != FS_CLOSE) { res = MV_ESTALE; break; }/if (0) break;/'
mutant "the service sector read before fs hears BLK" dos/fs.c 's/^\tmedia_start();$/\t(void)0;/; s/^\tblk_mask = 1u << bit;$/\tblk_mask = 1u << bit;\n\tmedia_start();/'
mutant "a medium not there still listed"        dos/fs.c 's/static int vol_present(uint32_t d) { return /static int vol_present(uint32_t d) { return vol_known(d) || /'
echo "o3sd2: $n mutations of dos caught"
