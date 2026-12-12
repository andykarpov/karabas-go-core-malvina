#!/bin/bash
# О4.1 o4gfx: the gfx library under preemption and death in the emulator, then the same test against
# broken os/gfx / kernel sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O4GFX END 0 WRONG", no WRONG line, the kernel halts, nothing lost, no panic
	timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --frames 1500 --quiet --debug-fifo 8 > "$O4/run_out.txt" 2>&1 || true
	local o=$O4/run_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O4GFX END' "$o")" = 1 ] \
		&& grep -qx 'O4GFX END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}

passes "$O4/o4gfx.mvx" || { grep -v ' ok$' "$O4/run_out.txt"; echo "o4gfx: FAILED"; exit 1; }
grep -c ' ok$' "$O4/run_out.txt" | sed 's/^/o4gfx: /; s/$/ checks ok/'
grep '^cost:' "$O4/run_out.txt" | sed 's/^/o4gfx: /'

[ -n "$O4_NO_MUTANTS" ] && exit 0   # О4.8: the TG68K runs (src/sim/soc/socemu) check the test and the frames only
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o4gfx: mutation '$1' changed nothing"; exit 1; }
	case "$base" in
	*.S) ${CROSS}gcc -m68000 -I"$OS/kernel" -c -o "$T/$obj" "$T/$base" ;;
	*) ${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base" ;;
	esac
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o4gfx: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o4gfx: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "no blitter lock"                 gfx/gfx.c 's/^\tmv_sem_obtain(K_PUB->blit_sem, MV_FOREVER);/\t(void)0;/'
mutant "no wait for the idle blitter"    gfx/gfx.c '/^static void blt_take/,/^}/s/^\tblt_wait();/\t(void)0;/'
mutant "Б2.3: the blitter waited for by yields"   gfx/gfx.c 's/^\t\tmv_wait(K_SIG_BLIT, 20000);/\t\tmv_yield();/'
mutant "Б2.3: the BLIT interrupt not enabled"    gfx/gfx.c 's/^\t\t__asm__ volatile("or.w %0,0xE0000A"/\t\tif (0) __asm__ volatile("or.w %0,0xE0000A"/'
mutant "Б2.3: a stale end not cleared"          gfx/gfx.c 's/^\t\tif (!(SYS_IRQ_MASK \& IRQ_BLIT)) SYS_IRQ_STAT = IRQ_BLIT;/\t\t(void)0;/'
mutant "Б2.3: the waiters not signalled"        kernel/drv.c 's/k_signal_task(t, K_SIG_BLIT);/(void)t;/'
mutant "Б2.3: the interrupt left on"            kernel/drv.c 's/^\t\tSYS_IRQ_MASK \&= (uint16_t)~IRQ_BLIT;/\t\t(void)0;/'
mutant "Б2.3: a frame without its right side"     gfx/gfx.c 's/^\t\t\tif (r->w > 1) mv_fill(s, \&(mv_rect_t){ (int16_t)x1,/\t\t\tif (0) mv_fill(s, \&(mv_rect_t){ (int16_t)x1,/'
# not here: the CPU reading a surface while the blitter writes it (mv_surface_lock without mv_sync). The
# emulator does an operation at once when it starts and only keeps STATUS busy for its time, so it cannot
# show; the RTL can (TG68K tb_soc / the board).
mutant "the clip one pixel wide"         gfx/gfx.c 's/^\tif (\*x + \*w > cx + s->clip.w) \*w = cx + s->clip.w - \*x;/\tif (*x + *w > cx + s->clip.w + 1) *w = cx + s->clip.w + 1 - *x;/'
mutant "A4 from an odd column"           gfx/gfx.c 's/^\t\tif (sx \& 1) { sx++; dx++; if (--w <= 0) return; }/\t\t(void)0;/'
# video memory freed under the running blitter: ktest (the address given again), for the same reason
# VRAM_BANK per task: ktest (here all surfaces are in one bank)
mutant "the blitter's lock kept by the dead" kernel/obj.c 's/else if (s->holder == id) sem_handover(s);/else if (0) sem_handover(s);/'
echo "o4gfx: $n mutations of gfx / the kernel caught"
