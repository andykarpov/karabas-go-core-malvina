#!/bin/bash
# О18 o18mcode: Malvina Code (apps/mcode) built on the host, run on a pty, its screen through apps/term/vt.c checked
# (mcodetest.py, sketch o18-mcode.png C1-C5), the plain answers, the texts against the font; then broken copies of
# code.c / mtext.c, each must fail a check.
#   run.sh <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
mkdir -p "$1"; B=$(cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
SRC=$SDK/apps/mcode
CC="cc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror"
INC="-I$SDK/apps/cmd -I$SDK/apps/sh -I$SRC"
$CC -I"$SDK/apps/term" -o "$B/vtdump" "$HERE/vtdump.c" "$SDK/apps/term/vt.c"
$CC $INC -o "$B/code" "$SRC/code.c" "$SRC/mtext.c" "$SRC/net.c" "$SRC/local.c" "$SRC/llm.c" "$SDK/apps/sh/edit.c" "$SDK/apps/cmd/cmd.c" -pthread
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
if ! timeout 180 python3 "$HERE/mcodetest.py" "$B/code" "$B/vtdump" "$SDK" > "$B/code_out.txt" 2>&1; then
	grep -v ' ok$' "$B/code_out.txt" | tail -30; echo "o18mcode: FAILED"; exit 1
fi
tail -1 "$B/code_out.txt"

[ -n "$O18MCODE_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = the file (code.c / mtext.c / net.c), $3 = sed script on it
	mut_gate "$SRC/$2" || return 0      # О9.8 (tests/mutgate.sh)
	cp "$SRC/code.c" "$SRC/mtext.c" "$SRC/net.c" "$SRC/local.c" "$SRC/llm.c" "$SRC/llm.h" "$T/"
	sed "$3" "$SRC/$2" > "$T/$2"
	cmp -s "$SRC/$2" "$T/$2" && { echo "o18mcode: mutation '$1' changed nothing"; exit 1; }
	$CC $INC -o "$T/code" "$T/code.c" "$T/mtext.c" "$T/net.c" "$T/local.c" "$T/llm.c" "$SDK/apps/sh/edit.c" "$SDK/apps/cmd/cmd.c" -pthread 2> "$T/cc.txt" || { cat "$T/cc.txt"; echo "o18mcode: mutation '$1' not built"; exit 1; }
	if timeout 180 python3 "$HERE/mcodetest.py" "$T/code" "$B/vtdump" "$SDK" --first > "$T/out.txt" 2>&1; then
		echo "o18mcode: mutation '$1' NOT caught"; exit 1
	fi
	n=$((n + 1))
}
mutant "Esc alone: the line kept"          code.c  's/if (d < 0) { ed_key(&E, 5); ed_key(&E, 21); continue; }/if (d < 0) continue;/'
mutant "no scroll region"                  code.c  's/\toutf("\\033\[1;%dr", rows - BOX);/\t(void)0;/'
mutant "the question under the spinner"    code.c  's/\ttalk_end();             \/\* the question stays/\t(void)0; \/* /'
mutant "Esc while thinking: not heard"     code.c  's/\t\t\tif (key_wait(30) < 0) { \*fr = f; \*tok = t; return 1; }/\t\t\t(void)0;/'
mutant "Ctrl+C while thinking: not heard"  code.c  's/\t\tif (c == 3) { \*fr = f; \*tok = t; return 1; }/\t\t(void)0;/'
mutant "the thinking hint not shown"       code.c  's/\thint(T(8, "thinking… Esc to stop"));/\thint("");/'
mutant "the tokens not added up"           code.c  's/\tM.tokens += tok;/\t(void)tok;/'
mutant "quit: the region left"             code.c  's/outs("\\033\[?25h\\033\[r\\033\[u/outs("\\033[?25h\\033[u/'
mutant "/clear: no banner"                 code.c  's/\t\tlayout(1);/\t\tbox(T(7, "?"));/'
mutant "/local: not switched"              code.c  's/^\t\tlocal = 1;$/\t\tlocal = 0;/'
mutant "local: no footer"                  code.c  's/\t\toutf(T(84, "(my own model/\t\tif (0) outf(T(84, "(my own model/'
mutant "local: no model, no note"          code.c  's/\tif (net == -2) outf(T(87, "(no model file %s: I answered myself)"), model);/\tif (net == -2) (void)0;/'
mutant "local: the seed ignored"           local.c 's/\trng = seed ? seed : 1;/\trng = seed * 0 + 1;/'
mutant "the same answer twice"             mtext.c 's/\tif (n > 1 \&\& base + k == m->last) k = (k + 1) % n;/\t(void)0;/'
mutant "the question not folded"           mtext.c 's/\tu8_fold(t, n + 2);/\t(void)0;/'
mutant "punctuation kept"                  mtext.c "s/ \*p = ' ';$/ (void)p;/"
mutant "never a show for a general one"    mtext.c 's/\tif (mc_rand(m) % 5 == 0) {/\tif (0) {/'
mutant "a new size: read broken, quit"      code.c  's/\t\tif (r < 0 \&\& errno == EINTR) {          \/\* a new size/\t\tif (0) {  \/* a new size/'
mutant "a new size while thinking: missed" code.c  's/\t\tif (size()) { resized(q); if (local \&\& !\*net) room(); }/\t\t(void)q;/'
mutant "--online: an operand"              code.c  's/\t\tif (!strcmp(argv\[k\], "--online")) argv\[k\] = "-o";/\t\t(void)0;/'
# О18.2: online (net.c, the server's reply)
mutant "online: control bytes let through"    net.c   's/if (c >= 0x20 \&\& c != 0x7F \&\& in_font(c))/if (in_font(c) || 1)/'
mutant "online: characters not in the font"   net.c   's/if (c >= font\[i\]\[0\] \&\& c <= font\[i\]\[1\]) return 1;/return c || 1;/'
mutant "online: the question not encoded"     net.c   "s/else { J.url\[at++\] = '%'; J.url\[at++\] = hx\[c >> 4\]; J.url\[at++\] = hx\[c \& 15\]; }/else J.url[at++] = (char)(c + 0 * hx[0]);/"
mutant "online: a question of any length"     net.c   's/chars < MC_QNET;/chars < 100000;/'
mutant "online: a question cut inside UTF-8"  net.c   's/size_t k = u8char(p);/size_t k = 1;/'
mutant "online: a 404 taken"                  net.c   's/|| code != 200)/)/'
mutant "online: the asked one never dropped"  code.c  's/\tif (net) mc_net_drop();/\t(void)0;/'
mutant "online: no time out"                  code.c  's/\tif (on\[.t.\]) net_ms = atoi(val\[.t.\]);/\t(void)0;/'
mutant "online: the language always en"       code.c  's/\treturn l \&\& !strcmp(l, "ru") ? "ru" : "en";/\treturn l ? "en" : "en";/'
mutant "/offline: still online"               code.c  's/^\t\tonline = local = 0;/\t\tlocal = 0;/'
echo "o18mcode: $n mutants caught"
