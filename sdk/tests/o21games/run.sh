#!/bin/bash
# О21 o21games: the MG1 client on the PC (apps/games/mg1.c, mgsess.c, mghttp.c: tests/o21games/mgtest.c) against
# fakesrv.py, which replays the protocol's transcripts first (mg1/*.txt = karabas-go-api internal/games/testdata/mg1);
# then broken copies of mg1.c / mgsess.c, each must fail a check.
#   run.sh <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"
mkdir -p "$1"; B=$(cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
SRC=$SDK/apps/games
CC="cc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror"
python3 -I "$HERE/fakesrv.py" --replay "$HERE/mg1"
"$HERE/sync.sh"
$CC -I"$SRC" -o "$B/mgtest" "$HERE/mgtest.c" "$SRC/mg1.c" "$SRC/mgsess.c" "$SRC/mghttp.c"
T=$(mktemp -d)
SRV=
cleanup() { [ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"; }
trap cleanup EXIT
start() {   # a fresh fake server (no games): its port in PORT
	[ -n "$SRV" ] && kill "$SRV" 2>/dev/null
	rm -f "$T/port"
	python3 -I "$HERE/fakesrv.py" "$T/log.txt" > "$T/port" & SRV=$!
	for _ in $(seq 50); do [ -s "$T/port" ] && break; sleep 0.1; done
	PORT=$(head -1 "$T/port")
}
start
if ! "$B/mgtest" "http://127.0.0.1:$PORT/api/malvina/game/" > "$B/mgtest_out.txt" 2>&1; then
	grep FAIL "$B/mgtest_out.txt" | head -20; echo "o21games: FAILED"; exit 1
fi
tail -1 "$B/mgtest_out.txt"
$CC -I"$SRC" -o "$B/nettest" "$HERE/nettest.c" "$SRC/mgnet.c" "$SRC/mg1.c" "$SRC/mgsess.c" "$SRC/mghttp.c" -pthread
start
if ! timeout 60 "$B/nettest" "http://127.0.0.1:$PORT/api/malvina/game/" > "$B/nettest_out.txt" 2>&1; then
	grep FAIL "$B/nettest_out.txt" | head -20; echo "o21games: the net task FAILED"; exit 1
fi
tail -1 "$B/nettest_out.txt"

[ -n "$O21GAMES_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = the file, $3 = sed script on it
	mut_gate "$SRC/$2" || return 0
	cp "$SRC/mg1.c" "$SRC/mgsess.c" "$SRC/mghttp.c" "$SRC/mgnet.c" "$SRC"/*.h "$T/"
	sed "$3" "$SRC/$2" > "$T/$2"
	cmp -s "$SRC/$2" "$T/$2" && { echo "o21games: mutation '$1' changed nothing"; exit 1; }
	$CC -I"$T" -o "$T/mgtest" "$HERE/mgtest.c" "$T/mg1.c" "$T/mgsess.c" "$T/mghttp.c" 2> "$T/cc.txt" || { cat "$T/cc.txt"; echo "o21games: mutation '$1' not built"; exit 1; }
	$CC -I"$T" -o "$T/nettest" "$HERE/nettest.c" "$T/mgnet.c" "$T/mg1.c" "$T/mgsess.c" "$T/mghttp.c" -pthread 2> "$T/cc.txt" || { cat "$T/cc.txt"; echo "o21games: mutation '$1' not built"; exit 1; }
	start
	if timeout 60 "$T/mgtest" "http://127.0.0.1:$PORT/api/malvina/game/" > "$T/out.txt" 2>&1; then
		start
		if timeout 60 "$T/nettest" "http://127.0.0.1:$PORT/api/malvina/game/" > "$T/out.txt" 2>&1; then
			echo "o21games: mutation '$1' NOT caught"; exit 1
		fi
	fi
	n=$((n + 1))
}
mutant "control bytes kept"              mg1.c    's/if (n == 1 \&\& (p\[0\] < 0x20 || p\[0\] == 0x7F)) { i++; continue; }/(void)0;/'
mutant "broken UTF-8 kept"               mg1.c    's/if (n == 0 || i + n > len) { i++; continue; }/if (n == 0) n = 1;/'
mutant "values not encoded"              mg1.c    's/int c = \*p, plain = /int c = *p, plain = 1 || /'
mutant "a code with O / I"               mg1.c    's/"23456789ABCDEFGHJKLMNPQRSTUVWXYZ"/"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"/'
mutant "events past MG_MAXEV"            mg1.c    's/else if (is(tag, tl, "ev") \&\& r->nev < MG_MAXEV) {/else if (is(tag, tl, "ev") \&\& r->nev < MG_MAXEV + 1000) {/'
mutant "not MG1 taken as ok"             mg1.c    's/if (!is(tag, tl, "MG1")) return r->status = MG_BAD;/(void)0;/'
mutant "a lost reply: the write dropped" mgsess.c 's/if (st == MG_S_NET || st == MG_S_LIMIT) return st;/if (st == MG_S_NET || st == MG_S_LIMIT) { s->pend = 0; return st; }/'
mutant "a write sent at the new length"  mgsess.c 's/snprintf(k, sizeof k, "%ld", (long)s->pk);/snprintf(k, sizeof k, "%ld", (long)s->r.n);/'
mutant "a write over untaken events"     mgsess.c 's/if (s->pend || !s->code\[0\] || s->known != s->n || s->more) return 0;/if (s->pend || !s->code[0]) return 0;/'
mutant "limit: at once again"            mgsess.c 's/if (st == MG_LIMIT) { s->fails++; return MG_S_LIMIT; }      \/\* later/if (st == MG_LIMIT) { return MG_S_LIMIT; }      \/* later/'
mutant "the state from any reply"        mgsess.c 's/if (!s->r.game_in || !s->code\[0\] || strcmp(s->r.code, s->code)) return;/(void)0;/'
mutant "the state not kept"              mgsess.c 's/^\tkeep(s);$/\t(void)0;/'
mutant "stale seen as refused"           mgsess.c 's/return !strcmp(s->r.why, "stale") ? MG_S_STALE : MG_S_REFUSED;/return MG_S_REFUSED;/'
mutant "the token not kept"              mgsess.c 's/if (st == MG_S_POLLED \&\& s->r.token\[0\]) memcpy/if (0) memcpy/'
mutant "no backoff"                      mgsess.c 's/if (!s->fails) return 0;/return 0;/'
mutant "polls after the end"             mgsess.c 's/if (s->state == MG_END) return -1;/(void)0;/'
mutant "net: a dropped write kept"         mgnet.c  's/^\t\t\t\tset(\&wr, 0);$/\t\t\t\t(void)0;/'
mutant "net: the moves not taken"          mgnet.c  's/\t\tmg_took(\&S, e->i);/\t\t(void)0;/'
mutant "net: leave ignored"                mgnet.c  's/if (get(\&leave) \&\& S.code\[0\])/if (0 \&\& get(\&leave))/'
mutant "net: two calls at once"            mgnet.c  's/if (get(\&call) || get(\&done)) return 0;/if (get(\&done)) return 0;/'
mutant "net: the opponent not in status"   mgnet.c  's/snprintf(ST.opp, sizeof ST.opp, "%s", S.r.opp);/ST.opp[0] = 0;/'
mutant "net: the end's draws not opened"   mgnet.c  's/if (strcmp(arena + off\[e->i\], e->x) \&\& used/if (0 \&\& used/'
mutant "net: a draw sent as a move"        mgnet.c  's/: wcnt ? mg_write(\&S, "draw"/: 0 ? mg_write(\&S, "draw"/'
mutant "net: a roll sent as a draw"        mgnet.c  's/if (wface ? mg_write/if (0 ? mg_write/'
mutant "net: the rematch not asked"        mgnet.c  's/mg_new(\&S, ca, cb, cx, cp\[0\] ? cp : 0)/mg_new(\&S, ca, cb, cx, 0)/'
mutant "net: the log read again in play"   mgnet.c  's/if (S.code\[0\] \&\& S.state == MG_END \&\& !opened/if (S.code[0] \&\& !opened/'
mutant "net: the end read again only on a kick" mgnet.c 's/w = !opened ? 200 : get(\&open_) ? 5000 : -1;/w = -1;/'
mutant "net: a given up game left on the server" mgnet.c 's/if (op == MN_NEW \&\& R.st == MG_S_POLLED \&\& S.state == MG_WAIT)/if (0)/'
mutant "net: given up, the old game forgotten"   mgnet.c 's/^\t\t\tback();$//'
mutant "net: the dropped game stays the task's"  mgnet.c 's/^\t\tback();$//'
mutant "net: the stop not heard"                 mgnet.c 's/{ set(\&commit, 1); return get(\&ab); }/{ set(\&commit, 1); return 0; }/'
echo "o21games: $n mutants caught"
