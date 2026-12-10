#!/bin/bash
# О2 o2proc: the libc state of a process (os/libc) against broken copies of os/libc: each copy is built
# into its own c library, pack and image (make LIBCSRC= O2= OP=, a dir of its own: the real build is
# never touched) and must fail o2proc (passes.sh); built without the guard (LIBCGUARD=:), which refuses
# some of them already: the run must catch them by itself. Then the guard: a c library with writable
# data shared by every process (getopt's, a static of os/libc) must not build.
#   libc_mutants.sh <emulator>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
EMU=$1
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(realpath -m "$SDK/../build/o2proc/libcmut")
DEF=$(realpath -m "$SDK/../build/o2/c.def")      # the real table: a mutant must not change it
mkdir -p "$T"
OP=$T/op
. "$HERE/passes.sh"
n=0
mutant() {   # $1 = what, $2 = file of os/libc, $3 = sed script
	mut_gate "$SDK/os/libc/$2" || return 0      # О9.8 (tests/mutgate.sh)
	rm -rf -- "${T:?}/src" "${T:?}/o2" "${T:?}/op"
	mkdir -p "$T/src" "$T/op"
	cp "$SDK"/os/libc/* "$T/src/"
	sed -i "$3" "$T/src/$2"
	cmp -s "$SDK/os/libc/$2" "$T/src/$2" && { echo "libc mutants: '$1' changed nothing"; exit 1; }
	make -s -C "$SDK" LIBCSRC="$T/src" O2="$T/o2" OP="$T/op" LIBCGUARD=: CDEF_FROM="$DEF" "$T/op/o2proc.mvx" > "$T/make.txt" 2>&1 \
		|| { tail -5 "$T/make.txt"; echo "libc mutants: '$1' does not build"; exit 1; }
	if passes "$T/op/o2proc.mvx"; then echo "libc mutants: '$1' PASSED the tests"; exit 1; fi
	n=$((n + 1))
}
mutant "one stdout for all processes"    proc.c '/^FILE \*\*__mv_stdio(void)$/,/^}/s/^\tstruct libc_proc \*p = proc();$/\tstatic struct libc_proc one; struct libc_proc *p = \&one;/'
mutant "exit does not flush"             proc.c 's/^\t__mv_flush_all();$//'
mutant "the atexit list not the process's" proc.c '/^static int add(/,/^}/s/^\tstruct libc_proc \*p = proc();$/\tstatic struct libc_proc one; struct libc_proc *p = \&one;/'
mutant "one atexit list for all processes" proc.c '/^static int add(/,/^}/s/^\tstruct libc_proc \*p = proc();$/\tstruct libc_proc *p = __mv_one();/; /^void exit(int code)$/,/^}/s/^\tstruct libc_proc \*p = proc();$/\tstruct libc_proc *p = __mv_one();/; s/^static int add(/struct libc_proc *__mv_one(void) { static struct libc_proc one; return \&one; }\n&/'
mutant "the first stdout touch changes errno" proc.c 's/^\terrno = e;$/\t(void)e;/; s/^\tif (!p->std\[2\]) {$/\tif (!p->std[2]) { errno = 88;/'
mutant "one libc block for the system"   proc.c 's/^\tvoid \*\*pp = __mv_proc_libc();$/\tstatic void *one; void **pp = \&one;/'
mutant "exit gives all 32 bits of the code" proc.c 's/^\tmv_proc_exit(code \& 0xFF);$/\tmv_proc_exit(code);/'
mutant "heap chunks owned by the calling task" malloc.c 's/mv_alloc(CHUNK, MV_MEM_PROCESS)/mv_alloc(CHUNK, 0)/'
mutant "big blocks owned by the calling task" malloc.c 's/mv_alloc((uint32_t)n + pre, flags | MV_MEM_PROCESS)/mv_alloc((uint32_t)n + pre, flags)/'
echo "libc mutants: $n mutations of os/libc caught"

# the guard (tools/libcguard.py)
refused() {   # $1 = what, $2 = file of os/libc, $3 = sed script, $4 = what it must name, $5 = 'own': its own table
	rm -rf -- "${T:?}/src" "${T:?}/o2"
	mkdir -p "$T/src"
	cp "$SDK"/os/libc/* "$T/src/"
	sed -i "$3" "$T/src/$2"
	local keep="CDEF_FROM=$DEF"
	[ "$5" = own ] && keep=
	if make -s -C "$SDK" LIBCSRC="$T/src" O2="$T/o2" $keep "$T/o2/c.mvx" > "$T/make.txt" 2>&1; then
		echo "libc mutants: the guard let '$1' build"; exit 1
	fi
	grep -q "libcguard: $4" "$T/make.txt" || { tail -5 "$T/make.txt"; echo "libc mutants: '$1': the guard did not name $4"; exit 1; }
}
refused "getopt's data" malloc.c '$a #include <unistd.h>\nint *__guard_test(void) { return \&optind; }' 'optind '
refused "a static stdout" proc.c '/^FILE \*\*__mv_stdio(void)$/,/^}/s/^\tstruct libc_proc \*p = proc();$/\tstatic struct libc_proc one; struct libc_proc *p = \&one;/' 'one.0 '
refused "unnamed data in assembler" tp.S '$a .data\n.long 0' '.data:'
refused "setlocale in the table: the locale of the system writable" table.txt '/^out setlocale /d' '__global_locale: allowed only while setlocale' own
echo "libc mutants: the guard refuses writable data shared by processes (4 cases)"
rm -rf -- "${T:?}"
