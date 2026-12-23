#!/bin/bash
# О46 o46videotex: «Видеотекс» — vdcore.c on the PC (vdhost.c), then Videotex.mvx in the emulator (vtmain.c) against
# vdsrv.py on this PC (made-up pages). Frames against ref/ (vtxcheck.py; O46_UPDATE=1 make o46videotex: written, after a
# look). Then the same against broken sources of vdcore.c (on the PC) and plasma.c (in the emulator).
#   run.sh <build dir> <emulator> <kernel test .mvx> <Videotex.mvx> "<videotex rebuild>" <fonts image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; FONTS=$6
UPDATE=${O46_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC

host() {   # $1 = vdcore.c: vdhost passes
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/videotex" -o "$T/vdhost" "$HERE/vdhost.c" "$1" 2> "$T/cc.log" \
		&& timeout 30 "$T/vdhost" > "$T/host.txt" 2>&1   # a mutant may loop
}
host "$SDK/apps/videotex/vdcore.c" || { cat "$T/cc.log" "$T/host.txt"; echo "o46videotex: FAILED (vdhost)"; exit 1; }
echo "o46videotex: core: $(grep -c ' ok$' "$T/host.txt") checks ok"

cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true

passes() {   # $1 = Videotex.mvx
	local o=$O4/o46v_out.txt
	[ -n "$SRV" ] && kill "$SRV" 2>/dev/null && wait "$SRV" 2>/dev/null || true
	rm -f -- "$T"/*_000.png "$T/ports" "$O4/o46v_check.txt"
	python3 -u "$HERE/vdsrv.py" "$O4/o46v_srv.log" > "$T/ports" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
	cut -d' ' -f2- "$T/ports" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Videotex.mvx
	(cd "$T" && timeout "${O46_TIMEOUT:-400}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 60000 --quiet --debug-fifo 8 \
		--esp-net simnet > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx "O46VIDEOTEX END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/vtxcheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/o46v_check.txt" 2>&1
}
s=$SECONDS
passes "$APP" || { grep -v ' ok$' "$O4/o46v_out.txt" | grep -v '^EMU ' | tail -30; cat "$O4/o46v_check.txt" 2>/dev/null || true
	rm -rf -- "${O4:?}/o46v_fail"; mkdir -p "$O4/o46v_fail"; cp "$T"/*.png "$O4/o46v_fail/" 2>/dev/null || true; echo "o46videotex: FAILED (frames: $O4/o46v_fail)"; exit 1; }
echo "o46videotex: $(grep -c ' ok$' "$O4/o46v_out.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^vtxcheck: //' "$O4/o46v_check.txt")"
for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/o46v_$(basename "$f" _000.png).png"; done
echo "o46videotex: frames to look at: $O4/o46v_v1.png .. v13.png"

[ -n "$O46_NO_MUTANTS" ] && exit 0
n=0
cmutant() {   # $1 = what, $2 = sed script on apps/videotex/vdcore.c: vdhost must fail
	mut_gate "$SDK/apps/videotex/vdcore.c" || return 0
	sed "$2" "$SDK/apps/videotex/vdcore.c" > "$T/vdcore.c"
	cmp -s "$SDK/apps/videotex/vdcore.c" "$T/vdcore.c" && { echo "o46videotex: mutation '$1' changed nothing"; exit 1; }
	if host "$T/vdcore.c"; then echo "o46videotex: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on apps/videotex/videotex.c
	mut_gate "$SDK/apps/videotex/videotex.c" || return 0
	sed "$2" "$SDK/apps/videotex/videotex.c" > "$T/videotex.c"
	cmp -s "$SDK/apps/videotex/videotex.c" "$T/videotex.c" && { echo "o46videotex: mutation '$1' changed nothing"; exit 1; }
	sed -i "s|\"../online/online.h\"|\"$SDK/apps/online/online.h\"|" "$T/videotex.c"
	$REBUILD VTX_SRC="$T/videotex.c" VTX_OUT="$T/m" > /dev/null 2>&1 || { echo "o46videotex: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 O46_TIMEOUT=200 passes "$T/m.mvx"; then echo "o46videotex: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
cmutant "a colour at once, not from the next place" 's/^\t\tuint32_t k = c\[x\], ch = .*$/&\n\t\tif (k \&\& k < 8) fg = k;/'
cmutant "a new ground only from the next place"   's/^\t\t\tcase 0x1D: bg = fg; break;$/\t\t\tcase 0x1D: break;/'
cmutant "a new row keeps the colour"              's/^\tuint32_t fg = 7,/\tstatic uint32_t fg = 7; uint32_t/'
cmutant "the hidden seen on"                      's/^\t\t\thide = 0;$//'
cmutant "capitals as mosaics"                     's/mosaic \&\& (k \& 0x20)/mosaic \&\& k/'
cmutant "nothing held"                            's/if (hold \&\& mosaic)/if (0)/'
cmutant "held without its separate look"          's/s = held_sep; }/s = 0; }/'
cmutant "the row under double height: its own"    's/int low = y \&\& .*$/int low = 0;/'
cmutant "the lower half not drawn again"          's/ \&\& !(low \&\& above)//'
cmutant "scrolling: stays at the foot"            's/if (++v->y == VD_H) v->y = 0;/if (++v->y == VD_H) v->y = VD_H - 1;/'
cmutant "no wrap up from the top"                 's/case 0x0B: if (--v->y < 0) v->y = VD_H - 1;/case 0x0B: if (--v->y < 0) v->y = 0;/'
cmutant "telnet shown"                            's/if (c == 0xFF) { v->iac = 1; continue; }//'
cmutant "the diagonals not rounded"               's/ || (d\[r + dy\]\[c\].*$/;/'
cmutant "the sixth block forgotten"               's/ | (c \& 0x40) >> 1;/;/'
mutant "Enter: CR"                                's/s = "_"; break;/s = "\\x0D"; break;/'
mutant "the pound as #"                           "s/else if (c == 0xA3) b = '#';.*$/else if (c == 0xA3) b = '_';/"
mutant "the hidden shown at once"                 's/((l \& VD_CONCEAL) \&\& !reveal) || //'
mutant "narrow: the wide characters kept"         's/^\tmemset(have, 0, sizeof have);$//'
mutant "the halves of double height the same"     's/l \& VD_BOTTOM ? 2 \* NGLYPH : 0/l \& VD_BOTTOM ? NGLYPH : 0/'
mutant "a page number without its end"            's/"\*0_", "\*_", "\*00_", "\*%s_", 0 },$/"*0_", "*_", "*00_", "*%s", 0 },/'
mutant "a letter as a page number"                's/(int)strspn(v, .*) != n || //'
mutant "lost: not said"                           's/if (term) lost(); else onl_fail();/if (!term) onl_fail();/'
mutant "the width not in the settings"            's/wide, colours);/1, colours);/'
mutant "the colours not in the settings"          's/wide, colours);/wide, 0);/'
mutant "a colour set not there taken"             's/ \&\& v >= 0 \&\& v < 3//'
mutant "new colours: not drawn at once"           's/^\tif (term) term_draw();$//'
echo "o46videotex: $n mutations caught"
