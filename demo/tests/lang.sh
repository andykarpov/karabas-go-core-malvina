#!/bin/bash
# The language of the texts (lang.c) in the emulator: which locale.cfg wins. A frame of part 2's scroller tells.
set -e
cd "$(dirname "$0")/.."; W=$PWD/build/wlang; EMU=$PWD/../src/emu/build/malvina-emu
make -s >/dev/null; mkdir -p "$W"
export MTOOLS_SKIP_CHECK=1
img() {   # $1 = the image, $2 = the file in it, $3 = "lang = .." ("-": no file)
	rm -f "$W/$1"; mkfs.fat -C -F 16 -n LANG "$W/$1" 16384 >/dev/null
	[ "$3" = - ] && return 0
	local d=${2%/*}; mmd -i "$W/$1" "::${d%/*}" "::$d"
	printf 'tz = +03:00\n%s\nkeysw = ctrl+shift\n' "$3" | mcopy -i "$W/$1" - "::$2"
}
pic() { "$EMU" --load build/malvdemo.mvx --disk "$W/$1" ${2:+--sd2 "$W/$2"} --frames 2501 --quiet --shot "2500:$W/f.png" >/dev/null; md5sum < "$W/f.png"; }
SYS=System/Settings/locale.cfg; CARD=malvina/Settings/locale.cfg
img none.img $SYS -; img ru.img $SYS 'lang = ru'; img en.img $SYS 'lang = en'; img uk.img $SYS 'lang = uk'; img de.img $SYS 'lang = de'
img cru.img $CARD 'lang = ru'; img cen.img $CARD 'lang = en'; img cno.img $CARD -
EN=$(pic none.img); RU=$(pic ru.img); bad=0
[ "$EN" != "$RU" ] || { echo "lang: Russian and English look the same"; exit 1; }
is() { local g; g=$(pic "$2" "$3"); if [ "$g" = "${!1}" ]; then echo "lang: image ${2%.img}, card ${3:-none}: $1 ok"; else echo "lang: image ${2%.img}, card ${3:-none}: not $1: WRONG"; bad=1; fi; }
is EN en.img; is RU uk.img; is EN de.img
is RU en.img cru.img; is EN ru.img cen.img; is RU ru.img cno.img; is EN none.img cno.img
[ $bad = 0 ] && echo "lang: OK"
exit $bad
