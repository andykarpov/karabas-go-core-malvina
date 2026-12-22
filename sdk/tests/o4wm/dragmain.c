/* О4.5 o4drag: the cursor (sprite 0) and dragging a window with Alt + the left button (docs/OS-PLAN.md
 * О4.5). The emulator moves the mouse one step a frame ("EMU GLIDE n dx dy buttons") and prints what each
 * latch took ("GLIDE k S0 en x y base ... W0 en x y ..."); the lines "DRAGCASE ..." printed here say
 * what each frame must show, dragcheck.py compares. With and without load: a task counting in a loop, a
 * task reading a file from /disk, a baked window drawing without a pause (wm busy with the desktop). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern hw_win_t __mv_wm_hw[8];
extern int32_t __mv_wm_pointer[2];
extern mv_surface_t *__mv_wm_desk;
static int bad;
static void say(const char *f, ...)
{
	char b[200];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-56s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
#define emu say
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static struct k_input *in(void) { return K_PUB->input; }

/* a program with a window: logs its events, does what it is told */
enum { C_CURSOR = 1, C_IMAGE, C_SPRITE, C_SPIN, C_SPRGET, C_BADIMG, C_BADSPR };
struct cli {
	int32_t x, y, w, h;
	uint32_t colour;
	volatile int ready, cmd, stop;
	int32_t ca, cb, cc;
	volatile int32_t res;
	volatile int n;
	struct { uint8_t type; int16_t x, y; } log[64];
	mv_tid_t t;
	mv_surface_t *img;
};
static int32_t client(void *arg)
{
	struct cli *c = arg;
	struct mv_win_new nw = { sizeof nw, "c", c->x, c->y, c->w, c->h, MV_WIN_SHADOW | MV_WIN_HIDDEN, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&nw);
	if (!w) { c->ready = -1; return 1; }
	mv_surface_t *s = mv_win_surface(w);
	mv_fill(s, 0, c->colour);
	mv_sync();
	mv_win_show(w, 2);
	c->ready = 1;
	struct mv_event e = { sizeof e };
	for (;;) {
		if (mv_event(&e, 2000) == 1 && c->n < 64) { c->log[c->n].type = (uint8_t)e.type; c->log[c->n].x = (int16_t)e.x; c->log[c->n].y = (int16_t)e.y; c->n++; }
		if (!c->cmd) continue;
		switch (c->cmd) {
		case C_CURSOR: c->res = mv_win_cursor(w, (uint32_t)c->ca); break;
		case C_IMAGE: {                 /* a 32 x 32 ARGB4444 cursor of its own, freed at once */
			mv_surface_t *im = mv_surface_new(32, 32, MV_FMT_ARGB4444, MV_SURF_CLEAR);
			uint16_t px[32];
			for (int y = 0; y < 32; y++) {
				for (int x = 0; x < 32; x++) px[x] = (x < 12 && y < 12) ? 0xFF00 : 0;
				mv_put(im, 0, y, px, 32, 1, 64, MV_FMT_ARGB4444);
			}
			c->res = mv_win_cursor_image(w, c->ca ? im : 0, c->ca, c->cb);
			mv_surface_free(im);
			break;
		}
		case C_SPRGET: c->res = mv_sprite_get(); break;
		case C_BADIMG: case C_BADSPR: {   /* an RGB565 surface where ARGB4444 32 x 32 is asked */
			mv_surface_t *bad = mv_surface_new(32, 32, MV_FMT_RGB565, MV_SURF_CLEAR);
			c->res = c->cmd == C_BADIMG ? mv_win_cursor_image(w, bad, 1, 1) : mv_sprite_set(c->ca, bad, 0, 0, 1);
			mv_surface_free(bad);
			break;
		}
		case C_SPRITE: {
			if (!c->img) {
				c->img = mv_surface_new(32, 32, MV_FMT_ARGB4444, MV_SURF_CLEAR);
				uint16_t px[32];
				for (int x = 0; x < 32; x++) px[x] = 0xF0F0;
				for (int y = 0; y < 32; y++) mv_put(c->img, 0, y, px, 32, 1, 64, MV_FMT_ARGB4444);
			}
			c->res = mv_sprite_set(c->ca, c->img, c->cb, c->cc, 1);
			break;
		}
		case C_SPIN: {                  /* draws and updates without a pause until told to stop */
			int k = 0;
			while (!c->stop) {
				mv_fill(s, &(mv_rect_t){ 10, 10, 60, 60 }, (k++ & 1) ? 0xFFFF0000u : 0xFF0000FFu);
				mv_sync();
				mv_win_update(w, &(mv_rect_t){ 10, 10, 60, 60 });
			}
			c->res = k;
			break;
		}
		}
		c->cmd = 0;
	}
	return 0;
}
static void start(struct cli *c)
{
	struct mv_spawn sp = { sizeof sp, client, c, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "client" };
	c->t = mv_task_spawn(&sp);
	while (!c->ready) quiet(1);
	quiet(60);
}
static int32_t cmd(struct cli *c, int what, int32_t a, int32_t b, int32_t cc)
{
	c->ca = a; c->cb = b; c->cc = cc; c->cmd = what;
	while (c->cmd) quiet(1);
	return c->res;
}
static int count(struct cli *c, int from, int type)
{
	int k = 0;
	for (int i = from; i < c->n; i++) k += c->log[i].type == type;
	return k;
}

/* the pointer to (x, y) at once (one EMU MOUSE line) */
static void point(int x, int y, int buttons)
{
	emu("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
/* n frames of motion (dx, dy) with the buttons; what each frame must show: the cursor at the pointer less
 * the hot spot (hx, hy; hx < 0: no cursor) with shape sh's picture (-1: not one of the 7), layer l at (lx, ly)
 * plus the motion (l = 9: any layer; -1: none); late: so from some frame on (printed), not from the first.
 * wait 0: returns at once (the caller waits) */
static void glide_x(const char *name, int n, int dx, int dy, int buttons, int hx, int hy, int sh, int l, int lx, int ly, int late, int wait)
{
	int px = (int)__mv_wm_pointer[0], py = (int)__mv_wm_pointer[1];
	say("DRAGCASE %s %d %d %d %d %d %d %d %d %d %d %d %d\n", name, px, py, dx, dy, n, hx, hy, sh, l, lx, ly, late);
	emu("EMU GLIDE %d %d %d %d\n", n, dx, dy, buttons);
	if (wait) quiet(n * 17 + 120);
}
static void glide(const char *name, int n, int dx, int dy, int buttons, int hx, int hy, int sh, int l, int lx, int ly)
{
	glide_x(name, n, dx, dy, buttons, hx, hy, sh, l, lx, ly, 0, 1);
}

/* loads */
static volatile int stop_loads, busy_n, reads_n;
static int32_t busy(void *a) { (void)a; while (!stop_loads) busy_n++; return 0; }
static int32_t reader(void *a)
{
	(void)a;
	static char buf[4096];
	while (!stop_loads) {
		int32_t fd = mv_open("/disk/winprog.mvx", MV_O_RDONLY, 0);
		if (fd < 0) { mv_sleep_us(10000); continue; }
		while (mv_read(fd, buf, sizeof buf) > 0) reads_n++;
		mv_close(fd);
	}
	return 0;
}
static void spawn(int32_t (*f)(void *), const char *name)
{
	struct mv_spawn sp = { sizeof sp, f, 0, 0, MV_PRI_NORMAL, { 1, 0, 0 }, name };
	mv_task_spawn(&sp);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(60);
	check("the cursor on: the arrow (record 0)", in()->cur, (long)0x80000000u);
	say("CURSORS");
	for (int k = 0; k < 7; k++) say(" %06lX", (unsigned long)in()->ctab[k].base);
	say("\n");

	/* the cursor alone, then at the edge */
	glide("free", 40, 3, 1, 0, 1, 1, MV_CURSOR_ARROW, -1, 0, 0);
	point(700, 500, 0);
	glide("edge", 20, 20, 12, 0, 1, 1, MV_CURSOR_ARROW, -1, 0, 0);
	check("  the pointer stopped at the edge (wm sees it too)", __mv_wm_pointer[0] == 799 && __mv_wm_pointer[1] == 599, 1);

	/* windows: B is baked under A (focused, on a layer) */
	static struct cli B = { 420, 260, 300, 220, 0xFFE0D8C8u }, A = { 100, 100, 260, 180, 0xFFE8ECF0u }, C = { 600, 40, 120, 80, 0xFFC8E0D0u };
	start(&B);
	start(&A);
	point(200, 180, 0);
	glide("over A: the arrow", 3, 1, 0, 0, 1, 1, MV_CURSOR_ARROW, -1, 0, 0);
	check("A's shape TEXT", cmd(&A, C_CURSOR, MV_CURSOR_TEXT, 0, 0), 0);
	glide("over A: TEXT", 3, 1, 0, 0, 16, 16, MV_CURSOR_TEXT, -1, 0, 0);
	check("  a shape it has not: MV_EINVAL", cmd(&A, C_CURSOR, MV_CURSOR_BUSY + 1, 0, 0), MV_EINVAL);
	check("  BUSY (OS-API 99): a program's too", cmd(&A, C_CURSOR, MV_CURSOR_BUSY, 0, 0), 0);
	check("  back to TEXT", cmd(&A, C_CURSOR, MV_CURSOR_TEXT, 0, 0), 0);
	check("  an image not ARGB4444 32 x 32: MV_EINVAL", cmd(&A, C_BADIMG, 0, 0, 0), MV_EINVAL);
	check("A's own image, hot spot (5, 7)", cmd(&A, C_IMAGE, 5, 7, 0), 0);
	glide("over A: its own image", 3, 1, 0, 0, 5, 7, -1, -1, 0, 0);
	cmd(&A, C_IMAGE, 0, 0, 0);
	check("A's shape NONE", cmd(&A, C_CURSOR, MV_CURSOR_NONE, 0, 0), 0);
	glide("over A: none", 3, 1, 0, 0, -1, 0, 0, -1, 0, 0);
	cmd(&A, C_CURSOR, MV_CURSOR_ARROW, 0, 0);
	point(380, 50, 0);
	glide("over the desktop: the arrow", 3, 1, 0, 0, 1, 1, MV_CURSOR_ARROW, -1, 0, 0);

	/* drag A with Alt + the left button; the press first, then the motion */
	for (int load = 0; load < 2; load++) {
		if (load) {
			stop_loads = 0;
			spawn(busy, "busy");
			spawn(reader, "reader");
			B.stop = 0; B.cmd = C_SPIN;
			quiet(300);
		}
		int ax = 100 + load * 60, ay = 100 + load * 40;   /* where A is now */
		point(ax + 50, ay + 40, 0);
		int n0 = A.n;
		emu("EMU KEYS 226\n");          /* the left Alt held */
		quiet(40);
		point(ax + 50, ay + 40, 1);
		for (int k = 0; k < 500 && !(in()->drag & 0x80000000u); k++) quiet(1);
		check(load ? "loaded: Alt + the press: the drag is the interrupt's" : "Alt + the press: the drag is the interrupt's", (in()->drag >> 31) & 1, 1);
		if (!load) emu("EMU SHOTS 1 look\n");   /* a look at the cursor over the dragged window (drag.sh keeps it) */
		if (load) glide("drag loaded", 40, -3, -2, 1, 16, 16, MV_CURSOR_MOVE, 0, ax, ay);
		else {                          /* a window opens in the middle: A keeps a layer (now 1), still dragged */
			glide_x("drag, a window opens", 40, 3, 2, 1, 16, 16, MV_CURSOR_MOVE, 9, ax, ay, 0, 0);
			quiet(10 * 17);
			start(&C);
			uint32_t f1 = SYS_FRAME;
			for (int k = 1; k < 4; k++) {   /* closed and open again, at other places of the frame: each time A changes its layer */
				mv_task_kill(C.t);
				while (__mv_alive(C.t)) quiet(1);
				quiet(30 + 5 * k);
				C.ready = 0;
				start(&C);
			}
			f1 = SYS_FRAME - f1;
			quiet(40 * 17 + 120 - 10 * 17);
			check("  C opened four times within the drag", f1 < 28, 1);
			check("  the window opened while dragging: on layer 0, A on 1 (the drag's)", __mv_wm_hw[0].x == C.x && ((in()->drag >> 24) & 7) == 1, 1);
		}
		emu("EMU MOUSE 0 0 0 0\n");
		emu("EMU KEYS 226u\n");
		quiet(100);
		int fx = ax + 40 * (load ? -3 : 3), fy = ay + 40 * (load ? -2 : 2);
		check("  released: the drag off", in()->drag, 0);
		int on = 0;
		for (int k = 0; k < 7; k++) on |= (__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].x == fx && __mv_wm_hw[k].y == fy;
		if (!load) {                    /* C has the focus: A, dragged no more, is baked where it was left */
			uint16_t p = 0;
			mv_get(__mv_wm_desk, &(mv_rect_t){ (int16_t)(fx + 5), (int16_t)(fy + 5), 1, 1 }, &p, 2);
			on = p == 0xEF7E && !(in()->drag >> 31);   /* 0xE8ECF0 in RGB565 */
		}
		check(load ? "  A's layer stays where the drag left it" : "  A baked where the drag left it (C focused)", on, 1);
		for (int k = 0; k < 200 && count(&A, n0, MV_EV_MOVE) < 1; k++) quiet(1);
		quiet(30);
		check("  A told once: MV_EV_MOVE", count(&A, n0, MV_EV_MOVE), 1);
		int i;
		for (i = n0; i < A.n && A.log[i].type != MV_EV_MOVE; i++) {}
		check("    at the place", i < A.n && A.log[i].x == fx && A.log[i].y == fy, 1);
		check("  no mouse events to A while dragged", count(&A, n0, MV_EV_MOUSE_MOVE) + count(&A, n0, MV_EV_BUTTON_DOWN) + count(&A, n0, MV_EV_BUTTON_UP), 0);
		if (load) {
			B.stop = 1;
			while (B.cmd) quiet(1);
			stop_loads = 1;
			quiet(100);
			say("load: the busy task counted %d, the reader read %d blocks, B drew %d times\n", busy_n, reads_n, (int)B.res);
			check("  the loads ran", busy_n > 1000 && reads_n > 10 && B.res > 5, 1);
		}
		/* the next round's A: 60, 40 further from where this one began */
		emu("EMU KEYS 226\n");
		quiet(40);
		point(fx + 50, fy + 40, 1);
		for (int k = 0; k < 500 && !(in()->drag & 0x80000000u); k++) quiet(1);
		emu("EMU MOUSE %d %d 1 0\n", 100 + (load + 1) * 60 - fx, 100 + (load + 1) * 40 - fy);
		quiet(60);
		emu("EMU MOUSE 0 0 0 0\n");
		emu("EMU KEYS 226u\n");
		quiet(100);
	}

	/* B (baked) dragged from the press on, with the loads and A drawing (baked once B has the focus): the
	 * press goes through wm (the raise, the desktop drawn again), then the interrupt has it */
	stop_loads = 0;
	busy_n = reads_n = 0;
	spawn(busy, "busy");
	spawn(reader, "reader");
	A.stop = 0; A.cmd = C_SPIN;
	quiet(300);
	point(600, 400, 0);
	emu("EMU KEYS 226\n");
	quiet(40);
	glide_x("drag from the press, loaded", 60, 2, 1, 1, 16, 16, MV_CURSOR_MOVE, 9, 420 - 2, 260 - 1, 1, 1);
	emu("EMU MOUSE 0 0 0 0\n");
	emu("EMU KEYS 226u\n");
	quiet(100);
	A.stop = 1;
	while (A.cmd) quiet(1);
	stop_loads = 1;
	quiet(100);
	/* the first step came with the press: B follows from the second */
	check("  B where the drag left it", in()->drag == 0 && __mv_wm_hw[0].x == 420 + 118 && __mv_wm_hw[0].y == 260 + 59, 1);
	check("  the loads ran", busy_n > 1000 && reads_n > 10 && A.res > 3, 1);

	/* the sprites 1 .. 3: a program's; freed when it ends */
	struct mv_screen_info si = { sizeof si };
	mv_screen_info(&si);
	check("sprites: 4, 3 free", si.sprites == 4 && si.sprites_free == 3, 1);
	check("A takes sprite 1", cmd(&A, C_SPRGET, 0, 0, 0), 1);
	check("  2", cmd(&A, C_SPRGET, 0, 0, 0), 2);
	check("  3", cmd(&A, C_SPRGET, 0, 0, 0), 3);
	check("  a 4th: MV_EBUSY", cmd(&A, C_SPRGET, 0, 0, 0), MV_EBUSY);
	check("  sprite 2 shown at (10, 20)", cmd(&A, C_SPRITE, 2, 10, 20), 0);
	check("  a picture not ARGB4444 32 x 32: MV_EINVAL", cmd(&A, C_BADSPR, 2, 0, 0), MV_EINVAL);
	check("  a sprite of another program: MV_EINVAL", mv_sprite_set(2, 0, 0, 0, 0), MV_EINVAL);
	say("SPRITECASE on 2 10 20\n");
	glide("sprite", 2, 0, 0, 0, 1, 1, MV_CURSOR_ARROW, -1, 0, 0);
	mv_task_kill(A.t);
	while (__mv_alive(A.t)) quiet(1);
	quiet(60);
	mv_screen_info(&si);
	check("A ended: its sprites free", si.sprites_free, 3);
	say("SPRITECASE off 2\n");
	glide("sprite gone", 2, 0, 0, 0, 1, 1, MV_CURSOR_ARROW, -1, 0, 0);

	/* the cost of VBL */
	uint32_t i0 = K_PUB->irqs, u0 = K_PUB->irq_us, f0 = SYS_FRAME;
	quiet(1000);
	uint32_t v0 = in()->vbls, vu0 = in()->vbl_us;
	quiet(1000);
	say("cost: interrupts of an idle second: %lu us a frame (%lu interrupts); the VBL handler %lu us a frame\n",
	    (unsigned long)((K_PUB->irq_us - u0) / (SYS_FRAME - f0)), (unsigned long)(K_PUB->irqs - i0),
	    (unsigned long)((in()->vbl_us - vu0) / (in()->vbls - v0)));

	check("every VBL handler of the test (loads too) ended in the blanking", in()->vbl_late, 0);
	say("cost: %lu VBL handlers, the latest ended on line %u (the blanking: lines 600..627)\n", (unsigned long)in()->vbls, in()->vbl_line_max);

	mv_task_kill(B.t); mv_task_kill(C.t);
	while (__mv_alive(B.t) || __mv_alive(C.t)) quiet(1);
	say("O4DRAG END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
