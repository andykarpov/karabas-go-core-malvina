#!/bin/bash
# О72 o72telega: the gateway's part of «Телега»: tools/gate/tg.py by HTTP with a made-up Telegram (fake.py), tgnet.py on the real Telethon without
# a network (GATE_PY: a python3 that has it, by default ~/.venvs/gate); telegacore.c on the PC (corehost.c, against the answers of the gateway
# itself: core.py); Telega.mvx in the emulator (telegamain.c) against telsrv.py: mode plain (the ESP8266), mode zifi (the ZiFi32 alone).
# Frames against ref/ (../o65news/newscheck.py; O72_UPDATE=1: written, after a look). MUTANTS=1: the mutants of all four
#   run.sh <build dir> <emulator> "<Telega rebuild>" <fonts image> <SD2 image>       (O72_ONLY=win: the window alone)
set -e
O4=$1 EMU=$2 REBUILD=$3 FONTS=$4 SD2=$5
. "$(dirname "$0")/../mutgate.sh"
HERE=$(cd "$(dirname "$0")" && pwd)
GATE=$(cd "$HERE/../../../tools/gate" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/telega/telegacore.c APP=$SDK/apps/telega/telega.c
UPDATE=${O72_UPDATE:+--update}
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
if [ "$O72_ONLY" != win ]; then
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
fi
core() {   # $1 = telegacore.c
	gcc -std=gnu99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/telega" -o "$T/corehost" "$HERE/corehost.c" "$1" 2> "$T/cc.log" && timeout 30 "$T/corehost" "$T/ans" > "$T/host.txt" 2>&1
}
mkdir "$T/ans"
python3 -B "$HERE/core.py" "$T/ans"
core "$CORE" || { cat "$T/cc.log" "$T/host.txt"; echo "o72telega: FAILED (corehost)"; exit 1; }
echo "o72telega: $(tail -1 "$T/host.txt")"
# the card: empty but for the file that is sent
cp "$SD2" "$T/sd2base.img"
mdel -i "$T/sd2base.img@@1M" '::*' 2>/dev/null || true
mdeltree -i "$T/sd2base.img@@1M" '::*' 2>/dev/null || true
python3 -c 'import sys; open(sys.argv[1], "wb").write(bytes(i * 7 & 255 for i in range(100000)))' "$T/up.bin"
mcopy -i "$T/sd2base.img@@1M" "$T/up.bin" "::Схема платы.bin"
serve() {   # $1 = the log
	[ -n "$SRV" ] && kill "$SRV" 2>/dev/null && wait "$SRV" 2>/dev/null || true
	rm -rf -- "${T:?}/home" "${T:?}/ports"
	mkdir "$T/home"
	python3 -B -u "$HERE/telsrv.py" "$T/home" "$1" > "$T/ports" 2> "$T/srv.err" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ports" ] && return; sleep 0.05; done
	cat "$T/srv.err"
	return 1
}
passes() {   # $1 = Telega.mvx, $2 = mode
	local m=$2 o=$O4/o72_out_$2.txt net="--esp-net simnet"
	rm -f -- "$T"/*_000.png "$O4/o72_check_$m.txt"
	serve "$O4/o72_srv_$m.log" || return 1
	cut -d' ' -f2- "$T/ports" > "$T/ports.txt"
	echo "$m" > "$T/mode.txt"
	cp "$FONTS" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mcopy -o -i "$T/disk.img" "$T/ports.txt" "$T/mode.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Telega.mvx
	mcopy -o -i "$T/disk.img" "$O4/view.mvx" ::Programs/View.mvx
	cp "$T/sd2base.img" "$T/sd2.img"
	[ $m != zifi ] || net="--zifi --zifi-state 1 --esp-faults 2 --zifi-log $O4/o72_zifi.log"
	(cd "$T" && timeout "${O72_TIMEOUT:-300}" "$EMU" --load "$O4/o72telega.mvx" --disk "$T/disk.img" --sd2 "$T/sd2.img" --frames 60000 --quiet --debug-fifo 8 --rtc "2026-12-30 13:40:00" $net > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx "O72TELEGA $m END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& { [ $m != zifi ] || grep -q '^get /g/m .*TG sent' "$O4/o72_srv_zifi.log"; } \
		&& python3 "$HERE/../o65news/newscheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/o72_check_$m.txt" 2>&1
}
for m in plain zifi; do
	s=$SECONDS
	r=0; passes "$O4/telega.mvx" $m || r=1
	for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/o72_$(basename "$f" _000.png).png"; done
	[ $r = 0 ] || { grep -v ' ok$' "$O4/o72_out_$m.txt" | grep -v '^EMU ' | tail -30; cat "$O4/o72_check_$m.txt" 2>/dev/null || true; echo "o72telega: FAILED ($m; frames: $O4/o72_*.png)"; exit 1; }
	echo "o72telega: $m: $(grep -c ' ok$' "$O4/o72_out_$m.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^newscheck: //' "$O4/o72_check_$m.txt")"
done

n=0
F=tg.py RUN=python3 TEST=test_tg.py
mutant() {   # $1 = what, $2 = sed script of $F, caught by $TEST
	[ "$O72_ONLY" != win ] && mut_gate "$GATE/$F" || return 0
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
# telegacore.c on the PC, telega.c in the emulator
broken() {   # $1 = what, $2 = sed script, $3 = the source: into $T/m.c
	sed "$2" "$3" > "$T/m.c"
	cmp -s "$3" "$T/m.c" && { echo "o72telega: mutation '$1' changed nothing"; exit 1; }
	n=$((n + 1))
}
cmutant() { mut_gate "$CORE" || return 0; broken "$1" "$2" "$CORE"; core "$T/m.c" && { echo "o72telega: mutation '$1' NOT caught"; exit 1; }; return 0; }
wmutant() {
	mut_gate "$APP" || return 0
	broken "$1" "$2" "$APP"
	$REBUILD TELEGA_SRC="$T/m.c" TELEGA_OUT="$T/m" > "$T/cc.log" 2>&1 || { tail -5 "$T/cc.log"; echo "o72telega: mutation '$1' does not build"; exit 1; }
	MALVINA_EMU_STOP_WRONG=1 UPDATE= O72_TIMEOUT=60 passes "$T/m.mvx" plain && { echo "o72telega: mutation '$1' NOT caught"; exit 1; }
	return 0
}
cmutant "the pinned like the others"   's/if ((a->flags ^ b->flags) \& TL_PINNED).*$//'
cmutant "what was typed lost"          's/^	free(c->s);$/	free(c->s); free(c->draft); c->draft = 0;/'
cmutant "a cut answer taken"           "s/if (b\[len - 1\] != '.n') return TL_E_NET;.*/if (b[len - 1] != 10) strcpy(b + len, \"\\n\");/"
cmutant "another gateway not seen"     's/if (t->epoch\[0\] \&\& strcmp(t->epoch, epoch)) return TL_E_AGAIN;//'
cmutant "a history moves the place"    's/if (what != TL_SINCE) {/if (0) {/'
cmutant "another chat taken"           's/int ours = .*$/int ours = 1;/'
cmutant "an old change put first"      's/if (what == TL_SINCE \&\& i == 0 \&\& t->nmsgs)/if (0)/'
cmutant "the bytes not counted"        's/t->bytes += bytes - m->bytes;/t->bytes += bytes;/'
cmutant "no end of base64"             's/if (at + 2 < end) o/o/'
cmutant "a letter case matters"        's/if (c >= 0x400 \&\& c <= 0x40F) return c + 80;//'
cmutant "the joiners shown"            's/c == 0xFE0E || c == 0xFE0F/0/'
cmutant "a stranger's code a picture"  's/ || (c >= 0xE000 \&\& c < 0xF900) || (c >= 0x2300/ || (c >= 0x2300/'
cmutant "the clipboard gets codes"     's/if (c >= 0xF000) c += 0x10000;//'
cmutant "a name out of the folder"     's/strchr("[^)]*(int)(c < 128 ? c : .a.))/0/'
cmutant "the end of a name lost"       's/most = TL_NAME - ext;/most = TL_NAME;/'
wmutant "a stopped file left there"    's/if ((!N.data || N.kind == Q_PIC) \&\& fd >= 0) mv_unlink(N.sink);//'
wmutant "a file written over another"  's/k < 1000; k++) snprintf(d->path/k < 0; k++) snprintf(d->path/'
wmutant "a file sent again unasked"    's/int only = o->tried \&\& !o->absent;/int only = 0; nonce(o->nonce);/'
wmutant "a click does not stop"        's/if (going(Q_FILE, id)) net_cut();//'
wmutant "asked again under a new number" 's/if (r < 0) { if (++o->fails >= 8)/if (r < 0) { nonce(o->nonce); if (++o->fails >= 8)/'
wmutant "given up at once"             's/if (++o->fails >= 8) o->bad/if (++o->fails >= 1) o->bad/'
wmutant "one part for all"             's/{ o->part++; return; }/{ return; }/'
wmutant "read though not seen"         's/end != read_id \&\& !scroll/end != read_id/'
wmutant "the new ones not marked"      's/if (!new_from) for (/if (0) for (/'
wmutant "no older ones"                's/!M.whole \&\& !M.full) need_old = 1;/0) need_old = 1;/'
wmutant "the answer to nobody"         's/^	o->reply = reply;$/	o->reply = 0;/'
wmutant "the talk not asked anew"      's/need_last = M.cur\[0\] != 0;/need_last = 0;/'
wmutant "the old key kept"             's/^	key\[0\] = 0;$//'
wmutant "a silent gateway waited for"  's/^	else { pair_run = 1; net_cut(); }/	else { pair_run = 1; }/'
wmutant "a paste not seen"             's/mv_ui_edit(u, MV_UI_PASTE); typed();/mv_ui_edit(u, MV_UI_PASTE);/'
wmutant "the chat not remembered"      's/^	if (key\[0\]) cfg_write();$//'
[ $n = 0 ] || echo "o72telega: $n mutations caught"
