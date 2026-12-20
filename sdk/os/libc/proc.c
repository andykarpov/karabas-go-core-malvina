/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS libc (О2): the state of a PROCESS in the one libc of the system. TLS (tls.c) is per task;
 * the heap (malloc.c), the open FILEs, stdin / stdout / stderr and the atexit list belong to the
 * process: a thread may open a file or malloc and end, exit() from any task ends the whole process
 * and flushes every FILE of it. One block per process, made at its first use (under forbid: two
 * tasks of a process may race), owned by the process (MV_MEM_PROCESS: freed when it ends); its
 * address is kept by exec in the process's first task (__mv_proc_libc). The patched picolibc
 * (sdk/picolibc/patches) asks __mv_stdio / __mv_file_list / __mv_flush_all; malloc.c __mv_heap.
 * Within a process stdio is not thread-safe (picolibc single-thread build): its tasks share a FILE
 * at their own risk. */
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include "local-stdio.h"                 /* picolibc's: struct __file_bufio (the list of open FILEs) */
#include "exec.h"
#include "dos.h"
#include "heap.h"

#define ATEXIT_MAX 32                     /* ISO C asks for 32 at least */
enum { EX_ATEXIT = 1, EX_ONEXIT, EX_CXA };
/* exit codes as POSIX (spec correction 27): exit() gives code & 0xFF, so a code never looks like
 * MV_EXIT_CRASHED / MV_EXIT_KILLED; libc failing inside (no memory for its block) ends with 127 */
#define LIBC_FAIL 127
struct exitfn { int kind; void *fn; void *arg; };
struct libc_proc {
	struct mv_heap heap;              /* malloc.c: the bins of the free blocks of the process */
	FILE *std[3];                     /* made at the first stdin / stdout / stderr */
	FILE *files;                      /* picolibc's __stdio_file_list: every open bufio FILE */
	int nexit;
	struct exitfn ex[ATEXIT_MAX];
};

static struct libc_proc *proc(void)
{
	void **pp = __mv_proc_libc();
	struct libc_proc *p = *pp;
	if (p) return p;
	mv_forbid();
	p = *pp;
	if (!p) {
		p = mv_alloc(sizeof *p, MV_MEM_CLEAR | MV_MEM_PROCESS);
		if (!p) { mv_permit(); mv_proc_exit(LIBC_FAIL); }
		*pp = p;
	}
	mv_permit();
	return p;
}

FILE **__mv_file_list(void) { return &proc()->files; }
void **__mv_heap(void) { return (void **)&proc()->heap; }

FILE **__mv_stdio(void)
{
	struct libc_proc *p = proc();
	if (p->std[2]) return p->std;
	int e = errno;                    /* the first touch of stdout leaves errno alone (perror) */
	mv_forbid();                      /* fdopen / setvbuf only allocate: no task switch wanted here */
	if (!p->std[2]) {
		FILE *in = fdopen(0, "r"), *out = fdopen(1, "w"), *err = fdopen(2, "w");
		if (!in || !out || !err) { mv_permit(); mv_proc_exit(LIBC_FAIL); }
		setvbuf(out, NULL, _IOLBF, BUFSIZ);       /* the console: whole lines */
		setvbuf(err, NULL, _IONBF, 0);
		p->std[0] = in; p->std[1] = out; p->std[2] = err;
	}
	mv_permit();
	errno = e;
	return p->std;
}

/* fflush(NULL), exit(): every open FILE of the process, all kept open */
void __mv_flush_all(void)
{
	for (FILE *f = proc()->files; f; f = ((struct __file_bufio *)f)->next) fflush(f);
}

static int add(int kind, void *fn, void *arg)
{
	struct libc_proc *p = proc();
	mv_forbid();
	int r = -1;
	if (p->nexit < ATEXIT_MAX) {
		p->ex[p->nexit].kind = kind; p->ex[p->nexit].fn = fn; p->ex[p->nexit].arg = arg;
		p->nexit++;
		r = 0;
	}
	mv_permit();
	return r;
}

int atexit(void (*fn)(void)) { return add(EX_ATEXIT, (void *)fn, 0); }
int on_exit(void (*fn)(int, void *), void *arg) { return add(EX_ONEXIT, (void *)fn, arg); }
int __cxa_atexit(void (*fn)(void *), void *arg, void *dso) { (void)dso; return add(EX_CXA, (void *)fn, arg); }

/* the process ends: its atexit functions (the last added first; they may add more), its FILEs
 * flushed, then the OS ends every task of it (descriptors, memory) */
void exit(int code)
{
	struct libc_proc *p = proc();
	for (;;) {
		mv_forbid();
		if (!p->nexit) { mv_permit(); break; }
		struct exitfn e = p->ex[--p->nexit];
		mv_permit();
		if (e.kind == EX_ATEXIT) ((void (*)(void))e.fn)();
		else if (e.kind == EX_ONEXIT) ((void (*)(int, void *))e.fn)(code, e.arg);
		else ((void (*)(void *))e.fn)(e.arg);
	}
	__mv_flush_all();
	mv_proc_exit(code & 0xFF);
	__builtin_unreachable();
}

void _exit(int code) { mv_proc_exit(code & 0xFF); __builtin_unreachable(); }
void _Exit(int code) { mv_proc_exit(code & 0xFF); __builtin_unreachable(); }
void abort(void) { mv_proc_exit(128 + 6); __builtin_unreachable(); }      /* as a shell shows SIGABRT; no signals in libc yet */

/* picolibc's __LIBC_LOCK (the 0002 patch): its short sections (the time zone, a list of FILEs) */
void __mv_libc_lock(void) { mv_forbid(); }
void __mv_libc_unlock(void) { mv_permit(); }
