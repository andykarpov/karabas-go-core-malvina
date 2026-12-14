#!/bin/bash
# Н2.3 n23play: the list parser on the PC (plisttest.c), then Play.mvx («Проигрыватель») in the emulator with its
# ZiFi32 (mode zifi) and without (mode none), the net task running (playmain.c); the frames against ref/ (n23check.py;
# N23_UPDATE=1 N23_NO_MUTANTS=1 make n23play: written, after a look); what the module was told (--zifi-log). Then the
# same against broken sources of the player (each must fail).
#   run.sh <build dir> <emulator> <kernel test .mvx> <Play.mvx> "<play rebuild>" <fonts image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; FONTS=$6
UPDATE=${N23_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC

gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/play" -o "$T/plisttest" \
	"$HERE/plisttest.c" "$SDK/apps/play/plist.c" && "$T/plisttest" > "$T/plist.txt" 2>&1 \
	|| { cat "$T/plist.txt"; echo "n23play: FAILED (plisttest)"; exit 1; }
echo "n23play: $(tail -1 "$T/plist.txt")"

python3 "$HERE/mkfiles.py" "$T/snd" "$SDK/tests/o7mod/mkmod.py" > /dev/null
cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::Snd ::System ::System/Settings 2>/dev/null || true
mcopy -i "$T/base.img" "$T/snd/v.ogg" "$T/snd/u.it" "$T/snd/t.xm" "$T/snd/s.mp3" "$T/snd/r.m3u" "$T/snd/c.mod" ::Snd/

passes() {   # $1 = Play.mvx, $2 = mode
	local m=$2 o=$O4/n23_out_$2.txt l=$O4/n23_zifi_$2.log z="--zifi --zifi-state 1"
	[ "$m" = none ] && z=""
	rm -f -- "$T"/*_000.png "$O4/n23_check_$m.txt"
	cp "$T/base.img" "$T/disk.img"
	echo "$m" > "$T/mode.txt"
	mcopy -i "$T/disk.img" "$T/mode.txt" ::
	mcopy -i "$T/disk.img" "$1" ::Programs/Play.mvx
	(cd "$T" && timeout "${N23_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 30000 --quiet --debug-fifo 8 \
		$z --zifi-log "$l" > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && [ "$(grep -c '^N23PLAY END' "$o")" = 1 ] \
		&& grep -qx 'N23PLAY END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" || return 1
	if [ "$m" = zifi ]; then
		# the radio's addresses given to the module; nothing refused; the module (t.xm) loaded, the MP3 streamed
		grep -qx 'ZIFI URL http://radio.example/live' "$l" && grep -qx 'ZIFI URL http://radio.example/jazz' "$l" \
			&& ! grep -q refused "$l" && grep -qx 'ZIFI A0' "$l" && grep -qx 'ZIFI 90' "$l" \
			|| { echo "n23play: zifi: the module's log"; return 1; }
	fi
	python3 "$HERE/n23check.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/n23_check_$m.txt" 2>&1
}
mkdir -p "$HERE/ref"
for m in zifi none; do
	s=$SECONDS
	passes "$APP" $m || { grep -v ' ok$' "$O4/n23_out_$m.txt" | grep -v '^EMU ' | tail -30; cat "$O4/n23_check_$m.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/n23_fail"; mkdir -p "$O4/n23_fail"; cp "$T"/*.png "$O4/n23_fail/" 2>/dev/null || true; echo "n23play: FAILED ($m; frames: $O4/n23_fail)"; exit 1; }
	echo "n23play: $m: $(grep -c ' ok$' "$O4/n23_out_$m.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^n23check: //' "$O4/n23_check_$m.txt")"
	for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/n23_$(basename "$f" _000.png).png"; done
done
echo "n23play: frames to look at: $O4/n23_z1.png .. z7.png, n23_n1.png, n23_n2.png"

[ -n "$N23_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on apps/play/play.c (or $3 = plist.c: the PC's test fails)
	local src=$SDK/apps/play/${3:-play.c}
	mut_gate "$src" || return 0
	sed "$2" "$src" > "$T/$(basename "$src")"
	cmp -s "$src" "$T/$(basename "$src")" && { echo "n23play: mutation '$1' changed nothing"; exit 1; }
	if [ -n "$3" ]; then
		if gcc -std=c99 -w -I"$SDK/apps/play" -o "$T/pm" "$HERE/plisttest.c" "$T/$3" 2>/dev/null && "$T/pm" > /dev/null 2>&1; then
			echo "n23play: mutation '$1' NOT caught"; exit 1; fi
	else
		$REBUILD PLAY_SRC="$T/play.c" PLAY_OUT="$T/m" > /dev/null 2>&1 || { echo "n23play: mutation '$1' does not build"; exit 1; }
		if passes "$T/m.mvx" zifi > /dev/null 2>&1 && passes "$T/m.mvx" none > /dev/null 2>&1; then echo "n23play: mutation '$1' NOT caught"; exit 1; fi
	fi
	n=$((n + 1))
}
mutant "no ID3 name"                         's/zid3 = pl_id3(h, (size_t)r, t, sizeof t);/zid3 = 0; t[0] = 0;/'
mutant "MOD: no micromod without ZiFi32"     's/if (err == MV_ENODEV || err == MV_ENOSYS) {/if (0) {/'
mutant "an IT not refused"                   's/return k == K_IT ? E_UNSUP : 0;/return 0;/'
mutant "the tracker's volume on"             's/mv_ui_enable(u, S_VOL, kind != K_TRK);/mv_ui_enable(u, S_VOL, 1);/'
mutant "the radio as a file's address"       's/pfd = mv_net_play(zurl_file ? MV_PLAY_URL : MV_PLAY_RADIO, zwhere, 0);/pfd = mv_net_play(MV_PLAY_URL, zwhere, 0);/'
mutant "a list played as a sound"            '/^\tif (kind_of(p) == K_LIST) { open_list(p); return; }$/d'
mutant "the list's lines not shown"          's/^\tlist_ver++;$//'
mutant "the address not kept"                's/if (ok) recent_add(out);/(void)0;/'
mutant "EXTINF: no titles"                   's/if (!strncasecmp(l, "#EXTINF:", 8)) {/if (0) {/' plist.c
mutant "ID3 Latin-1 taken as cp1251"         's/ru > other \&\& ru >= 2 ? cp1251(p\[k\])/1 ? cp1251(p[k])/' plist.c
mutant "S3M not known"                       's/if (n >= 48 \&\& !memcmp(h + 44, "SCRM", 4))/if (0)/' plist.c
mutant "a retry: the box left"                's/if (zifi_kind(kind) \&\& was != err) {/if (0) {/'
mutant "an Ogg's length by BITRATE"          's/if (zogg_ms \&\& kind == K_ESP) return zogg_ms;//'
mutant "Opus: the pre-skip kept"             's/(uint32_t)((g - skip) \* 1000 \/ rate)/(uint32_t)(g * 1000 \/ rate)/' plist.c
mutant "PLS: no files"                       's/int file = ln > 4 \&\& !strncasecmp(l, "File", 4)/int file = 0/' plist.c
echo "n23play: $n mutants caught"
