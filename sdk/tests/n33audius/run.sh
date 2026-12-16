#!/bin/bash
# Н3.3 n33audius: Audius.mvx in the emulator against srv.py (a made-up Audius API on this PC): modes main (the
# popular, a track played, the search, the genres, the artist, full screen), nonet (not joined), none (no ZiFi32).
# The whole screen's frames against ref/ (n33check.py; N33_UPDATE=1 MUTANTS=0 make n33audius: written, after a look),
# copies to look at in <build dir>/n33_*.png. Then the same against broken sources of audius.c.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Audius.mvx> "<audius rebuild>" <fonts image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; FONTS=$6
UPDATE=${N33_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC
python3 "$HERE/srv.py" "$T/port.txt" "$T/srv.log" &
SRV=$!
for k in $(seq 100); do [ -s "$T/port.txt" ] && break; sleep 0.05; done
[ -s "$T/port.txt" ] || { echo "n33audius: FAILED (srv.py did not start)"; exit 1; }
cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System ::System/Settings 2>/dev/null || true
mcopy -i "$T/base.img" "$T/port.txt" ::api.txt

passes() {   # $1 = Audius.mvx, $2 = mode
	local m=$2 o=$O4/n33_out_$2.txt z
	case $m in main) z="--zifi --zifi-state 1";; nonet) z="--zifi --zifi-state 2";; *) z="";; esac
	cp "$T/base.img" "$T/disk.img"
	echo "$m" > "$T/mode.txt"
	mcopy -i "$T/disk.img" "$T/mode.txt" ::
	mcopy -i "$T/disk.img" "$1" ::Programs/Audius.mvx
	rm -f -- "$T"/*_[0-9][0-9][0-9].png "$O4/n33_check_$m.txt"
	(cd "$T" && timeout "${N33_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 40000 --quiet --debug-fifo 8 \
		$z --zifi-log "$O4/n33_zifi_$m.log" > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx 'N33AUDIUS END 0 WRONG' "$o" \
		&& python3 "$HERE/n33check.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/n33_check_$m.txt" 2>&1
}
for m in main nonet none; do
	s=$SECONDS
	passes "$APP" $m || { grep -v ' ok$' "$O4/n33_out_$m.txt" | grep -v '^EMU ' | tail -30; cat "$O4/n33_check_$m.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/n33_fail"; mkdir -p "$O4/n33_fail"; cp "$T"/*.png "$O4/n33_fail/" 2>/dev/null || true
		echo "n33audius: FAILED ($m; frames: $O4/n33_fail)"; exit 1; }
	echo "n33audius: $m: $(grep -c ' ok$' "$O4/n33_out_$m.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^n33check: //' "$O4/n33_check_$m.txt")"
	for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/n33_$(basename "$f" _000.png).png"; done
	[ -f "$T/fl_008.png" ] && cp "$T/fl_008.png" "$O4/n33_f2.png" && rm -f -- "$O4/n33_fl.png"
done
cp "$T/srv.log" "$O4/n33_srv.log"
# the week asked again while the month's was in flight came after the search (asked later, shown first): jl[] per list
awk '/trending\?time=week&limit/ { w++; if (w == 2) wk = NR } /search\?query=lumen/ && !se { se = NR }
	END { exit !(se && wk > se) }' "$T/srv.log" || { grep -v content "$T/srv.log"; echo "n33audius: FAILED (the week's again not after the search)"; exit 1; }
echo "n33audius: frames to look at: $O4/n33_*.png"

n=0
mutant() {   # $1 = what, $2 = sed script on apps/audius/audius.c, $3 = the mode that must fail
	mut_gate "$SDK/apps/audius/audius.c" || return 0
	sed "$2" "$SDK/apps/audius/audius.c" > "$T/audius.c"
	cmp -s "$SDK/apps/audius/audius.c" "$T/audius.c" && { echo "n33audius: mutation '$1' changed nothing"; exit 1; }
	$REBUILD AUDIUS_SRC="$T/audius.c" AUDIUS_OUT="$T/m" > /dev/null 2>&1 || { echo "n33audius: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 N33_TIMEOUT=150 passes "$T/m.mvx" "${3:-main}"; then echo "n33audius: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the drop-down's menu not given to ui"  's/if (e.key >= M_CLOSE) { menu_cmd(e.key, \&quit); continue; }/{ menu_cmd(e.key, \&quit); continue; }/' main
mutant "the covers not drawn"               's/int got = au_cache_get(&cache, key, &d, &sz) && sz > 4;/int got = 0;/'
mutant "the grid's genre not marked"        's/if (k == gsel) rect(xx + 1, yy, gw - 2, 24, C_ACC);//'
mutant "no «20 more» in the head"           's/if (v->more && v == &V\[V_TOP\])/if (0)/'
mutant "the full screen not seen"           's/full = (uint32_t)e.w == si.w && (uint32_t)e.h == si.h;/full = 0;/'
mutant "the parts not copied to the window" 's/for (int k = 0; k < nrec; k++) mv_copy/for (int k = 0; k < 0; k++) mv_copy/'
mutant "«Повторить» not on"                 's/cv \&\& cv->err \&\& !cv->loading ? 0 : MV_UI_HIDDEN/MV_UI_HIDDEN/' nonet
mutant "« » not on when their list comes"    's/^\tnav_buttons(0);$//'
mutant "one list's ask drops another's"     's/jl\[vi\].on = 1; jl\[vi\].gen = v->gen;/memset(jl, 0, sizeof jl); jl[vi].on = 1; jl[vi].gen = v->gen;/'
mutant "the parts not ui's own places"      's/add(\&id, MV_UI_OWN, 0,/if (0) add(\&id, MV_UI_OWN, 0,/'
mutant "a playing track's button a play"    's/pstate == P_PLAY \&\& !paused ? MV_UI_MARK_PAUSE/0 ? MV_UI_MARK_PAUSE/'
[ -n "$MUT_SAID" ] || echo "n33audius: $n mutants caught"
