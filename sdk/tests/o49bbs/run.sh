#!/bin/bash
# О49 o49bbs: «BBS» — bbscore.c on the PC (bbhost.c), then BBS.mvx in the emulator (bbmain.c) against bbssrv.py on this PC (made-up
# screens). Frames against ref/ (bbscheck.py; O49_UPDATE=1 make o49bbs: written, after a look). Then the same against broken
# sources of bbscore.c (on the PC) and bbs.c (in the emulator).
# О52: files by ZMODEM: zmodem.c's two sides on the PC (zmhost.c), then BBS.mvx with an SD2 card against zmpy.py: the files compared.
#   run.sh <build dir> <emulator> <kernel test .mvx> <BBS.mvx> "<bbs rebuild>" <fonts image> <SD2 image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; FONTS=$6 SD2=$7
UPDATE=${O49_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC

host() {   # $1 = bbscore.c: bbhost passes
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/bbs" -o "$T/bbhost" "$HERE/bbhost.c" "$1" 2> "$T/cc.log" \
		&& timeout 30 "$T/bbhost" > "$T/host.txt" 2>&1   # a mutant may loop
}
zhost() {  # $1 = zmodem.c: zmhost passes
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/bbs" -DZMC="\"$1\"" -o "$T/zmhost" "$HERE/zmhost.c" 2> "$T/cc.log" \
		&& timeout 30 "$T/zmhost" > "$T/zhost.txt" 2>&1
}
host "$SDK/apps/bbs/bbscore.c" || { cat "$T/cc.log" "$T/host.txt"; echo "o49bbs: FAILED (bbhost)"; exit 1; }
echo "o49bbs: core: $(grep -c ' ok$' "$T/host.txt") checks ok"
zhost "$SDK/apps/bbs/zmodem.c" || { cat "$T/cc.log"; grep -v ' ok$' "$T/zhost.txt"; echo "o49bbs: FAILED (zmhost)"; exit 1; }
echo "o49bbs: ZMODEM: $(grep -c ' ok$' "$T/zhost.txt") checks ok"
xhost() {  # $1 = xfer.c: xfhost passes
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/bbs" -DXFC="\"$1\"" -o "$T/xfhost" "$HERE/xfhost.c" 2> "$T/cc.log" \
		&& timeout 30 "$T/xfhost" > "$T/xhost.txt" 2>&1
}
xhost "$SDK/apps/bbs/xfer.c" || { cat "$T/cc.log"; grep -v ' ok$' "$T/xhost.txt"; echo "o49bbs: FAILED (xfhost)"; exit 1; }
echo "o49bbs: XMODEM, Punter: $(grep -c ' ok$' "$T/xhost.txt") checks ok"
if command -v sz > /dev/null && command -v rz > /dev/null; then       # other people's ZMODEM: lrzsz of this PC
	gcc -std=gnu99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/bbs" -o "$T/zmreal" "$HERE/zmreal.c" "$SDK/apps/bbs/zmodem.c"
	python3 "$HERE/zmreal.py" "$T/zmreal" "$T" > "$T/real.txt" 2>&1 || { grep -v ' ok$' "$T/real.txt"; echo "o49bbs: FAILED (sz, rz)"; exit 1; }
	echo "o49bbs: sz and rz: $(grep -c ' ok$' "$T/real.txt") checks ok"
	gcc -std=gnu99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/bbs" -o "$T/xfreal" "$HERE/xfreal.c" "$SDK/apps/bbs/xfer.c"
	python3 "$HERE/xfreal.py" "$T/xfreal" "$T" > "$T/xreal.txt" 2>&1 || { grep -v ' ok$' "$T/xreal.txt"; echo "o49bbs: FAILED (sx, rx)"; exit 1; }
	echo "o49bbs: sx and rx: $(grep -c ' ok$' "$T/xreal.txt") checks ok"
else echo "o49bbs: no lrzsz here: sz and rz NOT checked"; fi

cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System/Settings ::Documents 2>/dev/null || true
python3 -c "import sys; sys.stdout.buffer.write(bytes(i * i >> 3 & 255 for i in range(5000)))" > "$T/up"
touch -d "2026-12-20 12:00:00" "$T/up"
mcopy -o -m -i "$T/base.img" "$T/up" "::Documents/письмо 1.txt"

python3 "$HERE/nappage.py" view > "$T/light.nap"

zfiles() {   # the files on the card: whole, under the right names, nothing else
	local f=$T/sd2.img@@1M n; rm -f -- "$T"/z_*
	mdir -b -i "$f" ::Downloads > "$T/z_dir" 2>&1
	n=$(grep -c . "$T/z_dir")
	mcopy -n -i "$f" ::Downloads/picture.ans "$T/z_40" && mcopy -n -i "$f" ::Downloads/readme.txt "$T/z_50" \
		&& mcopy -n -i "$f" "::Downloads/picture (2).ans" "$T/z_51" \
		&& cmp "$T/z_40" "$T/zd/40" && cmp "$T/z_50" "$T/zd/50" && cmp "$T/z_51" "$T/zd/51" && cmp "$T/up" "$T/zd/got" && [ "$n" = 5 ] \
		&& mcopy -n -i "$f" ::Downloads/disk.xex "$T/z_x" && mcopy -n -i "$f" ::Downloads/game.prg "$T/z_p" && cmp "$T/z_x" "$T/zd/xsent" && cmp "$T/z_p" "$T/zd/psent" \
		&& cmp "$T/up" "$T/zd/pgot" && cmp -n 5000 "$T/up" "$T/zd/xgot" \
		|| { echo "o49bbs: the files on SD2 are wrong: $(tr '\n' ' ' < "$T/z_dir")"; return 1; }
}

passes() {   # $1 = BBS.mvx
	local o=$O4/o49b_out.txt
	[ -n "$SRV" ] && kill "$SRV" 2>/dev/null && wait "$SRV" 2>/dev/null || true
	rm -f -- "$T"/*_000.png "$T/ports" "$O4/o49b_check.txt" "$T"/zd/*
	mkdir -p "$T/zd"
	python3 -u "$HERE/bbssrv.py" "$O4/o49b_srv.log" "$T/zd" > "$T/ports" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
	cut -d' ' -f2- "$T/ports" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	cp "$SD2" "$T/sd2.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$T/light.nap" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/BBS.mvx
	(cd "$T" && timeout "${O49_TIMEOUT:-400}" "$EMU" --load "$TEST" --disk "$T/disk.img" --sd2 "$T/sd2.img" --frames 90000 --quiet --debug-fifo 8 \
		--esp-net simnet > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx "O49BBS END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/bbscheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/o49b_check.txt" 2>&1 \
		&& zfiles >> "$O4/o49b_check.txt" 2>&1
}
s=$SECONDS
passes "$APP" || { grep -v ' ok$' "$O4/o49b_out.txt" | grep -v '^EMU ' | tail -30; cat "$O4/o49b_check.txt" 2>/dev/null || true
	rm -rf -- "${O4:?}/o49b_fail"; mkdir -p "$O4/o49b_fail"; cp "$T"/*.png "$O4/o49b_fail/" 2>/dev/null || true; echo "o49bbs: FAILED (frames: $O4/o49b_fail)"; exit 1; }
echo "o49bbs: $(grep -c ' ok$' "$O4/o49b_out.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^bbscheck: //' "$O4/o49b_check.txt")"
for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/o49b_$(basename "$f" _000.png).png"; done
echo "o49bbs: frames to look at: $O4/o49b_b1.png .. b18.png"

[ -n "$O49_NO_MUTANTS" ] && exit 0
n=0
cmutant() {   # $1 = what, $2 = sed script on apps/bbs/bbscore.c: bbhost must fail
	mut_gate "$SDK/apps/bbs/bbscore.c" || return 0
	sed "$2" "$SDK/apps/bbs/bbscore.c" > "$T/bbscore.c"
	cmp -s "$SDK/apps/bbs/bbscore.c" "$T/bbscore.c" && { echo "o49bbs: mutation '$1' changed nothing"; exit 1; }
	if host "$T/bbscore.c"; then echo "o49bbs: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
zcmutant() {  # $1 = what, $2 = sed script on apps/bbs/zmodem.c: zmhost must fail
	mut_gate "$SDK/apps/bbs/zmodem.c" || return 0
	sed "$2" "$SDK/apps/bbs/zmodem.c" > "$T/zmodem.c"
	cmp -s "$SDK/apps/bbs/zmodem.c" "$T/zmodem.c" && { echo "o49bbs: mutation '$1' changed nothing"; exit 1; }
	if zhost "$T/zmodem.c"; then echo "o49bbs: mutation '$1' NOT caught"; exit 1; fi
	[ -s "$T/cc.log" ] && { cat "$T/cc.log"; echo "o49bbs: mutation '$1' does not build"; exit 1; }
	n=$((n + 1))
}
zmutant() {   # $1 = what, $2 = sed script on apps/bbs/zfiles.h
	mut_gate "$SDK/apps/bbs/zfiles.h" || return 0
	sed "$2" "$SDK/apps/bbs/zfiles.h" > "$T/zfiles.h"
	cmp -s "$SDK/apps/bbs/zfiles.h" "$T/zfiles.h" && { echo "o49bbs: mutation '$1' changed nothing"; exit 1; }
	sed "s|\"../online/online.h\"|\"$SDK/apps/online/online.h\"|; s|\"zfiles.h\"|\"$T/zfiles.h\"|" "$SDK/apps/bbs/bbs.c" > "$T/bbs.c"
	$REBUILD BBS_SRC="$T/bbs.c" BBS_OUT="$T/m" > /dev/null 2>&1 || { echo "o49bbs: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 O49_TIMEOUT=200 passes "$T/m.mvx"; then echo "o49bbs: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
rmutant() {   # $1 = what, $2 = sed script on apps/bbs/ripscr.h
	mut_gate "$SDK/apps/bbs/ripscr.h" || return 0
	sed "$2" "$SDK/apps/bbs/ripscr.h" > "$T/ripscr.h"
	cmp -s "$SDK/apps/bbs/ripscr.h" "$T/ripscr.h" && { echo "o49bbs: mutation '$1' changed nothing"; exit 1; }
	sed "s|\"../online/online.h\"|\"$SDK/apps/online/online.h\"|; s|\"ripscr.h\"|\"$T/ripscr.h\"|" "$SDK/apps/bbs/bbs.c" > "$T/bbs.c"
	$REBUILD BBS_SRC="$T/bbs.c" BBS_OUT="$T/m" > /dev/null 2>&1 || { echo "o49bbs: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 O49_TIMEOUT=200 passes "$T/m.mvx"; then echo "o49bbs: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
nmutant() {   # $1 = what, $2 = sed script on apps/bbs/napscr.h
	mut_gate "$SDK/apps/bbs/napscr.h" || return 0
	sed "$2" "$SDK/apps/bbs/napscr.h" > "$T/napscr.h"
	cmp -s "$SDK/apps/bbs/napscr.h" "$T/napscr.h" && { echo "o49bbs: mutation '$1' changed nothing"; exit 1; }
	sed "s|\"../online/online.h\"|\"$SDK/apps/online/online.h\"|; s|\"napscr.h\"|\"$T/napscr.h\"|" "$SDK/apps/bbs/bbs.c" > "$T/bbs.c"
	$REBUILD BBS_SRC="$T/bbs.c" BBS_OUT="$T/m" > /dev/null 2>&1 || { echo "o49bbs: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 O49_TIMEOUT=200 passes "$T/m.mvx"; then echo "o49bbs: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
omutant() {   # $1 = what, $2 = sed script on apps/online/online.h
	mut_gate "$SDK/apps/online/online.h" || return 0
	sed "$2" "$SDK/apps/online/online.h" > "$T/online.h"
	cmp -s "$SDK/apps/online/online.h" "$T/online.h" && { echo "o49bbs: mutation '$1' changed nothing"; exit 1; }
	sed "s|\"../online/online.h\"|\"$T/online.h\"|" "$SDK/apps/bbs/bbs.c" > "$T/bbs.c"
	$REBUILD BBS_SRC="$T/bbs.c" BBS_OUT="$T/m" > /dev/null 2>&1 || { echo "o49bbs: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 O49_TIMEOUT=200 passes "$T/m.mvx"; then echo "o49bbs: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on apps/bbs/bbs.c
	mut_gate "$SDK/apps/bbs/bbs.c" || return 0
	sed "$2" "$SDK/apps/bbs/bbs.c" > "$T/bbs.c"
	cmp -s "$SDK/apps/bbs/bbs.c" "$T/bbs.c" && { echo "o49bbs: mutation '$1' changed nothing"; exit 1; }
	sed -i "s|\"../online/online.h\"|\"$SDK/apps/online/online.h\"|" "$T/bbs.c"
	$REBUILD BBS_SRC="$T/bbs.c" BBS_OUT="$T/m" > /dev/null 2>&1 || { echo "o49bbs: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 O49_TIMEOUT=200 passes "$T/m.mvx"; then echo "o49bbs: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
tmutant() {   # О63: $1 = what, $2 = sed script on apps/bbs/retro.h: bbhost must fail
	mut_gate "$SDK/apps/bbs/retro.h" || return 0
	cp "$SDK/apps/bbs/bbscore.c" "$T/bbscore.c"
	sed "$2" "$SDK/apps/bbs/retro.h" > "$T/retro.h"
	cmp -s "$SDK/apps/bbs/retro.h" "$T/retro.h" && { echo "o49bbs: mutation '$1' changed nothing"; exit 1; }
	if host "$T/bbscore.c"; then echo "o49bbs: mutation '$1' NOT caught"; exit 1; fi
	[ -s "$T/cc.log" ] && { cat "$T/cc.log"; echo "o49bbs: mutation '$1' does not build"; exit 1; }
	rm -- "$T/retro.h"
	n=$((n + 1))
}
xmutant() {   # О63: $1 = what, $2 = sed script on apps/bbs/xfer.c: xfhost must fail
	mut_gate "$SDK/apps/bbs/xfer.c" || return 0
	sed "$2" "$SDK/apps/bbs/xfer.c" > "$T/xfer.c"
	cmp -s "$SDK/apps/bbs/xfer.c" "$T/xfer.c" && { echo "o49bbs: mutation '$1' changed nothing"; exit 1; }
	if xhost "$T/xfer.c"; then echo "o49bbs: mutation '$1' NOT caught"; exit 1; fi
	[ -s "$T/cc.log" ] && { cat "$T/cc.log"; echo "o49bbs: mutation '$1' does not build"; exit 1; }
	n=$((n + 1))
}
tmutant "the other set: what is there stays"       's/l\[x\] ^= RT_LOW;/(void)l[x];/'
tmutant "Return leaves it reversed"                's/case 13: b->inv = 0; rt_nl(b);/case 13: rt_nl(b);/'
tmutant "ESC shows the line's end too"             's/^\tif (c == 155) { rt_nl(b); return; }$/\tif (c == 155 \&\& !esc) { rt_nl(b); return; }/'
tmutant "the Atari's moves scroll"                 's/b->y = b->y < b->h - 1 ? b->y + 1 : 0; return;/rt_down(b); return;/'
cmutant "a 255 first: always telnet"               's/if (\*s >= SB \&\& \*s <= DONT) { b->raw = 0;/if (1) { b->raw = 0;/'
xmutant "Punter: a block's sums not looked at"     's/^\tif (memcmp(s, x->buf, 4)) {/\tif (0) {/'
xmutant "XMODEM: a block's check not looked at"    's/^\tint good = x->buf\[0\] == .*$/\tint good = 1;/'
xmutant "XMODEM: the same block once more: an end" 's/^\tif (x->buf\[0\] == (uint8_t)(x->blk - 1) .*$/\tif (0) {}/'
xmutant "Punter: the BBS's text after it eaten"    "s/ && s\[k\] != 'S' && s\[k\] != 'Y' && s\[k\] != 'N') {/ \&\& 0) {/"
xmutant "Punter: gone after the last word: broken" 's/const int all = x->proto/const int all = 0 \&\& x->proto/'
xmutant "Punter: silence: for ever"                's/^\telse if (all > ((x->seq == R_BEGIN .*$//'
mutant "24 rows: no strips"                        's/^\t\tfor (int i = 0; i < 2; i++) mv_fill(s, \&r\[i\], 0xFF0A3286u);$//'
mutant "an Atari's keys as a Commodore's"          's/B.cp >= BB_ATA40 ? KR\[i\].ata : KR\[i\].pet/KR[i].pet/'
zmutant "a file's kind: always PRG"                's/^\tmv_ui_set(x_u, x_ty, e .*$//'
zmutant "received without a name"                  's/^\t\tif (!n\[strspn(n, .*$//'
cmutant "the 80th character waits"                 's/^\tif (b->wrap) { b->x = 0; lf(b); }$/\tif (b->wrap) { b->x = BB_W - 1; }/'
cmutant "bold is not bright"                       's/if (b->bold \&\& f < 8) f += 8;//'
cmutant "ESC[2J stays where it is"                 's/^\t\tif (k == 2) clear(b);$/\t\tif (k == 2) { int x = b->x, y = b->y; clear(b); b->x = x; b->y = y; }/'
cmutant "cleared: black"                           's/ | (uint32_t)(b->inv ? 0 : b->bg) << 22;/;/'
cmutant "ESC[! waits for its end"                  's/if (c == 27 || b->inter) {/if (c == 27) {/'
cmutant "a font's name moves the cursor"           's/^\tif (b->inter) return;$//'
cmutant "a string without its end: for ever"       's/ || ++b->len > STR_MAX) / || (++b->len, 0)) /'
cmutant "a region's lines into the history"        's/if (a == 0 \&\& z == BB_H - 1) {/if (1) {/'
cmutant "the code page: only what comes"           's/^\t\tif (BB_BYTE(c)) b->ring\[i\] = .*$//'
cmutant "255 typed once"                           's/^\t\treturn k == IAC ? 2 : 1;$/\t\treturn 1;/'
cmutant "an option answered each time"             's/^\t\tif (b->him\[k\] == (verb == WILL)) return;$//'
cmutant "the size not told"                        's/if (o == 31 \&\& verb == DO \&\& b->send)/if (0)/'
omutant "the settings: 4 KB of them"                's/^#define ONL_CFG .*$/#define ONL_CFG 4096/'
omutant "built in now: his own beside it"          's/^\t\t\tif (i < onl_ns) { if (g) .*$//'
omutant "built in now: his characters lost"        's/^\t\t\tif (i < onl_ns) { if (g) .*$/\t\t\tif (i < onl_ns) continue;/'
omutant "one more into a full list"                's/!onl_busy() \&\& onl_ns < ONL_MAX/!onl_busy()/; s/ || (onl_d_edit < 0 \&\& onl_ns == ONL_MAX)//'
mutant "scrolled: the picture stays"               's/^\t\tmv_copy(s, px0, top, s, &r);$//'
mutant "in the history: a key does not come back"  's/^\tif (back) look_back(-back);$//'
mutant "the characters not kept"                   's/^\t\t\tonl_s\[onl_sel\].cp = B.cp;$//'
mutant "no blinking: nothing instead"              's/if (!blinks) g |= 8;/if (!blinks) g |= 0;/'
mutant "lost: not said"                            's/if (term) lost(); else onl_fail();/if (!term) onl_fail();/'
mutant "Enter pasted as LF"                        's/^\t\tif (c == .*) say(B.cp .*, 1);$/\t\tif (c == 10) say("\\n", 1);/'
cmutant "ZMODEM's start on the screen"             's/^\t\t\tfor (; b->stars \&\& b->x; .*$//'
cmutant "a NUL after CR is the file's"             's/^\t\t\tif (cr \&\& !\*s) .*$//'
cmutant "255 of a file sent once"                  's/^\t\tif (\*s == IAC) t\[k++\] = IAC;$/\t\tif (0) {}/'
zcmutant "a subpacket's check not looked at"       's/^\t\t\tif (fcs_ok(z->buf, .*$/\t\t\ttake_data(z);/'
zcmutant "ZDATA from another place taken"          's/^\t\tif (v != z->pos) { if (++z->errs .*$//'
zcmutant "ZEOF of another length taken"            's/^\t\tif (v != z->pos) break; .*$//'
zcmutant "ZFIN in the middle: all well"            's/broken ? ZM_PEER : ZM_OK/broken ? ZM_OK : ZM_OK/'
zcmutant "a folder in a name"                      "s/if (\*q == '\/' || /if (/"
zcmutant "CR as it is"                             's/ || k == 0x0D//'
zcmutant "any ZACK lets it go on"                  's/if (z->st == S_ACK \&\& v == z->pos)/if (z->st == S_ACK)/'
zcmutant "a command read on"                       's/^\tcase ZCOMMAND: .*$//'
zcmutant "silence: for ever"                       's/^\tif (++z->tries > TRIES) give_up(z, ZM_SILENT);$/\tif (0) {}/'
zmutant "a broken file stays"                      's/^\tmv_unlink(z_part);$//'
zmutant "over a file that is there"                's/if (!z_there(z_path) \&\& !z_there(z_part)) break;/break;/'
zmutant "the end of the buffer not written"        's/int no = whole ? z_flush() : 0;/int no = 0;/'
mutant "a file's window behind the screen's"       's/^\t\t\tif (ev.type == MV_EV_FOCUS_IN .*$//'
rmutant "a button let go beside it: pressed"        's/^\t\tif (i == k) r_press(k); .*$/\t\tr_press(k);/'
rmutant "any file into the BBS's folder"           's/^\tif (strcmp(e, ".RIP") .*$//'
rmutant "a file by XMODEM waited for"              's/^\telse if (s\[2\] == .0.) say(.*$//'
rmutant "a picture looked at may write"            's/ || (write \&\& \*v_nm)//'
rmutant "Tab always the picture's"                 's/if (!ron || non || !up_at || r_dw || z_busy() || !r_tabs || !G->nf) return 0;/if (!ron) return 1;/'
rmutant "a picture asks in the middle of a click"   's/r_in++; ripf_play(\(.*\); r_in--;/ripf_play(\1;/'
rmutant "Tab onto a field nobody sees"              's/^\t\tif (!r_seen(&G->f\[i\], &r)) continue;$//'
rmutant "the BBS told of the user's own icons"      's/^\tif (!\*r_dir || mv_stat(r_file(p, sizeof p, name), &st) < 0 .*$/\tif (mv_stat(r_file(p, sizeof p, name), \&st) < 0) { snprintf(p, sizeof p, R_ICONS "\/%s", name); if (mv_stat(p, \&st) < 0) return -1; }/'
rmutant "a space presses too"                       "s/c == 13 && r_sel_ok()/(c == 13 || c == ' ') \&\& r_sel_ok()/"
nmutant "ESC % A in pieces: not seen"                's/^\t\t} else if (n_held == 1 .*$/\t\t} else if (0) {}/'
nmutant "ESC before another code lost"               's/n_held = 0; n_text((const uint8_t \*)"\\033", 1);/n_held = 0;/'
nmutant "what waited at the end lost"                's/^\tif (n) n_feed(0, b, n);$//'
nmutant "read on though there is no room"            's/return n_nq + 1100 <= sizeof n_q;/return 1;/'
nmutant "a key does not end a pause"                 's/if (non) nap_skip(N);//'
nmutant "switched off: all the same"                 's/ || n_plain)) k++;/)) k++;/'
nmutant "F5: over the old picture"                   's/^\tnap_init(N, N->pic);$//'
nmutant "the cursor not drawn"                       's/^\tif (on \&\& !n_cur) {$/\tif (0) {/'
echo "o49bbs: $n mutations caught"
