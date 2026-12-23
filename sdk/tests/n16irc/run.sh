#!/bin/bash
# Н1.6 n16irc: «Чат IRC» — irccore.c on the PC (irchost.c), then IRC.mvx in the emulator (ircmain.c) against
# ircsrv.py on this PC: mode plain (the dialog, the talks, typed lines, CTCP, the connection lost and again, Ctrl+Q),
# mode tls (lib tls, the nick taken). Frames against ref/ (n16check.py; N16I_UPDATE=1 N1_NO_MUTANTS=1 make n16irc:
# written, after a look). Then the same against broken sources of irccore.c (on the PC) and irc.c (in the emulator).
#   run.sh <build dir> <emulator> <kernel test .mvx> <IRC.mvx> "<irc rebuild>" <fonts image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; FONTS=$6
UPDATE=${N16I_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC

host() {   # $1 = irccore.c: irchost passes
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/irc" -o "$T/irchost" "$HERE/irchost.c" "$1" 2> "$T/cc.log" \
		&& "$T/irchost" > "$T/host.txt" 2>&1
}
host "$SDK/apps/irc/irccore.c" || { cat "$T/cc.log" "$T/host.txt"; echo "n16irc: FAILED (irchost)"; exit 1; }
echo "n16irc: $(tail -1 "$T/host.txt")"

# the image: the fonts' disk in Russian, the test CA's roots, the program
cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System/Certs ::System/Settings 2>/dev/null || true
python3 "$SDK/tools/mkta.py" "$T/roots.ta" --time 1780272000 "$SDK/tests/n1tlsc/certs/ca-rsa.pem" > /dev/null
mcopy -o -i "$T/base.img" "$T/roots.ta" ::System/Certs/roots.ta

passes() {   # $1 = IRC.mvx, $2 = mode
	local m=$2 o=$O4/n16i_out_$2.txt
	[ -n "$SRV" ] && kill "$SRV" 2>/dev/null && wait "$SRV" 2>/dev/null || true
	rm -f -- "$T"/*_000.png "$T/ports" "$O4/n16i_check_$m.txt"
	python3 -u "$HERE/ircsrv.py" "$O4/n16i_srv_$m.log" > "$T/ports" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
	cut -d' ' -f2- "$T/ports" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	echo "$m" > "$T/mode.txt"
	mcopy -o -i "$T/disk.img" "$T/mode.txt" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/IRC.mvx
	(cd "$T" && timeout "${N16I_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 40000 --quiet --debug-fifo 8 \
		--esp-net simnet --esp-log "$O4/n16i_esp_$m.log" > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && [ "$(grep -c '^N16IRC' "$o")" = 1 ] \
		&& grep -qx "N16IRC $m END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/n16check.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/n16i_check_$m.txt" 2>&1
}
for m in plain tls pass; do
	s=$SECONDS
	passes "$APP" $m || { grep -v ' ok$' "$O4/n16i_out_$m.txt" | grep -v '^EMU ' | tail -30; cat "$O4/n16i_check_$m.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/n16i_fail"; mkdir -p "$O4/n16i_fail"; cp "$T"/*.png "$O4/n16i_fail/" 2>/dev/null || true; echo "n16irc: FAILED ($m; frames: $O4/n16i_fail)"; exit 1; }
	echo "n16irc: $m: $(grep -c ' ok$' "$O4/n16i_out_$m.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^n16check: //' "$O4/n16i_check_$m.txt")"
	for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/n16i_$(basename "$f" _000.png).png"; done
done
echo "n16irc: frames to look at: $O4/n16i_i1.png .. i5.png, n16i_t1.png"

[ -n "$N1_NO_MUTANTS" ] && exit 0
n=0
only() { [ -z "$N16I_MUT" ] || [[ $1 =~ $N16I_MUT ]]; }      # N16I_MUT=<regex>: only the mutants so named
cmutant() {   # $1 = what, $2 = sed script on apps/irc/irccore.c: irchost must fail
	mut_gate "$SDK/apps/irc/irccore.c" && only "$1" || return 0
	sed "$2" "$SDK/apps/irc/irccore.c" > "$T/irccore.c"
	cmp -s "$SDK/apps/irc/irccore.c" "$T/irccore.c" && { echo "n16irc: mutation '$1' changed nothing"; exit 1; }
	if host "$T/irccore.c"; then echo "n16irc: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on apps/irc/irc.c, $3 = the mode that must fail
	mut_gate "$SDK/apps/irc/irc.c" && only "$1" || return 0
	sed "$2" "$SDK/apps/irc/irc.c" > "$T/irc.c"
	cmp -s "$SDK/apps/irc/irc.c" "$T/irc.c" && { echo "n16irc: mutation '$1' changed nothing"; exit 1; }
	$REBUILD IRC_SRC="$T/irc.c" IRC_OUT="$T/m" > /dev/null 2>&1 || { echo "n16irc: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 N16I_TIMEOUT=150 passes "$T/m.mvx" "${3:-plain}"; then echo "n16irc: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
cmutant "no PONG"                                's/send(c, "PONG :%s", m.n ? m.p\[0\] : "");/(void)0;/'
cmutant "lines not put together across reads"    's/c->nin = 0;\n\t\t\t\tc->over = 0;//; s/if (c->nin < 510) c->in\[c->nin++\] = k;/if (c->nin < 510) c->in[c->nin++] = k; if (i == n - 1) c->nin = 0;/'
cmutant "the nick taken: no _"                   "s/n\[l\] = '_';/n[l] = 0;/"
cmutant "the nicks not sorted"                   's/qsort(v, (size_t)n, sizeof v\[0\], by_rank);//'
cmutant "the shown talk counted unread"          's/if (i != c->cur \&\& (k == IRC_L_MSG/if ((k == IRC_L_MSG/'
cmutant "ACTION as a message"                    's/action = 1; text += text\[6\] ? 7 : 6;/text += text[6] ? 7 : 6;/'
cmutant "QUIT kept in the list"                  's/\t\t\telse names_del(t, nick);/\t\t\telse (void)0;/'
cmutant "a NICK keeps the old name in the list"  's/names_del(t, from);\n//; s/^\tnames_del(t, from);$//'
cmutant "the ring keeps the oldest"              's/memmove(t->arena, t->arena + at, t->used - at);/memmove(t->arena, t->arena, t->used - at);/'
cmutant "a line out over 512"                    's/if (n > 510) {/if (n > 9999) {/'
cmutant "/join without #"                        's/snprintf(n, sizeof n, "%s%s", is_chan(ch) ? "" : "#", ch);/snprintf(n, sizeof n, "%s", ch);/'
cmutant "mIRC colours kept"                      's/^\t\tif (k == 3) {/\t\tif (k == 99) {/'
cmutant "channels not joined again"              's/\t\t\t\tsend(c, "JOIN %s", c->t\[i\]->name);/\t\t\t\t(void)0;/'
cmutant "001: channels not joined"               's/\t\t\tsend(c, "JOIN %s", b);/\t\t\t(void)b;/'
cmutant "О43: FAIL not taken as denied"          's/"ACCOUNT_REQUIRED")) denied(c);/"ACCOUNT_REQUIRED")) (void)0;/'
mutant "О43: the password not sent"              's/irc_register(&C, pass())/irc_register(\&C, 0)/' pass
mutant "О43: not let in: again and again"        's/ \&\& !C.denied//' pass
mutant "О43: another server's password filled in" 's/^\t\tpw = "";$/\t\t(void)0;/' pass
mutant "О43: a channel joined already: not shown" 's/if (i) { irc_show(&C, i); return; }/if (i) return;/' pass
mutant "Enter in the field sends nothing"        's/if (mv_ui_event(u, \&ev, \&a) == 1 \&\& a.id == e_field \&\& a.what == MV_UI_ENTER) send_line();\n\t\t\tbreak;\n\t\t}/X/; s/^\tint r = irc_input(\&C, b);/\tint r = 0;/' plain
mutant "lost: no reconnect"                      's/again_at = mv_time_us() + (uint64_t)again_s \* 1000000;/again_at = 0;/' plain
mutant "the reconnect drops the talks"           's/^\tif (fresh) {/\tif (1) {/' plain
mutant "no TLS"                                  's/if (N.tls) {/if (0) {/' tls
mutant "no unread badge"                         's/if (t->unread) {/if (0) {/' plain
mutant "the side list's click misses"            's/int k = (ev.y - 8) \/ 24;/int k = (ev.y - 8) \/ 24 + 1;/' plain
mutant "Ctrl+Q: no QUIT"                         's/if (connected) out_line(0, "QUIT :Malvina IRC");/(void)0;/' plain
echo "n16irc: $n mutations caught"
