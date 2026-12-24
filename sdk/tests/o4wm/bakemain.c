/* О4.4 o4bake: windows baked into the desktop with their shadows (docs/OS-PLAN.md О4.4). The focused
 * window is on a layer, the others are in the desktop (layer 7, two buffers). Frames of each change are
 * taken by the emulator ("EMU SHOTS n name" -> name_NNN.png) and compared on the host (bakecheck.py,
 * the lines "BAKECASE name kind"): a raise where nothing moves changes no pixel by more than the
 * rounding to RGB565; a raise that changes the picture shows only the picture before or after. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int __mv_alive(mv_tid_t id);
extern hw_win_t __mv_wm_hw[8];
extern mv_surface_t *__mv_wm_desk;
extern int __mv_wm_no_cursor;
extern uint32_t __mv_wm_bakes, __mv_wm_click_us, __mv_wm_regs_us, __mv_wm_bake_us, __mv_wm_shadow_us;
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
static int layers_on(void) { int n = 0; for (int i = 0; i < 7; i++) n += __mv_wm_hw[i].ctrl & 1; return n; }
static uint32_t vram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.vram_free; }
static uint16_t desk_px(int x, int y)
{
	uint16_t p = 0;
	mv_get(__mv_wm_desk, &(mv_rect_t){ (int16_t)x, (int16_t)y, 1, 1 }, &p, 2);
	return p;
}
static uint16_t c565(uint32_t c) { return (uint16_t)(((c >> 19) & 31) << 11 | ((c >> 10) & 63) << 5 | ((c >> 3) & 31)); }

/* a program with a window; it does what it is told in its own task */
enum { C_DRAW = 1, C_MOVE, C_CLOSE, C_ALPHA, C_SPIN, C_SHOW };
struct prog {
	int32_t x, y, w, h;
	uint32_t colour, flags;
	volatile int stop;
	volatile int ready, cmd;
	int32_t ca, cb, cc;
	volatile int32_t res;
	mv_tid_t t;
	volatile int32_t seen, told;    /* О55: the last MV_EV_VISIBLE's key; how many came */
};
static int32_t program(void *arg)
{
	struct prog *p = arg;
	struct mv_win_new n = { sizeof n, "p", p->x, p->y, p->w, p->h, MV_WIN_SHADOW | MV_WIN_HIDDEN | p->flags, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) { p->ready = -1; return 1; }
	mv_surface_t *s = mv_win_surface(w);
	mv_fill(s, 0, p->colour);
	for (int y = 8; y < p->h - 8; y += 12) mv_fill(s, &(mv_rect_t){ 8, (int16_t)y, (int16_t)(p->w / 2 + y % 50), 4 }, 0xFF8090A0u);
	mv_frame(s, &(mv_rect_t){ 0, 0, (int16_t)p->w, (int16_t)p->h }, 0xFF303030u);
	mv_sync();
	mv_win_show(w, 2);              /* shown once drawn */
	p->ready = 1;
	for (;;) {
		while (!p->cmd) {
			struct mv_event e = { .size = sizeof e };
			if (!(p->flags & MV_WIN_VISIBILITY)) { mv_sleep_us(20000); continue; }
			if (mv_event(&e, 20000) == 1 && e.type == MV_EV_VISIBLE) { p->seen = e.win == w ? (int32_t)e.key : -1; p->told++; }
		}
		switch (p->cmd) {
		case C_DRAW: {
			mv_rect_t r = { (int16_t)p->ca, (int16_t)p->cb, 20, 20 };
			mv_fill(s, &r, (uint32_t)p->cc);
			mv_sync();
			mv_win_update(w, &r);
			p->res = 0;
			break;
		}
		case C_MOVE: p->res = mv_win_move(w, p->ca, p->cb); break;
		case C_CLOSE: mv_win_close(w); p->res = 0; break;
		case C_ALPHA: p->res = mv_win_alpha(w, (uint32_t)p->ca); break;
		case C_SHOW: p->res = mv_win_show(w, p->ca); break;
		case C_SPIN: {                  /* draws and updates without a pause until told to stop */
			int k = 0;
			p->res = 0;
			while (!p->stop) {
				mv_fill(s, &(mv_rect_t){ 10, 10, 40, 40 }, (k++ & 1) ? 0xFFFF0000u : 0xFF0000FFu);
				mv_sync();
				mv_win_update(w, &(mv_rect_t){ 10, 10, 40, 40 });
				p->res++;
			}
			break;
		}
		}
		p->cmd = 0;
	}
	return 0;
}
static void start(struct prog *p)
{
	struct mv_spawn sp = { sizeof sp, program, p, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "prog" };
	p->t = mv_task_spawn(&sp);
	while (!p->ready) quiet(1);
	for (int k = 0; k < 200 && __mv_wm_hw[0].x != p->x; k++) quiet(1);   /* on layer 0: focused */
}
static int32_t cmd(struct prog *p, int what, int32_t a, int32_t b, int32_t c)
{
	p->ca = a; p->cb = b; p->cc = c; p->cmd = what;
	while (p->cmd) quiet(1);
	return p->res;
}
static void settle(void) { quiet(100); }   /* a few frames: the last change shown */
static void click(int x, int y)            /* the pointer is kept at (0, 0) between clicks */
{
	emu("EMU MOUSE %d %d 1 0\n", x, y);
	emu("EMU MOUSE 0 0 0 0\n");
	emu("EMU MOUSE -5000 -5000 0 0\n");
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	__mv_wm_no_cursor = 1;          /* the frames are compared without the cursor (o4drag has it) */
	check("the wm task starts", __mv_wm_start(), 0);
	uint32_t v0 = vram_free();
	emu("EMU MOUSE -5000 -5000 0 0\n");
	const uint16_t bg = c565(0x203040);
	check("the desktop: its colour", desk_px(400, 300), bg);

	/* A alone; C over B */
	static struct prog A = { 40, 40, 300, 200, 0xFFE8ECF0u }, B = { 300, 260, 320, 220, 0xFFF0E6D8u }, C = { 420, 340, 260, 200, 0xFFDDEEDDu };
	start(&A);
	start(&B);
	start(&C);
	settle();
	check("C (focused) on layer 0; A, B baked; the desktop on 7", layers_on() == 1 && __mv_wm_hw[0].x == 420 && (__mv_wm_hw[7].ctrl & 1), 1);
	check("the desktop: A's content", desk_px(45, 100), c565(0xE8ECF0));
	check("  B's", desk_px(305, 300), c565(0xF0E6D8));
	check("  not C's (on its layer): the colour under it", desk_px(670, 500), bg);
	/* A's shadow on the desktop 3 below its bottom, in the middle: the hardware's strength there */
	{
		int dy = 0, y = 40 + 200 + 3, y1 = 40 + 6 + 200 - 1 - 4;
		dy = y - y1;
		static const int tab[10] = { 256, 230, 198, 164, 130, 98, 70, 45, 25, 10 };
		int st = (tab[0] * ((((tab[dy] * 102) >> 8) * 256) >> 8)) >> 8;
		int r = 0x21, g = 0x30, b = 0x42;   /* 0x203040 as RGB565 shows it */
		r -= (r * st) >> 8; g -= (g * st) >> 8; b -= (b * st) >> 8;
		check("  A's baked shadow below it: the hardware's, rounded", desk_px(190, y), (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)));
	}

	/* a raise where nothing moves: A (alone) takes the layer, C is baked */
	emu("EMU SHOTS 1 s1ref\n");
	settle();
	say("BAKECASE s1 same %d %d %d %d %d %d %d %d\n", 40 - 1, 40, 40 + 300 + 9, 40 + 200 + 11, 420 - 1, 340, 420 + 260 + 9, 340 + 200 + 11);   /* the shadow bands of A and C */
	uint32_t b0 = __mv_wm_bakes;
	emu("EMU SHOTS 60 s1\n");
	click(190, 140);
	for (int k = 0; k < 2000 && __mv_wm_hw[0].x != 40; k++) quiet(1);
	uint32_t raise_us = __mv_wm_regs_us - __mv_wm_click_us;
	quiet(1100);                    /* the 60 frames */
	check("A raised: on layer 0, C baked", layers_on() == 1 && __mv_wm_hw[0].x == 40, 1);
	check("  the desktop drawn again once", __mv_wm_bakes - b0, 1);
	say("cost: a raise (the press handled to the registers written, a frame begun): %lu.%lu ms; the desktop drawn %lu ms, of it shadows %lu ms\n",
	    (unsigned long)(raise_us / 1000), (unsigned long)(raise_us / 100 % 10), (unsigned long)(__mv_wm_bake_us / 1000), (unsigned long)(__mv_wm_shadow_us / 1000));

	/* a raise that changes the picture: B over C */
	emu("EMU SHOTS 1 s2ref\n");
	settle();
	emu("EMU SHOTS 60 s2\n");
	click(310, 270);
	for (int k = 0; k < 2000 && __mv_wm_hw[0].x != 300; k++) quiet(1);
	quiet(1100);
	emu("EMU SHOTS 1 s2end\n");
	settle();
	say("BAKECASE s2 either\n");
	check("B raised over C", layers_on() == 1 && __mv_wm_hw[0].x == 300, 1);

	/* a baked window's content changed: shown after mv_win_update; two in a row (both buffers) */
	cmd(&A, C_DRAW, 10, 10, (int32_t)0xFFFF0000u);
	cmd(&C, C_DRAW, 200, 150, (int32_t)0xFF0000FFu);
	settle();
	check("A (baked) draws, then C: both on the desktop", desk_px(55, 55) == 0xF800 && desk_px(630, 500) == 0x001F, 1);
	cmd(&A, C_DRAW, 30, 10, (int32_t)0xFF00FF00u);
	settle();
	check("  and again A: the other buffer has all three", desk_px(55, 55) == 0xF800 && desk_px(75, 55) == 0x07E0 && desk_px(630, 500) == 0x001F, 1);

	/* a baked window moves, closes; a program with one dies */
	cmd(&A, C_MOVE, 60, 40, 0);
	settle();
	check("A (baked) moved 20 right: its old strip is the desktop", desk_px(45, 100) == bg && desk_px(65, 100) == c565(0xE8ECF0), 1);
	cmd(&C, C_CLOSE, 0, 0, 0);
	settle();
	check("C (baked) closed: the desktop under it", desk_px(670, 530), bg);
	mv_task_kill(A.t);
	while (__mv_alive(A.t)) quiet(1);
	settle();
	check("A's program killed: the desktop where A was", desk_px(200, 100), bg);

	/* more windows than layers: all of them, baked; one that needs a layer, under them, keeps one */
	static struct prog L = { 500, 30, 200, 120, 0xFF884422u, MV_WIN_LAYER };
	start(&L);
	static struct prog M[10];
	for (int i = 0; i < 10; i++) {
		M[i] = (struct prog){ 20 + i * 30, 20 + i * 25, 120, 80, 0xFF000000u | (uint32_t)(0x404040 + i * 0x101010) };
		start(&M[i]);
	}
	settle();
	check("10 windows more: the focused on layer 0", __mv_wm_hw[0].x == 290 && (__mv_wm_hw[0].ctrl & 1), 1);
	check("  a MV_WIN_LAYER window under them: carried up to layer 5", layers_on() == 6 && __mv_wm_hw[5].x == 500 && (__mv_wm_hw[5].ctrl & 1), 1);
	check("    not in the desktop", desk_px(600, 90), bg);
	check("  the 2nd in the desktop, over the 1st", desk_px(20 + 1 * 30 + 5, 20 + 1 * 25 + 70), c565(0x404040 + 1 * 0x101010));
	/* 6 windows that need a layer: a baked one made translucent would be the 7th */
	static struct prog N[5];
	for (int i = 0; i < 5; i++) { N[i] = (struct prog){ 560 + i * 20, 300 + i * 20, 100, 60, 0xFF336699u, MV_WIN_LAYER }; start(&N[i]); }
	settle();
	check("6 MV_WIN_LAYER windows: all on layers", layers_on(), 6);
	check("  a baked one translucent: MV_EBUSY", cmd(&M[1], C_ALPHA, 128, 0, 0), MV_EBUSY);
	for (int i = 0; i < 5; i++) mv_task_kill(N[i].t);
	for (int i = 0; i < 5; i++) while (__mv_alive(N[i].t)) quiet(1);
	settle();
	check("  5 of them gone: then it is allowed", cmd(&M[1], C_ALPHA, 128, 0, 0), 0);

	/* a baked window drawing without a pause: another client's request waits for the desktop */
	M[2].stop = 0;
	M[2].ca = 0; M[2].cmd = C_SPIN;
	quiet(200);
	uint32_t worst = 0;
	for (int k = 0; k < 30; k++) {
		struct mv_screen_info sc = { sizeof sc };
		uint64_t t0 = mv_time_us();
		mv_screen_info(&sc);
		uint32_t d = (uint32_t)(mv_time_us() - t0);
		if (d > worst) worst = d;
		quiet(7);
	}
	M[2].stop = 1;
	while (M[2].cmd) quiet(1);
	check("a baked window updating without a pause: updates shown", M[2].res > 5, 1);
	say("cost: a request (mv_screen_info) beside a baked window updating without a pause: worst %lu ms (%ld updates)\n", (unsigned long)(worst / 1000), (long)M[2].res);
	for (int i = 0; i < 10; i++) mv_task_kill(M[i].t);
	mv_task_kill(B.t); mv_task_kill(C.t); mv_task_kill(L.t);
	for (int i = 0; i < 10; i++) while (__mv_alive(M[i].t)) quiet(1);
	while (__mv_alive(B.t) || __mv_alive(C.t) || __mv_alive(L.t)) quiet(1);
	settle();
	check("all gone: the desktop is its colour again", desk_px(100, 100) == bg && desk_px(400, 300) == bg && layers_on() == 0, 1);
	check("  video memory back", vram_free(), v0);

	/* О55: a baked window drawing under an opaque one: the desktop is not drawn again until it is uncovered, whatever uncovers it */
	static struct prog V = { 200, 150, 200, 150, 0xFFD0D8E0u, MV_WIN_VISIBILITY }, K = { 150, 100, 320, 260, 0xFF405060u }, Z = { 560, 420, 120, 80, 0xFF607040u };
	V.seen = -2;
	start(&V);
	start(&Z);                      /* takes the focus when K goes: V stays baked */
	settle();
	check("V, seen: no MV_EV_VISIBLE", V.told, 0);
	start(&K);
	settle();
	check("K (on a layer) covers V: MV_EV_VISIBLE 0, once", V.seen == 0 && V.told == 1, 1);
	b0 = __mv_wm_bakes;
	for (int i = 0; i < 5; i++) cmd(&V, C_DRAW, 20, 20, (int32_t)0xFFFF0000u);
	settle();
	check("  V draws 5 times: the desktop not drawn again", __mv_wm_bakes - b0, 0);
	check("    what it drew is not there yet", desk_px(225, 175) != 0xF800, 1);
	emu("EMU SHOTS 1 s3ref\n");
	settle();
	emu("EMU SHOTS 60 s3\n");
	cmd(&K, C_CLOSE, 0, 0, 0);
	quiet(1100);
	emu("EMU SHOTS 1 s3end\n");
	settle();
	say("BAKECASE s3 either\n");        /* no frame with K gone and V as it was */
	check("  K closed: it is there; MV_EV_VISIBLE 1", desk_px(225, 175) == 0xF800 && V.seen == 1 && V.told == 2, 1);
	cmd(&V, C_DRAW, 60, 20, (int32_t)0xFF0000FFu);
	settle();
	check("  and in the other buffer", desk_px(225, 175) == 0xF800 && desk_px(265, 175) == 0x001F, 1);

	static struct prog K2 = { 150, 100, 320, 260, 0xFF405060u };
	start(&K2);
	settle();
	cmd(&V, C_DRAW, 20, 20, (int32_t)0xFF00FF00u);
	settle();
	check("covered again, draws: not there", desk_px(225, 175), 0xF800);
	cmd(&K2, C_ALPHA, 128, 0, 0);
	settle();
	check("  K2 translucent: there, MV_EV_VISIBLE 1", desk_px(225, 175) == 0x07E0 && V.seen == 1, 1);
	cmd(&K2, C_ALPHA, 255, 0, 0);
	settle();
	cmd(&V, C_DRAW, 20, 20, (int32_t)0xFF0000FFu);
	settle();
	check("  opaque, V draws: not there", desk_px(225, 175) == 0x07E0 && V.seen == 0, 1);
	cmd(&K2, C_SHOW, 0, 0, 0);
	settle();
	check("  K2 hidden: there", desk_px(225, 175) == 0x001F && V.seen == 1, 1);
	cmd(&K2, C_SHOW, 2, 0, 0);
	settle();
	cmd(&V, C_DRAW, 20, 20, (int32_t)0xFFFF0000u);
	settle();
	check("  shown, V draws: not there", desk_px(225, 175) == 0x001F && V.seen == 0, 1);
	cmd(&K2, C_MOVE, 250, 100, 0);
	settle();
	check("  K2 moved aside (V half covered): there, MV_EV_VISIBLE 1", desk_px(225, 175) == 0xF800 && V.seen == 1, 1);
	b0 = __mv_wm_bakes;
	cmd(&V, C_DRAW, 20, 20, (int32_t)0xFF00FF00u);
	settle();
	check("  V draws where it is seen: at once", __mv_wm_bakes - b0 == 1 && desk_px(225, 175) == 0x07E0, 1);
	cmd(&V, C_DRAW, 100, 20, (int32_t)0xFFFF0000u);
	settle();
	check("  where it is covered: not", __mv_wm_bakes - b0, 1);
	cmd(&K2, C_MOVE, 150, 100, 0);
	settle();
	check("  K2 back over V", desk_px(305, 175) != 0xF800 && V.seen == 0, 1);
	/* dragged with Alt + the left button: what was drawn is there before the button is up */
	emu("EMU KEYS 226\n");
	emu("EMU MOUSE 440 330 1 0\n");
	quiet(300);
	check("  K2 taken to be dragged, not moved yet: there already", desk_px(305, 175) == 0xF800 && __mv_wm_hw[0].x == 150, 1);   /* VBL may move it before wm runs */
	emu("EMU MOUSE 200 150 1 0\n");
	settle();
	check("  K2 dragged, the button down: there", desk_px(305, 175) == 0xF800 && V.seen == 1, 1);
	emu("EMU MOUSE 0 0 0 0\n");
	emu("EMU KEYS 226u\n");
	settle();
	check("  dropped beside it", V.seen, 1);

	/* a baked cover: Z on the layer, K3 and V under it in the desktop */
	static struct prog K3 = { 150, 100, 320, 260, 0xFF405060u };
	start(&K3);
	cmd(&Z, C_SHOW, 2, 0, 0);
	settle();
	check("K3 baked over V", desk_px(225, 175) == c565(0x405060) && V.seen == 0, 1);
	b0 = __mv_wm_bakes;
	cmd(&V, C_DRAW, 20, 20, (int32_t)0xFF0000FFu);
	settle();
	check("  V draws: the desktop not drawn again", __mv_wm_bakes - b0, 0);
	cmd(&K3, C_CLOSE, 0, 0, 0);
	settle();
	check("  K3 closed: there", desk_px(225, 175) == 0x001F && V.seen == 1, 1);
	int told = V.told;
	cmd(&V, C_SHOW, 0, 0, 0);
	settle();
	cmd(&V, C_SHOW, 1, 0, 0);
	settle();
	check("V hidden and shown by its own program: no MV_EV_VISIBLE", V.told, told);
	mv_task_kill(V.t); mv_task_kill(K.t); mv_task_kill(K2.t); mv_task_kill(K3.t); mv_task_kill(Z.t);

	say("O4BAKE END %d WRONG\n", bad);
	__mv_wm_quit(0);
	return bad;
}
