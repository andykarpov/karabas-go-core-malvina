/* Б1.2 b1watch: mv_dir_watch (dos slot 40, correction 71) in the emulator (tests/b1watch/run.sh). Watchers are processes
 * of their own (as "Файлы"): a port, a folder, the messages counted (and freed, or left unread to see the bound). The
 * test process changes /ram/w and /disk: each kind of change (made, written and closed, removed, renamed both ways,
 * times, attributes, a folder made / removed) tells the folder's watcher once; a read tells nothing; the parent folder is
 * not told of its child's entries; the watcher's own changes are not told to it; the folder removed / renamed: gone = 1;
 * an unread message: no second one (1000 changes, one message), the next change after it is taken: one more; stop, the
 * folder changed by a second call, a port deleted, a watcher killed: its place back; 16 at most; the errors; memory back. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "../kernel/kernel.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
static int bad;
static void say(const char *f, ...)
{
	char b[300];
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
static uint32_t sram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.sram_free; }

/* ---------------------------------------------------------------- the watchers */
#define NW 4
enum { W_RUN = 0, W_STOP, W_DELPORT, W_REWATCH, W_HOLD, W_DRAIN };
static struct wst {
	volatile int ready, cmd, done, hold;
	volatile int32_t res;           /* mv_dir_watch's at the start / of the command */
	volatile int n, gone;           /* messages got; with gone = 1 */
	volatile uint32_t type, size;
	const char *dir, *dir2;
	mv_tid_t tid;
} ws[NW];
static int32_t watcher(void *arg)
{
	struct wst *w = &ws[(int)(intptr_t)arg];
	mv_port_t *p = mv_port_create(0);
	w->res = p ? mv_dir_watch(p, 0x900 + (uint32_t)(w - ws), w->dir) : MV_ENOMEM;
	w->ready = 1;
	for (;;) {
		struct mv_dir_msg *m = p && !w->hold ? (struct mv_dir_msg *)mv_msg_wait(p, 10000) : 0;
		if (m) {
			w->n++; w->gone += m->gone != 0; w->type = m->m.type; w->size = m->m.size;
			mv_free(m);
		}
		if (!w->cmd) { if (!p || w->hold) quiet(10); continue; }
		if (w->cmd == W_STOP) w->res = mv_dir_watch(p, 0, 0);
		else if (w->cmd == W_DELPORT) { mv_port_delete(p); p = 0; w->res = 0; }
		else if (w->cmd == W_REWATCH) w->res = mv_dir_watch(p, 0x950, w->dir2);
		else if (w->cmd == W_HOLD) { w->hold = 1; w->res = 0; }
		else if (w->cmd == W_DRAIN) { w->hold = 0; w->res = 0; }
		w->cmd = 0;
		w->done = 1;
	}
	return 0;
}
static int32_t spawn(int k, const char *dir)
{
	memset((void *)&ws[k], 0, sizeof ws[k]);
	ws[k].dir = dir;
	struct mv_spawn sp = { sizeof sp, watcher, (void *)(intptr_t)k, 4096, MV_PRI_NORMAL, { 1, 0, 0 }, "watcher" };   /* a process of its own */
	ws[k].tid = mv_task_spawn(&sp);
	for (int j = 0; j < 300 && !ws[k].ready; j++) quiet(5);
	return ws[k].ready ? ws[k].res : -999;
}
static void wcmd(int k, int c)
{
	ws[k].done = 0; ws[k].cmd = c;
	for (int j = 0; j < 300 && !ws[k].done; j++) quiet(5);
}
static void kill(int k)
{
	mv_task_kill(ws[k].tid);
	for (int j = 0; j < 300 && __mv_alive(ws[k].tid); j++) quiet(5);
}
static int counts[NW];
static void mark(void) { for (int k = 0; k < NW; k++) counts[k] = ws[k].n; }
static int got(int k) { quiet(60); return ws[k].n - counts[k]; }   /* the watchers take theirs meanwhile */

static int put(const char *p, const char *t, uint32_t flags)
{
	int32_t fd = mv_open(p, flags, 0644);
	if (fd < 0) return fd;
	int32_t n = t ? mv_write(fd, t, (uint32_t)strlen(t)) : 0;
	mv_close(fd);
	return n < 0 ? n : 0;
}
static int made(const char *p, const char *t) { return put(p, t, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC); }

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	quiet(40);
	check("/ram/w made", mv_mkdir("/ram/w", 0755), 0);
	check("/ram/w/d made", mv_mkdir("/ram/w/d", 0755), 0);
	check("/ram/w/old.txt made", made("/ram/w/old.txt", "old"), 0);
	check("/ram/u made (not watched)", mv_mkdir("/ram/u", 0755), 0);
	uint32_t m0 = sram_free();

	/* the errors */
	{
		mv_port_t *p = mv_port_create(0);
		check("not there: MV_ENOENT", mv_dir_watch(p, 1, "/ram/none"), MV_ENOENT);
		check("a file: MV_ENOTDIR", mv_dir_watch(p, 1, "/ram/w/old.txt"), MV_ENOTDIR);
		check("\"/\" (the volumes: mv_volume_watch): MV_EINVAL", mv_dir_watch(p, 1, "/"), MV_EINVAL);
		check("stop with none: 0", mv_dir_watch(p, 1, 0), 0);
		mv_port_delete(p);
		check("a port not there: MV_EINVAL", mv_dir_watch(p, 1, "/ram/w"), MV_EINVAL);
		check("no port: MV_EINVAL", mv_dir_watch(0, 1, "/ram/w"), MV_EINVAL);
	}

	check("watcher 0 on /ram/w", spawn(0, "/ram/w"), 0);
	check("watcher 1 on /ram (the parent)", spawn(1, "/ram"), 0);
	check("watcher 2 on /ram/W/d/ (inside; another case, a slash)", spawn(2, "/ram/W/d/"), 0);
	check("watcher 3 on /disk (a volume's root)", spawn(3, "/disk"), 0);

	mark();
	check("a file made in /ram/w", made("/ram/w/a.txt", "abc"), 0);
	int n0 = got(0);
	check("  watcher 0 told (once or twice: made, closed)", n0 >= 1 && n0 <= 2, 1);
	check("  its type, its size", ws[0].type == 0x900 && ws[0].size == sizeof(struct mv_dir_msg), 1);
	check("  not gone", ws[0].gone, 0);
	check("  /ram (the parent) not told", got(1), 0);
	check("  /ram/w/d, /disk not told", got(2) + got(3), 0);
	mark();
	check("read and closed", put("/ram/w/a.txt", 0, MV_O_RDONLY), 0);
	check("  nothing told", got(0), 0);
	mark();
	check("written (no truncation) and closed", put("/ram/w/a.txt", "x", MV_O_WRONLY), 0);
	check("  told once", got(0), 1);
	mark();
	check("truncated at open, nothing written", put("/ram/w/a.txt", 0, MV_O_WRONLY | MV_O_TRUNC), 0);
	check("  told", got(0), 1);
	mark();
	check("times", mv_utime("/ram/w/a.txt", 1765400000LL), 0);
	check("  told", got(0), 1);
	mark();
	check("attributes (hidden)", mv_chattr("/ram/w/a.txt", 2, 0), 0);
	check("  told", got(0), 1);
	mark();
	check("renamed into /ram", mv_rename("/ram/w/a.txt", "/ram/b.txt"), 0);
	check("  /ram/w told", got(0), 1);
	check("  /ram told", got(1), 1);
	mark();
	check("removed (/ram/b.txt)", mv_unlink("/ram/b.txt"), 0);
	check("  /ram told, /ram/w not", got(1) * 10 + got(0), 10);
	mark();
	check("a folder made in /ram/w", mv_mkdir("/ram/w/e", 0755), 0);
	check("  told", got(0), 1);
	mark();
	check("a file on /disk (the root)", made("/disk/watch.txt", "w"), 0);
	int n3 = got(3);
	check("  /disk told", n3 >= 1 && n3 <= 2, 1);
	mv_unlink("/disk/watch.txt");
	quiet(60);

	/* the folder itself goes */
	mark();
	check("/ram/w/d removed", mv_rmdir("/ram/w/d"), 0);
	check("  its watcher told: gone", got(2) * 10 + ws[2].gone, 11);
	check("  /ram/w told (an entry less)", got(0), 1);
	mark();
	check("/ram/w renamed to /ram/v", mv_rename("/ram/w", "/ram/v"), 0);
	check("  its watcher told: gone", got(0) * 10 + ws[0].gone, 11);
	check("  /ram told", got(1), 1);
	check("back to /ram/w", mv_rename("/ram/v", "/ram/w"), 0);
	quiet(60);

	/* the own process's changes: not told to it */
	{
		mv_port_t *p = mv_port_create(0);
		check("this process watches /ram/w itself", mv_dir_watch(p, 0x999, "/ram/w"), 0);
		made("/ram/w/own.txt", "own");
		quiet(60);
		struct mv_msg *m = mv_msg_get(p);
		check("  its own change: no message", m != 0, 0);
		if (m) mv_free(m);
		mv_port_delete(p);
	}

	/* an unread message: no second one; taken: the next change tells again */
	uint64_t tb = mv_time_us();             /* the same, the watchers running, in a folder not watched */
	for (int k = 0; k < 1000; k++) { char nm[40]; snprintf(nm, sizeof nm, "/ram/u/f%d.txt", k % 20); made(nm, "f"); }
	say("cost: 1000 files written and closed in a folder not watched: %lu ms\n", (unsigned long)((mv_time_us() - tb) / 1000));
	for (int k = 0; k < 20; k++) { char nm[40]; snprintf(nm, sizeof nm, "/ram/u/f%d.txt", k); mv_unlink(nm); }
	mv_rmdir("/ram/u");
	wcmd(0, W_HOLD);
	mark();
	uint64_t t0 = mv_time_us();
	for (int k = 0; k < 1000; k++) {
		char nm[40];
		snprintf(nm, sizeof nm, "/ram/w/f%d.txt", k % 20);
		made(nm, "f");
	}
	say("cost: 1000 files written and closed in a watched folder: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	quiet(60);
	wcmd(0, W_DRAIN);
	check("1000 changes while unread: one message", got(0), 1);
	mark();
	made("/ram/w/f0.txt", "g");
	check("  taken: the next change tells again", got(0), 1);

	/* a second call: another folder; stop; a port deleted; killed: the places back */
	ws[0].dir2 = "/ram";
	wcmd(0, W_REWATCH);
	check("watcher 0 now on /ram", ws[0].res, 0);
	mark();
	made("/ram/w/f1.txt", "h");
	check("  /ram/w's change not told to it", got(0), 0);
	mark();
	made("/ram/c.txt", "c");
	int nr = got(0);
	check("  /ram's: told (made, closed), its new type", (nr >= 1 && nr <= 2) * 10 + (ws[0].type == 0x950), 11);
	wcmd(1, W_STOP);
	mark();
	mv_unlink("/ram/c.txt");
	check("watcher 1 stopped: not told", got(1), 0);
	check("  watcher 0 (same folder) told", got(0), 1);
	wcmd(0, W_DELPORT);
	kill(3);
	{
		mv_port_t *p[NW + 16];
		int ok = 0, busy = 0;
		for (int k = 0; k < 16; k++) {
			p[k] = mv_port_create(0);
			int32_t r = mv_dir_watch(p[k], 1, "/ram");
			ok += r == 0; busy += r == MV_EBUSY;
		}
		check("16 at most: a port deleted, one stopped, one killed: their places back", ok * 100 + busy, 15 * 100 + 1);
		for (int k = 0; k < 16; k++) mv_port_delete(p[k]);
	}
	kill(0); kill(1); kill(2);
	mv_unlink("/ram/c.txt");
	for (int k = 0; k < 20; k++) { char nm[40]; snprintf(nm, sizeof nm, "/ram/w/f%d.txt", k); mv_unlink(nm); }
	mv_unlink("/ram/w/own.txt");
	mv_rmdir("/ram/w/e");
	quiet(300);
	check("the memory back (the watchers' processes, the messages)", sram_free(), m0);

	say("B1WATCH END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
