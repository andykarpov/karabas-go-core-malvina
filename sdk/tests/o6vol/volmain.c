/* О6.2 o6vol: mv_volume_watch (dos slot 28, OS-API 61) and SD2's icon on the desktop, in the emulator:
 * --disk font.img --disk-alt fontb.img --sd2 none --sd2-alt sd2a.img (tests/o6vol/run.sh). Watchers are processes
 * of their own (as "Файлы"): a port, a subscription, the messages logged and freed. A card in / out, the image
 * swapped: each watcher gets one message (its type, the volume) with no fs request made meanwhile (fs looks in its
 * idle time); the desktop shows SD2's icon with a card and not without (volcheck.py: pixel by pixel). Stop (p NULL),
 * the same port again (its type changed), a port deleted, a bad port, 8 at most; watchers killed and 10 "openings"
 * in a row (each subscribes, then killed): their places come back; a change after a killed watcher; memory back. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int __mv_wm_no_cursor;
extern int32_t __mv_wm_clock_delta;
extern volatile uint32_t __mv_fs_media;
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
#define NW 12
enum { W_RUN = 0, W_STOP, W_DELPORT, W_REWATCH };
static struct wst {
	volatile int ready, cmd, done;
	volatile int32_t res;           /* mv_volume_watch's at the start / of the command */
	volatile int n;                 /* messages got */
	volatile uint32_t type, volume, size, owner_ok;
	mv_tid_t tid;
	uint32_t pad;                   /* bytes taken before the port: each "opening" has its port elsewhere */
} ws[NW];
static int32_t watcher(void *arg)
{
	struct wst *w = &ws[(int)(intptr_t)arg];
	void *pad = w->pad ? mv_alloc(w->pad, 0) : 0;
	mv_port_t *p = mv_port_create(0);
	(void)pad;
	w->res = p ? mv_volume_watch(p, 0x600 + (uint32_t)(w - ws)) : MV_ENOMEM;
	w->ready = 1;
	for (;;) {
		struct mv_volume_msg *m = p ? (struct mv_volume_msg *)mv_msg_wait(p, 20000) : 0;
		if (m) {
			w->n++; w->type = m->m.type; w->volume = m->volume; w->size = m->m.size;
			mv_free(m);
		}
		if (!w->cmd) { if (!p) quiet(20); continue; }
		if (w->cmd == W_STOP) w->res = mv_volume_watch(0, 0);
		else if (w->cmd == W_DELPORT) { mv_port_delete(p); p = 0; w->res = 0; }
		else if (w->cmd == W_REWATCH) w->res = mv_volume_watch(p, 0x700);
		w->cmd = 0;
		w->done = 1;
	}
	return 0;
}
static int32_t spawn_pad(int k, uint32_t pad)
{
	memset((void *)&ws[k], 0, sizeof ws[k]);
	ws[k].pad = pad;
	struct mv_spawn sp = { sizeof sp, watcher, (void *)(intptr_t)k, 4096, MV_PRI_NORMAL, { 1, 0, 0 }, "watcher" };   /* a process of its own */
	ws[k].tid = mv_task_spawn(&sp);
	for (int j = 0; j < 300 && !ws[k].ready; j++) quiet(5);
	return ws[k].ready ? ws[k].res : -999;
}
static int32_t spawn(int k) { return spawn_pad(k, 0); }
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
static int got(int k) { return ws[k].n - counts[k]; }

/* a medium changes; fs is asked nothing: it sees it in its idle time (300 ms) */
static uint64_t media(const char *what)
{
	mark();
	uint64_t t0 = mv_time_us();
	say("EMU MEDIA %s\n", what);
	for (int j = 0; j < 200 && !got(0) && !got(1); j++) quiet(5);
	uint64_t dt = mv_time_us() - t0;
	quiet(150);                             /* the others' and wm's too */
	return dt;
}
static void shot(const char *name)
{
	quiet(150);
	say("VOLSHOT %s %d\n", name, (int)(__mv_fs_media >> 1 & 1));
	say("EMU SHOTS 1 %s\n", name);
	quiet(100);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD); mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	uint32_t m0 = sram_free();
	check("no card in SD2: fs says so (no SD2 bit)", __mv_fs_media >> 1 & 1, 0);
	shot("v1");

	check("watcher 0 subscribes", spawn(0), 0);
	check("watcher 1 subscribes", spawn(1), 0);
	uint64_t dt = media("sd2 swap");
	say("cost: a card in: the first watcher told after %lu ms (fs idle)\n", (unsigned long)(dt / 1000));
	check("a card in: watcher 0 told once", got(0), 1);
	check("  its type, the volume 2 (SD2), the size", ws[0].type == 0x600 && ws[0].volume == 2 && ws[0].size == sizeof(struct mv_volume_msg), 1);
	check("  watcher 1 told once, its type", got(1) == 1 && ws[1].type == 0x601 && ws[1].volume == 2, 1);
	check("  within a second, no request made", dt < 1000000, 1);
	check("  fs: SD2 has a medium", __mv_fs_media >> 1 & 1, 1);
	shot("v2");
	media("sd2 eject");
	check("the card out: each told once more (volume 2)", got(0) == 1 && got(1) == 1 && ws[0].volume == 2, 1);
	shot("v3");
	media("disk swap");
	check("the image swapped: volume 1", got(0) == 1 && ws[0].volume == 1 && got(1) == 1 && ws[1].volume == 1, 1);
	media("disk swap");
	check("  back", got(0) == 1 && ws[0].volume == 1, 1);

	wcmd(0, W_STOP);
	check("watcher 0 stops (p NULL)", ws[0].res, 0);
	wcmd(1, W_REWATCH);
	check("watcher 1: its port again, another type", ws[1].res, 0);
	media("sd2 insert");
	check("  a card in: watcher 0 nothing; watcher 1 once, the new type", got(0) == 0 && got(1) == 1 && ws[1].type == 0x700, 1);

	/* 8 at most: 1 (and 0 again) + 6 more */
	kill(0);
	check("watcher 0 killed, a new one subscribes", spawn(0), 0);
	int ok = 0;
	for (int k = 2; k < 8; k++) ok += spawn(k) == 0;
	check("6 more: 8 in all", ok, 6);
	check("a 9th: MV_EBUSY", spawn(8), MV_EBUSY);
	kill(8);
	{
		mv_port_t *p = mv_port_create(0);
		mv_port_delete(p);
		check("a port not there: MV_EINVAL", mv_volume_watch(p, 1), MV_EINVAL);
	}
	for (int k = 2; k < 8; k++) kill(k);
	media("sd2 eject");
	check("6 killed, then a change: the two left told, nothing breaks", got(0) == 1 && got(1) == 1, 1);
	int opened = 0;
	void *hold[10][4];
	for (int r = 0; r < 10; r++) {          /* "Файлы" opened and closed 10 times */
		opened += spawn_pad(2 + r % 6, 512u * (uint32_t)(r + 1)) == 0;
		kill(2 + r % 6);
		for (int j = 0; j < 4; j++) hold[r][j] = mv_alloc(48, 0);   /* the next one's port elsewhere: a new address each time */
	}
	check("10 openings in a row, each killed: each subscribed", opened, 10);
	ok = 0;
	for (int k = 2; k < 8; k++) ok += spawn(k) == 0;
	check("  then 6 at once again: the places came back", ok, 6);
	for (int r = 0; r < 10; r++) for (int j = 0; j < 4; j++) mv_free(hold[r][j]);
	for (int k = 2; k < 8; k++) kill(k);
	wcmd(1, W_DELPORT);
	media("sd2 insert");
	check("watcher 1's port deleted: a change, watcher 0 told", got(0), 1);
	shot("v4");
	kill(0);
	kill(1);
	media("sd2 eject");
	check("all gone: a change, nothing breaks; no SD2", __mv_fs_media >> 1 & 1, 0);
	quiet(300);
	check("the memory back (the watchers' processes, the messages)", sram_free(), m0);

	say("O6VOL END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
