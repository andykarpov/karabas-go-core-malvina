#!/bin/bash
# Б3 b3less: less (apps/cmd/less.c) built on the host, run on a pty, its screen through apps/term/vt.c checked
# (lesstest.py, sketch b3-less.png L1-L6); then broken copies of less.c, each must fail a check.
#   run.sh <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
mkdir -p "$1"; B=$(cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../../apps/cmd
CC="cc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror"
$CC -I"$HERE/../../apps/term" -o "$B/vtdump" "$HERE/vtdump.c" "$HERE/../../apps/term/vt.c"
$CC -I"$SRC" -o "$B/less" "$SRC/less.c" "$SRC/cmd.c"
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
if ! timeout 120 python3 "$HERE/lesstest.py" "$B/less" "$B/vtdump" > "$B/less_out.txt" 2>&1; then
	grep -v ' ok$' "$B/less_out.txt" | tail -30; echo "b3less: FAILED"; exit 1
fi
tail -1 "$B/less_out.txt"

n=0
mutant() {   # $1 = what, $2 = sed script on less.c
	mut_gate "$SRC/less.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$SRC/less.c" > "$T/less.c"
	cmp -s "$SRC/less.c" "$T/less.c" && { echo "b3less: mutation '$1' changed nothing"; exit 1; }
	$CC -I"$SRC" -o "$T/less" "$T/less.c" "$SRC/cmd.c" 2> "$T/cc.txt" || { cat "$T/cc.txt"; echo "b3less: mutation '$1' not built"; exit 1; }
	if timeout 120 python3 "$HERE/lesstest.py" "$T/less" "$B/vtdump" --first > "$T/out.txt" 2>&1; then
		echo "b3less: mutation '$1' NOT caught"; exit 1
	fi
	n=$((n + 1))
}
mutant "the search: case not folded"        's/	if (!pat_case) u8_fold(lb, \*n);/	(void)0;/'
mutant "a capital: still folded"            's/	pat_case = strcmp(fpat, pat) != 0;/	pat_case = 0;/'
mutant "the matches not highlighted"        's/outs(cell\[x\].hit ? "\\033\[30;43m" : "\\033\[0m")/outs("\\033[0m")/'
mutant "no alternate screen"                's/	outs("\\033\[?1049h\\033\[H\\033\[2J");/	outs("\\033[H\\033[2J");/'
mutant "a short tail: rows left empty"      's/	if (n < page_rows()) up(page_rows() - n);/	(void)0;/'
mutant "wrapped a column late"              's/		if (!chop \&\& c + d > w \&\& c) { row++;/		if (!chop \&\& c + d > w + 1 \&\& c) { row++;/'
mutant "a tab one column"                   "s/		int d = b == '\\\\t' ? 8 - c % 8 : 1;/		int d = 1;/"
mutant "n: the same match again"            's/again \&\& found >= tl \&\& found <= bot ? found + dir :/again \&\& found >= tl \&\& found <= bot ? found :/'
mutant "?: from the top line"               's/ : dir > 0 ? tl : bot;/ : tl;/'
mutant "F: the last line not grown"         "s/		if (partial) { nl--; done = ls\[nl\]; partial = 0; }/		(void)0;/"
mutant "-S: no \">\" at the edge"           's/			if (chop \&\& c + d > shift + w) return 1;/			if (chop \&\& c + d > shift + w) return 0;/'
mutant "Right: a column only"               's/		case K_RIGHT: if (chop) shift += width() \/ 2; break;/		case K_RIGHT: if (chop) shift += 1; break;/'
mutant "-N: numbers narrower"               's/outf("\\033\[90m%6ld\\033\[0m ", k + 1)/outf("\\033[90m%5ld\\033[0m ", k + 1)/'
mutant "a pipe: no keys"                    's/	kfd = isatty(0) ? 0 : isatty(2) ? 2 : -1;/	kfd = isatty(0) ? 0 : -1;/'
mutant "the percent one line short"         's/	if (known()) return (int)((bot + 1) \* 100 \/ nl);/	if (known()) return (int)(bot * 100 \/ nl);/'
mutant "Esc u: half a page back"            's/		if (k == K_U) k = last_esc ? (hl = 0, K_NONE) : K_HALFBACK;/		if (k == K_U) k = last_esc \&\& 0 ? K_NONE : K_HALFBACK;/'
mutant ":n: the same file"                  's/if (fi + 1 < nfiles) return 1;/if (fi + 1 < nfiles) return 0;/'
mutant "the count: twice"                   's/for (const char \*m = p; (m = strstr(m, fpat)); m += fl) c++;/for (const char *m = p; (m = strstr(m, fpat)); m += fl) c += 2;/'
mutant "a missing file: not left out"       's/			nfiles--; k--;/			(void)0;/'
mutant "the status: no \"of\" lines"        's/		if (known()) ADD(T(24, " of %ld"), nl);/		(void)0;/'
echo "b3less: $n mutants caught"
