/* Malvina OS: the core of «Системный монитор» (Б1.5) without the OS - built on the PC too (tests/b1mon/monhost.c).
 * A sample: the tasks as mv_task_info gives them; from two samples: each task's share of the CPU (the growth of its
 * cpu_us over the time between them), the processes (their tasks summed), the rows of the table (sorted, with the
 * tasks under their process or not, the system's shown or not), the last 60 samples for the graphs. */
#ifndef MONCORE_H
#define MONCORE_H
#include <stdint.h>

#define MON_TASKS 128                   /* the kernel's K_TASKS */
#define MON_HIST 60                     /* the graphs: the last 60 samples */
#define MON_F_SYSTEM 0x01               /* MV_TASK_F_SYSTEM */
enum { MON_RUNNING = 1, MON_READY, MON_WAITING, MON_DONE };     /* MV_TASK_* */

struct mon_task {                       /* one task in a sample (from mv_task_info) */
	int32_t id, process;
	uint8_t state, flags;
	int8_t prio;
	uint32_t stack_size, stack_used;
	uint64_t cpu_us;
	uint32_t mem, vram;
	char name[32];
};
struct mon_proc {
	int32_t pid;
	const char *name;               /* its first task's name (a task of the sample) */
	const char *shown;              /* the name shown (the program's in the language): sorted by it; NULL: name */
	int32_t ntasks;
	int32_t cpu10;                  /* tenths of a per cent over the last interval */
	uint32_t mem, vram;
	uint8_t sys;
};
enum { MON_K_NAME, MON_K_CPU, MON_K_MEM, MON_K_VRAM, MON_K_TASKS, MON_K_PID };   /* the table's columns */
struct mon_row {                        /* a row of the table: a process, or one of its tasks (task 1) */
	int32_t id;                     /* the process's id; a task's: its own */
	int32_t pid;                    /* the process it is of */
	uint8_t task, sys, state;
	int32_t cpu10, ntasks;
	uint32_t mem, vram, stack_size, stack_used;
	const char *name;
};
struct mon {
	struct mon_task t[MON_TASKS], prev[MON_TASKS];
	int32_t nt, np;
	int32_t cpu10[MON_TASKS];       /* of t[k]: tenths of a per cent; 0 for a task new in this sample */
	uint64_t at_us, prev_us;        /* when the samples were taken */
	int32_t total10;                /* all the tasks: tenths of a per cent (at most 1000) */
	struct mon_proc p[MON_TASKS];
	int32_t npr;
	int16_t hist_cpu[MON_HIST];     /* oldest first: tenths of a per cent */
	int16_t hist_mem[MON_HIST];     /* SRAM used: tenths of a per cent of all */
	int32_t nhist;
};

void mon_init(struct mon *m);
/* a new sample of n tasks (those MON_DONE left out) taken at now_us; sram_used / sram_total: the graph's point;
 * 1: a point added to the graphs (0: the first sample, or no time since the last) */
int mon_sample(struct mon *m, const struct mon_task *t, int32_t n, uint64_t now_us, uint32_t sram_used, uint32_t sram_total);
/* the processes sorted by a column (MON_K_*), down: the biggest first; ties by the id */
void mon_sort(struct mon *m, int key, int down);
/* the table's rows: the processes in their order, each one's tasks under it (tasks) by id; the system's left out
 * unless sys; at most max; the count */
int32_t mon_rows(const struct mon *m, int tasks, int sys, struct mon_row *r, int32_t max);
/* the row of id (a process's or a task's) among n, -1: none */
int32_t mon_find(const struct mon_row *r, int32_t n, int32_t id, int task);
const struct mon_proc *mon_proc_of(const struct mon *m, int32_t pid);
/* the video memory in parts: used = total - free; wm (the system's "wm" process: the screen and the windows), the
 * programs (the other processes), the rest (used minus those two, never below 0) */
void mon_vram_parts(const struct mon *m, uint32_t used, uint32_t part[3]);

/* texts: a size ("—" for 0, "214 KB", "2,8 MB", "7,4 GB": the units given, dec the decimal sign); a share of the
 * CPU ("0" below 0.1 %, "31,0 %") */
void mon_size(char *b, uint32_t n, uint64_t bytes, char dec, const char *kb, const char *mb, const char *gb);
void mon_pct(char *b, uint32_t n, int32_t tenths, char dec);
#endif
