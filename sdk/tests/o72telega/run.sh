#!/bin/bash
# О72 o72telega: the gateway's part of «Телега»: tools/gate/tg.py by HTTP with a made-up Telegram (fake.py), tgnet.py on the real Telethon without
# a network (GATE_PY: a python3 that has it, by default ~/.venvs/gate). MUTANTS=1: their mutants, ~2 s each
set -e
. "$(dirname "$0")/../mutgate.sh"
HERE=$(cd "$(dirname "$0")" && pwd)
GATE=$(cd "$HERE/../../../tools/gate" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
python3 -B "$GATE/test_tg.py" > "$T/o.txt" 2>&1 || { cat "$T/o.txt"; echo "o72telega: FAILED (test_tg.py)"; exit 1; }
echo "o72telega: $(tail -1 "$T/o.txt")"
PY=${GATE_PY:-$HOME/.venvs/gate/bin/python3}
[ -x "$PY" ] && "$PY" -c 'import telethon' 2>/dev/null || PY=
if [ -n "$PY" ]; then
	timeout 90 "$PY" -B "$GATE/test_tgnet.py" > "$T/o.txt" 2>&1 || { cat "$T/o.txt"; echo "o72telega: FAILED (test_tgnet.py)"; exit 1; }
	echo "o72telega: $(tail -1 "$T/o.txt")"
else
	echo "o72telega: test_tgnet.py SKIPPED: no Telethon (python3 -m venv --system-site-packages ~/.venvs/gate; ~/.venvs/gate/bin/pip install telethon==1.46.0)"
fi
n=0
F=tg.py RUN=python3 TEST=test_tg.py
mutant() {   # $1 = what, $2 = sed script of $F, caught by $TEST
	mut_gate "$GATE/$F" || return 0
	rm -rf -- "${T:?}/r"; mkdir -p "$T/r/tools/gate" "$T/r/sdk/tests/o72telega"
	cp "$GATE"/*.py "$T/r/tools/gate/"; cp "$HERE/fake.py" "$T/r/sdk/tests/o72telega/"
	sed "$2" "$GATE/$F" > "$T/r/tools/gate/$F"
	cmp -s "$GATE/$F" "$T/r/tools/gate/$F" && { echo "o72telega: mutation '$1' changed nothing"; exit 1; }
	timeout 60 "$RUN" -B "$T/r/tools/gate/$TEST" > "$T/o.txt" 2>&1 && { echo "o72telega: mutation '$1' NOT caught"; exit 1; }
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
mutant "deleted in a channel too"      "s/ and int(c) > -10 \*\* 12//"
mutant "UTC told"                      "s/int(t) + int(time.localtime(t).tm_gmtoff)/int(t)/"
mutant "the length in letters' bytes"  "s/len(whole.encode('utf-16-le')) \/\/ 2 > TEXT/len(whole.encode()) > TEXT/"
mutant "a tab in a field"              "s/.replace('\\\\n', '\\\\\\\\n')//"
mutant "no connection is no sign-in"   "s/raise No('net' if self.state() == 'wait' else 'login')/raise No('net')/"
F=tgnet.py RUN=$PY TEST=test_tgnet.py
if [ -n "$PY" ]; then
mutant "marks instead of letters"      "s/c.parse_mode = None .*/pass/"
mutant "slept, not told"               "s/flood_sleep_threshold=0/flood_sleep_threshold=60/; s/ASK, LONG = 25/ASK, LONG = 3/"
mutant "changes out of turn"           "s/^        self.met((getattr(u, '_entities'/        await asyncio.sleep(0.05 * isinstance(u, types.UpdateNewMessage)); &/; s/sequential_updates=True/sequential_updates=False/"
mutant "names in the log"              "s/print('telegram: %s of %s'.*/print(self.names, flush=True)/"
mutant "a lost session is tried on"    "s/^            except LOST:\$/            except ZeroDivisionError:/"
mutant "the old machines stay"         "s/^        tg.Machines().forget()\$/        pass/"
mutant "the session stays"             "s/self.keep(session='')/pass/"
mutant "left without telling"          "s/await asyncio.wait_for(c.log_out(), 10)/pass/"
mutant "cut before it was told"        "s/^            c, self.client = self.client, None\$/            self.task.cancel(); await asyncio.sleep(0.05); &/"
mutant "an old code: no way back"      "s/^                self.st = 'phone'\$/                pass/"
mutant "own messages not told"         "s/^        await self.came(m)\$/        pass/"
mutant "a stranger not seen"           "s/^            return self.refresh()\$/            return/"
mutant "a hole not seen"               "s/m.id > max(t))/m.id < 0)/; s/d.message.id > max(t)/False/"
mutant "the last deleted: row stays"   "s/^            self.rows\[i\]\['top'\] = 0\$/            pass/"
mutant "read there, unread here"       "s/^                row\['unread'\] = 0\$/                pass/"
mutant "not asked after a sleep"       "s/^        await self.catch_up()\$/        pass/"
mutant "a topic's head answered"       "s/ or getattr(r, 'forum_topic', None) and not r.reply_to_top_id//"
mutant "a photo once seen kept"        "s/ and not m.ttl_seconds//"
mutant "a channel open to all"         "s/^        return not (e.admin_rights and e.admin_rights.post_messages)/        return False/"
mutant "another's words as one's own"  "s/^        elif src: .*/        elif False:/"
mutant "a file goes on by itself"      "s/^                    self.ask(it.close())/                    [None for b in iter(lambda: self.ask(piece(), 9), b'')]/"
fi
[ $n = 0 ] || echo "o72telega: $n mutations caught"
