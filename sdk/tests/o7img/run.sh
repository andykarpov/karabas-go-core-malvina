#!/bin/bash
# О7.3 o7img: mv_image_load / _ex / mv_image_info (OS-API 65) on the pictures of imgcheck.py (a FAT16 disk), each
# result point by point against imgcheck.py's own decode (JPEG: the same TJpgDec built on the PC, tjref.c); then the
# same test against broken os sources (each must fail). O7IMG_COST=1: + 1024 x 640 pictures, their time (cost:).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
TJ=$HERE/../../third_party/tjpgd-R0.03
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
mkdir -p "$T/img" "$T/out"
gcc -O2 -I"$TJ" -o "$T/tjref" "$HERE/tjref.c" "$TJ/tjpgd.c"
python3 "$HERE/imgcheck.py" make "$T/img" ${O7IMG_COST:+--cost}
truncate -s 24M "$T/base.img"
mkfs.fat -F 16 "$T/base.img" > /dev/null
mcopy -i "$T/base.img" "$T/img"/* ::/
FRAMES=6000; [ -n "$O7IMG_COST" ] && FRAMES=60000

passes() {   # $1 = .mvx: one "O7IMG END 0 WRONG", the kernel halts, no panic; the pictures right
	cp "$T/base.img" "$T/disk.img"
	rm -rf -- "${T:?}/out"; mkdir "$T/out"
	rm -f -- "$O4/o7img_chk.txt"
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$1" --disk "$T/disk.img" --frames $FRAMES --quiet --debug-fifo 8 \
		> "$O4/o7img_out.txt" 2>&1) || true
	local o=$O4/o7img_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O7IMG END' "$o")" = 1 ] \
		&& grep -qx 'O7IMG END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& mcopy -i "$T/disk.img" '::out/*' "$T/out/" 2>/dev/null \
		&& python3 "$HERE/imgcheck.py" check "$T/img" "$T/out" "$o" "$T/tjref" > "$O4/o7img_chk.txt" 2>&1
}

passes "$O4/o7img.mvx" || { grep -v ' ok$' "$O4/o7img_out.txt" | grep -v '^EMU ' | tail -40; grep -q '^O7IMG END' "$O4/o7img_out.txt" || echo "o7img: the test did not end (frames: $FRAMES)"; cat "$O4/o7img_chk.txt" 2>/dev/null; echo "o7img: FAILED"; exit 1; }
grep -c ' ok$' "$O4/o7img_out.txt" | sed 's/^/o7img: /; s/$/ checks ok/'
grep '^cost:' "$O4/o7img_out.txt" | sed 's/^/o7img: /' || true
sed 's/^imgcheck/o7img/' "$O4/o7img_chk.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o7img: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" -I"$TJ" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o7img: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o7img: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "alpha over black"                  gfx/image.c 's/(c \* a + 255u \* (255u - a) + 127u)/(c * a + 127u)/'
mutant "averages not rounded"              gfx/image.c 's/uint32_t c = k->xcnt\[x\] \* rows, h = c \/ 2;/uint32_t c = k->xcnt[x] * rows, h = 0;/'
mutant "the centre rule off"               gfx/image.c 's/k->xmap\[x\] = (uint16_t)(((2 \* x + 1) \* k->ow)/k->xmap[x] = (uint16_t)(((2 * x) * k->ow)/'
mutant "ARGB4444 without its alpha"        gfx/image.c 's/\*o++ = (uint16_t)(0xF000 |/*o++ = (uint16_t)(0x0000 |/'
mutant "a BMP bottom-up taken top-down"    gfx/image.c 's/sink_row(k, h->topdown ? i : hh - 1 - i, row, src);/sink_row(k, i, row, src);/'
mutant "BMP 565 read as 555"               gfx/image.c 's/if (h->rmask == 0xF800) { r5/if (0) { r5/'
mutant "66: a surface's record the task's"  gfx/gfx.c 's/mv_alloc(sizeof \*s, MV_MEM_CLEAR | MV_MEM_PROCESS)/mv_alloc(sizeof *s, MV_MEM_CLEAR)/'
mutant "66: its video memory the task's"   gfx/gfx.c 's/mv_vram_alloc(bytes, MV_VRAM_SURFACE | MV_VRAM_PROCESS)/mv_vram_alloc(bytes, MV_VRAM_SURFACE)/'
mutant "66: the flag not kept"             kernel/obj.c 's/(a\[1\] \& MV_VRAM_PROCESS) ? c->process : c->id;/c->id;/'
mutant "66: freed by its task only"        kernel/obj.c 's/if (vb\[i\].owner != c->id \&\& vb\[i\].owner != c->process) return MV_EPERM;/if (vb[i].owner != c->id) return MV_EPERM;/'
mutant "the palette's alpha lost"          gfx/image.c 's/for (uint32_t i = 0; i < len; i++) pal\[i \* 4 + 3\] = t\[i\];/(void)t;/'
mutant "a grey key ignored"                gfx/image.c 's/\*o++ = trns \&\& v == key\[0\] ? 0 : 255; }$/*o++ = 255; }/'
mutant "Paeth: b and c tied"               gfx/image.c 's/a : pb <= pc ? b : c)/a : pb < pc ? b : c)/'
mutant "Up carries between bytes"          gfx/image.c 's/ ^ ((a ^ c) \& 0x80808080u);/;/'
mutant "Average in 8 bits"                 gfx/image.c 's/(uint8_t)((uint16_t)(\*l++ + \*u++) >> 1)/(uint8_t)((uint8_t)(*l++ + *u++) >> 1)/'
mutant "the fit not rounded"               gfx/image.c 's/k.oh = (hh \* mw + w \/ 2) \/ w;/k.oh = (hh * mw) \/ w;/'
mutant "JPEG never at 1/8"                 gfx/image.c 's/k->oh ? 3 : 0;/k->oh ? 0 : 0;/'
mutant "bands of 17"                       gfx/image.c 's/if (++k->bn == BAND) band_flush(k);/if (++k->bn == BAND + 1) band_flush(k);/'
mutant "the stop ignored"                  gfx/image.c 's/(uint32_t)k->by1 + 1)) k->stop = 1;/(uint32_t)k->by1 + 1)) (void)0;/'
mutant "Adam7 taken"                       gfx/image.c 's/if (b\[20\] || h->i.w > IMG_MAX/if (h->i.w > IMG_MAX/'
mutant "info: tRNS not alpha"              gfx/image.c 's/{ h.i.flags |= MV_IMAGE_ALPHA; break; }/break;/'
mutant "inflate: distance extra bits lost" gfx/inflate.c 's/d += bits \& ((1u << e) - 1); bits >>= e; nb -= e;/bits >>= e; nb -= e;/'
mutant "inflate: stored length + 1"        gfx/inflate.c 's/z->left = (uint32_t)lo;/z->left = (uint32_t)lo + 1;/'
mutant "inflate: fixed 280-287 as 7 bits"  gfx/inflate.c 's/for (; i < 288; i++) len\[i\] = 8;/for (; i < 288; i++) len[i] = 7;/'
mutant "inflate: long codes off by one"    gfx/inflate.c 's/while (s < 16 \&\& (int32_t)k >= h->maxcode\[s\]) s++;/while (s < 16 \&\& (int32_t)k > h->maxcode[s]) s++;/'
mutant "inflate: half the window kept"     gfx/inflate.c 's/memcpy(z->win, z->win + z->wpos - 32768u, 32768u);/memcpy(z->win, z->win + z->wpos - 16384u, 16384u); z->wpos -= 16384u; z->rpos -= 16384u;/'
mutant "JPEG: a colour table off"          ../third_party/tjpgd-R0.03/tjpgd.c 's/cv_b\[i\] = (int16_t)((int)(1.772 \* 1024) \* c \/ 1024);/cv_b[i] = (int16_t)((int)(1.772 * 1024) * c \/ 1000);/'
mutant "JPEG: a DC column as zeros"        ../third_party/tjpgd-R0.03/tjpgd.c 's/src\[8 \* 6\] = src\[8 \* 7\] = src\[8 \* 0\];/src[8 * 6] = src[8 * 7] = 0;/'
mutant "JPEG: a DC row not offset"         ../third_party/tjpgd-R0.03/tjpgd.c 's/int16_t d = (int16_t)((src\[0\] + (128L << 8)) >> 8);/int16_t d = (int16_t)(src[0] >> 8);/'
mutant "JPEG: mul16 without its high half" ../third_party/tjpgd-R0.03/tjpgd.c 's/return (int32_t)(lo + ((uint32_t)hi << 16));/return (int32_t)lo;/'
mutant "JPEG: mul16 in 16 bits always"     ../third_party/tjpgd-R0.03/tjpgd.c 's/if ((uint32_t)(x + 32768) < 65536u) {/if (1) {/'
mutant "JPEG: a negative AC as positive"   ../third_party/tjpgd-R0.03/tjpgd.c 's/(d < 0 ? -mul16(dqf\[i\], (uint16_t)-d)/(d < 0 ? mul16(dqf[i], (uint16_t)-d)/'
mutant "JPEG 565: chroma rows not stepped" ../third_party/tjpgd-R0.03/tjpgd.c 's/yb += 8u << vsh, cb0 += 8,/yb += 8u << vsh, cb0 += 0,/'
mutant "JPEG 565: the right edge"          ../third_party/tjpgd-R0.03/tjpgd.c 's/for (y = 0; y < ry; y++, s += mx - rx)/for (y = 0; y < ry; y++, s += 0)/'
mutant "JPEG 888: chroma per sample off"   ../third_party/tjpgd-R0.03/tjpgd.c 's/int dr, dg, db, ix0 = cx << hsh, iy0 = cy << vsh;/int dr, dg, db, ix0 = cx, iy0 = cy << vsh;/'
echo "o7img: $n mutations of the images caught"
