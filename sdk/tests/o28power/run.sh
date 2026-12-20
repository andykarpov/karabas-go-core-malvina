#!/bin/bash
# О28 o28power: switching off, restarts, the safe mode (OS-API 96), from the boot ROM on: powermain.c is AUTORUN.MVX and starts
# several times in one run of the emulator. Three runs at a time: A with a card, B without one (English, F8), C a card
# taken out under a file. O28POWER_UPDATE=1 MUTANTS=0: the references written, after a look. Then broken sources (each must fail).
#   run.sh <build dir> <emulator> <build/o4> <sd2a.img> <make> <cross> "<cflags>" "<ld>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"
O=$1; EMU=$2; O4=$3; SD2=$4; MAKE=$5; CROSS=$6; KCFLAGS=$7; LDCMD=$8; OBJS=$9; LIBS=${10}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
put() { printf "$3" | mcopy -o -i "$1" - "::$2"; }     # image, path, text

# the system's disk without the kernel, and the card
D=$T/disk0.img; C=$T/sd2.img; P=$C@@1M
cp "$O4/font.img" "$D"; cp "$SD2" "$C"
"$SDK/tests/l10n/add_ru.sh" "$D"
mmd -i "$D" ::Programs 2>/dev/null || true
mcopy -o -i "$D" "$O/stub.mvx" ::Programs/Stub.mvx
mcopy -o -i "$D" "$SDK/os/pics/Boot.mvp" ::System/Boot.mvp
put "$D" Programs/over.txt 'image\n'
put "$D" System/Settings/look.cfg 'theme = light\n'
mcopy -n -i "$D" ::System/Settings/locale.cfg "$T/ru.cfg"
mmd -i "$D" ::System/Keymaps 2>/dev/null || true
mcopy -o -i "$D" "$SDK/os/locale/keymaps/RU.kmap" "$SDK/os/locale/keymaps/UA.kmap" ::System/Keymaps/
printf 'keymaps = EN\nkeysw = alt+shift\n' >> "$T/ru.cfg"
mmd -i "$P" ::malvina ::malvina/Settings ::malvina/Programs ::malvina/Packages ::malvina/Documents
mcopy -i "$P" "$T/ru.cfg" ::malvina/Settings/locale.cfg
put "$P" malvina/Settings/look.cfg 'theme = dark\n'
put "$P" malvina/Settings/autostart.cfg 'run = /disk/Programs/Stub.mvx\n'
put "$P" malvina/Settings/esp32.net 'mine\n'
put "$P" malvina/Settings/games.cfg 'player = me\n'
put "$P" malvina/Programs/over.txt 'card\n'
put "$P" malvina/Packages/over.pkg 'ver 1\nshow 1.0\nos 0.1\nfile Programs/over.txt\n'
put "$P" malvina/Documents/d.txt 'doc\n'

OFF=${O28_OFF:-4400}                    # run A is switched off before this frame: the frame, then a key
pixels() { python3 -c "import sys; from PIL import Image; sys.stdout.buffer.write(Image.open(sys.argv[1]).convert('RGB').tobytes())" "$1" 2>/dev/null; }
one() {   # $1 the run, $2 the directory, $3 the kernel, $4 Power.mvx, $5 the boot ROM
	local d=$2 o=() n=6000
	mkdir -p "$d"; cp "$D" "$d/disk.img"
	mcopy -o -i "$d/disk.img" "$4" ::System/Power.mvx
	mcopy -o -i "$d/disk.img" "$3" ::AUTORUN.MVX
	put "$d/disk.img" run.txt "$1"
	: > "$d/script"
	case $1 in
	A) cp "$C" "$d/sd2.img"; o=(--sd2 "$d/sd2.img"); n=$((OFF + 900))
	   put "$d/disk.img" System/Settings/locale.cfg 'lang = en\n'
	   printf '%d shot %s\n%d key down 44\n%d key up 44\n' "$OFF" "$d/off.png" $((OFF + 5)) $((OFF + 8)) > "$d/script" ;;
	B) o=(--sd2 none)
	   put "$d/disk.img" System/Settings/locale.cfg 'lang = en\nkeysw = caps\n'
	   put "$d/disk.img" System/Settings/look.cfg 'theme = dark\n'
	   put "$d/disk.img" System/Settings/games.cfg 'player = me\n'
	   printf '54 shot %s\n55 key down 65\n56 key up 65\n60 shot %s\n' "$d/rom.png" "$d/romsafe.png" > "$d/script" ;;
	C) cp "$C" "$d/sd2.img"; o=(--sd2 "$d/sd2.img") ;;
	esac
	(cd "$d" && timeout "${O4_TIMEOUT:-120}" "$EMU" --rom "$5" --disk disk.img "${o[@]}" --script script --rtc "2026-12-20 18:01:00" \
		--frames "$n" --quiet --debug-fifo 8 > out.txt 2>&1) || true
	for f in "$d"/*_000.png; do [ -e "$f" ] && mv "$f" "${f%_000.png}.png"; done
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|CRASH\|mv_free:\|  WRONG$\|exception' "$d/out.txt" \
		&& [ "$(grep -c '^POWER START' "$d/out.txt")" = "$6" ] && grep -q "^O28POWER END $1. 0 WRONG" "$d/out.txt" \
		&& fsck.fat -n "$d/disk.img" > "$d/fsck.txt" 2>&1 \
		&& { [ "$1" != A ] || [ -n "$O28POWER_UPDATE" ] || cmp -s <(pixels "$d/off.png") <(pixels "$HERE/ref/off.png"); }
}
R=
all() {   # kernel, Power.mvx, the ROM: into a new directory R
	local ok=0 p pids=
	R=$(mktemp -d -p "$T")
	one A "$R/A" "$1" "$2" "$3" 4 & pids="$!"
	one B "$R/B" "$1" "$2" "$3" 3 & pids="$pids $!"
	one C "$R/C" "$1" "$2" "$3" 2 & pids="$pids $!"
	for p in $pids; do wait "$p" || ok=1; done
	mkdir "$R/f"; cp "$R"/[ABC]/*.png "$R/f/" 2>/dev/null || true
	return $ok
}
ROM=$O/../loader.rom; KERNEL=$O/powermain.mvx; POWER=$O4/power.mvx
ok=0; all "$KERNEL" "$POWER" "$ROM" || ok=1
rm -rf -- "${O:?}/last"; mkdir "$O/last"; cp "$R/f/"*.png "$O/last/" 2>/dev/null || true
for r in A B C; do cp "$R/$r/out.txt" "$O/last/$r.txt"; done
[ $ok = 0 ] || { grep -h 'WRONG$\|PANIC\|CRASH\|exception\|^POWER\|^O28POWER\|DEBUG' "$R"/[ABC]/out.txt | grep -v ' ok$'; echo "o28power: FAILED ($O/last)"; exit 1; }
echo "o28power: $(cat "$R"/[ABC]/out.txt | grep -c ' ok$') checks ok, 9 starts of 3 machines"
python3 "$HERE/powercheck.py" "$R/f" "$HERE/ref" ${O28POWER_UPDATE:+--update} | sed 's/^powercheck/o28power/'; [ "${PIPESTATUS[0]}" = 0 ]

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0; pids=()
mutant() {   # $1 = what, $2 = the run that must fail, $3 = the source under sdk/ (or loader), $4 = sed script; three at a time
	local src=$SDK/$3 base d=$T/m$n k=$KERNEL a=$POWER r=$ROM o objs="" c=$2
	[ "$3" = loader ] && src=$SDK/../src/sw/loader/loader.c
	mut_gate "$src" || return 0
	base=$(basename "$src"); mkdir "$d"
	sed "$4" "$src" > "$d/$base"
	cmp -s "$src" "$d/$base" && { echo "o28power: mutation '$1' changed nothing"; exit 1; }
	(
		case $3 in
		apps/*) $MAKE power-mut PW_SRC="$d/$base" PW_OUT="$d/p" CC="${CROSS}gcc -I$SDK/apps/power -I$SDK/os/dos" > "$d/log" 2>&1 || { echo "o28power: mutation '$1' does not build"; exit 1; }
			a=$d/p.mvx ;;
		loader) $MAKE loader-mut LDM_SRC="$d/$base" LDM_OUT="$d/l" > "$d/log" 2>&1 || { echo "o28power: mutation '$1' does not build"; exit 1; }
			r=$d/l.rom ;;
		*)	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$SDK/os/kernel" -c -o "$d/m.o" "$d/$base" || exit 1
			for o in $OBJS; do [ "$(basename "$o")" = "${base%.c}.o" ] && objs="$objs $d/m.o" || objs="$objs $o"; done
			$LDCMD -o "$d/m.elf" $objs $LIBS || exit 1
			python3 "$SDK/tools/mkmvx.py" "$d/m.elf" "$d/k.mvx" --bootpic --cross "$CROSS" > /dev/null
			k=$d/k.mvx ;;
		esac
		case $c in A) s=4 ;; B) s=3 ;; C) s=2 ;; esac
		if one $c "$d/$c" "$k" "$a" "$r" $s; then echo "o28power: mutation '$1' NOT caught"; exit 1; fi
	) & pids+=($!)
	n=$((n + 1))
	if [ ${#pids[@]} = 3 ]; then joined; fi
}
joined() { local p e=0; for p in "${pids[@]}"; do wait "$p" || e=1; done; pids=(); [ $e = 0 ] || exit 1; }
W=os/wm/wm.c; F=os/dos/fs.c; P=apps/power/power.c
mutant "a dialog is no question"              A $W 's/if (question) { cl_p\[k\].gone = 0; return MV_CLOSING_ASKS; }//'
mutant "the window before its dialog"         A $W 's/i < WMAX \&\& !dlg; i++)/i < WMAX; i++)/; s/else if (!dlg \&\& cl_sent\[i\] != handle(i)) {/else if (0) {/'
mutant "never refused"                        A $W 's/ >= __mv_wm_refuse_us ? MV_CLOSING_REFUSED/ >= 1000000000u ? MV_CLOSING_REFUSED/'
mutant "the programs of the start in safe mode" A $W 's/if (oi.boot_flags \& MV_BOOT_SAFE) {     /if (0) {     /'
mutant "the card's programs in safe mode"     A $F 's/safe_mode = __mv_safe_mode();/safe_mode = 0;/'
mutant "the network lost with the settings"   A $F 's|"/esp32.net", "/games.cfg"|"/games.cfg"|'
mutant "the open files not synced"           A $F 's/if (q.n \&\& (res = sync_all()) < 0 \&\& q.n != 2) break;//'
mutant "the cut installs finished in safe mode" A os/dos/dos.c 's/if (on == 1 \&\& !__mv_safe_mode()) {/if (on == 1) {/'
mutant "an error not told"                    C os/exec/proc.c 's/if (r \&\& !force) return r;/(void)force;/'
# (FS_QUIT n = 2, an error of sync_all passed over: no run here makes sync_all fail - a taken out card is MV_ESTALE of n = 3)
mutant "the caller asked too"                 A $W 's/return wins\[i\].owner \&\& wins\[i\].owner != by \&\& /return wins[i].owner \&\& /'
mutant "busy taken for No"                    A $W 's/if (busy) { cl_p\[k\].gone = 0; return MV_CLOSING_WAIT; }//'
mutant "the language's file not kept"         B $P 's|^\tif (r >= 0) r = copy(SET_DISK ".old/locale.cfg".*||'
mutant "a lost file is no error"              C $F 's/obj\[i\].wr \&\& obj\[i\].stale) res = MV_ESTALE/0) res = MV_ESTALE/'
mutant "the look written in safe mode"        A $W 's/^\tif (look_safe()) return 0;//'
mutant "the look read in safe mode"           A $W 's/fd = look_safe() ? -1 : mv_open/fd = mv_open/'
mutant "locale.cfg written in safe mode"      A os/locale/locale.c 's/^\tif (safe) return 0;//'
mutant "its keyboards in safe mode"           A os/locale/locale.c 's/: "EN");/: "EN"); r.on[0] = 0;/'
mutant "the word stays for the next start"    A os/kernel/task.c 's/^\tMV_BOOT_SAFEM = 0; .*//; s/boot_flags = MV_BOOT_SAFEM == MV_BOOT_SAFEOK/boot_flags = 0/'
mutant "a restart in safe mode is ordinary"   A os/kernel/boot.c 's/if (how == MV_DOWN_SAFE) MV_BOOT_SAFEM/if (0) MV_BOOT_SAFEM/'
mutant "no key is waited for"                 A os/kernel/boot.c 's/if (how == MV_DOWN_OFF) {/if (0) {/'
mutant "F8 not looked at"                     B loader 's/safe = k == MV_KEY_F8;/(void)k;/; s/key() == MV_KEY_F8/0/'
mutant "the system's word not read"           A loader 's/safe = first \&\& MV_BOOT_SAFEM == MV_BOOT_SAFEOK;/safe = 0;/'
mutant "the settings only moved"              B $P 's|^\tif (r >= 0) r = copy(SET_DISK ".old/games.cfg".*||'
mutant "the programs not removed"             A $P 's/if (r >= 0 \&\& fix_pkg) r = packages_remove();//'
mutant "a cut install goes on"                A $P 's/for (int k = 0; k < 3; k++)$/for (int k = 0; k < 2; k++)/'
mutant "the hung one is never named"          A $P 's/now - since >= HUNG_US/0/'
mutant "the error ignored"                    C $P 's/while ((r = mv_shutdown(how)) < 0) {/while ((r = mv_shutdown(how | MV_DOWN_FORCE)) < 0) {/'
joined
echo "o28power: $n mutations caught"
