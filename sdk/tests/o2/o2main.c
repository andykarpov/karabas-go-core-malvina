/* О2.1 slice, the first task of the kernel image (as ktest): load the libc module (MVX2, TLS build of
 * picolibc) and two programs (gcc, vbcc) with the MVX2 loader, run each program alone, then four of
 * them at once (two of each compiler) and compare: per-task libc state (TLS) must give the same lines. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include "exec.h"
#include "mvx2load.h"

void __mv_kdebug(const char *s);
extern const uint8_t o2_libc[], o2_libc_end[], o2_pg[], o2_pg_end[], o2_pv[], o2_pv_end[];
extern const uint8_t __lib_table_exec[], __lib_table_dos[];   /* exec's / dos's slot tables */

static int bad;
static void say(const char *f, ...)
{
	char b[256];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-40s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}

/* the libraries in memory (the registry of О2.4 comes later) */
static struct mvx2_lib libs[3];
static int nlibs;
static int give_system;                         /* a library's block belongs to the system */
static void *e_alloc(uint32_t size, void *c)
{
	(void)c;
	void *p = mv_alloc(size, 0);
	if (p && give_system) mv_mem_give(p, 0);
	return p;
}
static void e_free(void *p, void *c) { (void)c; mv_free(p); }
static uint32_t e_addr(const void *p, void *c) { (void)c; return (uint32_t)p; }
static const struct mvx2_lib *e_find(uint8_t id, void *c)
{
	(void)c;
	for (int i = 0; i < nlibs; i++) if (libs[i].id == id) return &libs[i];
	return 0;
}
static const struct mvx2_env env = { e_alloc, e_free, e_find, e_addr, 0 };

struct job { long seed; char text[40]; char out[200]; volatile long done; };
static struct job jobs[4], solo[4];
static const char *texts[4] = { "alpha beta gamma delta", "one two three", "x y z w v u", "kilo lima mike" };

static mv_tid_t run(struct mvx2_loaded *p, struct job *j, const char *name)
{
	struct mv_spawn sp = { sizeof sp, (int32_t (*)(void *))p->entry, j, 0, MV_PRI_NORMAL, { 0 }, name };
	return mv_task_spawn(&sp);
}

/* jobprog.c's job, by the libc linked into this image */
static void ref(struct job *j)
{
	size_t len;
	srand((unsigned int)j->seed);
	snprintf(j->out, sizeof j->out, "r%d", rand());
	for (char *t = strtok(j->text, " "); t; t = strtok(0, " ")) {
		len = strlen(j->out);
		snprintf(j->out + len, sizeof j->out - len, " %s/%d", t, rand() % 1000);
	}
	errno = 0;
	strtol(j->seed & 1 ? "99999999999" : "12", 0, 10);
	len = strlen(j->out);
	snprintf(j->out + len, sizeof j->out - len, " e%d", errno);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	struct mvx2_loaded C, PG, PV;
	libs[0].id = 1; libs[0].nslots = *(const uint32_t *)__lib_table_exec; libs[0].table = __lib_table_exec;
	libs[1].id = 2; libs[1].nslots = *(const uint32_t *)__lib_table_dos; libs[1].table = __lib_table_dos; nlibs = 2;
	give_system = 1;
	int32_t r = mvx2_load(o2_libc, (uint32_t)(o2_libc_end - o2_libc), &env, &C);
	check("libc module loads", r, 0);
	if (r) goto end;
	say("libc: %s at %06lx, %lu bytes, %lu slots\n", C.name, (unsigned long)C.mem, (unsigned long)C.size, (unsigned long)C.nslots);
	libs[2].id = C.lib_id; libs[2].nslots = C.nslots; libs[2].table = (const uint8_t *)C.table; nlibs = 3;
	give_system = 0;
	check("gcc program loads", mvx2_load(o2_pg, (uint32_t)(o2_pg_end - o2_pg), &env, &PG), 0);
	check("vbcc program loads", mvx2_load(o2_pv, (uint32_t)(o2_pv_end - o2_pv), &env, &PV), 0);
	struct mvx2_loaded *prog[4] = { &PG, &PV, &PG, &PV };
	struct mv_mem_info m0 = { sizeof m0 }, m1 = { sizeof m1 };
	mv_mem_info(&m0);
	/* each alone: the reference */
	for (int i = 0; i < 4; i++) {
		solo[i].seed = i + 1;
		strcpy(solo[i].text, texts[i]);
		int32_t code;
		mv_tid_t t = run(prog[i], &solo[i], "solo");
		mv_task_wait(t, &code, 1000000);
		say("solo %d (%s): %s\n", i, i & 1 ? "vbcc" : "gcc", solo[i].out);
	}
	/* each alone = the same job by this image's own libc (the same picolibc, no TLS): a program whose
	 * libc state is lost between calls (a new TLS block each time) gives other numbers */
	for (int i = 0; i < 4; i++) {
		struct job r = { i + 1, "", "", 0 };
		strcpy(r.text, texts[i]);
		ref(&r);
		char what[48];
		snprintf(what, sizeof what, "alone: task %d (%s) = this libc", i, i & 1 ? "vbcc" : "gcc");
		check(what, solo[i].done && !strcmp(solo[i].out, r.out), 1);
	}
	/* four at once, every libc call followed by a yield */
	mv_tid_t t[4];
	for (int i = 0; i < 4; i++) {
		jobs[i].seed = i + 1;
		strcpy(jobs[i].text, texts[i]);
		t[i] = run(prog[i], &jobs[i], i & 1 ? "vbcc" : "gcc");
	}
	for (int i = 0; i < 4; i++) { int32_t code; mv_task_wait(t[i], &code, 1000000); }
	for (int i = 0; i < 4; i++) {
		char what[48];
		snprintf(what, sizeof what, "4 at once: task %d (%s) = alone", i, i & 1 ? "vbcc" : "gcc");
		check(what, solo[i].done && jobs[i].done && !strcmp(solo[i].out, jobs[i].out), 1);
	}
	check("errno is per task (seed 1: ERANGE)", strstr(jobs[0].out, " e34") != 0, 1);
	check("errno is per task (seed 2: 0)", strstr(jobs[1].out, " e0") != 0, 1);
	/* the same job by the other compiler: the same line */
	struct job same = { 2, "", "", 0 };
	strcpy(same.text, texts[1]);
	int32_t code;
	mv_task_wait(run(&PG, &same, "gcc2"), &code, 1000000);
	check("gcc and vbcc: the same line for the same job", same.done && !strcmp(same.out, solo[1].out), 1);
	mv_mem_info(&m1);
	check("the TLS blocks went with their tasks (free SRAM)", (long)m1.sram_free, (long)m0.sram_free);
end:
	say("O2TEST END %d WRONG\n", bad);
	return bad;
}
