#!/bin/bash
# О1 ktest: the kernel tests in the emulator, then the same tests against broken kernels (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
#   (the Makefile gives them)
# A pass: exactly one "KTEST END 0 WRONG", then "KERNEL HALT 0", the two CRASH reports, no PANIC.
set -e
KB=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os

passes() {   # $1 = .mvx; prints why when it does not pass
	"$EMU" --load "$1" --frames 120 --quiet > "$KB/ktest_out.txt" 2>&1 || true
	local o=$KB/ktest_out.txt
	[ "$(grep -c '^KTEST END' "$o")" = 1 ] && grep -qx 'KTEST END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& grep -q "^CRASH task .* 'illegal': illegal instruction (vector 4)" "$o" \
		&& grep -q "^CRASH task .* 'overflow': stack overflow (vector 0)" "$o" && ! grep -q PANIC "$o"
}

passes "$KB/ktest.mvx" || { cat "$KB/ktest_out.txt"; echo "ktest: FAILED"; exit 1; }
grep -c ' ok$' "$KB/ktest_out.txt" | sed 's/^/ktest: /; s/$/ checks ok/'

# mutations of the kernel: build one source changed, link, run; the tests must notice every one
T=$(mktemp -d)
trap 'rm -r -- "$T"' EXIT
n=0
mutant() {   # $1 = what, $2 = kernel source (task / obj / mem), $3 = sed expression on it
	sed "$3" "$OS/kernel/$2.c" > "$T/$2.c"
	cmp -s "$OS/kernel/$2.c" "$T/$2.c" && { echo "ktest: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$2.o" "$T/$2.c"
	local objs=" $OBJS "
	$LDCMD -o "$T/m.elf" ${objs/ $KB\/$2.o / $T/$2.o } $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" >/dev/null
	if passes "$T/m.mvx"; then echo "ktest: mutation '$1' PASSED the tests"; exit 1; fi
	n=$((n + 1))
}
mutant "no stack guard check"   task 's/^\t\tif (t->stack\[i\] != K_GUARD) return 0;/\t\t;/'
mutant "forbid ignored"         task 's/^\t\t\tif (K_PUB->forbid > 0) { K_PUB->resched = 1; need = 0; return; }//'
mutant "no time slices"         task 's/^\tif (c \&\& c->slice \&\& !--c->slice) need = 1;//'
mutant "no preemption on wake"  task 's/^\tif (!CUR || t->priority > CUR->priority) need = 1;/\tif (!CUR) need = 1;/'
mutant "memory kept at the end" task 's/^\tk_mem_free_owner(t->id);        \/\* its stack too/\t\/\* its stack too/'
mutant "threads outlive the process" task 's/^\t\t\t\ttask_end(u, MV_EXIT_KILLED);/\t\t\t\tcontinue;/'
mutant "timeouts ignored"       task 's/^\t\twake(t, (uint32_t)t->timeout_result);.*/\t\tt->state = T_WAIT;/'
mutant "semaphore never busy"   obj  's/^\treturn MV_EBUSY;$/\treturn 0;/'
mutant "no handover at the end" obj  's/^\t\telse if (s->holder == id) sem_handover(s);//'
mutant "waiters not by priority" obj 's/^\twhile (\*p \&\& (\*p)->priority >= c->priority) p = \&(\*p)->next;/\twhile (*p) p = \&(*p)->next;/'
mutant "timers not repeated"    obj  's/^\t\tif (t->period \&\& o) {/\t\tif (0) {/'
mutant "messages of the dead kept" obj 's/^\t\t\tif (k_mem_owner_at(\*m) == id) \*m = (\*m)->next;/\t\t\tif (0) ;/'
mutant "ports outlive the owner" obj 's/^\t\tif (p->owner == id) { port_free(p); continue; }//'
mutant "surfaces across banks"  obj  's/^\t\t\tx = (x \/ VRAM_BANK + 1) \* VRAM_BANK;.*//'
mutant "memory owner not freed" mem  's/^\t\tif ((b->size \& USED) \&\& b->owner == owner) {/\t\tif (0) {/'
echo "ktest: $n mutations of the kernel caught"
