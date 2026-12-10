#!/bin/bash
# О6.2 o6vol: mv_volume_watch and SD2's icon on the desktop (volmain.c); 4 frames of the volumes compared pixel by
# pixel (volcheck.py), then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>" <disk image> <card image>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7; DISK=$8; CARD=$9
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O6VOL END 0 WRONG", the kernel halts, no panic; the frames right
	cp "$DISK" "$T/disk.img"; cp "$DISK" "$T/diskb.img"; cp "$CARD" "$T/sd2a.img"
	rm -f -- "$T"/v*_000.png
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --disk-alt "$T/diskb.img" --sd2 none --sd2-alt "$T/sd2a.img" \
		--frames 3000 --quiet --debug-fifo 8 > "$O4/vol_out.txt" 2>&1) || true
	local o=$O4/vol_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|EMU MEDIA: cannot\|  WRONG$' "$o" && [ "$(grep -c '^O6VOL END' "$o")" = 1 ] \
		&& grep -qx 'O6VOL END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/volcheck.py" "$T" "$o" "$OS/wm/desk.h" "$HERE/../../fonts" > "$O4/vol_frame.txt" 2>&1
}

rm -f -- "$O4/vol_frame.txt"
passes "$O4/o6vol.mvx" || { grep -v ' ok$' "$O4/vol_out.txt" | grep -v '^EMU '; cat "$O4/vol_frame.txt" 2>/dev/null; for k in 1 2 3 4; do cp "$T/v${k}_000.png" "$O4/vol_look$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o6vol: FAILED"; exit 1; }
grep -c ' ok$' "$O4/vol_out.txt" | sed 's/^/o6vol: /; s/$/ checks ok/'
for k in 1 2 3 4; do cp "$T/v${k}_000.png" "$O4/vol_look$k.png"; done; echo "o6vol: frames to look at: $O4/vol_look1.png .. 4"
grep '^cost:' "$O4/vol_out.txt" | sed 's/^/o6vol: /'
sed 's/^volcheck/o6vol/' "$O4/vol_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o6vol: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o6vol: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o6vol: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "no message at a change"               dos/fs.c 's/^\t\twatch_tell((uint32_t)d);/\t\t(void)d;/'
mutant "the volume id from 0"                 dos/fs.c 's/m->volume = d + 1;/m->volume = d;/'
mutant "a dead task's place kept"             dos/fs.c 's/if (watches\[k\].port \&\& (!__mv_alive(watches\[k\].task) || !mv_port_signal(watches\[k\].port))) watches\[k\].port = 0;/(void)k;/'
mutant "the message not given to the watcher" dos/fs.c 's/mv_mem_give(m, w->task) == 0/1/'
mutant "stop does nothing"                    dos/fs.c 's/if (watches\[k\].task == t) watches\[k\].port = 0;/(void)k;/'
mutant "the same port twice"                  dos/fs.c 's/if (watches\[k\].port == p) { watches\[k\].type = q->n; watches\[k\].task = t; return 0; }/(void)0;/'
mutant "no limit of 8"                        dos/fs.c 's/if (free_k < 0) return MV_EBUSY;/if (free_k < 0) return 0;/'
mutant "a bad port taken"                     dos/fs.c 's/if (!mv_port_signal(p)) return MV_EINVAL;/(void)0;/'
mutant "SD2 never published"                  dos/fs.c 's/if (sec\[d\]) __mv_fs_media |= 1u << d; else/if (0) __mv_fs_media |= 1u << d; else/'
mutant "the desktop not redrawn at a change"  wm/wm.c 's/if ((__mv_fs_media >> 1 \& 1) != sd2_shown) { desk_draw_all(); return; }/(void)0;/'
mutant "SD2's icon where Диск is"             wm/wm.c 's/icon_at(IC_SD, DESK_SD_N, DISK_X - 16, 110);/icon_at(IC_SD, DESK_SD_N, DISK_X - 16, 40);/'
echo "o6vol: $n mutants caught"
