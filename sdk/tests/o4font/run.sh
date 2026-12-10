#!/bin/bash
# О4.6 o4font: fonts from disk and the glyph cache; the frame compared pixel by pixel (fontcheck.py),
# then the same test against broken os/gfx / kernel sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O4FONT END 0 WRONG", no WRONG line, the kernel halts, no panic; the frame right
	cp "$O4/font.img" "$T/font.img"
	rm -f -- "$T/font_000.png"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/font.img" --frames 1500 --quiet --debug-fifo 8 > "$O4/font_out.txt" 2>&1) || true
	local o=$O4/font_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O4FONT END' "$o")" = 1 ] \
		&& grep -qx 'O4FONT END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/fontcheck.py" "$T/font_000.png" "$o" "$HERE/../../fonts" > "$O4/font_frame.txt" 2>&1
}

passes "$O4/o4font.mvx" || { grep -v ' ok$' "$O4/font_out.txt" | grep -v '^EMU \|^FONTTEXT '; cat "$O4/font_frame.txt"; echo "o4font: FAILED"; exit 1; }
grep -c ' ok$' "$O4/font_out.txt" | sed 's/^/o4font: /; s/$/ checks ok/'
cp "$T/font_000.png" "$O4/font_look.png" && echo "o4font: a frame to look at: $O4/font_look.png"
grep '^cost:\|^cache:' "$O4/font_out.txt" | sed 's/^/o4font: /'
sed 's/^fontcheck/o4font/' "$O4/font_frame.txt"
# the committed files against the host's FreeType: a note, not a failure (frames must not depend on the host)
mkdir "$T/gen"
if python3 "$HERE/../../tools/mkmvf.py" --set "$T/gen" > /dev/null 2>&1 && (cd "$T/gen" && for f in *.mvf; do cmp -s "$f" "$HERE/../../fonts/$f" || exit 1; done); then
	echo "o4font: the committed fonts = tools/mkmvf.py with this host's FreeType"
else
	echo "o4font: note: tools/mkmvf.py with this host's FreeType makes other files than the committed ones (not an error)"
fi

[ -n "$O4_NO_MUTANTS" ] && exit 0   # О4.8: the TG68K runs (src/sim/soc/socemu) check the test and the frames only
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o4font: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o4font: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o4font: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the nearest size: the larger of two"     gfx/gfx.c 's/(d == bd \&\& fdir\[i\].px < fdir\[best\].px)/(d == bd \&\& fdir[i].px > fdir[best].px)/'
mutant "no style fallback"                       gfx/gfx.c 's/style \& ~MV_FONT_ITALIC, style \& ~MV_FONT_BOLD, 0 };/style, style, style };/'
mutant "no cache: loaded every time"             gfx/gfx.c 's/^\t\tf = fonts\[best\];/\t\tf = 0;/'
mutant "a failed scan remembered"                gfx/gfx.c 's/if (d < 0) { mv_free(t); return; }/if (d < 0) { mv_free(t); nfdir = 0; return; }/'
mutant "the glyph table not checked"             gfx/gfx.c 's/if (!glyphs_ok(\&f->h, g)) goto bad;/(void)0;/'
mutant "a failed load keeps its memory"          gfx/gfx.c 's/^\tif (g) mv_free(g);/\tif (g) mv_mem_give(g, 0);/'
mutant "the load not the caller's until whole"   gfx/gfx.c 's/struct mv_font \*f = mv_alloc(sizeof \*f, MV_MEM_CLEAR);/struct mv_font *f = mv_alloc(sizeof *f, MV_MEM_CLEAR | MV_MEM_SHARED);/'
mutant "the cache's place never advanced"       gfx/gfx.c 's/^\tchunk_used += bytes;$/\tchunk_used += 0;/'
mutant "a missing glyph not '?'"                 gfx/gfx.c "s/cp = '?';/break;/"
mutant "UTF-8: a broken byte skipped"            gfx/gfx.c 's/if (more < 0 || s + more > e) { \*p = \*p + 1; return 0xFFFD; }/if (more < 0 || s + more > e) { *p = *p + 1; return 0x20; }/'
mutant "mv_text_fit counts a half character"     gfx/gfx.c 's/^\t\tp = q;$/\t\tp = q - (q - p > 1);/'
mutant "a clipped glyph from its own corner"     gfx/gfx.c 's/^\t\tsx += dx - x0; sy += dy - y0;$/\t\tsx += dx - x0;/'
mutant "the caller's video window not restored"  gfx/gfx.c 's/^\tVID_VRAM_BANK = bank;$/\t(void)bank;/'
mutant "the system's video memory from below"    kernel/obj.c 's/if (a\[1\] \& MV_VRAM_SHARED) {    \/\* the system/if (0) {    \/* the system/'
mutant "the shared video memory freed at the end" kernel/obj.c 's/vb\[i\] = (struct vblk){ x, size, 0 };/vb[i] = (struct vblk){ x, size, c->id };/'
echo "o4font: $n mutations of the fonts caught"
