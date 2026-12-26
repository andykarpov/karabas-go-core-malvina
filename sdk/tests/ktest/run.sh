#!/bin/bash
# О1 ktest: the kernel tests in the emulator, then the same tests against broken kernels (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
#   (the Makefile gives them)
# A pass: exactly one "KTEST END 0 WRONG", then "KERNEL HALT 0", no check line WRONG (a broken memcpy may
# clobber the counter itself), the two CRASH reports, no PANIC.
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
KB=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os

passes() {   # $1 = .mvx; prints why when it does not pass
	"$EMU" --load "$1" --frames 500 --quiet --debug-fifo 8 > "$KB/ktest_out.txt" 2>&1 || true
	local o=$KB/ktest_out.txt
	[ "$(grep -c '^flood [0-9]* \.*$' "$o")" = 150 ] && ! grep -q 'DEBUG FIFO\|\[DEBUG:' "$o" \
		&& [ "$(grep -c '^KTEST END' "$o")" = 1 ] && grep -qx 'KTEST END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& ! grep -q '  WRONG$' "$o" \
		&& grep -q "^CRASH task .* 'illegal': illegal instruction (vector 4)" "$o" \
		&& grep -q "^CRASH task .* 'overflow': stack overflow (vector 0)" "$o" && ! grep -q PANIC "$o"
}

tear_ok() {   # О39: SYS.US torn at its carry (the board: 1 clock; the emulator's --us-tear: 500 us) is no wrap
	"$EMU" --load "$1" --frames 500 --quiet --debug-fifo 8 --us-tear 500 > "$KB/ktest_tear.txt" 2>&1 || true
	grep -q '^time: torn SYS.US reads are no wraps.* ok$' "$KB/ktest_tear.txt"
}

passes "$KB/ktest.mvx" || { cat "$KB/ktest_out.txt"; echo "ktest: FAILED"; exit 1; }
grep -c ' ok$' "$KB/ktest_out.txt" | sed 's/^/ktest: /; s/$/ checks ok/'
tear_ok "$KB/ktest.mvx" || { grep '^time:\|KTEST END\|PANIC' "$KB/ktest_tear.txt"; echo "ktest: FAILED (torn SYS.US)"; exit 1; }
echo "ktest: torn SYS.US reads ok"

# mutations of the kernel: build one source changed, link, run; the tests must notice every one
T=$(mktemp -d)
trap 'rm -r -- "$T"' EXIT
n=0
mutant() {   # $1 = what, $2 = source under os/ (kernel/task.c, exec/stubs.S ...), $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "ktest: mutation '$1' changed nothing"; exit 1; }
	case "$base" in
	*.S) ${CROSS}gcc -m68000 -I"$OS/kernel" -c -o "$T/$obj" "$T/$base" ;;
	*) ${CROSS}gcc $KCFLAGS -Wno-error -w -I"$OS/kernel" -I"$(dirname "$src")" -c -o "$T/$obj" "$T/$base" ;;
	esac
	local objs=" $OBJS "
	$LDCMD -o "$T/m.elf" ${objs/ $KB\/$obj / $T/$obj } $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" >/dev/null
	if ${CHK:-passes} "$T/m.mvx"; then echo "ktest: mutation '$1' PASSED the tests"; exit 1; fi
	n=$((n + 1))
}
mutant "VRAM_BANK not kept per task"     kernel/entry.S 's/^\tmove.w\tCTX_BANK(%a0),VRAM_BANK$/\tnop/'
mutant "vram freed under the blitter"    kernel/obj.c 's/if (BLT_STATUS \& 1) vb\[i\].owner = VDEAD;/if (0) vb[i].owner = VDEAD;/'
mutant "a program takes the system's vram blocks" kernel/obj.c 's/if (nvb == K_VBLOCKS || !p || !(p->flags \& K_TF_SYSTEM)) return -1;/if (nvb == K_VBLOCKS) return -1;/'
mutant "memcpy: odd start not counted" kernel/string.S '/both odd: one byte, then both even/{n;s/^\tsubq.l\t#1,%d0$/\tnop/}'
mutant "memmove: overlap forward"  kernel/string.S 's/^\tbls.s\t1f\t\t\t| src + n <= dst: no overlap/\tbra.s\t1f/'
mutant "memset: no tail"           kernel/string.S 's/^\tand.l\t#3,%d1$/\tmoveq\t#0,%d1/'
mutant "memcpy: longs left lost"   kernel/string.S '0,/^5:\tdbra\t%d1,4b/ s/^5:\tdbra\t%d1,4b/5:\tnop/'
mutant "no stack guard check"   kernel/task.c 's/^\t\tif (t->stack\[i\] != K_GUARD) return 0;/\t\t;/'
mutant "forbid ignored"         kernel/task.c 's/^\t\t\tif (K_PUB->forbid > 0) { K_PUB->resched = 1; need = 0; return; }//'
mutant "no time slices"         kernel/task.c 's/^\tif (c \&\& c->slice \&\& !--c->slice) need = 1;//'
mutant "no preemption on wake"  kernel/task.c 's/^\tif (!CUR || t->priority > CUR->priority) need = 1;/\tif (!CUR) need = 1;/'
mutant "memory kept at the end" kernel/task.c 's/^\tk_mem_free_owner(t->id);        \/\* its stack too/\t\/\* its stack too/'
mutant "threads outlive the process" kernel/task.c 's/^\t\t\t\ttask_end(u, MV_EXIT_KILLED);/\t\t\t\tcontinue;/'
mutant "timeouts ignored"       kernel/task.c 's/^\t\twake(t, (uint32_t)t->timeout_result);.*/\t\tt->state = T_WAIT;/'
mutant "semaphore never busy"   kernel/obj.c  's/^\treturn MV_EBUSY;$/\treturn 0;/'
mutant "no handover at the end" kernel/obj.c  's/^\t\telse if (s->holder == id) sem_handover(s);//'
mutant "waiters not by priority" kernel/obj.c 's/^\twhile (\*p \&\& (\*p)->priority >= c->priority) p = \&(\*p)->next;/\twhile (*p) p = \&(*p)->next;/'
mutant "timers not repeated"    kernel/obj.c  's/^\t\tif (t->period \&\& o) {/\t\tif (0) {/'
mutant "messages of the dead kept" kernel/obj.c 's/^\t\t\tif (k_mem_owner_at(\*m) == id) \*m = (\*m)->next;/\t\t\tif (0) ;/'
mutant "ports outlive the owner" kernel/obj.c 's/^\t\tif (p->owner == id) { port_free(p); continue; }//'
mutant "surfaces across banks"  kernel/obj.c  's/^\t\t\tx = (x \/ VRAM_BANK + 1) \* VRAM_BANK;.*//'
mutant "memory owner not freed" kernel/mem.c  's/^\t\tif ((b->size \& USED) \&\& b->owner == owner) {/\t\tif (0) {/'
mutant "lost wake-up window"    kernel/task.c 's/^\tint32_t r = k_block(c, to, 0, 0); .*/\tk_unlock(s); int32_t r = k_block(c, to, 0, 0);/'
mutant "signals wake object waits" kernel/task.c 's/^\tif (obj) c->sig_wait = 0;.*//; s/^\tt->sig_wait = 0;$//'
mutant "slice not renewed"      kernel/task.c 's/^\t\t\t\tif (!c->slice) c->slice = K_SLICE_TICKS;.*//'
mutant "result marks clash with masks" kernel/task.c 's/^\tif (c->state == T_RUN) {.*/\tif (r != (int32_t)0x80000001 \&\& r != (int32_t)0x80000002) {/'
mutant "no mv_signal in supervisor" kernel/entry.S 's/^\tcmp.l\t#K_SIGNAL,%d0$/\tcmp.l\t#999,%d0/'
mutant "clearing inside the kernel" exec/exec.c 's/__mv_k_alloc(size, flags \& ~MV_MEM_CLEAR)/__mv_k_alloc(size, flags)/'
mutant "free blocks not merged"  kernel/mem.c 's/^\twhile ((n = NEXT(b)) < heap_end \&\& !(n->size \& USED)) b->size += n->size;/\t(void)n;/'
mutant "ended orphans kept"      kernel/task.c 's/^\t\telse t->state = T_FREE;         \/\* an orphan/\t\telse (void)0;         \/* an orphan/'
mutant "console not paced"       kernel/kdebug.c 's/^static void out(char c) { if (!lost) put(c); else lost++; }.*/static void out(char c) { SYS_DEBUG = (uint8_t)c; }/'
mutant "console waits take MV_SIG_BREAK" exec/exec.c 's/__mv_pause_us(1000);$/mv_sleep_us(1000);/'
mutant "task lines dropped when full" kernel/kdebug.c 's/if ((n > room || lost) \&\& n <= RING \/ 2) { k_unlock(sr); return MV_EAGAIN; }//'
mutant "ended children kept"     kernel/task.c 's/^\t\t\tif (u->state == T_DONE) u->state = T_FREE;/\t\t\tif (0) u->state = T_FREE;/'
CHK=tear_ok mutant "torn SYS.US taken for a wrap" kernel/task.c 's/^\tif ((int32_t)(lo - K_PUB->time_lo_last) < 0) lo += 0x10000;$//'
CHK=tear_ok mutant "torn SYS.US: mv_time_us jumps" exec/exec.c 's/^\tif ((int32_t)(lo - last) < 0) lo += 0x10000; .*//'
echo "ktest: $n mutations of the kernel caught"
