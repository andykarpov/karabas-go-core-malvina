/* Б2.1 b2load: the measurement of the sound under load (a table) and, since Б2.2, its bounds checked. Play.mvx (PLAY_STATS) plays
 * /disk/Snd/long.mod, long.wav, long.mid (tests/b2load/mkfiles.py) in turn; each through the phases of 5 s:
 *   idle   nothing else;
 *   cpu    a task of this process at MV_PRI_NORMAL spinning (as a picture's decoding, a long computation);
 *   drag   the player's window dragged round by its title (wm: the move, the frames);
 *   disk   a task of this process reading /disk/big.bin (1 MB) again and again (fs: one task for all);
 *   apps   other programs started one after another, each taking the focus (the player in the background, as on the
 *          board 12-09): View on a JPEG, Paint, Notepad, Calculator, Monitor; ended after;
 *   busy   Б2.3: a task of this process at MV_PRI_UI spinning 3 s (a server that busy: above the programs, below the
 *          feeder; since the wm of Б2.3 the "apps" phase no longer starves a feeder at MV_PRI_NORMAL);
 * and a probe task at MV_PRI_AUDIO sleeping 1 ms again and again: its longest oversleep (the latency an audio task
 * would see). A line a phase: "B2 kind phase fills empty minq_ms gap_ms late_ms mix_max_us mix_avg_us probe_us lag_ms"
 * (lag: how much less was played than the phase's time: the music that slower). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "snd.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_snd_start(void);
mv_err_t __mv_snd_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern hw_win_t __mv_wm_hw[8];
static int bad;
static void say(const char *f, ...)
{
	char b[400];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-72s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 200 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
}
#define PLAY_W (418 + 2)
static int cx, cy;
static int play_at(void)
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == PLAY_W) { cx = __mv_wm_hw[k].x; cy = __mv_wm_hw[k].y; return 1; }
	return 0;
}

static volatile int spin_on, read_on, probe_on = 1;
static volatile uint32_t probe_max;
static int32_t spinner(void *a) { (void)a; volatile uint32_t x = 0; while (spin_on) x++; return 0; }
static int32_t busy(void *a) { (void)a; volatile uint32_t x = 0; uint64_t end = mv_time_us() + 3000000; while (mv_time_us() < end) x++; return 0; }
static int32_t reader(void *a)
{
	(void)a;
	static uint8_t b[4096];
	while (read_on) {
		int32_t f = mv_open("/disk/Snd/big.bin", MV_O_RDONLY, 0);
		if (f < 0) return 1;
		while (read_on && mv_read(f, b, sizeof b) > 0) ;
		mv_close(f);
	}
	return 0;
}
static int32_t probe(void *a)
{
	(void)a;
	while (probe_on) {
		uint64_t t = mv_time_us();
		mv_sleep_us(1000);
		uint32_t d = (uint32_t)(mv_time_us() - t);
		d = d > 1000 ? d - 1000 : 0;
		if (d > probe_max) probe_max = d;
	}
	return 0;
}
static mv_tid_t task(int32_t (*f)(void *), int pri, const char *name)
{
	struct mv_spawn sp = { sizeof sp, f, 0, 2048, pri, { 0 }, name };
	return mv_task_spawn(&sp);
}

static struct { uint32_t id; uint64_t us; } cs[48];
static int ncs;
static void cpu_snap(void)              /* every task's CPU now */
{
	uint32_t ids[48];
	int32_t n = mv_task_list(ids, 48);
	ncs = 0;
	for (int k = 0; k < n && k < 48; k++) {
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info((mv_tid_t)ids[k], &ti) == 0) { cs[ncs].id = ids[k]; cs[ncs].us = ti.cpu_us; ncs++; }
	}
}
static void cpu_report(const char *kind, uint64_t ms)   /* the tasks that took over 5 % of the phase since cpu_snap */
{
	uint32_t ids[48];
	int32_t n = mv_task_list(ids, 48);
	for (int k = 0; k < n && k < 48; k++) {
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info((mv_tid_t)ids[k], &ti)) continue;
		uint64_t was = 0;
		for (int j = 0; j < ncs; j++) if (cs[j].id == ids[k]) was = cs[j].us;
		uint64_t d = ti.cpu_us - was;
		if (d * 20 > ms * 1000) say("B2CPU %-4s %-24s pri %4d  %6lu ms %3lu %%\n", kind, ti.name, ti.priority, (unsigned long)(d / 1000), (unsigned long)(d / 10 / ms));
	}
}
static char sb[8192];
static void phase_report(const char *kind, const char *ph, uint64_t from_ms, uint64_t to_ms)
{
	int32_t f;
	for (int k = 0; (f = mv_open("/disk/stats.txt", MV_O_RDONLY, 0)) == MV_EBUSY && k < 100; k++) quiet(5);   /* the player writes it now */
	if (f < 0) say("stats.txt: %ld\n", (long)f);
	int32_t n = f >= 0 ? mv_read(f, sb, sizeof sb - 1) : 0;
	if (f >= 0) mv_close(f);
	sb[n > 0 ? n : 0] = 0;
	unsigned long fills = 0, empty = 0, gap = 0, late = 0, mmax = 0, msum = 0, mn = 0;
	long minq = -1, lag = 0;
	for (char *ln = sb, *nl; *ln; ln = nl + 1) {
		if (!(nl = strchr(ln, '\n'))) break;
		*nl = 0;
		unsigned long ms, fi, em, g, la, mx, ma;
		long mq, lg;
		int k;
		if (sscanf(ln, "STAT %lu %d %lu %lu %ld %lu %lu %lu %lu %ld", &ms, &k, &fi, &em, &mq, &g, &la, &mx, &ma, &lg) != 10) continue;
		if (ms <= from_ms || ms > to_ms) continue;
		lag += lg;
		fills += fi; empty += em;
		if (mq >= 0 && (minq < 0 || mq < minq)) minq = mq;
		if (g > gap) gap = g;
		if (la > late) late = la;
		if (mx > mmax) mmax = mx;
		if (ma) { msum += ma; mn++; }
	}
	say("B2 %-4s %-4s %6lu %5lu %6ld %6lu %6lu %8lu %8lu %8lu %6ld\n", kind, ph, fills, empty, minq, gap, late, mmax,
	    mn ? msum / mn : 0, (unsigned long)probe_max, lag);
	char w[80];                             /* Б2.2: the bounds (the feeder at MV_PRI_AUDIO - 2) */
	snprintf(w, sizeof w, "%s %s: the voice never empty", kind, ph);
	check(w, (long)empty, 0);
	snprintf(w, sizeof w, "%s %s: queued >= 200 ms, MIDI late <= 50 ms, lag <= 100 ms", kind, ph);
	check(w, (minq < 0 || minq >= 200) && late <= 50 && lag <= 100 && fills > 0, 1);
}

static void run_kind(const char *kind, const char *file)
{
	mv_unlink("/disk/stats.txt");
	const char *av[] = { "Play.mvx", file, 0 };
	const char *env[] = { "PLAY_STATS=/disk/stats.txt", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Play.mvx", av, env, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_tid_t app = mv_exec(&x);
	int came = 0;
	for (int k = 0; k < 1500 && !(came = play_at()); k++) quiet(10);
	char w[64];
	snprintf(w, sizeof w, "%s: the player's window", kind);
	check(w, came, 1);
	if (!came) { if (app > 0) mv_task_kill(app); return; }
	quiet(2000);                            /* its start: loaded, playing */
	static const char *const ph[] = { "idle", "cpu", "drag", "disk", "apps", "busy" };
#ifdef B2_APPS_ONLY                     /* Б2.3: the profile of the program starts alone (no checks of the others) */
	for (int p = 4; p < 5; p++) {
#else
	for (int p = 0; p < 6; p++) {
#endif
		uint64_t a = mv_time_us() / 1000;
		probe_max = 0;
		if (p == 1) { spin_on = 1; task(spinner, MV_PRI_NORMAL, "spin"); }
		if (p == 3) { read_on = 1; task(reader, MV_PRI_NORMAL, "read"); }
		if (p == 2) {                   /* round by the title: 5 s, a step each 40 ms */
			play_at();
			int x0 = cx + 60, y0 = cy + 12;
			point(x0, y0, 0); point(x0, y0, 1);
			for (int k = 0; k < 125; k++) {
				int dx = (k % 50 < 25 ? k % 25 : 25 - k % 25) * 6, dy = (k % 30 < 15 ? k % 15 : 15 - k % 15) * 8;
				point(x0 + dx - 60, y0 + dy, 1);
				quiet(40);
			}
			point(x0, y0, 0);
		} else if (p == 4) {            /* one after another, 1.2 s each */
			static const char *const pr[][2] = { { "View.mvx", "/disk/Snd/pic.jpg" }, { "Paint.mvx", 0 }, { "Notepad.mvx", 0 },
			                                     { "Calc.mvx", 0 }, { "Monitor.mvx", 0 } };
			mv_tid_t got[5];
			cpu_snap();
			uint64_t c0 = mv_time_us();
			for (int k = 0; k < 5; k++) {
				char path[64];
				snprintf(path, sizeof path, "/disk/Programs/%s", pr[k][0]);
				const char *a2[] = { pr[k][0], pr[k][1], 0 };
				struct mv_exec y = { sizeof y, path, a2, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
				got[k] = mv_exec(&y);
				quiet(1200);
			}
			cpu_report(kind, (mv_time_us() - c0) / 1000);
			for (int k = 0; k < 5; k++) if (got[k] > 0) mv_task_kill(got[k]);
			quiet(500);
		} else if (p == 5) {            /* it ends itself: this task (MV_PRI_NORMAL) does not run meanwhile */
			cpu_snap();
			uint64_t c0 = mv_time_us();
			task(busy, MV_PRI_UI, "busy");
			quiet(3500);
			cpu_report(kind, (mv_time_us() - c0) / 1000);
		} else quiet(5000);
		spin_on = 0; read_on = 0;
		quiet(1100);                    /* the last second's line written */
		phase_report(kind, ph[p], a + 900, mv_time_us() / 1000 - 1000);
	}
	mv_task_kill(app);
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	quiet(300);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the snd task starts", __mv_snd_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	mv_font_open(0, 11, 0); mv_font_open(0, 11, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	task(probe, MV_PRI_AUDIO, "probe");
	say("B2 kind phase  fills empty minq_ms gap_ms late_ms mix_max_us mix_avg_us probe_us lag_ms\n");
	run_kind("mod", "Snd/long.mod");
#ifndef B2_APPS_ONLY
	run_kind("wav", "Snd/long.wav");
	run_kind("mid", "Snd/long.mid");
#endif
	probe_on = 0;
	quiet(50);
	say("B2LOAD END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_snd_quit();
	__mv_fs_quit();
	quiet(60);
	return bad;
}
