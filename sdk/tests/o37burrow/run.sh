#!/bin/bash
# О37 o37burrow: «Норка» — burrowcore.c on the PC (corehost.c), then Burrow.mvx in the emulator (burmain.c) against
# bursrv.py on this PC: modes gate, zgate, nogate (О59.2: through tools/gate/gate.py), mode esp (the ESP8266: Gopher, Gemini over TLS, the certificates), modes web, zweb (О59: HTTP by each module), mode zifi (the ZiFi32 alone:
# Gopher by mv_net_fetch). Frames against ref/ (o37check.py; O37_UPDATE=1 make o37burrow: written, after a look).
# Then the same against broken sources of burrowcore.c (on the PC) and burrow.c (in the emulator).
#   run.sh <build dir> <emulator> <kernel test .mvx> <Burrow.mvx> "<burrow rebuild>" <fonts image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; FONTS=$6
UPDATE=${O37_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
SRV= GATE=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; [ -n "$GATE" ] && kill "$GATE" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC

host() {   # $1 = burrowcore.c: corehost passes
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/burrow" -o "$T/corehost" "$HERE/corehost.c" "$1" 2> "$T/cc.log" \
		&& timeout 30 "$T/corehost" > "$T/host.txt" 2>&1   # a mutant may loop
}
host "$SDK/apps/burrow/burrowcore.c" || { cat "$T/cc.log" "$T/host.txt"; echo "o37burrow: FAILED (corehost)"; exit 1; }
echo "o37burrow: core: $(grep -c ' ok$' "$T/host.txt") checks ok"

python3 -B "$SDK/../tools/gate/test_gate.py" > "$T/gate_t.txt" 2>&1 || { cat "$T/gate_t.txt"; echo "o37burrow: FAILED (test_gate.py)"; exit 1; }
echo "o37burrow: $(tail -1 "$T/gate_t.txt")"

cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true

passes() {   # $1 = Burrow.mvx, $2 = mode
	local m=$2 o=$O4/o37_out_$2.txt z
	[ -n "$SRV" ] && kill "$SRV" 2>/dev/null && wait "$SRV" 2>/dev/null || true
	rm -f -- "$T"/*_000.png "$T/ports" "$O4/o37_check_$m.txt"
	python3 -u "$HERE/bursrv.py" "$O4/o37_srv_$m.log" > "$T/ports" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
	[ -n "$GATE" ] && kill "$GATE" 2>/dev/null && wait "$GATE" 2>/dev/null || true
	GATE=
	case $m in gate | zgate | pgate | zpgate | gset)        # pgate, zpgate (О59.3): the pictures of pages.py; О59.2: the web gateway, with dom.py for its Chrome
		rm -f -- "$T/gate.txt"
		python3 -u "$SDK/../tools/gate/gate.py" --port 0 --bind 127.0.0.1 --allow-private --chrome "$HERE/dom.py" --pages "$HERE/pages.py" > "$T/gate.txt" 2>&1 &
		GATE=$!
		for i in $(seq 100); do [ -s "$T/gate.txt" ] && break; sleep 0.05; done;; esac
	{ cut -d' ' -f2- "$T/ports"; [ -z "$GATE" ] || sed -n 's/^gate: port \([0-9]*\).*/\1/p' "$T/gate.txt"; } > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	echo "$m" > "$T/mode.txt"
	mcopy -o -i "$T/disk.img" "$T/mode.txt" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Burrow.mvx
	mcopy -o -i "$T/disk.img" "$O4/files.mvx" ::Programs/Files.mvx
	case $m in esp | web | start | gate | nogate | pgate | gset) z="--esp-net simnet";; zifi | zweb | zgate | zpgate) z="--zifi --zifi-state 1 --esp-faults 2 --zifi-log $O4/o37_zifi.log";; esac
	(cd "$T" && timeout "${O37_TIMEOUT:-400}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 60000 --quiet --debug-fifo 8 \
		$z > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && [ "$(grep -c '^O37BURROW' "$o")" = 1 ] \
		&& grep -qx "O37BURROW $m END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& { [ $m != zweb ] || [ "$(grep -c "^h> /gone" "$O4/o37_srv_$m.log")" = 2 ]; } \
		&& { [ $m != pgate ] || grep -q '^/p [123][0-9][0-9] bytes' "$T/gate.txt"; } \
		&& { [ $m != zifi ] || { grep -qx 'g> ' "$O4/o37_srv_$m.log" && grep -qx 'g> /news.txt' "$O4/o37_srv_$m.log" && ! grep -q '^g> /vs' "$O4/o37_srv_$m.log"; }; } \
		&& python3 "$HERE/o37check.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/o37_check_$m.txt" 2>&1
}
for m in ${O37_MODES:-start web zweb gate zgate nogate gset pgate zpgate esp zifi}; do
	s=$SECONDS
	passes "$APP" $m || { grep -v ' ok$' "$O4/o37_out_$m.txt" | grep -v '^EMU ' | tail -30; cat "$O4/o37_check_$m.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/o37_fail"; mkdir -p "$O4/o37_fail"; cp "$T"/*.png "$O4/o37_fail/" 2>/dev/null || true; echo "o37burrow: FAILED ($m; frames: $O4/o37_fail)"; exit 1; }
	echo "o37burrow: $m: $(grep -c ' ok$' "$O4/o37_out_$m.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^o37check: //' "$O4/o37_check_$m.txt")"
	for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/o37_$(basename "$f" _000.png).png"; done
done
echo "o37burrow: frames to look at: $O4/o37_b1.png .. b9.png, o37_z1.png .. z3.png"

[ -n "$O37_NO_MUTANTS" ] && exit 0
n=0
cmutant() {   # $1 = what, $2 = sed script on apps/burrow/burrowcore.c: corehost must fail
	mut_gate "$SDK/apps/burrow/burrowcore.c" || return 0
	[[ $1 =~ ${O37_MUT:-.} ]] || return 0
	sed "$2" "$SDK/apps/burrow/burrowcore.c" > "$T/burrowcore.c"
	cmp -s "$SDK/apps/burrow/burrowcore.c" "$T/burrowcore.c" && { echo "o37burrow: mutation '$1' changed nothing"; exit 1; }
	if host "$T/burrowcore.c"; then echo "o37burrow: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on apps/burrow/burrow.c, $3 = the mode that must fail
	mut_gate "$SDK/apps/burrow/burrow.c" || return 0
	[[ $1 =~ ${O37_MUT:-.} ]] || return 0         # O37_MUT=regex: only those
	sed "$2" "$SDK/apps/burrow/burrow.c" > "$T/burrow.c"
	cmp -s "$SDK/apps/burrow/burrow.c" "$T/burrow.c" && { echo "o37burrow: mutation '$1' changed nothing"; exit 1; }
	$REBUILD BUR_SRC="$T/burrow.c" BUR_OUT="$T/m" > /dev/null 2>&1 || { echo "o37burrow: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 O37_TIMEOUT=200 passes "$T/m.mvx" "${3:-esp}"; then echo "o37burrow: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
cmutant "a Gopher port by default lost"          's/u->scheme = BU_GOPHER; u->port = 70; p += 9;/u->scheme = BU_GOPHER; p += 9;/'
cmutant "a search's %09 not split"               's/while (t + 2 < e \&\& !(t\[0\] == .%. \&\& t\[1\] == .0. \&\& t\[2\] == .9.)) t++;/t = e;/'
cmutant "a Gopher request without its TAB"       's/snprintf(out, n, "%s\\t%s\\r\\n", u->path, u->query);/snprintf(out, n, "%s%s\\r\\n", u->path, u->query);/'
cmutant "the dots of a path kept"                's/^\tdots(path);/\t(void)dots;/'
cmutant "'.' does not end a menu"                's/if (!strcmp(ln, ".")) break;/(void)0;/'
cmutant "a line without tabs dropped"            's/i->type = .i.; i->text = ln; i->sel = i->host = (char \*)""; i->port = 0;/continue;/'
cmutant "a Gemini header's meta kept with its space" 's/uint32_t m = k > 3 ? 3 : k;/uint32_t m = k > 2 ? 2 : k;/'
cmutant "preformatted lines parsed"              's/else if (pre) { g->kind = G_PRE; g->text = ln; k++; }/else if (0) {}/'
cmutant "words broken anywhere"                  's/if (words) for (int32_t k = lo; k > 0; k--) if (s\[k\] == . .) return k;/(void)0;/'
mutant "no TOFU: a changed certificate opens"    's/if (N.has_peer \&\& any \&\& N.have_want \&\& memcmp(N.peer, N.want, 32)) {/if (0) {/' esp
mutant "no session kept (each page a handshake)"  's/MV_TLS_NOVERIFY | MV_TLS_KEEP, N.sess)/MV_TLS_NOVERIFY, N.sess)/' esp
mutant "the certificate not remembered"          's/^\t\tknown_write();\n\t\tsnprintf(b, n, "%s", T(83/X/; s/^\t\tk->until = N.until;$/\t\tk->until = N.until; nkn--;/' esp
mutant "a redirect not followed"                 's/^\t\tgo(to, 2);/\t\t(void)to;/' esp
mutant "a question's answer not in the query"    's/snprintf(to + L, sizeof to - L, "?%s", enc);/(void)L;/' esp
mutant "Backspace does not go back"              's/case 0x2A: back(-1); return; /case 0x2A: return; /' esp
mutant "the ZiFi32 asked for a search"           's/if (bu.scheme == BU_GOPHER \&\& zifi_only() \&\& !zifi_can(\&bu)) {/if (0) {/' zifi
mutant "Ctrl+D writes nothing"                   's/^\tbm_add(P.url, P.title\[0\] ? P.title : P.url);/\tbm_add(P.url, P.title[0] ? P.title : P.url); nbm--;/' esp
mutant "no hand over links (О38)"              's/P.hover >= 0 || P.hbut ? MV_CURSOR_HAND/0 ? MV_CURSOR_HAND/' esp
mutant "no busy pointer while loading"           's/loading \&\& D.state != DL_RUN ? MV_CURSOR_BUSY : MV_CURSOR_ARROW/MV_CURSOR_ARROW/' esp
mutant "↓ scrolls only (no Lynx)"                's/case 0x51: if (!lynx(1)) scroll += 20;/case 0x51: scroll += 20;/' esp
mutant "→ does not open"                         's/case 0x4F: if (P.sel >= 0) open_link(P.sel); return;/case 0x4F: return;/' esp
mutant "the page jumps to the top at a click"    's/^\twant_scroll = push == 0 \&\& hpos/\tscroll = 0; want_scroll = push == 0 \&\& hpos/' esp
mutant "the hovered link not underlined"         's/if (r->link >= 0 \&\& r->link == P.hover) fill/if (0) fill/' esp
cmutant "a file's name with FAT's bad characters"  's/c == 127 || strchr("[^"]*\\"<>|", c) ? ._. : (char)c/c == 127 ? 0 : (char)c/'
cmutant "О59.3: a far address with 192.168 in it: home" 's/ \&\& (size_t)n == l)/)/'
cmutant "a told size with junk believed"           's/return \*s == 0 || \*s == .;. || \*s == . . ? v : 0;/return v;/'
mutant "a file fetched by the click (О48)"         's/if (bu.scheme == BU_GOPHER \&\& bu_file_type(bu.type)) {/if (0) {/' esp
mutant "a Gemini file fetched whole"               's/if (hl > 0 \&\& st_ok() \&\& !N.pic \&\& file_meta()) {/if (0) {/' esp
mutant "the .part left"                            's/^\tmv_unlink(D.part);/\t(void)0;/' esp
mutant "fewer bytes than told taken for the file"  's/else if (N.total \&\& N.n != N.total) N.code = FE_IO;/else if (0) {}/' esp
mutant "the Gemini header in the file"             's/memmove(N.buf, N.buf + hl, have);/(void)0;/' esp
mutant "leaving a download not asked"              's/^\tif (D.state != DL_RUN) return 0;/\tif (1) return 0;/' esp
mutant "Esc leaves"                                's/a.value == 1 \&\& !esc/a.value == 1 || esc/' esp
mutant "a first bookmark's old title kept"         's/!strcmp(BM_OLD\[k\].t, title)) title = 0;/!strcmp(BM_OLD[k].t, title)) (void)0;/' esp
mutant "О59: a redirect of the web not followed"    's/^\t\t\tgo(to, 2);\n\t\t\treturn;/X/; s/if (st \/ 100 == 3 \&\& HH.location\[0\]) {/if (0) {/' web
mutant "О59: chunks left in the page"              's/if (HH.chunked) { int32_t m/if (0) { int32_t m/' web
mutant "О59: Content-Length not heeded"            's/if (N.whole \&\& N.n >= N.whole) break;/(void)0;/' web
mutant "О59: a file of the web fetched whole"      's/return N.meta\[0\] \&\& strncmp(N.meta, "text\/", 5)/return 0 \&\& strncmp(N.meta, "text\/", 5)/' web
mutant "О59: the head in a web file"               's/int hl = head_of(have);/int hl = head_of(have) > 0 ? 1 : 0;/' web
mutant "О59: a missing page shown as a page"       's/if (st \/ 100 != 2 \&\& (k/if (0 \&\& (k/' web
mutant "О59: the charset not guessed (ZiFi32)"     's/int set = bh_sniff(cs, body, n);/int set = bh_sniff("utf-8", body, n);/' zweb
mutant "О59: https not tried after http (ZiFi32)"  's/zifi_only()) {$/0) {/' zweb
mutant "О59: no question about scripts"            's/else if (!P.via \&\& bh_needs_scripts(\&P.d)) {/else if (0) {/' web
mutant "О59: pictures wait for the mouse"          's/if (img < 0 \&\& !loading \&\& !checking) img_next();/else if (!loading) img_next();/' web
mutant "О59: a big picture fetched by itself"      's/if ((int32_t)o->w \* o->h > 320 \* 240)/if (0)/' web
mutant "О59: no GIF"                               's/if (n > 13 \&\& !memcmp(b, "GIF8", 4)) {/if (0) {/' web
mutant "О59: letters do not come to a field"       's/^\tweb_put(o, P.caret, 0, t);\r*$/\t(void)t;/' web
mutant "О59: Enter does not press the button"      's/else if (o->kind == BO_SUBMIT) { web_send(o->form, k); return; }/else if (0) {}/' web
mutant "О59: the list's row not taken"             's/P.d.obj\[P.selobj\].opt = (int16_t)(id - A_OPT0);/(void)0;/' web
mutant "О59.2: links leave the gateway"             's/P.via \&\& web \&\& strncmp/0 \&\& web \&\& strncmp/' gate
mutant "О59.2: the history forgets the gateway"     's/via ? "text:" : own ? "own:" : ""/""/' gate
mutant "О59.2: the next part asked of the site"     's/} else if ((via = gate_link(url, of, sizeof of))) url = of;/}/; s/P.via \&\& web \&\& strncmp(to, gate, strlen(gate))/P.via \&\& web/' gate
mutant "О59.2: a file: not asked by itself"         's/if (!strcmp(w, "direct") || (load_auto/if (0 || (load_auto/' gate
mutant "О59.2: the site not remembered"             's/gsite_set(bu.host, b == B_GPIC ? 2 : 1); cfg_write();/(void)0;/' gate
mutant "О59.2: Space does not tick the box"         's/P.kind == K_ERR \&\& P.box) { box_flip(); return; }/0) return;/' gate
mutant "О59.2: a remembered site asked directly"    's/gsite_find(bu.host) >= 0) { via = 1;/0) { via = 1;/' zgate
mutant "О59.2: Shift+F6 does not forget the site"         's/gsite_set(bu.host, 0); cfg_write();/(void)0;/' nogate
mutant "О59.3: the gateway not told what came"      's/^\t\tV.ack = V.askw;/\t\t(void)0;/' pgate
mutant "О59.3: what comes late not seen"            's/if (V.peek \&\& !m \&\& !V.lost) {/if (0) {/' pgate
mutant "О59.3: the place on the page lost"          's/if (i.flags \& TC_AT) want_scroll/if (0) want_scroll/' pgate
mutant "О59.3: a password seen while typed"         's/secret ? MV_UI_SECRET : 0/0/' pgate
mutant "О59.3: a password not taken at home"        's/kind == TC_PASS \&\& !bu_home(gate)/kind == TC_PASS/' pgate
mutant "О59.3: the gateway's address not kept"      's/^\tsnprintf(gate, sizeof gate, "%s", t);/\t(void)0;/' gset
mutant "О59.3: the question as before the gateway"  's/P.but\[0\] == B_GTEXT)) scripts_ask();/P.but[0] == B_GTEXT)) (void)0;/' gset
mutant "О59.3: a silent gateway answers"            's/int k = GC_NO;/int k = GC_YES;/' gset
mutant "О59.3: a file of a press not fetched"       's/if (!strncmp(w, "direct http", 11)) {/if (0) {/' pgate
mutant "О59.3: a press: no new page in the history" 's/if (V.run == V_PRESS) { hist_push(kept);/if (V.run == V_PRESS) {/' pgate
mutant "О59.3: the next screen not asked before"    's/^\tif (!m \&\& (V.lost/\tif (!m) return;\n\tif (!m \&\& (V.lost/' pgate
mutant "О59.3: F6 always as text"                   's/int pic = P.via \&\& !P.pic, i/int pic = 0, i/' pgate
mutant "О59.3: no room: all the tiles let go"        's/if (pic_room(s)) return -2;/if (!V.cell[s] \&\& pic_cell(s)) return -2; if (0) pic_room(s);/' pgate
mutant "О60: a tile a block of video memory"         's/^#define SHEETS 20 /#define SHEETS 320 /; s/^#define CELLS 4 /#define CELLS 1 /' pgate
mutant "О59.3: the tiles let go not told"           's/^\t\tV.gone\[V.ngone++\] = (uint16_t)e;/\t\t(void)0;/' pgate
mutant "О59.3: what is seen goes at a late answer"  's/V.ngone -= V.sent; /V.ngone = 0; if (V.hold) break_hold(); /; s/^static int pic_room(int s) /static void break_hold(void) { V.hold = 0; }\n&/' pgate
mutant "О59.3: a new site not as a picture"          's/!own \&\& view_pic) via/0) via/' pgate
mutant "О59.3: the zoom not told"                   's/"\&z=%d", zoom/"%s", ""/' pgate
mutant "О59.3: the zoom not kept"                   's/^\tzoom = z;\r*$/\tzoom = z; if (0)/' pgate
mutant "О59.3: the site remembered as text"         's/pic = gspic\[gsite_find(bu.host)\];/pic = 0;/' zpgate
echo "o37burrow: $n mutations caught"
