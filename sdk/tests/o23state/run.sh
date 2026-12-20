#!/bin/bash
# О23 o23state: the settings on SD2 in the emulator (statemain.c), both media checked on the host: the first start with a
# card, a new system image with the same card, no card, a full card, exFAT, a power cut after each sector written by the
# first start. Then the same against broken os/dos sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"
O3=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd); OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
P=@@1M                                  # the card's partition
# the system image as a release has it
python3 -c "open('$T/big.cfg','wb').write(bytes(i * 7 & 255 for i in range(9000)))"
printf 'a = image\n' > "$T/a.cfg"; printf 'gone\n' > "$T/gone.cfg"; printf 'ssid = home\n' > "$T/esp32.net"; printf 'other\n' > "$T/other.txt"
mkfs.fat -C -F 16 -n O23 "$T/disk0.img" 16384 >/dev/null
mmd -i "$T/disk0.img" ::System ::System/Settings ::System/Settings2 ::Documents ::Programs
mcopy -i "$T/disk0.img" "$T/a.cfg" "$T/big.cfg" "$T/gone.cfg" ::System/Settings/
mcopy -i "$T/disk0.img" "$T/esp32.net" "$T/other.txt" ::System/
mcopy -i "$T/disk0.img" "$T/other.txt" ::System/Settings2/x
printf 'image\n' | mcopy -i "$T/disk0.img" - ::Programs/p.mvx; printf 'q\n' | mcopy -i "$T/disk0.img" - ::Programs/q.mvx
image() { cp "$T/disk0.img" "$1/disk.img"; printf '%s' "$2" | mcopy -i "$1/disk.img" - ::mode.txt; }
go() {   # $1 = .mvx, $2 = the directory (disk.img, and sd2.img if there is a card), then more options
	local m=$1 d=$2; shift 2
	timeout 120 "$EMU" --load "$m" --disk "$d/disk.img" "$@" --frames 900 --quiet --debug-fifo 8 > "$d/out.txt" 2>&1 || true
}
ok() {
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|EMU MEDIA: cannot\|WRONG$' <(grep -v '^O23STATE END' "$1/out.txt") \
		&& grep -qx 'O23STATE END 0 WRONG' "$1/out.txt" && grep -qx 'KERNEL HALT 0' "$1/out.txt" && return 0
	grep 'WRONG\|PANIC\|EMU' "$1/out.txt"; echo "  ($1)"; return 1
}
f() { mtype -i "$1" "::$2" 2>/dev/null; }
sound() { dd if="$1" of="$1.p" bs=1M skip=1 status=none; fsck.fat -n "$1.p" >/dev/null 2>&1 || { echo "  fsck: $1"; return 1; }; }

t_first() {   # then "again": the state outlives the image
	local d=$2; mkdir "$d"; cp "$O3/sd2a.img" "$d/sd2.img"; image "$d" first
	go "$1" "$d" --sd2 "$d/sd2.img"; ok "$d" || return 1
	sound "$d/sd2.img" || return 1
	local c=$d/sd2.img$P
	[ "$(f "$c" malvina/Settings/a.cfg)" = "a = mine" ] && [ "$(f "$c" malvina/Settings/esp32.net)" = "ssid = work" ] || return 1
	f "$c" malvina/Settings/big.cfg | cmp -s - "$T/big.cfg" || { echo "  big.cfg"; return 1; }
	! mdir -b -i "$c" ::malvina/Settings.new >/dev/null 2>&1 || return 1
	[ "$(f "$c" a.txt)" = "card A" ] || return 1
	mdel -i "$d/disk.img" ::mode.txt; cp "$T/disk0.img" "$d/w.img"     # /disk: not a byte of the user's on it
	[ "$(f "$d/disk.img" System/Settings/a.cfg)" = "a = image" ] && [ "$(f "$d/disk.img" System/esp32.net)" = "ssid = home" ] \
		&& [ "$(f "$d/disk.img" System/Settings/gone.cfg)" = gone ] || { echo "  /disk was written"; return 1; }
	printf 'doc\n' | mcopy -i "$c" - ::malvina/Documents/d.txt
	image "$d" again; go "$1" "$d" --sd2 "$d/sd2.img"; ok "$d" && sound "$d/sd2.img"
}
t_over() {
	local d=$2; mkdir "$d"; cp "$O3/sd2a.img" "$d/sd2.img"; image "$d" over
	go "$1" "$d" --sd2 "$d/sd2.img"; ok "$d" && sound "$d/sd2.img"
}
t_exfat() {
	local d=$2; mkdir "$d"; cp "$O3/sd2c.img" "$d/sd2.img"; image "$d" first
	go "$1" "$d" --sd2 "$d/sd2.img"; ok "$d" || return 1
	dd if="$d/sd2.img" of="$d/p.img" bs=1M skip=1 status=none
	fsck.exfat -n "$d/p.img" >/dev/null 2>&1 || { echo "  fsck.exfat"; return 1; }
}
t_none() {
	local d=$2; mkdir "$d"; cp "$O3/sd2a.img" "$d/sd2.img"; image "$d" none
	go "$1" "$d" --sd2 none --sd2-alt "$d/sd2.img"; ok "$d" || return 1
	cmp -s "$d/sd2.img" "$O3/sd2a.img" || { echo "  the card was written"; return 1; }
	[ "$(f "$d/disk.img" System/Settings/a.cfg)" = "a = disk" ]
}
t_full() {
	local d=$2; mkdir "$d"; cp "$O3/sd2a.img" "$d/sd2.img"; image "$d" full
	local free=$(mdir -i "$d/sd2.img$P" :: | sed -n 's/ bytes free//p' | tr -cd 0-9)
	head -c $((free - 4096)) /dev/zero | mcopy -i "$d/sd2.img$P" - ::fill.bin
	go "$1" "$d" --sd2 "$d/sd2.img"; ok "$d" || return 1
	! mdir -b -i "$d/sd2.img$P" ::malvina/Settings >/dev/null 2>&1 && [ "$(f "$d/disk.img" System/Settings/a.cfg)" = "a = disk" ]
}
t_cut() {   # the power goes after the N-th sector written by the first start; the next start makes it whole
	local d=$2 w n k=0; mkdir "$d"; image "$d" start; cp "$d/disk.img" "$d/d0.img"
	cp "$O3/sd2a.img" "$d/sd2.img"; go "$1" "$d" --sd2 "$d/sd2.img" --blk-cut -1; ok "$d" || return 1
	w=$(sed -n 's/^BLK WRITES //p' "$d/out.txt"); [ "${w:-0}" -gt 20 ] || { echo "  writes: $w"; return 1; }
	for ((n = 1; n < w; n += ${CUT_STEP:-3})); do
		cp "$O3/sd2a.img" "$d/sd2.img"; cp "$d/d0.img" "$d/disk.img"
		go "$1" "$d" --sd2 "$d/sd2.img" --blk-cut "$n"
		grep -q "^BLK CUT after $n " "$d/out.txt" || { echo "  no cut at $n"; return 1; }
		go "$1" "$d" --sd2 "$d/sd2.img"; ok "$d" || { echo "  after the cut at $n of $w"; return 1; }
		for x in a.cfg big.cfg gone.cfg esp32.net; do
			f "$d/sd2.img$P" "malvina/Settings/$x" | cmp -s - "$T/$x" || { echo "  $x after the cut at $n of $w"; return 1; }
		done
		k=$((k + 1))
	done
	echo "$k of $w" > "$d/cuts"
}
R=
all() {   # $1 = .mvx, the tests at once into a new directory R
	local x p=0 pids=""
	R=$(mktemp -d -p "$T")
	for x in ${2:-first over exfat none full cut}; do "t_$x" "$1" "$R/$x" > "$R/$x.log" 2>&1 & pids="$pids $!"; done
	for x in $pids; do wait "$x" || p=1; done
	return $p
}
all "$O3/o23state.mvx" || { cat "$R"/*.log; echo "o23state: FAILED"; exit 1; }
echo "o23state: first start, a new image, the card's programs over the image's, exFAT, no card, a full card, $(cat "$R/cut/cuts") power cuts: ok"
n=0
mutant() {   # $1 = what, $2 = the tests that must see it, $3 = sed script on dos/fs.c
	local src=$OS/dos/fs.c o objs=""
	mut_gate "$src" || return 0
	sed "$3" "$src" > "$T/fs.c"
	cmp -s "$src" "$T/fs.c" && { echo "o23state: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$OS/dos" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/fs.o" "$T/fs.c"
	for o in $OBJS; do [ "$(basename "$o")" = fs.o ] && objs="$objs $T/fs.o" || objs="$objs $o"; done
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if all "$T/m.mvx" "$2"; then echo "o23state: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "esp32.net stays on /disk"         first 's/^\tif (strcasecmp(p, net)) return 0;/\treturn 0;/'
mutant "a name that only begins so"       first 's/ \&\& (!p\[n\] || p\[n\] == .\/.)) {/) {/'
mutant "the case of the names"            first 's/if (!strncasecmp(p, dir, n)/if (!strncmp(p, dir, n)/'
mutant "nothing copied"                   first 's/^\t\t\tif ((r = state_copy(a, b)) != FR_OK) break;/\t\t\t(void)0;/'
mutant "the old settings win again"       first 's/^\tif (r == FR_NO_FILE || r == FR_NO_PATH) r = state_make();/\tr = state_make(); if (r == FR_EXIST) r = FR_OK;/; s/#define STATE_DIR "1:\/malvina\/Settings"/&\n#define f_rename(x, y) (f_unlink(y "\/a.cfg"), f_unlink(y "\/esp32.net"), state_copy(x "\/a.cfg", y "\/a.cfg"), f_rename(x, y))\nstatic FRESULT state_copy(const char *from, const char *to);/; s/return f_rename(nw, STATE_DIR)/return f_rename(STATE_DIR ".new", STATE_DIR)/; s/f_rename(path, path2)/(f_rename)(path, path2)/g'
mutant "copied into its place at once"    cut   's/STATE_DIR "\.new", old/STATE_DIR, old/; s/^\treturn f_rename(nw, STATE_DIR);/\treturn FR_OK;/'
mutant "a full card not seen"             full  's/ \&\& w != n) r = FR_DENIED;/ \&\& w > n) r = FR_DENIED;/'
mutant "no Documents"                     first 's/^\tf_mkdir("1:\/malvina\/Documents");.*/\t(void)0;/'
mutant "the card's programs not read"     over  's/ over_path(path);$/ (void)0;/'
mutant "stat: the image's"                over  's/^\t\tover_path(path);/\t\t(void)0;/'
mutant "written into the card's"          over  's/if (acc == MV_O_RDONLY \&\& !(q->flags \& (MV_O_CREAT | MV_O_TRUNC))) over_path/over_path/'
mutant "a folder taken from the card"     over  's/ || (fi.fattrib \& AM_DIR)) return 0;$/) return 0;/'
mutant "all of System from the card"      over  's/"System\/Games\/", /"System\/", /'
mutant "no Programs made"                 over  's/^\tf_mkdir(OVER_DIR "\/Programs");/\t(void)0;/'
echo "o23state: $n mutations of fs caught"
