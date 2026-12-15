#!/bin/bash
# О2 o2proc: processes and the library registry in the emulator, then the same test against broken
# exec / kernel sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
#   (the Makefile gives them; <objects> = the kernel image's objects, the os/ ones replaceable by name)
# A pass: passes.sh.
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
OP=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os

. "$HERE/passes.sh"

passes "$OP/o2proc.mvx" || { grep -v ' ok$' "$OP/run_out.txt"; echo "o2proc: FAILED"; exit 1; }
grep -c ' ok$' "$OP/run_out.txt" | sed 's/^/o2proc: /; s/$/ checks ok/'

T=$(mktemp -d)
trap 'rm -r -- "$T"' EXIT
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o2proc: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc $KCFLAGS -Wno-error -w -I"$OS/kernel" -I"$(dirname "$src")" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o2proc: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" >/dev/null
	if passes "$T/m.mvx"; then echo "o2proc: mutation '$1' PASSED the tests"; exit 1; fi
	n=$((n + 1))
}
mutant "mv_proc_cpu: the running slice left out" kernel/task.c 's/		us += t->cpu_us + (t == c ? SYS_US - switch_us : 0);/		us += t->cpu_us;/'
mutant "mv_proc_cpu: any process found"     kernel/task.c 's/	if (!found) return MV_ESRCH;/	(void)found;/'
mutant "mv_proc_cpu: nothing written"       kernel/task.c 's/	if (a\[1\]) \*(uint64_t \*)a\[1\] = us;/	(void)us;/'
mutant "an ended process holds its libraries" exec/libs.c 's/return t->id == id \&\& (t->state == T_RUN/return t->id == id \&\& (t->state == T_DONE || t->state == T_RUN/'
mutant "a process does not hold its libraries" exec/libs.c 's/^\tint f = -1;$/\tif (holder > 0) return 0;\n\tint f = -1;/'
mutant "resident libraries unloaded too"  exec/libs.c 's/ \&\& !(l->flags \& MVX2_F_RESIDENT) \&\& !held(i)/ \&\& !held(i)/'
mutant "libraries never unloaded"         exec/libs.c 's/else if (l->state == L_READY \&\& l->mem/else if (0 \&\& l->mem/'
mutant "a dead loader's entry kept"       exec/libs.c 's/if (l->state == L_LOADING \&\& !__mv_alive(l->loader)) {/if (0) {/'
mutant "no cycle check"                   exec/libs.c 's/if (cycle(i)) {/if (0) {/'
mutant "a library's block stays the loader's" exec/libs.c 's/if (libs\[i\].mem) mv_mem_give(libs\[i\].mem, 0);/(void)0;/'
mutant "the child runs before it owns its block" exec/proc.c 's/^\tmv_mem_give(b, t);$//; s/^\tprocs\[t \& 0xFF\].started = 0;$/&\n\tmv_permit(); mv_mem_give(b, t); mv_forbid();/'
mutant "mv_exec ignores the child's end"  exec/proc.c 's/^\t\tif (!alive) {$/\t\tif (0) {/'
mutant "the child never marks its start"  exec/proc.c 's/procs\[id \& 0xFF\].started = 1;/(void)0;/'
mutant "libraries stay until the next call after a reap" exec/proc.c 's/{ procs\[id \& 0xFF\].id = 0; __mv_lib_gc(); }/{ procs[id \& 0xFF].id = 0; }/'
mutant "only the spawning task reaps a child process" kernel/task.c 's/if (t->process != c->process \&\& t->pproc != c->process) return MV_EPERM;/if (t->process != c->process \&\& t->parent != c->id) return MV_EPERM;/'
mutant "an orphan by its starting task, not the process" kernel/task.c 's/if (pp \&\& pp->state != T_DONE) k_signal_task(p \&\& p->state != T_DONE ? p : pp, MV_SIG_CHILD);/if (p) k_signal_task(p, MV_SIG_CHILD);/'
mutant "mv_proc_wait takes a child mv_exec waits for" exec/proc.c 's/if (!procs\[i\].given) { starting = 1; continue; }/(void)0;/'
mutant "waiters do not wait for a loading library" exec/libs.c 's/set_waits((int8_t)i);/mv_permit(); return MV_ELIBBAD;/'
mutant "exit() of a thread ends only the thread" kernel/task.c 's/^\ttask_end(p, (int32_t)a\[0\]);/\ttask_end(c, (int32_t)a[0]);/'
mutant "a cycle seen only within one task" exec/libs.c 's/^\t\te = next;$/\t\te = -1;/'
mutant "mv_proc_path: an ended one still answers" exec/proc.c 's/if (p > 0 \&\& procs\[p \& 0xFF\].id == p \&\& __mv_alive(p) \&\& procs\[p \& 0xFF\].b \&\& n)/if (p > 0 \&\& procs[p \& 0xFF].id == p \&\& procs[p \& 0xFF].b \&\& n)/'
mutant "mv_proc_path: cut, not refused" exec/proc.c 's/r = s\[k\] ? MV_EINVAL : (int32_t)k;/r = (int32_t)k;/'
echo "o2proc: $n mutations of exec / the kernel caught"
