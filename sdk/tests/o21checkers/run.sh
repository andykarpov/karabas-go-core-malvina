#!/bin/bash
# О21.5 o21checkers: checkers. 1) ckcore.c and ckai.c on the PC (ckhost.c, ASan), then broken copies of them (each must
# fail); 2) the same engine on the 68000 in the emulator (ckspeed.c): the same moves as on the PC, its speed and stack.
# 3) Checkers.mvx in the emulator (ckmain.c) with the net task against fakesrv.py and ckbot (the other player, on the
# PC): frames and games.cfg against ref/ (ckcheck.py; O21CHECKERS_UPDATE=1 O21CHECKERS_NO_MUTANTS=1 make o21checkers: the
# references written, after a look), then broken copies of checkers.c. O21CHECKERS_REF=<dir>: other references.
#   run.sh <build dir> [<emulator> <ckspeed.mvx> <O4> <kernel test .mvx> <Checkers.mvx> <checkers rebuild>]
set -e
. "$(dirname "$0")/../mutgate.sh"
mkdir -p "$1"; B=$(cd "$1" && pwd)
EMU=$2; SPEED=$3; O4=$4; TEST=$5; APP=$6; REBUILD=$7
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/checkers/ckcore.c
AI=$SDK/apps/checkers/ckai.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
host() {   # $1 ckcore.c, $2 ckai.c, $3 games of the levels: 0 the checks pass, 1 not, 2 not built
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/checkers" -o "$T/ckhost" "$HERE/ckhost.c" "$1" "$2" 2> "$T/cc.txt" || return 2
	timeout 60 "$T/ckhost" "$3" > "$T/host.txt" 2>&1 || return 1
}
host "$CORE" "$AI" 4 || { cat "$T/cc.txt"; tail -20 "$T/host.txt"; echo "o21checkers: the core FAILED"; exit 1; }
cat "$T/host.txt"

if [ -n "$EMU" ]; then
	gcc -std=c99 -O2 -Wall -Wextra -Werror -iquote "$SDK/apps/checkers" -o "$T/pc" "$HERE/ckspeed.c" "$CORE" "$AI"
	"$T/pc" | grep '^CKMOVE' > "$T/pc.txt"
	(cd "$T" && timeout 200 "$EMU" --load "$SPEED" --frames 60000 --quiet --debug-fifo 8 > "$B/speed.txt" 2>&1) || true
	grep '^CKMOVE' "$B/speed.txt" > "$T/emu.txt" || true
	if grep -q 'DEBUG FIFO\|PANIC\|CRASH' "$B/speed.txt" || ! grep -qx 'CKSPEED END 0' "$B/speed.txt" || ! cmp -s "$T/pc.txt" "$T/emu.txt"; then
		diff "$T/pc.txt" "$T/emu.txt" | head; tail -5 "$B/speed.txt"; echo "o21checkers: the 68000 plays otherwise than the PC: FAILED"; exit 1
	fi
	echo "o21checkers: $(wc -l < "$T/emu.txt") moves of the 68000 as on the PC"
	grep '^cost:' "$B/speed.txt" | sed 's/^/o21checkers: /'
fi
UPDATE=${O21CHECKERS_UPDATE:+--update}
REF=${O21CHECKERS_REF:-$HERE/ref}
GAMES=$SDK/apps/games
export MTOOLS_SKIP_CHECK=1
SRV= BOT=
stop() { for p in $BOT $SRV; do kill "$p" 2>/dev/null || true; wait "$p" 2>/dev/null || true; done; SRV= BOT=; }
trap 'stop; rm -r -- "${T:?}"' EXIT
wait_bot() { for _ in $(seq 50); do kill -0 $BOT 2>/dev/null || return 0; sleep 0.1; done; return 0; }
passes() {   # $1 = Checkers.mvx
	stop
	rm -f -- "$T"/*_000.png "$T/port" "$O4/checkers_check.txt"
	FAKESRV_SEED=21 python3 -I "$SDK/tests/o21games/fakesrv.py" "$T/srv.log" > "$T/port" & SRV=$!
	for _ in $(seq 100); do [ -s "$T/port" ] && break; sleep 0.05; done
	local port; port=$(head -1 "$T/port")
	timeout "${O4_TIMEOUT:-300}" "$T/ckbot" "http://127.0.0.1:$port/api/malvina/game/" ho+d+b+c+h > "$O4/checkers_bot.txt" 2>&1 & BOT=$!
	echo "$port" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Games/Checkers.mvx
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 400000 --quiet --debug-fifo 8 \
		--esp-net simnet --esp-log "$O4/checkers_esp.log" > "$O4/checkers_out.txt" 2>&1) || true
	local o=$O4/checkers_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx 'O21CHECKERS END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& wait_bot && [ "$(grep -c '^BOT END' "$O4/checkers_bot.txt")" = 6 ] && grep -q '^BOT END h \(.\) \1$' "$O4/checkers_bot.txt" \
		&& python3 "$HERE/ckcheck.py" "$o" "$T" "$REF" $UPDATE > "$O4/checkers_check.txt" 2>&1
}
if [ -n "$EMU" ]; then
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -iquote "$SDK/apps/checkers" -iquote "$GAMES" -o "$T/ckbot" "$HERE/ckbot.c" \
		"$CORE" "$GAMES/mgnet.c" "$GAMES/mgsess.c" "$GAMES/mg1.c" "$GAMES/mghttp.c" -pthread
	cp "$O4/font.img" "$T/base.img"
	mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true
	mmd -i "$T/base.img" ::Programs/Games ::System/Games 2>/dev/null || true
	"$SDK/tests/l10n/add_ru.sh" "$T/base.img"
	mcopy -o -i "$T/base.img" "$O4/checkers.set" ::System/Games/checkers.set
	s=$SECONDS
	mkdir -p "$REF"
	passes "$APP" || { grep -v ' ok$' "$O4/checkers_out.txt" | grep -v '^EMU \|^CKSHOT\|^CFG' | tail -40; cat "$O4/checkers_bot.txt" "$O4/checkers_check.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/checkers_fail"; mkdir -p "$O4/checkers_fail"; cp "$T"/*.png "$T/srv.log" "$O4/checkers_fail/" 2>/dev/null || true; echo "o21checkers: FAILED (frames: $O4/checkers_fail)"; exit 1; }
	echo "o21checkers: $(grep -c ' ok$' "$O4/checkers_out.txt") checks ok in the emulator ($((SECONDS - s)) s)"
	grep '^cost:' "$O4/checkers_out.txt" | sed 's/^/o21checkers: /'
	for k in $(seq 16); do [ ! -f "$T/k${k}_000.png" ] || cp "$T/k${k}_000.png" "$O4/checkers_k$k.png"; done
	echo "o21checkers: frames to look at: $O4/checkers_k1.png .. k16.png"
	sed 's/^ckcheck/o21checkers/' "$O4/checkers_check.txt"
fi
[ -n "$O21CHECKERS_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = the file, $3 = sed script on it: the host checks must fail
	mut_gate "$2" || return 0
	sed "$3" "$2" > "$T/m.c"
	cmp -s "$2" "$T/m.c" && { echo "o21checkers: mutation '$1' changed nothing"; exit 1; }
	local r=0
	if [ "$2" = "$CORE" ]; then host "$T/m.c" "$AI" 0 || r=$?; else host "$CORE" "$T/m.c" 0 || r=$?; fi
	[ $r = 2 ] && { cat "$T/cc.txt"; echo "o21checkers: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "o21checkers: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant "the taken leave at once"              "$CORE" 's/b\[o\] |= TAKEN;/b[o] |= 0;/'
mutant "a king lands anywhere"                "$CORE" 's/if (!on) for (int l/for (int l/'
mutant "a piece bars its own square"          "$CORE" 's/g->b\[\*s\] = 0;  /(void)0;  /'
mutant "any number taken"                     "$CORE" 's/if (Q.g->rules == CK_INT) {  /if (0) {  /'
mutant "crowned in passing everywhere"        "$CORE" 's/(crown \&\& Q.g->rules == CK_RU)/crown/'
mutant "never crowned in passing"             "$CORE" 's/(crown \&\& Q.g->rules == CK_RU)/0/'
mutant "English men take backwards"           "$CORE" 's/if (en \&\& !king \&\& (d > 0) == Q.foe) continue;/(void)0;/'
mutant "the same take twice"                  "$CORE" 's/if (!Q.all \&\& n > 1)/if (0)/'
mutant "a taken king comes back a man"        "$CORE" 's/u->kings |= (uint32_t)1 << i;/(void)0;/'
mutant "a man's move does not count anew"     "$CORE" 's/if (m->n || (p \& 3) == CK_WM) g->half = 0;/if (m->n) g->half = 0;/'
mutant "twice is a draw"                      "$CORE" 's/same >= 2/same >= 1/'
mutant "the few not counted"                  "$CORE" 's/if (c \&\& c == g->cls)/if (0)/'
mutant "blocked is a draw"                    "$CORE" 's/? CK_BLOCKED : CK_TAKEN/? CK_REP3 : CK_TAKEN/'
mutant "a short text of two takes"            "$CORE" 's/ck_same_move(\&l\[i\], m)) full = 1;/ck_same_move(\&l[i], m)) full = 0;/'
mutant "a text of two takes read"             "$CORE" 's/!ck_same_move(m, \&l\[i\])) hit = 2;/!ck_same_move(m, \&l[i])) hit = 1;/'
mutant "the key without the side"             "$CORE" 's/ g->hi ^= SIDE_HI;//;s/ g->lo ^= SIDE_LO;//'
mutant "the value of one side only"           "$AI" 's/int v = g->side ? -g->val : g->val/int v = g->val/'
mutant "the stop not asked"                   "$AI" 's/if (halt \&\& \*halt) return 0;//'
mutant "the budget not kept"                  "$AI" 's/if (++nodes >= budget) over = 1;/if (++nodes >= budget * 2) over = 1;/'
mutant "takes cut off at the end"             "$AI" 's/if (depth <= 0 \&\& .*$/if (depth <= 0) {/'
umutant() {   # $1 = what, $2 = sed script on checkers.c: Checkers.mvx rebuilt, the emulator's run must fail
	local src="$SDK/apps/checkers/checkers.c"
	mut_gate "$src" || return 0
	[ -n "$O21CHECKERS_MUT" ] && [[ "$1" != *"$O21CHECKERS_MUT"* ]] && return 0   # (one of them, by its words)
	sed "$2" "$src" > "$T/m.c"
	cmp -s "$src" "$T/m.c" && { echo "o21checkers: mutation '$1' changed nothing"; exit 1; }
	$REBUILD CHECKERS_SRC="$T/m.c" CHECKERS_OUT="$T/u" > /dev/null 2>&1 || { echo "o21checkers: mutation '$1' does not build"; exit 1; }
	if passes "$T/u.mvx"; then echo "o21checkers: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
if [ -n "$EMU" ]; then
	UPDATE=
	umutant "my move back in the log: still in flight" 's/if (sd == side) inflight = has_pend = 0;/(void)0;/'
	umutant "the search in the window's task"          's/ai_task = mv_task_spawn(&sp);/ai_task = 0;/'
	umutant "a search not given up for a take-back"    's/^\tai_quit();\n\tint n/\tint n/;s/int n = two_here() || G.side != me ? 1 : 2;/int n = 1;/'
	umutant "the computer's games not counted"         's/ai_v\[G.rules\]\[level\]\[r\]++; cfg_write/cfg_write/'
	umutant "a false end taken"                        's/if (r == 0) ended(E_FALSE, -1);/(void)0;/'
	umutant "a game of a false end counted"            's/ || how == E_FALSE;/;/;s/mismatch = r == 0 ||/mismatch =/'
	umutant "my draw offer lost"                       's/if (my_offer \&\& !st) strcat(t, " =");/(void)0;/'
	umutant "the jumps named forgotten"                's/trail\[ntrail++\] = (uint8_t)q;/(void)q;/'
	umutant "two ways: the first one played"           's/^\t\tif (here < 0) here = i; else if.*$/\t\tif (here < 0) here = i;/'
	umutant "the last square waits for each jump"      's/if (here >= 0 \&\& !two \&\& !other)/if (here >= 0 \&\& !two \&\& !other \&\& all[here].n == ntrail + 1)/'
	umutant "the rules of the net game not read"       's/ck_start(\&G, rules_of(rl, \&bl));/(void)rules_of(rl, \&bl); ck_start(\&G, CK_EN);/'
	umutant "a turned board's clicks"                  's/return view() ? ck_cell(\&G, N - 1 - f, N - 1 - r) : ck_cell(\&G, f, r);/return ck_cell(\&G, f, r);/'
	umutant "a drag moves nothing"                     's/if (q == from || q < 0 || !can_move() || !step(q)) sel = -1;/(void)q; (void)from; sel = -1;/'
	umutant "a dragged piece leaves a trail"           's/^\t\t\tif (x < ox + SQ \&\& ox < x + SQ.*$/\t\t\t(void)oy;/'
	umutant "a refused move not told"                  's/if (strcmp(NS.why, "stale")) { net_err = 1;/if (0) { net_err = 1;/'
	umutant "a counted game's code not kept"           's/snprintf(done_codes\[0\], sizeof done_codes\[0\], "%s", code);/(void)0;/'
	umutant "a wrong move played on"                   's/|| !ck_parse(\&G, t, \&m)) { broken = 1; continue; }/|| !ck_parse(\&G, t, \&m)) continue;/'
	umutant "what can take not shown"                  's/if (all\[i\].n \&\& all\[i\].from != sel) bd.go/if (0) bd.go/'
fi
echo "o21checkers: $n mutants caught"
