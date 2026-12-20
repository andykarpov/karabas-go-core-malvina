/* Malvina OS: /disk/Programs/Monitor.mvx, «Системный монитор» (Б1.5, the approved sketch docs/sketches/b15-monitor.png,
 * icon A). One window, resized; three tabs (F1 / F2 / F3):
 *  - Процессы: ui's table (MV_UI_TABLE: an icon, the name in the language, CPU, memory, video, tasks, the id; a click on a
 *    column's title sorts), Вид - «Показывать задачи» puts each process's tasks under it, «Процессы системы» hides
 *    init / fs / wm / snd; «Снять процесс…» (Delete) asks, then mv_task_kill (the process with its tree, О5.5); the
 *    system's: the button grey, the line under the table says why;
 *  - Загрузка: the CPU and the SRAM for the last 60 samples, the video memory in parts (moncore.c mon_vram_parts);
 *  - Диски: the volumes (mv_volume_info, by a task of its own: FAT32's free space may take seconds), the trash.
 * The data: mv_task_list / mv_task_info every interval (0.5 / 1 / 2 / 5 s), a process's CPU = the growth of its tasks'
 * cpu_us (moncore.c); its name and icon by its file (mv_proc_path, mvx2_info: correction 72). Own drawing (the graphs,
 * the disks, the status line) is composed off the screen and copied (the window is a hardware layer).
 * The settings: /disk/System/Settings/monitor.cfg. The texts: English, the catalog "monitor" (ru: apps/monitor/ru.cat).
 * The test (tests/b1mon): MON_FAKE=<file> shows the tasks of that file instead of the kernel's (frames that do not
 * depend on timing), MON_DUMP=<file> writes the rows of every sample (the live checks), MON_COST=<file> the cost of
 * a sample with its drawing. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "os/mvx2info.h"
#include "moncore.h"
#include "monart.h"

static mv_catalog_t *l10n_cat;

#define CFG "/disk/System/Settings/monitor.cfg"
#define CW 618                          /* the content (the sketch's window 620 x 470) */
#define CH 444
#define TOP 47                          /* the pages under the tabs */
#define LINE_H 24                       /* the status line */
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF646A74u, TD_DIM)
#define C_OFF TH(0xFFA0A6B0u, TD_OFF)
#define C_LINE TH(0xFF969EAAu, TD_LINE)
#define C_SEP TH(0xFFD6DAE0u, TD_SEP)
#define C_GRID TH(0xFFECEEF2u, 0xFF243048u)
#define C_TRACK TH(0xFFECEEF2u, TD_SIDE)
#define C_ACC TH(0xFF384E88u, TD_ACC)
#define C_ACC_A TH(0xFFC8D0E2u, 0xFF263A62u)             /* the accent's area under the line (60 of 255 over white) */
#define C_GREEN TH(0xFF288C46u, 0xFF6CC88Au)
#define C_GREEN_A TH(0xFFC9E2D0u, 0xFF1E4434u)
#define C_VIOLET TH(0xFF8250AAu, 0xFFB48CE0u)
#define C_LILAC TH(0xFF9678BEu, 0xFF8268B0u)
#define C_SCREEN TH(0xFF46669Cu, 0xFF6E96DCu)
#define C_WARN TH(0xFF6E5414u, 0xFFE6C878u)

static mv_win_t *w;
static mv_ui_t *u;
static mv_font_t *r11, *r12, *r13, *b13;
static int32_t ww = CW, wh = CH;
static int quit;

/* settings */
static int page, show_tasks, show_sys = 1, sort_key = MON_K_CPU, sort_down = 1;
static uint32_t every_ms = 1000;
static const uint32_t EVERY[4] = { 500, 1000, 2000, 5000 };

/* the data */
static struct mon M;
static struct mon_task T[MON_TASKS];
static struct mon_row R[MON_TASKS * 2];
static int32_t nrows;
static struct mv_mem_info mi = { .size = sizeof mi };
static int32_t sel_id = -1, sel_task;   /* the selected row: held by its id, not its place */
static uint64_t next_us;
static const char *fake_file, *dump_file, *cost_file;
static mv_tid_t self;
static uint32_t samples;                /* graph points taken so far (the vertical grid: every 10th) */

/* ---------------------------------------------------------------- names and icons (by the process's file) */
#define NCACHE 64
static struct { int32_t pid; char name[40]; char path[96]; int icon; } nc[NCACHE];
static mv_surface_t *vicons;            /* VOL_ICON: 4 x 32 x 32 in a row */
static mv_surface_t *icons;             /* ARGB4444 16 x 16 squares, 16 a row: 0 the system's mark, 1 + k: cache k's */
static char fake_path[MON_TASKS][96];   /* MON_FAKE: "path <pid> <file>" */
static int32_t fake_pid[MON_TASKS], nfake_path;

static int proc_path(int32_t pid, char *b, uint32_t n)
{
	if (fake_file) {
		for (int32_t k = 0; k < nfake_path; k++)
			if (fake_pid[k] == pid) { strncpy(b, fake_path[k], n); b[n - 1] = 0; return (int)strlen(b); }
		return MV_ESRCH;
	}
	return mv_proc_path(pid, b, n);
}
static const char *sys_name(const char *task)
{
	if (!strcmp(task, "fs")) return T(40, "fs — disks");
	if (!strcmp(task, "wm")) return T(41, "wm — windows");
	if (!strcmp(task, "snd")) return T(42, "snd — sound");
	return task;
}
static int cached(int32_t pid, const char *task, int sys)   /* the cache's slot of a process (filled the first time) */
{
	int free_k = -1;
	for (int k = 0; k < NCACHE; k++) {
		if (nc[k].pid == pid) return k;
		if (!nc[k].pid && free_k < 0) free_k = k;
	}
	if (free_k < 0) {                       /* full: a slot of a process gone */
		for (int k = 0; k < NCACHE && free_k < 0; k++) if (!mon_proc_of(&M, nc[k].pid)) free_k = k;
		if (free_k < 0) free_k = 0;
	}
	int k = free_k;
	nc[k].pid = pid;
	nc[k].icon = sys ? 0 : -1;
	nc[k].path[0] = 0;
	snprintf(nc[k].name, sizeof nc[k].name, "%s", sys ? sys_name(task) : task);
	char p[96], nm[40];
	static uint16_t i16[256];
	if (!sys && proc_path(pid, p, sizeof p) > 0 && p[0] == '/') {
		snprintf(nc[k].path, sizeof nc[k].path, "%s", p);
		nm[0] = 0;
		if (mvx2_info(p, nm, sizeof nm, i16, 0) >= 0) {
			if (nm[0]) snprintf(nc[k].name, sizeof nc[k].name, "%s", nm);
			int any = 0;
			for (int i = 0; i < 256 && !any; i++) any = (i16[i] & 0xF000) != 0;
			if (any && icons) {
				int s = 1 + k;
				mv_put(icons, (s % 16) * 16, (s / 16) * 16, i16, 16, 16, 32, MV_FMT_ARGB4444);
				nc[k].icon = s;
			}
		}
	}
	return k;
}
static void cache_drop(void)            /* the slots of the processes gone (a pid is not reused at once) */
{
	for (int k = 0; k < NCACHE; k++) if (nc[k].pid && !mon_proc_of(&M, nc[k].pid)) nc[k].pid = 0;
}

/* ---------------------------------------------------------------- texts */
static char dec_sign(void) { const char *d = T(30, "."); return d[0] ? d[0] : '.'; }
static void size_t_(char *b, uint32_t n, uint64_t v) { mon_size(b, n, v, dec_sign(), T(31, "KB"), T(32, "MB"), T(33, "GB")); }
static const char *state_name(int s)
{
	return s == MON_RUNNING ? T(20, "running") : s == MON_READY ? T(21, "ready") : T(22, "waiting");
}

/* ---------------------------------------------------------------- the samples */
static int fake_read(void)               /* MON_FAKE: the tasks (two samples: their CPU as given), memory, history */
{
	int32_t fd = mv_open(fake_file, MV_O_RDONLY, 0);
	if (fd < 0) return 0;
	static char b[4096];
	int32_t n = mv_read(fd, b, sizeof b - 1);
	mv_close(fd);
	if (n <= 0) return 0;
	b[n] = 0;
	static struct mon_task z[MON_TASKS];
	static int16_t hc[MON_HIST], hm[MON_HIST];
	int32_t nt = 0, nh = 0;
	nfake_path = 0;
	for (char *ln = b, *nl; *ln; ln = nl + 1) {
		if (!(nl = strchr(ln, '\n'))) nl = ln + strlen(ln) - 1;
		else *nl = 0;
		long id, pr, st, fl, cpu, mem, vr, su, ss, a[6];
		int at = 0;
		if (sscanf(ln, "task %ld %ld %ld %ld %ld %ld %ld %ld %ld %n", &id, &pr, &st, &fl, &cpu, &mem, &vr, &su, &ss, &at) == 9 && at && nt < MON_TASKS) {
			struct mon_task *t = &T[nt];
			memset(t, 0, sizeof *t);
			t->id = id; t->process = pr; t->state = (uint8_t)st; t->flags = (uint8_t)fl; t->cpu_us = (uint64_t)cpu * 1000;
			t->mem = (uint32_t)mem * 1024; t->vram = (uint32_t)vr * 1024; t->stack_used = (uint32_t)su; t->stack_size = (uint32_t)ss;
			snprintf(t->name, sizeof t->name, "%s", ln + at);
			z[nt] = *t;
			z[nt].cpu_us = 0;
			nt++;
		} else if (sscanf(ln, "mem %ld %ld %ld %ld %ld %ld", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) == 6) {
			mi.sram_total = (uint32_t)a[0] * 1024; mi.sram_free = (uint32_t)a[1] * 1024; mi.sram_largest = (uint32_t)a[2] * 1024;
			mi.vram_total = (uint32_t)a[3] * 1024; mi.vram_free = (uint32_t)a[4] * 1024; mi.vram_largest = (uint32_t)a[5] * 1024;
		} else if (sscanf(ln, "hist %ld %ld", &a[0], &a[1]) == 2 && nh < MON_HIST) {
			hc[nh] = (int16_t)a[0]; hm[nh] = (int16_t)a[1]; nh++;
		} else if (sscanf(ln, "path %ld %n", &id, &at) == 1 && at && nfake_path < MON_TASKS) {
			fake_pid[nfake_path] = id;
			snprintf(fake_path[nfake_path], sizeof fake_path[0], "%s", ln + at);
			nfake_path++;
		}
	}
	mon_init(&M);
	mon_sample(&M, z, nt, 1000000, 0, 1);
	mon_sample(&M, T, nt, 2000000, 0, 1);    /* cpu given in ms of 1 s: tenths of a per cent */
	samples = (uint32_t)nh;
	memcpy(M.hist_cpu, hc, sizeof hc);
	memcpy(M.hist_mem, hm, sizeof hm);
	M.nhist = nh;
	return nh;
}
static void dump(void)                  /* MON_DUMP: "pid cpu10 mem_kb sys name" a process, then "total", then "file pid
                                         * icon path name" a process named by its file */
{
	char b[3072];
	int n = 0;
	for (int32_t j = 0; j < M.npr && n < (int)sizeof b - 80; j++)
		n += snprintf(b + n, sizeof b - (size_t)n, "%ld %ld %lu %d %s\n", (long)M.p[j].pid, (long)M.p[j].cpu10,
		              (unsigned long)(M.p[j].mem / 1024), M.p[j].sys, M.p[j].name);
	n += snprintf(b + n, sizeof b - (size_t)n, "total %ld rows %ld sel %ld\n", (long)M.total10, (long)nrows, (long)sel_id);
	for (int k = 0; k < NCACHE && n < (int)sizeof b - 140; k++)   /* the names and icons found by the files (OS-API 74) */
		if (nc[k].pid && nc[k].path[0])
			n += snprintf(b + n, sizeof b - (size_t)n, "file %ld %d %s %s\n", (long)nc[k].pid, nc[k].icon > 0, nc[k].path, nc[k].name);
	int32_t fd = mv_open(dump_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
}
static void sample(void)
{
	if (fake_file) {                        /* frozen: read once */
		static int done;
		if (done) return;
		done = 1;
		fake_read();
		return;
	}
	static uint32_t ids[MON_TASKS];
	int32_t n = mv_task_list(ids, MON_TASKS), k = 0;
	if (n > MON_TASKS) n = MON_TASKS;
	for (int32_t j = 0; j < n; j++) {
		struct mv_task_info in = { .size = sizeof in };
		if (mv_task_info((mv_tid_t)ids[j], &in) < 0 || in.state == MV_TASK_DONE) continue;
		struct mon_task *t = &T[k++];
		t->id = in.id; t->process = in.process; t->state = in.state; t->flags = in.flags; t->prio = in.priority;
		t->stack_size = in.stack_size; t->stack_used = in.stack_used; t->cpu_us = in.cpu_us;
		t->mem = in.mem_bytes; t->vram = in.vram_bytes;
		memcpy(t->name, in.name, sizeof t->name);
		t->name[sizeof t->name - 1] = 0;
	}
	mi.size = sizeof mi;
	mv_mem_info(&mi);
	samples += (uint32_t)mon_sample(&M, T, k, mv_time_us(), mi.sram_total - mi.sram_free, mi.sram_total);
}

/* ---------------------------------------------------------------- the status line (all pages) */
static mv_surface_t *line_s;
static int32_t line_w;
static void draw_status(int force)       /* force 0: only when its text changed */
{
	mv_surface_t *win = mv_win_surface(w), *s;
	if (!win) return;
	if (line_s && line_w != ww) { mv_surface_free(line_s); line_s = 0; }
	if (!line_s && ww > 0) { line_s = mv_surface_new((uint32_t)ww, LINE_H, MV_FMT_RGB565, 0); line_w = ww; }
	s = line_s ? line_s : win;
	int32_t y = line_s ? 0 : wh - LINE_H;
	char t[200], a[24], c[24], d[24], e[24];
	if (page == 0) {
		int32_t nt = 0;
		for (int32_t j = 0; j < M.npr; j++) nt += M.p[j].ntasks;
		mon_pct(a, sizeof a, M.total10, dec_sign());
		size_t_(c, sizeof c, mi.sram_total - mi.sram_free);
		size_t_(d, sizeof d, mi.sram_total);
		char v1[24], v2[24];
		size_t_(v1, sizeof v1, mi.vram_total - mi.vram_free);
		size_t_(v2, sizeof v2, mi.vram_total);
		snprintf(t, sizeof t, T(50, "Processes %ld · tasks %ld · CPU %s · memory %s of %s · video %s of %s"), (long)M.npr, (long)nt, a, c, d, v1, v2);
	} else if (page == 1) {
		snprintf(e, sizeof e, "%lu", (unsigned long)every_ms / 1000);
		if (every_ms % 1000) snprintf(e, sizeof e, "0%c5", dec_sign());
		snprintf(t, sizeof t, T(51, "Every %s s · CPU: the share of time the processor was not idle"), e);
	} else
		snprintf(t, sizeof t, "%s", T(52, "Double click: open in «Files»"));
	static char shown[200];
	static int32_t shown_w;
	if (!force && line_s && shown_w == ww && !strcmp(shown, t)) return;
	strcpy(shown, t);
	shown_w = ww;
	mv_fill(s, &(mv_rect_t){ 0, (int16_t)y, (int16_t)ww, LINE_H }, C_PAGE);
	mv_fill(s, &(mv_rect_t){ 0, (int16_t)y, (int16_t)ww, 1 }, C_SEP);
	mv_text(s, r12, 8, y + 16, t, mv_text_fit(r12, t, -1, ww - 16), C_DIM);
	if (line_s) mv_copy(win, 0, wh - LINE_H, line_s, &(mv_rect_t){ 0, 0, (int16_t)ww, LINE_H });
}

/* ---------------------------------------------------------------- page 1: the processes */
static int32_t e_tabs, e_table, e_kill, e_info;
static char *cells[MON_TASKS * 2];
static int force_rows;                  /* the rows set again even if the same (the columns changed) */
static char cellbuf[MON_TASKS * 2][120];
static const struct mon_row *sel_row(void)
{
	int32_t i = mon_find(R, nrows, sel_id, sel_task);
	return i >= 0 ? &R[i] : 0;
}
static int can_kill(const struct mon_row *r)
{
	const struct mon_proc *p = r ? mon_proc_of(&M, r->pid) : 0;
	return p && !p->sys;
}
static void info_line(void)
{
	const struct mon_row *r = sel_row();
	char t[200] = "", a[24], b[24];
	if (r && r->task) {
		size_t_(a, sizeof a, r->stack_used);
		size_t_(b, sizeof b, r->stack_size);
		snprintf(t, sizeof t, T(53, "Task %s (%ld): %s, stack %s of %s"), r->name, (long)r->id, state_name(r->state), a, b);
	} else if (r) {
		int k = cached(r->pid, r->name, r->sys);
		if (r->sys) snprintf(t, sizeof t, T(54, "%s: a process of the system, not stopped"), nc[k].name);
		else if (nc[k].path[0]) snprintf(t, sizeof t, "%s — %s", nc[k].name, nc[k].path);
		else snprintf(t, sizeof t, "%s", nc[k].name);
	}
	static char shown[200];                 /* each set redraws: only when changed */
	static int on = -1;
	if (strcmp(t, shown)) { strcpy(shown, t); mv_ui_text(u, e_info, t); }
	if (can_kill(r) != on) { on = can_kill(r); mv_ui_enable(u, e_kill, on); }
}
static void columns(void)
{
	static const struct mv_tstr ct[6] = { TS(60, "Name"), TS(61, "CPU"), TS(62, "Memory"), TS(63, "Video"), TS(64, "Tasks"), TS(65, "Number") };
	static const int cw[6] = { 0, 64, 80, 80, 58, 66 };
	struct mv_ui_col c[6];
	for (int k = 0; k < 6; k++) {
		c[k].title = TT(ct[k]);
		c[k].width = cw[k];
		c[k].flags = (k ? MV_UI_COL_RIGHT : 0) | (k == sort_key ? (sort_down ? MV_UI_COL_DOWN : MV_UI_COL_UP) : 0);
	}
	mv_ui_columns(u, e_table, c, 6);
}
static void table(void)                 /* the rows again from the sample, the selection kept by its id */
{
	for (int32_t j = 0; j < M.npr; j++) M.p[j].shown = nc[cached(M.p[j].pid, M.p[j].name, M.p[j].sys)].name;
	mon_sort(&M, sort_key, sort_down);
	nrows = mon_rows(&M, show_tasks, show_sys, R, MON_TASKS * 2);
	static struct mv_ui_row rows[MON_TASKS * 2];
	char dec = dec_sign();
	for (int32_t i = 0; i < nrows; i++) {
		const struct mon_row *r = &R[i];
		char cpu[16], mem[24], vr[24];
		mon_pct(cpu, sizeof cpu, r->cpu10, dec);
		size_t_(mem, sizeof mem, r->mem);
		size_t_(vr, sizeof vr, r->vram);
		if (r->task)
			snprintf(cellbuf[i], sizeof cellbuf[i], "      %s · %s\t%s\t%s\t%s\t\t%ld", r->name, state_name(r->state), cpu, mem, vr, (long)r->id);
		else {
			int k = cached(r->pid, r->name, r->sys);
			snprintf(cellbuf[i], sizeof cellbuf[i], "%s\t%s\t%s\t%s\t%ld\t%ld", r->name, cpu, mem, vr, (long)r->ntasks, (long)r->id);
			rows[i].icon = nc[k].icon;
		}
		cells[i] = cellbuf[i];
		rows[i].text = cellbuf[i];
		rows[i].sub = 0;
		if (r->task) rows[i].icon = -1;
		rows[i].flags = r->task ? MV_UI_ROW_OFF : 0;
	}
	uint32_t h = 2166136261u ^ (uint32_t)nrows;     /* the rows as shown: set again (a redraw) only when changed */
	for (int32_t r = 0; r < nrows; r++) {
		for (const char *c = cellbuf[r]; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
		h = (h ^ (uint32_t)rows[r].icon ^ rows[r].flags << 8) * 16777619u;
	}
	static uint32_t shown_h;
	if (h != shown_h || force_rows) { shown_h = h; force_rows = 0; mv_ui_rows(u, e_table, rows, (uint32_t)nrows); }
	int32_t i = mon_find(R, nrows, sel_id, sel_task);
	if (i < 0 && sel_id >= 0 && sel_task) {     /* its task gone / hidden: its process */
		const struct mon_proc *p = 0;
		for (int32_t j = 0; j < M.nt && !p; j++) if (M.t[j].id == sel_id) p = mon_proc_of(&M, M.t[j].process);
		i = p ? mon_find(R, nrows, p->pid, 0) : -1;
	}
	if (i < 0) { sel_id = -1; sel_task = 0; }
	else { sel_id = R[i].id; sel_task = R[i].task; }
	if (mv_ui_get(u, e_table) != i) mv_ui_set(u, e_table, i);
	info_line();
}

/* ---------------------------------------------------------------- page 2: the load */
static mv_surface_t *pg;                /* the page off the screen */
static int32_t pg_w, pg_h;
static mv_surface_t *page_surface(void)
{
	int32_t h = wh - TOP - LINE_H;
	if (pg && (pg_w != ww || pg_h != h)) { mv_surface_free(pg); pg = 0; }
	if (!pg && ww > 0 && h > 0) { pg = mv_surface_new((uint32_t)ww, (uint32_t)h, MV_FMT_RGB565, 0); pg_w = ww; pg_h = h; }
	return pg;
}
static void page_show(void)
{
	mv_surface_t *win = mv_win_surface(w);
	if (win && pg) mv_copy(win, 0, TOP, pg, &(mv_rect_t){ 0, 0, (int16_t)pg_w, (int16_t)pg_h });
	mv_win_update(w, 0);
}
static void rtext(mv_surface_t *s, mv_font_t *f, int32_t rx, int32_t y, const char *t, uint32_t c)
{
	mv_text(s, f, rx - mv_text_width(f, t, -1), y, t, -1, c);
}
/* a graph's plot: kept in a surface of its own; a new sample shifts it left by a step (one mv_copy) and draws the
 * newest segment only; drawn whole when its size changed or samples were missed. The labels go over it on the page. */
struct plot { mv_surface_t *s; int32_t w, h; uint32_t at; uint32_t line, area; };
static struct plot pl_cpu = { 0 }, pl_mem = { 0 };
static int32_t step_of(int32_t w) { int32_t s = (w - 1 + MON_HIST - 2) / (MON_HIST - 1); return s > 0 ? s : 1; }   /* up: the oldest past the left edge, no gap */
static int32_t ypos(const struct plot *p, int16_t v)
{
	int32_t val = v < 0 ? 0 : v > 1000 ? 1000 : v;
	return p->h - 1 - (p->h - 3) * val / 1000;
}
static void columns_between(const struct plot *p, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t from)
{                                       /* the area under the segment, its columns x >= from */
	for (int32_t xx = x0 > from ? x0 : from; xx <= x1 && xx < p->w; xx++) {
		int32_t yy = x1 > x0 ? y0 + (y1 - y0) * (xx - x0) / (x1 - x0) : y1;
		if (yy < p->h) mv_fill(p->s, &(mv_rect_t){ (int16_t)xx, (int16_t)yy, 1, (int16_t)(p->h - yy) }, p->area);
	}
}
static void grid(const struct plot *p, int32_t x0, int32_t w)   /* the grid in columns x0 .. x0 + w - 1 */
{
	int32_t st = step_of(p->w);
	for (int k = 1; k < 4; k++) mv_fill(p->s, &(mv_rect_t){ (int16_t)x0, (int16_t)(p->h * k / 4), (int16_t)w, 1 }, C_GRID);
	for (int32_t j = 0; p->w - 1 - j * st >= 0; j++) {
		int32_t x = p->w - 1 - j * st;
		if (x >= x0 && x < x0 + w && (samples - (uint32_t)j) % 10 == 0) mv_fill(p->s, &(mv_rect_t){ (int16_t)x, 0, 1, (int16_t)p->h }, C_GRID);
	}
}
static void plot_draw(struct plot *p, const int16_t *v, int32_t n, int32_t w, int32_t h)
{
	if (p->s && (p->w != w || p->h != h)) { mv_surface_free(p->s); p->s = 0; }
	if (!p->s && w > 0 && h > 0) { p->s = mv_surface_new((uint32_t)w, (uint32_t)h, MV_FMT_RGB565, 0); p->w = w; p->h = h; p->at = samples + 2; }
	if (!p->s) return;
	int32_t st = step_of(w);
	if (p->at == samples) return;           /* nothing new */
	if (p->at + 1 == samples && n >= 2) {   /* one more: shifted, the newest segment */
		mv_copy(p->s, 0, 0, p->s, &(mv_rect_t){ (int16_t)st, 0, (int16_t)(w - st), (int16_t)h });
		mv_fill(p->s, &(mv_rect_t){ (int16_t)(w - st), 0, (int16_t)st, (int16_t)h }, C_WHITE);
		grid(p, w - st, st);
		int32_t xa = w - 1 - st, ya = ypos(p, v[n - 2]), xb = w - 1, yb = ypos(p, v[n - 1]);
		columns_between(p, xa, ya, xb, yb, w - st);
		mv_line(p->s, xa, ya, xb, yb, p->line);
		mv_line(p->s, xa, ya - 1, xb, yb - 1, p->line);
	} else {                                /* whole */
		mv_fill(p->s, 0, C_WHITE);
		grid(p, 0, w);
		for (int32_t i = 0; i + 1 < n; i++) {
			int32_t xa = w - 1 - (n - 1 - i) * st, xb = xa + st;
			columns_between(p, xa, ypos(p, v[i]), xb, ypos(p, v[i + 1]), 0);
		}
		for (int32_t i = 0; i + 1 < n; i++) {
			int32_t xa = w - 1 - (n - 1 - i) * st, xb = xa + st, ya = ypos(p, v[i]), yb = ypos(p, v[i + 1]);
			mv_line(p->s, xa, ya, xb, yb, p->line);
			mv_line(p->s, xa, ya - 1, xb, yb - 1, p->line);
		}
	}
	p->at = samples;
}
static void show_rect(int32_t x, int32_t y, int32_t rw, int32_t rh)  /* a part of the page onto the window */
{
	mv_surface_t *win = mv_win_surface(w);
	if (win && pg) mv_copy(win, x, TOP + y, pg, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)rw, (int16_t)rh });
}
static void tag(mv_surface_t *s, int32_t x, int32_t y, const char *t)   /* y: the baseline */
{
	mv_fill(s, &(mv_rect_t){ (int16_t)(x - 2), (int16_t)(y - 10), (int16_t)(mv_text_width(r11, t, -1) + 4), 13 }, C_WHITE);
	mv_text(s, r11, x, y, t, -1, C_OFF);
}
static void graph(mv_surface_t *s, int32_t x, int32_t y, int32_t gw, int32_t gh, struct plot *p, const int16_t *v, int32_t n,
                  const char *title, const char *value, const char *top, int full)
{
	plot_draw(p, v, n, gw - 2, gh - 2);
	if (p->s) mv_copy(s, x + 1, y + 1, p->s, &(mv_rect_t){ 0, 0, (int16_t)(gw - 2), (int16_t)(gh - 2) });
	if (full) {
		mv_frame(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)gw, (int16_t)gh }, C_LINE);
		mv_text(s, b13, x, y - 8, title, -1, C_TXT);
	} else
		mv_fill(s, &(mv_rect_t){ (int16_t)(x + gw / 2), (int16_t)(y - 22), (int16_t)(gw - gw / 2), 20 }, C_PAGE);
	rtext(s, b13, x + gw, y - 8, value, p->line);
	char ago[24];
	snprintf(ago, sizeof ago, T(70, "−%lu s"), (unsigned long)(every_ms * MON_HIST / 1000));
	tag(s, x + 4, y + 12, top);              /* the labels on white tags: readable over the area */
	tag(s, x + 4, y + gh - 4, ago);
	tag(s, x + gw - 4 - mv_text_width(r11, T(71, "now"), -1), y + gh - 4, T(71, "now"));
	if (!full) show_rect(x + 1, y - 22, gw - 2, gh + 21);
}
static void bar(mv_surface_t *s, int32_t x, int32_t y, int32_t bw, const uint32_t *part, const uint32_t *col, int n, uint32_t whole)
{
	mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)bw, 16 }, C_TRACK);
	int32_t xx = x + 1;
	for (int k = 0; k < n && whole; k++) {
		int32_t pw = (int32_t)((uint64_t)part[k] * (uint32_t)(bw - 2) / whole);
		if (xx + pw > x + bw - 1) pw = x + bw - 1 - xx;
		if (pw > 0) mv_fill(s, &(mv_rect_t){ (int16_t)xx, (int16_t)(y + 1), (int16_t)pw, 14 }, col[k]);
		xx += pw;
	}
	mv_frame(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)bw, 16 }, C_LINE);
}
static void text_line(mv_surface_t *s, int32_t x, int32_t y, int32_t lw, const char *t, char *shown, int full)
{                                       /* a line of grey text (y: its baseline) changed only: cleared, drawn, shown */
	if (!full && !strcmp(t, shown)) return;
	strcpy(shown, t);
	if (!full) mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)(y - 13), (int16_t)lw, 17 }, C_PAGE);
	mv_text(s, r12, x, y, t, mv_text_fit(r12, t, -1, lw), C_DIM);
	if (!full) show_rect(x, y - 13, lw, 17);
}
static int load_full = 1;               /* the next draw of the page whole (shown again, resized) */
static void draw_load(void)
{
	int full = load_full || !pg || pg_w != ww || pg_h != wh - TOP - LINE_H;
	mv_surface_t *s = page_surface();
	if (!s) return;
	load_full = 0;
	int32_t gw = ww - 40, x = 20, h = pg_h;
	if (full) mv_fill(s, 0, C_PAGE);
	char v[48], a[24], b[24], top[24];
	static char sh_busy[160], sh_vram[160], sh_big[160];
	mon_pct(v, sizeof v, M.total10, dec_sign());
	/* the heaviest process */
	const struct mon_proc *hp = 0;
	for (int32_t j = 0; j < M.npr; j++) if (!hp || M.p[j].cpu10 > hp->cpu10) hp = &M.p[j];
	int32_t gh1 = h > 380 ? 110 + (h - 380) / 2 : 110, gh2 = h > 380 ? 70 + (h - 380) / 4 : 70;
	snprintf(top, sizeof top, "100 %%");
	pl_cpu.line = C_ACC; pl_cpu.area = C_ACC_A; pl_mem.line = C_GREEN; pl_mem.area = C_GREEN_A;
	graph(s, x, 30, gw, gh1, &pl_cpu, M.hist_cpu, M.nhist, T(72, "Processor"), v, top, full);
	struct mv_os_info oi = { .size = sizeof oi };
	mv_os_info(&oi);
	char line[160];
	if (hp) {
		int k = cached(hp->pid, hp->name, hp->sys);
		char p[16];
		mon_pct(p, sizeof p, hp->cpu10, dec_sign());
		snprintf(line, sizeof line, T(73, "TG68K, %lu MHz · the busiest: %s %s"), (unsigned long)((oi.cpu_hz + 500000) / 1000000), nc[k].name, p);
	} else
		snprintf(line, sizeof line, "TG68K, %lu MHz", (unsigned long)((oi.cpu_hz + 500000) / 1000000));
	text_line(s, x, 30 + gh1 + 16, gw, line, sh_busy, full);
	int32_t y2 = 30 + gh1 + 48;
	size_t_(a, sizeof a, mi.sram_total - mi.sram_free);
	size_t_(b, sizeof b, mi.sram_total);
	snprintf(v, sizeof v, T(74, "%s of %s"), a, b);
	graph(s, x, y2, gw, gh2, &pl_mem, M.hist_mem, M.nhist, T(75, "Memory (SRAM)"), v, b, full);
	int32_t y3 = y2 + gh2 + 42;
	uint32_t used = mi.vram_total - mi.vram_free, part[4];
	mon_vram_parts(&M, used, part);
	part[3] = mi.vram_free;
	size_t_(a, sizeof a, used);
	size_t_(b, sizeof b, mi.vram_total);
	snprintf(v, sizeof v, T(74, "%s of %s"), a, b);
	snprintf(line, sizeof line, "%s %lu %lu %lu", v, (unsigned long)part[0], (unsigned long)part[1], (unsigned long)part[2]);
	if (full || strcmp(line, sh_vram)) {    /* the video memory: its block again when its figures changed */
		strcpy(sh_vram, line);
		if (!full) mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)(y3 - 22), (int16_t)gw, 64 }, C_PAGE);
		mv_text(s, b13, x, y3 - 8, T(76, "Video memory"), -1, C_TXT);
		rtext(s, b13, x + gw, y3 - 8, v, C_VIOLET);
		const uint32_t col[4] = { C_SCREEN, C_VIOLET, C_LILAC, C_TRACK };
		bar(s, x, y3, gw, part, col, 3, mi.vram_total);
		static const struct mv_tstr lg[4] = { TS(77, "screen, windows %s"), TS(78, "programs %s"), TS(79, "system, cache %s"), TS(80, "free %s") };
		for (int k = 0; k < 4; k++) {
			int32_t lx = x + k * (gw / 4);
			mv_fill(s, &(mv_rect_t){ (int16_t)lx, (int16_t)(y3 + 26), 10, 10 }, col[k]);
			mv_frame(s, &(mv_rect_t){ (int16_t)lx, (int16_t)(y3 + 26), 10, 10 }, C_LINE);
			size_t_(a, sizeof a, part[k]);
			snprintf(line, sizeof line, TT(lg[k]), a);
			mv_text(s, r12, lx + 15, y3 + 36, line, mv_text_fit(r12, line, -1, gw / 4 - 18), C_DIM);
		}
		if (!full) show_rect(x, y3 - 22, gw, 64);
	}
	size_t_(a, sizeof a, mi.sram_largest);
	size_t_(b, sizeof b, mi.vram_largest);
	snprintf(line, sizeof line, T(81, "the largest free piece: SRAM %s, video %s"), a, b);
	text_line(s, x, y3 + 58, gw, line, sh_big, full);
	if (full) page_show();
	else mv_win_update(w, 0);
}

/* ---------------------------------------------------------------- page 3: the disks (by a task of its own) */
struct vol { uint32_t id; int on, counted; struct mv_volume v; };
static struct { struct vol v[4]; int nv; int32_t trash_n; uint64_t trash_b; int trash_ok; } vin, vout;
static volatile int v_ready, v_want = 1, v_quit;
static int disks_shown;                 /* vout came at least once */
static int32_t vol_task(void *arg)
{
	(void)arg;
	while (!v_quit) {
		if (!v_want) { mv_sleep_us(100000); continue; }
		v_want = 0;
		uint32_t ids[4];
		int32_t n = mv_volumes(ids, 4);
		vin.nv = 0;
		for (int32_t k = 0; k < n && k < 4; k++) {
			struct vol *v = &vin.v[vin.nv++];
			memset(v, 0, sizeof *v);
			v->id = ids[k];
			v->v.size = sizeof v->v;
			v->on = mv_volume_info(ids[k], &v->v) == 0;
			v->counted = 1;
		}
		vin.trash_n = 0; vin.trash_b = 0; vin.trash_ok = 0;
		static const char *const bins[] = { "/disk/.Trash", "/sd2/.Trash" };   /* О23.3: one Trash of both */
		for (int k = 0; k < 2; k++) {
			int32_t dd = mv_opendir(bins[k]);
			if (dd < 0) continue;
			struct mv_dirent e = { .size = sizeof e };
			while (mv_readdir(dd, &e) == 0) {
				if (!strcmp(e.name, ".") || !strcmp(e.name, "..") || !strcmp(e.name, ".info")) continue;   /* .info: the Trash's own notes */
				vin.trash_n++;
				vin.trash_b += e.bytes;
			}
			mv_close(dd);
			vin.trash_ok = 1;
		}
		mv_forbid();
		vout = vin;
		v_ready = 1;
		mv_permit();
	}
	return 0;
}
static int vol_take(void)               /* 1: new figures */
{
	int r = 0;
	mv_forbid();
	if (v_ready) { v_ready = 0; r = 1; disks_shown = 1; }
	mv_permit();
	return r;
}
static int32_t row_y0 = 16, row_h = 66;
static void draw_disks(void)
{
	mv_surface_t *s = page_surface();
	if (!s) return;
	mv_fill(s, 0, C_PAGE);
	int32_t x = 20, bw = ww - 84, y = row_y0;
	char a[24], b[24], t[120];
	if (!disks_shown) {
		mv_text(s, r13, x, y + 14, T(90, "Counting…"), -1, C_DIM);
		page_show();
		return;
	}
	for (int k = 0; k < vout.nv; k++, y += row_h) {
		const struct vol *v = &vout.v[k];
		int present = v->on && (v->v.flags & MV_VOL_PRESENT) && v->v.total_bytes;
		const char *name = v->id == 1 ? T(91, "Disk") : v->id == 2 ? "SD2" : v->id == 3 ? T(92, "Memory") : v->v.mount;
		uint32_t tc = present ? C_TXT : C_OFF;
		if (vicons) mv_blend(s, x, y + 2, vicons, &(mv_rect_t){ (int16_t)(32 * (v->id == 2 ? 1 : v->id == 3 ? 2 : 0)), 0, 32, 32 });
		mv_text(s, b13, x + 44, y + 14, name, -1, tc);
		int32_t nx = x + 44 + mv_text_width(b13, name, -1) + 10;
		if (!present) snprintf(t, sizeof t, "%s · %s", v->v.mount, T(93, "no medium"));
		else if (v->v.fs[0] && v->v.label[0] && strcmp(v->v.fs, v->v.label)) snprintf(t, sizeof t, "%s · %s, «%s»", v->v.mount, v->v.fs, v->v.label);
		else snprintf(t, sizeof t, "%s · %s", v->v.mount, v->v.fs[0] ? v->v.fs : v->v.label);
		mv_text(s, r12, nx, y + 14, t, -1, C_DIM);
		if (present) {
			size_t_(a, sizeof a, v->v.free_bytes);
			size_t_(b, sizeof b, v->v.total_bytes);
			snprintf(t, sizeof t, T(94, "free %s of %s"), a, b);
			rtext(s, r13, ww - 20, y + 14, t, C_TXT);
			uint64_t used = v->v.total_bytes - v->v.free_bytes, whole = v->v.total_bytes;
			while (whole > 0xFFFFFFFFu) { whole >>= 10; used >>= 10; }
			uint32_t part[1] = { (uint32_t)used }, col[1] = { v->id == 3 ? C_GREEN : C_SCREEN };
			bar(s, x + 44, y + 22, bw, part, col, 1, (uint32_t)whole);
		} else {
			uint32_t part[1] = { 0 }, col[1] = { C_TRACK };
			bar(s, x + 44, y + 22, bw, part, col, 1, 1);
		}
	}
	if (vout.trash_ok) {
		if (vicons) mv_blend(s, x, y + 6, vicons, &(mv_rect_t){ 96, 0, 32, 32 });
		mv_text(s, b13, x + 44, y + 22, T(95, "Trash"), -1, C_TXT);
		snprintf(t, sizeof t, T(96, "on all disks · items: %ld"), (long)vout.trash_n);
		mv_text(s, r12, x + 44 + mv_text_width(b13, T(95, "Trash"), -1) + 10, y + 22, t, -1, C_DIM);
		size_t_(a, sizeof a, vout.trash_b);
		rtext(s, r13, ww - 20, y + 22, a, C_TXT);
	}
	page_show();
}
static const char *disk_at(int32_t y)   /* the mount of the volume (or the trash) at the window's y; NULL: none */
{
	int32_t k = (y - TOP - row_y0) / row_h;
	if (y < TOP + row_y0 || k < 0) return 0;
	if (k < vout.nv) return vout.v[k].on && (vout.v[k].v.flags & MV_VOL_PRESENT) ? vout.v[k].v.mount : 0;
	return k == vout.nv && vout.trash_ok ? "/disk/.Trash" : 0;
}

/* ---------------------------------------------------------------- pages, settings, menus */
static void draw_page(void)
{
	if (page == 1) { load_full = 1; draw_load(); }
	else if (page == 2) draw_disks();
	draw_status(1);
	mv_win_update(w, 0);
}
static void set_page(int p)
{
	page = p;
	mv_ui_set(u, e_tabs, p);
	if (p == 2) v_want = 1;
	if (p == 0) table();
	draw_page();
}
static void build(void)
{
	struct mv_ui_item it = { .size = sizeof it };
#define ADD(kind_, x_, y_, w_, h_, pg_, text_, val_) (it.kind = (kind_), it.x = (int16_t)(x_), it.y = (int16_t)(y_), \
	it.w = (int16_t)(w_), it.h = (int16_t)(h_), it.page = (uint8_t)(pg_), it.tabs = (int16_t)e_tabs, it.text = (text_), \
	it.value = (val_), mv_ui_add(u, &it))
	it.flags = MV_UI_WIDE;
	e_tabs = ADD(MV_UI_TABS, 10, 10, CW - 20, 28, 0, 0, page);
	const char *tn[3] = { T(1, "Processes"), T(2, "Load"), T(3, "Disks") };
	mv_ui_items(u, e_tabs, tn, 3);
	it.flags = MV_UI_WIDE | MV_UI_TALL;
	e_table = ADD(MV_UI_TABLE, 10, TOP + 6, CW - 20, CH - TOP - 6 - LINE_H - 52, 1, 0, -1);
	it.flags = MV_UI_RIGHT | MV_UI_BOTTOM;
	e_kill = ADD(MV_UI_BUTTON, CW - 10 - 140, CH - LINE_H - 40, 140, 0, 1, T(4, "Stop process…"), 0);
	it.flags = MV_UI_BOTTOM | MV_UI_WIDE;
	e_info = ADD(MV_UI_LABEL, 12, CH - LINE_H - 34, CW - 180, 16, 1, "", 0);
	it.flags = 0;
#undef ADD
	columns();
	if (icons) mv_ui_icons(u, e_table, icons);
}
static void cfg_read(void)
{
	char b[512];
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return;
	b[n] = 0;
	for (char *ln = b, *nl; *ln; ln = nl + 1) {
		if (!(nl = strchr(ln, '\n'))) nl = ln + strlen(ln) - 1;
		else *nl = 0;
		int v, v2;
		if (sscanf(ln, "tab = %d", &v) == 1 && v >= 0 && v <= 2) page = v;
		else if (sscanf(ln, "tasks = %d", &v) == 1) show_tasks = v != 0;
		else if (sscanf(ln, "system = %d", &v) == 1) show_sys = v != 0;
		else if (sscanf(ln, "sort = %d %d", &v, &v2) == 2 && v >= 0 && v <= MON_K_PID) { sort_key = v; sort_down = v2 != 0; }
		else if (sscanf(ln, "every = %d", &v) == 1) for (int k = 0; k < 4; k++) if ((int)EVERY[k] == v) every_ms = EVERY[k];
	}
}
static void cfg_write(void)
{
	char b[256];
	int n = snprintf(b, sizeof b, "# The system monitor's settings (it writes them at its end)\ntab = %d\ntasks = %d\nsystem = %d\n"
	                 "sort = %d %d\nevery = %lu\n", page, show_tasks, show_sys, sort_key, sort_down, (unsigned long)every_ms);
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
}

enum { M_CLOSE = 10, M_KILL, M_P0, M_P1, M_P2, M_TASKS, M_SYS, M_E0, M_E1, M_E2, M_E3, M_ABOUT };
static struct mv_menu_item menu[24];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t key, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, key, mods, 0, 0 };
}
static void menu_set(void)
{
	static char every_t[48];
	nmenu = 0;
	item(T(100, "File"), 1, 0, 0, 0, 0);
	item(T(101, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(102, "Process"), 2, 0, 0, 0, 0);
	item(T(4, "Stop process…"), M_KILL, page == 0 && can_kill(sel_row()) ? 0 : MV_MENU_OFF, 1, 0x4C, 0);
	item(T(103, "View"), 3, 0, 0, 0, 0);
	item(T(1, "Processes"), M_P0, page == 0 ? MV_MENU_CHECKED : 0, 1, 0x3A, 0);
	item(T(2, "Load"), M_P1, page == 1 ? MV_MENU_CHECKED : 0, 1, 0x3B, 0);
	item(T(3, "Disks"), M_P2, page == 2 ? MV_MENU_CHECKED : 0, 1, 0x3C, 0);
	item("", 90, MV_MENU_SEP, 1, 0, 0);
	item(T(104, "Show tasks"), M_TASKS, show_tasks ? MV_MENU_CHECKED : 0, 1, 0x17, MV_MOD_CTRL);
	item(T(105, "Processes of the system"), M_SYS, show_sys ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item("", 91, MV_MENU_SEP, 1, 0, 0);
	char e[16];
	if (every_ms % 1000) snprintf(e, sizeof e, "0%c5", dec_sign());
	else snprintf(e, sizeof e, "%lu", (unsigned long)every_ms / 1000);
	snprintf(every_t, sizeof every_t, T(106, "Update: every %s s"), e);
	item(every_t, 4, MV_MENU_SUB, 1, 0, 0);
	static char et[4][16];
	for (int k = 0; k < 4; k++) {
		if (EVERY[k] % 1000) snprintf(et[k], sizeof et[k], T(107, "0%c5 s"), dec_sign());
		else snprintf(et[k], sizeof et[k], T(108, "%lu s"), (unsigned long)EVERY[k] / 1000);
		item(et[k], M_E0 + (uint32_t)k, EVERY[k] == every_ms ? MV_MENU_CHECKED : 0, 2, 0, 0);
	}
	item(T(109, "Help"), 5, 0, 0, 0, 0);
	item(T(110, "About"), M_ABOUT, 0, 1, 0, 0);
	if (w) mv_win_menu(w, menu, (uint32_t)nmenu);
}
static mv_surface_t *icon48(void)       /* its own file's icon */
{
	char p[96];
	static uint16_t px[48 * 48];
	if (mv_proc_path(self, p, sizeof p) <= 0 || mvx2_info(p, 0, 0, 0, px) < 0) return 0;
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (ic) mv_put(ic, 0, 0, px, 48, 48, 96, MV_FMT_ARGB4444);
	return ic;
}
static void about(void)
{
	struct mv_win_new n = { sizeof n, T(110, "About"), MV_WIN_CENTER, MV_WIN_CENTER, 318, 144, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	mv_ui_t *au = mv_ui_new(d);
	mv_surface_t *ic = icon48();
	int32_t ok = -1;
	if (au) {
		struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, MV_UI_DEFAULT, 318 - 96, 144 - 40, 80, 0, 0, 0, 0, "OK", 0, 0, 0, 0, 0 };
		ok = mv_ui_add(au, &it);
		mv_ui_draw(au);
	}
	mv_surface_t *s = mv_win_surface(d);
	if (s) {
		if (ic) mv_blend(s, 16, 16, ic, 0);
		mv_text(s, b13, 80, 34, T(0, "System monitor"), -1, C_TXT);
		mv_text(s, r13, 80, 54, T(111, "Processes, the load, the disks"), -1, C_DIM);
		mv_text(s, r13, 80, 72, "Malvina, 2026", -1, C_DIM);
		mv_win_update(d, 0);
	}
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int got = mv_event(&e, au ? mv_ui_timeout(au) : MV_FOREVER) == 1;
		if (got && e.win != d) continue;        /* modal */
		if (got && e.type == MV_EV_CLOSE) break;
		if (got && e.type == MV_EV_KEY_DOWN && (e.key == 0x29 || e.key == 0x28)) break;
		if (au && mv_ui_event(au, got ? &e : 0, &a) == 1 && a.id == ok && a.what == MV_UI_PRESS) break;
	}
	if (ic) mv_surface_free(ic);
	if (au) mv_ui_free(au);
	mv_win_close(d);
}

/* ---------------------------------------------------------------- stopping a process */
static int32_t ask_kill, kill_pid;
static char kill_name[40];
static void kill_ask(void)
{
	const struct mon_row *r = sel_row();
	if (page != 0 || !can_kill(r) || ask_kill > 0) return;
	kill_pid = r->pid;                      /* the process as it was when asked */
	int k = cached(r->pid, r->name, r->sys);
	snprintf(kill_name, sizeof kill_name, "%s", nc[k].name);
	char t[200];
	snprintf(t, sizeof t, T(5, "Stop «%s» (%ld)? What is not saved in it is lost."), kill_name, (long)kill_pid);
	const char *b[2] = { T(6, "Stop"), T(7, "Cancel") };
	ask_kill = mv_ui_alert(u, T(8, "Stop process"), t, b, 2);
}
static void kill_do(void)
{
	if (kill_pid == (int32_t)self) { quit = 1; return; }     /* itself: end as by Close */
	if (fake_file) return;                  /* the test's tasks: not the kernel's */
	mv_task_kill(kill_pid);                 /* gone already (MV_ESRCH): fine */
	next_us = 0;                            /* sampled again at once */
}

/* ---------------------------------------------------------------- the loop */
static void cost_put(uint64_t us, uint64_t s_us, uint64_t t_us)
{
	char b[64];
	int n = snprintf(b, sizeof b, "%lu %lu %lu\n", (unsigned long)us, (unsigned long)s_us, (unsigned long)t_us);
	int32_t f = mv_open(cost_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
}
static void tick(void)
{
	uint64_t now = mv_time_us();
	int nv = vol_take();
	if (page == 2 && nv) { draw_disks(); draw_status(1); mv_win_update(w, 0); }
	if (now < next_us) return;
	next_us = now + (uint64_t)every_ms * 1000;
	uint64_t t0 = now;
	sample();
	cache_drop();
	uint64_t t1 = mv_time_us();
	if (page == 0) table();
	else if (page == 1) draw_load();
	uint64_t t2 = mv_time_us();
	if (page == 2 && !(now / 1000000 % 5)) v_want = 1;  /* the disks: every 5 s */
	draw_status(0);
	mv_win_update(w, 0);
	if (cost_file && !fake_file) cost_put(mv_time_us() - t0, t1 - t0, t2 - t1);
	if (dump_file) dump();
}
static void ui_act(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_ANSWER && a->id == ask_kill) { ask_kill = 0; if (a->value == 0) kill_do(); return; }
	if (a->id == e_tabs && a->what == MV_UI_CHANGE) { set_page(a->value); menu_set(); return; }
	if (a->id == e_kill && a->what == MV_UI_PRESS) { kill_ask(); return; }
	if (a->id == e_table) {
		if (a->what == MV_UI_SORT) {
			int k = a->value & 0xFF;
			if (k == sort_key) sort_down = !sort_down;
			else { sort_key = k; sort_down = k != MON_K_NAME && k != MON_K_PID; }   /* numbers: the biggest first */
			columns();
			force_rows = 1;
			table();
			return;
		}
		if (a->what == MV_UI_CHANGE || a->what == MV_UI_ENTER) {
			if (a->value >= 0 && a->value < nrows) { sel_id = R[a->value].id; sel_task = R[a->value].task; }
			info_line();
			menu_set();
		}
	}
}
static void menu_act(uint32_t id)
{
	switch (id) {
	case M_CLOSE: quit = 1; break;
	case M_KILL: kill_ask(); break;
	case M_P0: case M_P1: case M_P2: set_page((int)(id - M_P0)); menu_set(); break;
	case M_TASKS: show_tasks = !show_tasks; menu_set(); if (page == 0) table(); break;
	case M_SYS: show_sys = !show_sys; menu_set(); if (page == 0) table(); draw_status(1); break;
	case M_E0: case M_E1: case M_E2: case M_E3:
		every_ms = EVERY[id - M_E0];
		next_us = 0;
		menu_set();
		draw_status(1);
		mv_win_update(w, 0);
		break;
	case M_ABOUT: about(); break;
	}
}
static uint32_t due(void)
{
	uint32_t t = u ? mv_ui_timeout(u) : MV_FOREVER, d = 100000;   /* the disks' task looked at every 0.1 s */
	uint64_t now = mv_time_us();
	if (next_us > now && next_us - now < d) d = (uint32_t)(next_us - now);
	if (next_us <= now) d = 0;
	return t < d ? t : d;
}
static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r11, 0, 11, 0);
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
}
int main(void)
{
	l10n_cat = mv_cat_open("monitor");      /* named as its file (mvx2_local_name: the top bar, the menus) */
	self = mv_task_self();
	cfg_read();
	fake_file = mv_getenv("MON_FAKE");
	dump_file = mv_getenv("MON_DUMP");
	cost_file = mv_getenv("MON_COST");
	th_take();
	fonts();
	mon_init(&M);
	icons = mv_surface_new(256, 16 * ((NCACHE + 1 + 15) / 16), MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (icons) mv_put(icons, 0, 0, SYS_ICON16, 16, 16, 32, MV_FMT_ARGB4444);
	vicons = mv_surface_new(128, 32, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	for (int k = 0; vicons && k < 4; k++) mv_put(vicons, 32 * k, 0, VOL_ICON + 32 * 32 * k, 32, 32, 64, MV_FMT_ARGB4444);
	sample();                               /* the first: the shares need a second one */
	next_us = mv_time_us() + 300000;
	struct mv_spawn sp = { sizeof sp, vol_task, 0, 4096, MV_PRI_NORMAL, { 0 }, "disks" };
	mv_tid_t vt = mv_task_spawn(&sp);
	menu_set();
	struct mv_win_new n = { sizeof n, T(0, "System monitor"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR | MV_WIN_RESIZE,
	                        MV_FMT_RGB565, 255, 520, 360 };
	if (!(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	mv_win_menu(w, menu, (uint32_t)nmenu);
	build();
	mv_ui_draw(u);
	set_page(page);
	menu_set();
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	static uint32_t last_click_ms;
	static const char *last_click;
	while (!quit) {
		int got = mv_event(&e, due()) == 1;
		if (th_new()) { fonts(); mv_ui_draw(u); draw_page(); }
		tick();
		if (!got) {
			if (mv_ui_event(u, 0, &a) == 1) ui_act(&a);
			continue;
		}
		if (e.win != w) { if (mv_ui_event(u, &e, &a) == 1) ui_act(&a); continue; }   /* its alert */
		switch (e.type) {
		case MV_EV_CLOSE: quit = 1; break;
		case MV_EV_MENU: menu_act(e.key); break;
		case MV_EV_RESIZE:
			ww = e.w; wh = e.h;
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			draw_page();
			break;
		case MV_EV_KEY_DOWN:
			if (e.key == 0x4C && !(e.mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) && page == 0) { kill_ask(); break; }
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		case MV_EV_BUTTON_DOWN:
			if (page == 2 && e.button == 1 && e.y >= TOP) {   /* the disks; above them the tabs (ui) */
				const char *m = disk_at(e.y);
				if (m && m == last_click && e.time_ms - last_click_ms < 400) { mv_app_open("/disk/Programs/Files.mvx", m); m = 0; }
				last_click = m;
				last_click_ms = e.time_ms;
				break;
			}
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		default:
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
		}
	}
	cfg_write();
	v_quit = 1;
	for (int k = 0; vt > 0 && k < 100; k++) {      /* its task out of a request to fs (at most ~0.1 s asleep) */
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info(vt, &ti) < 0 || ti.state == MV_TASK_DONE) break;
		mv_sleep_us(10000);
	}
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
