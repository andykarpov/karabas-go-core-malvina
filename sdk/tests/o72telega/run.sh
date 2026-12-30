#!/bin/bash
# О72 o72telega: the gateway's part of «Телега» (tools/gate/tg.py) by HTTP with a made-up Telegram (fake.py); MUTANTS=1: its mutants, ~3 s each
set -e
. "$(dirname "$0")/../mutgate.sh"
HERE=$(cd "$(dirname "$0")" && pwd)
GATE=$(cd "$HERE/../../../tools/gate" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
python3 -B "$GATE/test_tg.py" > "$T/o.txt" 2>&1 || { cat "$T/o.txt"; echo "o72telega: FAILED (test_tg.py)"; exit 1; }
echo "o72telega: $(tail -1 "$T/o.txt")"
n=0
mutant() {   # $1 = what, $2 = sed script of tg.py
	mut_gate "$GATE/tg.py" || return 0
	rm -rf -- "${T:?}/r"; mkdir -p "$T/r/tools/gate" "$T/r/sdk/tests/o72telega"
	cp "$GATE"/*.py "$T/r/tools/gate/"; cp "$HERE/fake.py" "$T/r/sdk/tests/o72telega/"
	sed "$2" "$GATE/tg.py" > "$T/r/tools/gate/tg.py"
	cmp -s "$GATE/tg.py" "$T/r/tools/gate/tg.py" && { echo "o72telega: mutation '$1' changed nothing"; exit 1; }
	timeout 60 python3 -B "$T/r/tools/gate/test_tg.py" > "$T/o.txt" 2>&1 && { echo "o72telega: mutation '$1' NOT caught"; exit 1; }
	grep -q 'SyntaxError\|IndentationError' "$T/o.txt" && { cat "$T/o.txt"; echo "o72telega: mutation '$1' does not run"; exit 1; }
	n=$((n + 1))
}
mutant "codes tried without end"       "s/p\['left'\] -= 1/pass/"
mutant "a code good for ever"          "s/ or p.get('till', 0) < time.time():/:/"
mutant "a code good twice"             "s/^            save('pair.json', {})$/            pass/"
mutant "anybody may ask"               "s/if not self.machines.known(q.get('k')):/if False:/"
mutant "the token itself kept"         "s/m\[sha(t)\] = /m[t] = m[sha(t)] = /"
mutant "the same sent twice"           "s/^        if done:\$/        if False:/; s/^            if not done:\$/            if True:/"
mutant "two at once sent twice"        "s/^            if not done:\$/            if True:/"
mutant "sent by an old gateway"        "s/if q.get('e') != self.store.epoch:/if False:/"
mutant "a lost part not seen"          "s/if sorted(p) != list(range(1, n + 1)):/if False:/; s/p\[k\] for k in range(1, n + 1)/p[k] for k in sorted(p)/"
mutant "what broke may be sent again"  "s/^            done\[1\] = 'net'/            done[1] = 'net'; self.sent.clear()/"
mutant "the old place of a new epoch"  "s/if seq and epoch != self.epoch or seq > self.seq:/if False:/"
mutant "an answer without an end"      "s/if out and size + n > MOST:/if False:/"
mutant "a rest forgotten"              "s/\[self.head(seq, 1)\]/[self.head()]/"
mutant "opened: all told again"        "s/t.setdefault(m\['id'\], {\*\*m, 'ver': 0})/t.setdefault(m['id'], {**m, 'ver': self.store.touch()})/"
mutant "every opening asks Telegram"   "s/if t is not None:/if False:/"
mutant "deleted in a channel too"      "s/ and not c.startswith('-100')//"
mutant "UTC told"                      "s/int(t) + int(time.localtime(t).tm_gmtoff)/int(t)/"
mutant "the length in letters' bytes"  "s/len(whole.encode('utf-16-le')) \/\/ 2 > TEXT/len(whole.encode()) > TEXT/"
mutant "a tab in a field"              "s/.replace('\\\\n', '\\\\\\\\n')//"
[ $n = 0 ] || echo "o72telega: $n mutations caught"
