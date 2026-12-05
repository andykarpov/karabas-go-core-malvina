/* О4.2 o4wm: the window server's thin slice (docs/OS-PLAN.md О4.2). Programs are tasks in processes of
 * their own (as mv_exec makes them). Their windows: on hardware layers in z order (what the server wrote
 * to the write-only registers, __mv_wm_hw), each with its own surface the program draws into; a window
 * belongs to its process; an ended or killed program's windows go and their video memory comes back.
 * The last scene stays on the screen for the frame by hash (run.sh). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "dos.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t *__mv_errno(void);
extern hw_win_t __mv_wm_hw[8];
extern int __mv_wm_no_cursor;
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
static uint32_t vram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.vram_free; }
static int layers_on(void) { int n = 0; for (int i = 0; i < 7; i++) n += __mv_wm_hw[i].ctrl & 1; return n; }   /* 7: the desktop */
int __mv_alive(mv_tid_t id);
static void frames(int n) { mv_sleep_us((uint32_t)n * 20000); }

/* a program: opens a window as told, draws it, says so, then does what it is told */
struct prog {
	int32_t x, y, w, h;
	uint32_t format, flags, colour;
	const char *title;
	volatile mv_win_t *win;
	volatile int32_t err, step, go;   /* go: 1 close and end, 2 end with it open, 3 stay */
	mv_win_t *other;                  /* a window of another program to try */
	volatile int32_t other_res;
	volatile int32_t cmd, ca, cb, res; /* a call on its window, done in the program */
	mv_rect_t rc;
};
enum { C_MOVE = 1, C_RESIZE, C_SHOW, C_ALPHA, C_RECT, C_SFREE };
static int32_t program(void *arg)
{
	struct prog *p = arg;
	struct mv_win_new n = { sizeof n, p->title, p->x, p->y, p->w, p->h, p->flags | MV_WIN_LAYER, p->format, 255, 0, 0 };   /* О4.4: layers, as О4.2 had them all */
	mv_win_t *w = mv_win_open(&n);
	if (!w) { p->err = *__mv_errno(); p->step = -1; return 1; }
	mv_surface_t *s = mv_win_surface(w);
	mv_fill(s, 0, p->colour);
	mv_fill(s, &(mv_rect_t){ 4, 4, (int16_t)(p->w - 8), 12 }, 0xFFFFFFFFu);
	mv_frame(s, &(mv_rect_t){ 0, 0, (int16_t)p->w, (int16_t)p->h }, 0xFF000000u);
	mv_line(s, 0, 0, p->w - 1, p->h - 1, 0xFF000000u);
	mv_sync();
	mv_win_update(w, 0);
	p->win = w;
	if (p->other) p->other_res = mv_win_move(p->other, 0, 0);
	p->step = 1;
	while (!p->go) {
		switch (p->cmd) {
		case C_MOVE: p->res = mv_win_move(w, p->ca, p->cb); break;
		case C_RESIZE: p->res = mv_win_resize(w, p->ca, p->cb); break;
		case C_SHOW: p->res = mv_win_show(w, p->ca); break;
		case C_ALPHA: p->res = mv_win_alpha(w, (uint32_t)p->ca); break;
		case C_RECT: p->res = mv_win_rect(w, &p->rc, 0); break;
		case C_SFREE: {           /* its window's surface is the server's: mv_surface_free leaves it whole */
			mv_surface_t *s2 = mv_win_surface(w);
			struct mv_surface_info in = { sizeof in };
			mv_surface_free(s2);
			mv_fill(s2, 0, 0xFF000000u | p->colour);
			p->res = mv_surface_info(s2, &in) == 0 && mv_win_surface(w) == s2;
			break;
		}
		}
		if (p->cmd) p->cmd = 0;
		mv_sleep_us(2000);
	}
	if (p->go == 1) mv_win_close(w);
	while (p->go == 3) mv_sleep_us(100000);
	return 0;
}
static int32_t call(struct prog *p, int32_t cmd, int32_t a, int32_t b)
{
	p->ca = a; p->cb = b; p->cmd = cmd;
	while (p->cmd) mv_sleep_us(2000);
	return p->res;
}
static mv_tid_t start(struct prog *p)
{
	struct mv_spawn sp = { sizeof sp, program, p, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "prog" };   /* a process of its own */
	mv_tid_t t = mv_task_spawn(&sp);
	while (!p->step) mv_sleep_us(2000);
	return t;
}
static void end(struct prog *p, mv_tid_t t, int how)
{
	p->go = how;
	while (__mv_alive(t)) mv_sleep_us(2000);
}

/* a program killed at some point of opening / drawing / closing windows */
static volatile uint32_t churn_steps;
static int32_t churn(void *arg)
{
	(void)arg;
	for (uint32_t k = 0;; k++) {
		struct mv_win_new n = { sizeof n, "churn", (int32_t)(k % 300), 50, 120 + (int32_t)(k % 5) * 8, 90, 0, MV_FMT_RGB565, 255, 0, 0 };
		mv_win_t *a = mv_win_open(&n), *b = mv_win_open(&n);
		if (a) mv_fill(mv_win_surface(a), 0, 0xFF884422u);
		if (b) mv_win_resize(b, 60, 40 + (int32_t)(k & 7));
		if (a) mv_win_move(a, 10, 20);
		if (b && (k & 1)) mv_win_close(b);
		if (a) mv_win_close(a);
		churn_steps++;
	}
	return 0;
}


int32_t k_init_task(void *arg)
{
	(void)arg;
	__mv_wm_no_cursor = 1;          /* the frame by hash: without the cursor (o4drag has it) */
	check("the wm task starts", __mv_wm_start(), 0);
	uint32_t v0 = vram_free();      /* the desktop's two buffers taken */
	check("the desktop on layer 7: 800 x 600, opaque", __mv_wm_hw[7].ctrl == (1 | WIN_ALPHA(255)) && __mv_wm_hw[7].w == 800 && __mv_wm_hw[7].h == 600, 1);
	struct mv_screen_info si = { sizeof si };
	mv_screen_info(&si);
	check("screen: 800 x 600, 8 layers, 6 free (one the menus', one the desktop's)", si.w == 800 && si.h == 600 && si.layers == 8 && si.layers_free == 6, 1);
	check("no window: no layer on", layers_on(), 0);

	/* two programs, overlapping windows */
	static struct prog A = { 60, 50, 300, 200, MV_FMT_RGB565, 0, 0xFF2060C0u, "A" };
	static struct prog B = { 250, 150, 320, 220, MV_FMT_RGB565, MV_WIN_SHADOW, 0xFFC06020u, "B" };
	mv_tid_t ta = start(&A), tb = start(&B);
	check("A and B open their windows", A.step == 1 && B.step == 1, 1);
	mv_surface_t *sa = mv_win_surface((mv_win_t *)A.win);
	check("A's window is not mine (another process)", sa == 0, 1);
	check("two layers on", layers_on(), 2);
	check("layer 0 (top): B, the newest", __mv_wm_hw[0].x == 250 && __mv_wm_hw[0].y == 150 && __mv_wm_hw[0].w == 320, 1);
	check("  with its shadow", (__mv_wm_hw[0].ctrl & WIN_SHADOW) != 0, 1);
	check("layer 1: A", __mv_wm_hw[1].x == 60 && __mv_wm_hw[1].h == 200 && !(__mv_wm_hw[1].ctrl & WIN_SHADOW), 1);
	check("  stride: 300 pixels, 600 bytes", __mv_wm_hw[1].stride, 600);
	check("  opaque RGB565", __mv_wm_hw[1].ctrl, 1 | WIN_ALPHA(255));
	check("video memory taken: the two surfaces", v0 - vram_free(), 600 * 200 + 640 * 220);

	/* A's calls on its window */
	check("A moves its window", call(&A, C_MOVE, 70, 55), 0);
	check("  the layer moved", __mv_wm_hw[1].x == 70 && __mv_wm_hw[1].y == 55, 1);
	check("  mv_win_rect says so", call(&A, C_RECT, 0, 0) == 0 && A.rc.x == 70 && A.rc.y == 55 && A.rc.w == 300 && A.rc.h == 200, 1);
	check("A resizes it to 200 x 100", call(&A, C_RESIZE, 200, 100), 0);
	check("  the layer: 200 x 100, stride 400", __mv_wm_hw[1].w == 200 && __mv_wm_hw[1].h == 100 && __mv_wm_hw[1].stride == 400, 1);
	frames(3);
	check("  the old surface's video memory back", v0 - vram_free(), 400 * 100 + 640 * 220);
	check("A hides it", call(&A, C_SHOW, 0, 0) == 0 && layers_on() == 1 && __mv_wm_hw[0].x == 250, 1);
	check("A shows it (1): back under B", call(&A, C_SHOW, 1, 0) == 0 && layers_on() == 2 && __mv_wm_hw[1].x == 70, 1);
	check("A shows and raises it (2): on top", call(&A, C_SHOW, 2, 0) == 0 && __mv_wm_hw[0].x == 70 && __mv_wm_hw[1].x == 250, 1);
	check("A makes it translucent (128)", call(&A, C_ALPHA, 128, 0) == 0 && (__mv_wm_hw[0].ctrl >> 8) == 128, 1);
	check("A frees its window's surface: refused, the surface whole", call(&A, C_SFREE, 0, 0), 1);
	check("  video memory as before", v0 - vram_free(), 400 * 100 + 640 * 220);
	call(&A, C_ALPHA, 255, 0);
	call(&A, C_SHOW, 1, 0);
	call(&B, C_SHOW, 2, 0);
	check("B raised again", __mv_wm_hw[0].x == 250 && __mv_wm_hw[1].x == 70, 1);

	/* a third program tries A's window */
	static struct prog C = { 400, 400, 100, 80, MV_FMT_RGB565, 0, 0xFF20A040u, "C" };
	C.other = (mv_win_t *)A.win;
	mv_tid_t tc = start(&C);
	check("C cannot move A's window", C.other_res, MV_EINVAL);
	check("  A's stays where it was", __mv_wm_hw[2].x, 70);
	check("C's window on top", __mv_wm_hw[0].x, 400);
	end(&C, tc, 1);
	frames(3);
	check("C closed its window: two layers", layers_on(), 2);
	check("  B on top again", __mv_wm_hw[0].x, 250);

	/* the limit: 6 shown windows on layers (the 7th layer is the menus', OS-API 48) */
	static struct prog D[5];
	mv_tid_t td[5];
	for (int i = 0; i < 5; i++) {
		D[i] = (struct prog){ 10 + i * 20, 400, 80, 60, MV_FMT_RGB565, i == 4 ? MV_WIN_HIDDEN : 0, 0xFF808080u, "D" };
		td[i] = start(&D[i]);
	}
	check("6 windows shown, the 7th opened hidden", layers_on(), 6);
	static struct prog E = { 0, 0, 50, 50, MV_FMT_RGB565, 0, 0, "E" };
	struct mv_spawn sp = { sizeof sp, program, &E, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "prog" };
	mv_tid_t te = mv_task_spawn(&sp);
	while (!E.step) mv_sleep_us(2000);
	check("an 8th, shown: refused (no layer)", E.step, -1);
	check("  errno MV_EBUSY", E.err, -MV_EBUSY);
	while (__mv_alive(te)) mv_sleep_us(2000);
	for (int i = 0; i < 5; i++) end(&D[i], td[i], i & 1 ? 1 : 2);   /* half close, half just end */
	frames(3);
	check("their programs ended: two layers", layers_on(), 2);
	check("  B, A", __mv_wm_hw[0].x == 250 && __mv_wm_hw[1].x == 70, 1);

	/* a program ends with its window open */
	end(&A, ta, 2);
	frames(3);
	check("A ended with its window open: it went", layers_on(), 1);
	check("  video memory back but B's", v0 - vram_free(), 640 * 220);

	/* killed while opening / drawing / closing, many points */
	int fine = 0;
	for (uint32_t k = 0; k < 30; k++) {
		struct mv_spawn sc = { sizeof sc, churn, 0, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "churn" };
		mv_tid_t t = mv_task_spawn(&sc);
		mv_sleep_us(500 + k * 9973);    /* a step: ~8 calls, each waits for a frame to begin (О4.4) */
		mv_task_kill(t);
		while (__mv_alive(t)) mv_sleep_us(1000);
		int ok = 0;
		for (int j = 0; j < 50 && !ok; j++) {   /* the server drops them at its next turn, frees a frame later */
			frames(1);
			ok = layers_on() == 1 && __mv_wm_hw[0].x == 250 && v0 - vram_free() == 640 * 220;
		}
		fine += ok;
	}
	say("  churn steps in all: %lu\n", (unsigned long)churn_steps);
	check("a program killed 30 times in its windows: they go, memory back", fine, 30);
	check("  it worked between the kills (more than 10 steps)", churn_steps > 10, 1);
	struct mv_screen_info s2 = { sizeof s2 };
	mv_screen_info(&s2);
	check("the server still answers", s2.layers_free, 5);

	/* a real program (MVX2 from the pack, mv_exec): gfx and wm through the slot tables */
	{
		const char *av[] = { "winprog", "500", "300", "6040C0", "end", 0 };
		struct mv_exec x = { sizeof x, "winprog", av, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		mv_tid_t p = mv_exec(&x);
		int32_t code = -1;
		check("winprog (mv_exec): opens, draws, ends with code 0", (mv_proc_wait(p, &code, 5000000) == p) ? code : -100 + p, 0);
		frames(3);
		check("  its window went with it", layers_on(), 1);
	}

	/* the scene for the frame: B, a program's window and a real program's, raised in turn */
	static struct prog F = { 100, 80, 260, 180, MV_FMT_RGB565, MV_WIN_SHADOW, 0xFF30A070u, "F" };
	mv_tid_t tf = start(&F);
	const char *av[] = { "winprog", "440", "60", "E0D040", "stay", 0 };
	struct mv_exec x = { sizeof x, "winprog", av, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t tg = mv_exec(&x);
	for (int k = 0; k < 100 && layers_on() < 3; k++) mv_sleep_us(5000);
	check("the scene: three windows, winprog's on top", layers_on() == 3 && __mv_wm_hw[0].x == 440, 1);
	F.go = 3; B.go = 3;
	frames(2);
	say("O4WM END %d WRONG\n", bad);
	__mv_wm_quit(1);                /* the screen stays as it is for the frame */
	mv_task_kill(tb); mv_task_kill(tf); mv_task_kill(tg);
	return bad;
}
