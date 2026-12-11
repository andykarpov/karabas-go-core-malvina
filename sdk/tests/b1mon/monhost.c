/* Б1.5 b1mon: moncore.c on the PC: the shares of the CPU from two samples, the processes, the order of the
 * table, its rows (tasks, the system's), the history of the graphs, the video memory's parts, the texts. */
#include <stdio.h>
#include <string.h>
#include "moncore.h"

static int n, bad;
static void check(const char *what, long long got, long long want)
{
	n++;
	printf("%-64s %14lld %14lld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void check_s(const char *what, const char *got, const char *want)
{
	n++;
	int ok = !strcmp(got, want);
	printf("%-64s %14s %14s  %s\n", what, got, want, ok ? "ok" : "WRONG");
	if (!ok) bad++;
}
#define S1 1000000ULL
static struct mon M;
static struct mon_task T[16];
static int nt;
static void task(int id, int proc, int state, int flags, unsigned long long cpu, unsigned mem, unsigned vram, const char *name)
{
	struct mon_task *t = &T[nt++];
	memset(t, 0, sizeof *t);
	t->id = id; t->process = proc; t->state = (uint8_t)state; t->flags = (uint8_t)flags; t->cpu_us = cpu;
	t->mem = mem; t->vram = vram; t->stack_size = 8192; t->stack_used = 1000 + (unsigned)id;
	strcpy(t->name, name);
}
static const char *order(void)          /* the processes' names in their order */
{
	static char b[200];
	b[0] = 0;
	for (int j = 0; j < M.npr; j++) { strcat(b, M.p[j].name); if (j + 1 < M.npr) strcat(b, " "); }
	return b;
}
static const char *rows(int tasks, int sys)
{
	static char b[300];
	struct mon_row r[32];
	int32_t k = mon_rows(&M, tasks, sys, r, 32);
	b[0] = 0;
	for (int i = 0; i < k; i++) {
		char t[48];
		snprintf(t, sizeof t, "%s%s%s", r[i].task ? "-" : "", r[i].name, i + 1 < k ? " " : "");
		strcat(b, t);
	}
	return b;
}
static void s1(void)                    /* the first sample at 10 s */
{
	nt = 0;
	task(256, 256, MON_WAITING, MON_F_SYSTEM, 5 * S1, 17 * 1024, 0, "init");
	task(257, 257, MON_WAITING, MON_F_SYSTEM, 2 * S1, 10 * 1024, 0, "fs");
	task(258, 258, MON_WAITING, MON_F_SYSTEM, 3 * S1, 61 * 1024, 3840 * 1024, "wm");
	task(300, 300, MON_WAITING, 0, 1 * S1, 200 * 1024, 2000 * 1024, "Paint");
	task(301, 300, MON_READY, 0, 0, 14 * 1024, 878 * 1024, "load");
	task(400, 400, MON_WAITING, 0, 0, 63 * 1024, 0, "sh");
	task(500, 500, MON_DONE, 0, 9 * S1, 0, 0, "gone");
	check("  the first sample: no point", mon_sample(&M, T, nt, 10 * S1, 1000, 4000), 0);
}

int main(void)
{
	char b[40];
	mon_init(&M);
	s1();
	check("sample 1: the done one left out", M.nt, 6);
	check("  5 processes", M.npr, 5);
	check("  no interval yet: CPU 0", M.total10, 0);
	check("  no graph point yet", M.nhist, 0);
	const struct mon_proc *p = mon_proc_of(&M, 300);
	check("  Paint: 2 tasks", p ? p->ntasks : -1, 2);
	check("  Paint: memory of both", p ? p->mem : 0, 214 * 1024);
	check("  Paint: video of both", p ? p->vram : 0, 2878 * 1024);
	check("  fs: the system's", mon_proc_of(&M, 257)->sys, 1);
	check("  sh: not", mon_proc_of(&M, 400)->sys, 0);
	check("  no process 500", mon_proc_of(&M, 500) == 0, 1);

	/* 1 s later: Paint's loader 0.3 s, its main 0.01 s; wm 0.031 s; sh ended; a new task 600 */
	nt = 0;
	task(256, 256, MON_WAITING, MON_F_SYSTEM, 5 * S1, 17 * 1024, 0, "init");
	task(257, 257, MON_WAITING, MON_F_SYSTEM, 2 * S1, 10 * 1024, 0, "fs");
	task(258, 258, MON_WAITING, MON_F_SYSTEM, 3 * S1 + 31000, 61 * 1024, 3840 * 1024, "wm");
	task(300, 300, MON_WAITING, 0, S1 + 10000, 200 * 1024, 2000 * 1024, "Paint");
	task(301, 300, MON_RUNNING, 0, 300000, 14 * 1024, 878 * 1024, "load");
	task(600, 600, MON_RUNNING, 0, 7 * S1, 96 * 1024, 1210 * 1024, "Monitor");
	check("sample 2: a point", mon_sample(&M, T, nt, 11 * S1, 1200, 4000), 1);
	check("  total 34.1 %", M.total10, 341);
	check("  the loader 30.0 %", M.cpu10[4], 300);
	check("  Paint 31.0 % (its tasks summed)", mon_proc_of(&M, 300)->cpu10, 310);
	check("  wm 3.1 %", mon_proc_of(&M, 258)->cpu10, 31);
	check("  a new task: 0 (all its time before was not in the interval)", mon_proc_of(&M, 600)->cpu10, 0);
	check("  sh gone", mon_proc_of(&M, 400) == 0, 1);
	check("  a graph point", M.nhist, 1);
	check("  of the CPU", M.hist_cpu[0], 341);
	check("  of the memory: 30.0 %", M.hist_mem[0], 300);

	/* 2 s later: the shares over the real interval */
	T[4].cpu_us += 1000000;                 /* the loader 1 s of 2 */
	T[5].cpu_us += 500000;
	mon_sample(&M, T, nt, 13 * S1, 1200, 4000);
	check("sample 3 (2 s): the loader 50.0 %", M.cpu10[4], 500);
	check("  Monitor 25.0 %", mon_proc_of(&M, 600)->cpu10, 250);
	check("  total 75.0 %", M.total10, 750);
	/* more than the interval (a sample late, a clock step): at most 100 % */
	T[4].cpu_us += 5 * S1;
	mon_sample(&M, T, nt, 14 * S1, 1200, 4000);
	check("sample 4: a task at most 100 %", M.cpu10[4], 1000);
	check("  the total too", M.total10, 1000);
	check("  the process too", mon_proc_of(&M, 300)->cpu10, 1000);
	/* the same time again: no interval, no point */
	check("sample 5 (no time): no point", mon_sample(&M, T, nt, 14 * S1, 1200, 4000), 0);
	check("  shares 0", M.total10, 0);
	check("  no point added", M.nhist, 3);
	/* a process whose first task ended: named by the one left */
	nt = 0;
	task(301, 300, MON_RUNNING, 0, 9 * S1, 14 * 1024, 0, "load");
	mon_sample(&M, T, nt, 15 * S1, 1200, 4000);
	check_s("its first task gone: named by the other", mon_proc_of(&M, 300) ? mon_proc_of(&M, 300)->name : "?", "load");
	check("  its share from the other's growth", mon_proc_of(&M, 300)->cpu10, 1000);

	/* the order */
	mon_init(&M);
	s1();
	T[0].cpu_us += 0; T[2].cpu_us += 31000; T[3].cpu_us += 10000; T[4].cpu_us += 300000; T[5].cpu_us += 1000;
	mon_sample(&M, T, nt, 11 * S1, 1, 4);
	mon_sort(&M, MON_K_CPU, 1);
	check_s("by the CPU, down", order(), "Paint wm sh init fs");
	mon_sort(&M, MON_K_CPU, 0);
	check_s("  up (ties by the id)", order(), "init fs sh wm Paint");
	mon_sort(&M, MON_K_NAME, 0);
	check_s("by the name (no case)", order(), "fs init Paint sh wm");
	mon_sort(&M, MON_K_NAME, 1);
	check_s("  down", order(), "wm sh Paint init fs");
	((struct mon_proc *)mon_proc_of(&M, 400))->shown = "Ab";     /* sh shown as "Ab" */
	mon_sort(&M, MON_K_NAME, 0);
	check_s("by the name shown", order(), "sh fs init Paint wm");
	check_s("  the row named as shown", rows(0, 0), "Ab Paint");
	((struct mon_proc *)mon_proc_of(&M, 400))->shown = 0;
	mon_sort(&M, MON_K_MEM, 1);
	check_s("by the memory, down", order(), "Paint sh wm init fs");
	mon_sort(&M, MON_K_VRAM, 1);
	check_s("by the video, down (ties by the id, up)", order(), "wm Paint init fs sh");
	mon_sort(&M, MON_K_TASKS, 1);
	check_s("by the tasks, down", order(), "Paint init fs wm sh");
	mon_sort(&M, MON_K_PID, 1);
	check_s("by the id, down", order(), "sh Paint wm fs init");
	mon_sort(&M, MON_K_PID, 0);
	check_s("  up", order(), "init fs wm Paint sh");

	/* the rows */
	check_s("rows: the processes", rows(0, 1), "init fs wm Paint sh");
	check_s("  without the system's", rows(0, 0), "Paint sh");
	check_s("  with the tasks", rows(1, 0), "Paint -Paint -load sh -sh");
	check_s("  both", rows(1, 1), "init -init fs -fs wm -wm Paint -Paint -load sh -sh");
	struct mon_row r[32];
	int32_t k = mon_rows(&M, 1, 0, r, 32);
	check("  the loader's row: a task", r[2].task, 1);
	check("  of process 300", r[2].pid, 300);
	check("  its state", r[2].state, MON_READY);
	check("  its stack used", r[2].stack_used, 1301);
	check("  its share", r[2].cpu10, 300);
	check("  Paint's row: its 2 tasks", r[0].ntasks, 2);
	check("find process 400", mon_find(r, k, 400, 0), 3);
	check("find task 301", mon_find(r, k, 301, 1), 2);
	check("  process 300 is not task 300", mon_find(r, k, 300, 1), 1);
	check("  none", mon_find(r, k, 999, 0), -1);
	check("at most 3 rows", mon_rows(&M, 1, 1, r, 3), 3);
	check("  the third: fs", r[2].id, 257);

	/* the video memory's parts */
	uint32_t part[3];
	mon_vram_parts(&M, 11 * 1024 * 1024, part);
	check("vram: wm's", part[0], 3840 * 1024);
	check("  the programs'", part[1], 2878 * 1024);
	check("  the rest", part[2], 11 * 1024 * 1024 - 3840 * 1024 - 2878 * 1024);
	mon_vram_parts(&M, 5000 * 1024, part);
	check("  less used than owned: wm's whole", part[0], 3840 * 1024);
	check("  the programs' cut", part[1], 1160 * 1024);
	check("  the rest 0", part[2], 0);
	mon_vram_parts(&M, 1000, part);
	check("  wm's cut to the used", part[0] + part[1] + part[2], 1000);
	{                                       /* a program named "wm": a program's, not the screen's */
		struct mon v;
		mon_init(&v);
		struct mon_task w2[1] = { { .id = 900, .process = 900, .state = MON_RUNNING, .vram = 1000, .name = "wm" } };
		mon_sample(&v, w2, 1, S1, 0, 1);
		mon_vram_parts(&v, 4000, part);
		check("  a program named wm: the programs'", part[1], 1000);
		check("    not the screen's", part[0], 0);
	}

	/* the history: 60 points, the oldest dropped */
	mon_init(&M);
	nt = 0;
	task(300, 300, MON_RUNNING, 0, 0, 1, 0, "a");
	mon_sample(&M, T, nt, S1, 0, 100);
	for (int i = 1; i <= 65; i++) { T[0].cpu_us += (unsigned long long)i * 10000; mon_sample(&M, T, nt, (unsigned long long)(i + 1) * S1, (uint32_t)i, 100); }
	check("history: 60 points at most", M.nhist, 60);
	check("  the oldest kept: sample 6", M.hist_cpu[0], 60);
	check("  the newest last", M.hist_cpu[59], 650);
	check("  memory alongside", M.hist_mem[59], 650);
	check("  memory's oldest", M.hist_mem[0], 60);

	/* rounding: 0.6 ms of 1 s = 0.06 % -> 0.1 %; 0.4 ms -> 0 */
	mon_init(&M);
	nt = 0;
	task(700, 700, MON_RUNNING, 0, 0, 1024, 0, "a");
	task(701, 701, MON_RUNNING, 0, 0, 1024, 0, "b");
	mon_sample(&M, T, nt, S1, 0, 1);
	T[0].cpu_us = 600;
	T[1].cpu_us = 400;
	mon_sample(&M, T, nt, 2 * S1, 0, 1);
	check("rounding: 0.06 % as 0.1 %", mon_proc_of(&M, 700)->cpu10, 1);
	check("  0.04 % as 0", mon_proc_of(&M, 701)->cpu10, 0);
	check("  the total 0.1 %", M.total10, 1);
	T[0].cpu_us = 700600;
	mon_sample(&M, T, nt, 3 * S1, 0, 1);
	check("70 %", mon_proc_of(&M, 700)->cpu10, 700);
	T[0].cpu_us = 100;                      /* less than before (an id given again): no share, not a wrap */
	mon_sample(&M, T, nt, 4 * S1, 0, 1);
	check("cpu time going back: 0", mon_proc_of(&M, 700)->cpu10, 0);
	check("  the total 0", M.total10, 0);

	/* a process's tasks over 100 % (the clocks of a sample apart): capped */
	mon_init(&M);
	nt = 0;
	task(800, 800, MON_RUNNING, 0, 0, 1024, 0, "x");
	task(801, 800, MON_RUNNING, 0, 0, 1024, 0, "y");
	mon_sample(&M, T, nt, S1, 0, 1);
	T[0].cpu_us = T[1].cpu_us = 600000;
	mon_sample(&M, T, nt, 2 * S1, 0, 1);
	check("a process over 100 %: 100 %", mon_proc_of(&M, 800)->cpu10, 1000);
	check("  the total too", M.total10, 1000);

	/* the texts */
	mon_size(b, sizeof b, 0, ',', "KB", "MB", "GB"); check_s("size 0", b, "\xE2\x80\x94");
	mon_size(b, sizeof b, 1, ',', "KB", "MB", "GB"); check_s("size 1 byte", b, "1 KB");
	mon_size(b, sizeof b, 1024, ',', "KB", "MB", "GB"); check_s("size 1024", b, "1 KB");
	mon_size(b, sizeof b, 1025, ',', "KB", "MB", "GB"); check_s("size 1025", b, "2 KB");
	mon_size(b, sizeof b, 214 * 1024, ',', "КБ", "МБ", "ГБ"); check_s("size 214 KB", b, "214 КБ");
	mon_size(b, sizeof b, 2878 * 1024, ',', "KB", "MB", "GB"); check_s("size 2.8 MB", b, "2,8 MB");
	mon_size(b, sizeof b, 1024 * 1024, '.', "KB", "MB", "GB"); check_s("size 1 MB", b, "1.0 MB");
	mon_size(b, sizeof b, 1048575, ',', "KB", "MB", "GB"); check_s("size just below 1 MB", b, "1024 KB");
	mon_size(b, sizeof b, 2045000, ',', "KB", "MB", "GB"); check_s("size 1.95 MB rounded", b, "2,0 MB");
	mon_size(b, sizeof b, 7580ULL * 1024 * 1024, ',', "KB", "MB", "GB"); check_s("size 7.4 GB", b, "7,4 GB");
	mon_size(b, sizeof b, 40ULL * 1024 * 1024 * 1024, ',', "KB", "MB", "GB"); check_s("size 40 GB", b, "40,0 GB");
	mon_size(b, 5, 214 * 1024, ',', "KB", "MB", "GB"); check_s("size cut to 5 bytes", b, "214");
	memset(b, 'x', 8);
	mon_size(b, 2, 214 * 1024, ',', "KB", "MB", "GB"); check_s("size cut to 2 bytes", b, "2");
	check("  nothing written past them", b[2], 'x');
	mon_pct(b, sizeof b, 0, ','); check_s("pct 0", b, "0");
	mon_pct(b, sizeof b, 1, ','); check_s("pct 0.1", b, "0,1 %");
	mon_pct(b, sizeof b, 310, ','); check_s("pct 31.0", b, "31,0 %");
	mon_pct(b, sizeof b, 1000, '.'); check_s("pct 100", b, "100.0 %");
	printf("monhost: %d checks, %d WRONG\n", n, bad);
	return bad != 0;
}
