/* О4.3 o4ev: input, focus and events (docs/OS-PLAN.md О4.3). The input is given to the emulator by the
 * debug console ("EMU KEYS ...", "EMU MOUSE ..."); every step waits for the events it causes, not for
 * frames. Clients are tasks in processes of their own: one that reads, one that never reads, one in a busy
 * loop, one that takes one event per MV_SIG_WINDOW; a program from /disk waits for a key. */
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
int __mv_alive(mv_tid_t id);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
extern hw_win_t __mv_wm_hw[8];
extern uint32_t __mv_wm_lost;
extern int32_t __mv_wm_pointer[2];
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
#define emu say                         /* "EMU KEYS ..." / "EMU MOUSE ..." lines */
static int layers_on(void) { int n = 0; for (int i = 0; i < 8; i++) n += __mv_wm_hw[i].ctrl & 1; return n; }

/* ---------------------------------------------------------------- clients */
enum { READ = 1, NOREAD, BUSY, ONEPERWAKE, CMD };
enum { C_EVENT = 1, C_PEEK, C_SHORT, C_MOVE, C_RESIZE, C_HIDE, C_SHOW2 };
#define LOGN 160
struct rec { uint8_t type, button; uint16_t key, mods; uint32_t ch; int16_t x, y, dx, dy; uint32_t us; };
struct cli {
	int mode;
	int32_t x, y, w, h;
	uint32_t flags;
	volatile int cmd;               /* CMD: a call in the client's task */
	int32_t ca, cb;
	volatile int32_t res;
	uint32_t took_us;
	struct mv_event got;
	volatile mv_win_t *win;
	volatile int ready, drain;      /* NOREAD: drain = 1 takes what is queued, then 2 */
	volatile int n;
	struct rec log[LOGN];
	mv_tid_t t;
};
static void note(struct cli *c, const struct mv_event *e)
{
	if (c->n >= LOGN) return;
	struct rec r = { (uint8_t)e->type, (uint8_t)e->button, (uint16_t)e->key, (uint16_t)e->mods, e->ch,
	                 (int16_t)e->x, (int16_t)e->y, (int16_t)e->dx, (int16_t)e->dy, (uint32_t)mv_time_us() };
	c->log[c->n] = r;
	c->n++;
}
static int32_t client(void *arg)
{
	struct cli *c = arg;
	struct mv_win_new n = { sizeof n, "client", c->x, c->y, c->w, c->h, c->flags, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) { c->ready = -1; return 1; }
	mv_fill(mv_win_surface(w), 0, 0xFF406080u);
	c->win = w;
	c->ready = 1;
	struct mv_event e = { sizeof e };
	switch (c->mode) {
	case READ:
		for (;;) if (mv_event(&e, MV_FOREVER) == 1) note(c, &e);
	case NOREAD:
		for (;;) {
			while (c->drain != 1) mv_sleep_us(2000);
			while (mv_event(&e, 0) == 1) note(c, &e);
			c->drain = 2;
		}
	case BUSY:
		for (;;) c->drain++;
	case CMD:
		for (;;) {
			while (!c->cmd) mv_sleep_us(1000);
			uint32_t t0 = (uint32_t)mv_time_us();
			switch (c->cmd) {
			case C_EVENT: c->got.size = sizeof c->got; c->res = mv_event(&c->got, (uint32_t)c->ca); break;
			case C_PEEK: c->got.size = sizeof c->got; c->res = mv_event_peek(&c->got); break;
			case C_SHORT: {         /* a struct mv_event of 12 bytes: nothing written past them */
				static union { struct mv_event e; uint8_t b[sizeof(struct mv_event)]; } u;
				memset(u.b, 0xAA, sizeof u.b);
				u.e.size = 12;
				int32_t r = mv_event(&u.e, 0);
				int clean = 1;
				for (uint32_t k = 12; k < sizeof u.b; k++) clean &= u.b[k] == 0xAA;
				c->res = r == 1 && clean && u.e.size == 12 && u.e.type != 0;
				break;
			}
			case C_MOVE: c->res = mv_win_move(w, c->ca, c->cb); break;
			case C_RESIZE: c->res = mv_win_resize(w, c->ca, c->cb); break;
			case C_HIDE: c->res = mv_win_show(w, 0); break;
			case C_SHOW2: c->res = mv_win_show(w, 2); break;
			}
			c->took_us = (uint32_t)mv_time_us() - t0;
			c->cmd = 0;
		}
	case ONEPERWAKE:                /* its own wait with other bits, one event per wake */
		for (;;) {
			mv_wait(MV_SIG_WINDOW | MV_SIG_TIMER, MV_FOREVER);
			if (mv_event(&e, 0) == 1) note(c, &e);
		}
	}
	return 0;
}
static void start(struct cli *c)
{
	struct mv_spawn sp = { sizeof sp, client, c, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "client" };
	c->t = mv_task_spawn(&sp);
	while (!c->ready) mv_sleep_us(1000);
}
/* the index of the first record from 'from' of this type (and key, if key >= 0), waiting up to ms */
static int find(struct cli *c, int from, int type, int key, int ms)
{
	for (int t = 0;; t++) {
		for (int i = from; i < c->n; i++)
			if (c->log[i].type == type && (key < 0 || c->log[i].key == key)) return i;
		if (t >= ms) return -1;
		mv_sleep_us(1000);
	}
}
static int count(struct cli *c, int from, int type, int key)
{
	int k = 0;
	for (int i = from; i < c->n; i++) k += c->log[i].type == type && (key < 0 || c->log[i].key == key);
	return k;
}
static void drain(struct cli *c)
{
	c->drain = 1;
	while (c->drain != 2) mv_sleep_us(1000);
	c->drain = 0;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static int32_t cmd(struct cli *c, int what, int32_t a, int32_t b)
{
	c->ca = a; c->cb = b; c->cmd = what;
	while (c->cmd) mv_sleep_us(1000);
	return c->res;
}
static int next_type(struct cli *c)     /* CMD: the next event's type, 0 none */
{
	return cmd(c, C_EVENT, 0, 0) == 1 ? (int)c->got.type : 0;
}
static void empty(struct cli *c) { while (next_type(c)) ; }

static volatile uint32_t victim_got;
static int32_t victim(void *arg)        /* opens a window, reads events until killed */
{
	(void)arg;
	struct mv_win_new n = { sizeof n, "victim", 600, 400, 100, 100, 0, MV_FMT_RGB565, 255, 0, 0 };
	if (!mv_win_open(&n)) return 1;
	struct mv_event e = { sizeof e };
	for (;;) if (mv_event(&e, MV_FOREVER) == 1) victim_got++;
	return 0;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	struct mv_event e0 = { sizeof e0 };
	check("mv_event without a window: nothing (timeout 0)", mv_event(&e0, 0), 0);
	/* the kernel's ring with nobody reading (wm not started): 64 keys, a mouse move */
	struct k_input *ring = K_PUB->input;
	uint16_t mx0 = MOUSE_X;
	for (int k = 0; k < 4; k++) { emu("EMU KEYS 4 4u 4 4u 4 4u 4 4u 4 4u 4 4u 4 4u 4 4u\n"); quiet(5); }
	emu("EMU MOUSE 5 2 0 0\n");
	for (int k = 0; k < 1000 && MOUSE_X == mx0; k++) quiet(1);   /* its interrupt came right after */
	quiet(2);
	check("ring: 64 keys, nobody reads: 63 kept, 1 lost", (ring->head - ring->tail + K_INPUT_N) % K_INPUT_N == 63 && ring->lost == 1, 1);
	ring->tail = ring->head;        /* the test reads them */
	emu("EMU MOUSE 0 1 0 0\n");
	for (int k = 0; k < 500 && ring->tail == ring->head; k++) quiet(1);
	struct k_input_ev *me = &ring->ev[ring->tail];
	check("  the mouse waited: its next entry has all the motion (5, 3)", me->type == K_IN_MOUSE && me->dx == 5 && me->dy == 3, 1);
	emu("EMU KEYS 225\n");          /* Shift held: wm drops what came before it, this motion too */
	for (int k = 0; k < 1000 && (ring->head - ring->tail + K_INPUT_N) % K_INPUT_N < 2; k++) quiet(1);
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(20);
	check("  the motion from before it dropped: the pointer in the middle", __mv_wm_pointer[0] == 400 && __mv_wm_pointer[1] == 300, 1);
	check("  the Shift pressed before it: not held for wm", mv_mods() & MV_MOD_SHIFT, 0);
	emu("EMU KEYS 225u\n");
	quiet(20);

	static struct cli A = { READ, 100, 100, 200, 150 }, B = { READ, 400, 100, 200, 150 };
	start(&A);
	start(&B);
	check("A: the focus came, then went to B (newest)", find(&A, 0, MV_EV_FOCUS_IN, -1, 200) >= 0 && find(&A, 0, MV_EV_FOCUS_OUT, -1, 200) >= 0, 1);
	check("B has the focus", find(&B, 0, MV_EV_FOCUS_IN, -1, 200) >= 0, 1);
	check("  no key from before wm came to anyone", count(&A, 0, MV_EV_KEY_DOWN, -1) + count(&B, 0, MV_EV_KEY_DOWN, -1), 0);

	/* keys go to the focused window */
	int a0 = A.n, b0 = B.n;
	emu("EMU KEYS 4 4u\n");
	int i = find(&B, b0, MV_EV_KEY_UP, 4, 500);
	check("B: KEY_DOWN, CHAR 'a', KEY_UP", i >= 2 && B.log[i - 2].type == MV_EV_KEY_DOWN && B.log[i - 1].type == MV_EV_CHAR && B.log[i - 1].ch == 'a', 1);
	check("  A got nothing", A.n, a0);
	b0 = B.n;
	emu("EMU KEYS 225 4 4u 225u\n");
	i = find(&B, b0, MV_EV_CHAR, -1, 500);
	check("Shift + a: 'A', the key's mods say Shift", i >= 1 && B.log[i].ch == 'A' && (B.log[i - 1].mods & MV_MOD_SHIFT), 1);
	b0 = B.n;
	emu("EMU KEYS 5\n");
	find(&B, b0, MV_EV_KEY_DOWN, 5, 500);
	check("mv_key_down while held", mv_key_down(5), 1);
	emu("EMU KEYS 5u\n");
	find(&B, b0, MV_EV_KEY_UP, 5, 500);
	check("  and after", mv_key_down(5), 0);

	/* the mouse: pointer from the middle (400, 300) */
	a0 = A.n; b0 = B.n;
	emu("EMU MOUSE -250 -150 0 0\n");
	i = find(&A, a0, MV_EV_MOUSE_MOVE, -1, 500);
	check("into A: ENTER, then MOUSE_MOVE at (50, 50) in its content", i >= 1 && A.log[i - 1].type == MV_EV_ENTER && A.log[i].x == 50 && A.log[i].y == 50, 1);
	check("  the pointer (150, 150)", __mv_wm_pointer[0] == 150 && __mv_wm_pointer[1] == 150, 1);
	a0 = A.n;
	emu("EMU MOUSE 0 0 1 0\n");
	i = find(&A, a0, MV_EV_BUTTON_DOWN, -1, 500);
	check("a click in A: BUTTON_DOWN 1 at (50, 50)", i >= 0 && A.log[i].button == 1 && A.log[i].x == 50, 1);
	check("  A gets the focus", find(&A, a0, MV_EV_FOCUS_IN, -1, 100) >= 0 && find(&B, b0, MV_EV_FOCUS_OUT, -1, 100) >= 0, 1);
	for (int k = 0; k < 100 && __mv_wm_hw[0].x != 100; k++) quiet(1);   /* the registers follow the events */
	check("  and is raised (on layer 0)", __mv_wm_hw[0].x, 100);
	a0 = A.n; b0 = B.n;
	emu("EMU MOUSE 400 0 1 0\n");
	i = find(&A, a0, MV_EV_MOUSE_MOVE, -1, 500);
	check("dragged over B: A still gets the mouse (x 450)", i >= 0 && A.log[i].x == 450, 1);
	check("  B no ENTER while A holds it", count(&B, b0, MV_EV_ENTER, -1), 0);
	emu("EMU MOUSE 0 0 0 0\n");
	i = find(&A, a0, MV_EV_BUTTON_UP, -1, 500);
	check("released: BUTTON_UP and LEAVE to A, ENTER to B", i >= 0 && find(&A, i, MV_EV_LEAVE, -1, 200) >= 0 && find(&B, b0, MV_EV_ENTER, -1, 200) >= 0, 1);
	a0 = A.n; b0 = B.n;
	emu("EMU KEYS 6 6u\n");
	check("keys now go to A", find(&A, a0, MV_EV_KEY_DOWN, 6, 500) >= 0 && count(&B, b0, MV_EV_KEY_DOWN, -1) == 0, 1);
	b0 = B.n;
	emu("EMU MOUSE 0 0 0 3\n");
	i = find(&B, b0, MV_EV_WHEEL, -1, 500);
	check("the wheel: to B, under the pointer (dy 3)", i >= 0 ? B.log[i].dy : -99, 3);
	emu("EMU MOUSE -5000 -5000 0 0\n");
	for (int k = 0; k < 500 && __mv_wm_pointer[0]; k++) quiet(1);
	check("the pointer stops at the edge (0, 0)", __mv_wm_pointer[0] == 0 && __mv_wm_pointer[1] == 0, 1);

	/* several keys in one interrupt (the driver empties the FIFO) */
	a0 = A.n;
	emu("EMU KEYS 7 7u 8 8u 9 9u\n");
	find(&A, a0, MV_EV_KEY_UP, 9, 500);
	check("three keys in one interrupt: all three", count(&A, a0, MV_EV_KEY_DOWN, -1), 3);

	/* the second button keeps the mouse with A until both are up: pointer (0, 0) -> A (150, 150) */
	emu("EMU MOUSE 150 150 1 0\n");
	a0 = A.n;
	emu("EMU MOUSE 0 0 3 0\n");
	for (int k = 0; k < 500; k++) { i = find(&A, a0, MV_EV_BUTTON_DOWN, -1, 0); if (i >= 0 && A.log[A.n - 1].button == 2) break; quiet(1); }
	a0 = A.n;                       /* both down (the lines can come in one interrupt: one at a time here) */
	emu("EMU MOUSE 0 0 2 0\n");
	find(&A, a0, MV_EV_BUTTON_UP, -1, 500);   /* the left one */
	a0 = A.n;
	emu("EMU MOUSE 400 0 2 0\n");     /* over B, the right button still held */
	i = find(&A, a0, MV_EV_MOUSE_MOVE, -1, 500);
	check("left up, right held: A keeps the mouse (x 450)", i >= 0 && A.log[i].x == 450, 1);
	emu("EMU MOUSE -400 0 0 0\n");
	i = find(&A, a0, MV_EV_BUTTON_UP, -1, 500);
	check("  then BUTTON_UP 2", i >= 0 ? A.log[i].button : 0, 2);
	emu("EMU KEYS 224\n");
	for (int k = 0; k < 500 && !(mv_mods() & MV_MOD_CTRL); k++) quiet(1);
	check("mv_mods: Ctrl held", mv_mods() & MV_MOD_CTRL, MV_MOD_CTRL);
	a0 = A.n;
	emu("EMU KEYS 4 4u 224u\n");
	find(&A, a0, MV_EV_KEY_UP, 224, 500);
	check("  Ctrl + a: no CHAR", count(&A, a0, MV_EV_CHAR, -1), 0);

	/* a client calling mv_event itself */
	static struct cli G = { CMD, 650, 450, 100, 100 };
	start(&G);
	quiet(20);
	empty(&G);
	check("mv_event, 50 ms, nothing: 0 after 50 ms", cmd(&G, C_EVENT, 50000, 0) == 0 && G.took_us >= 50000 && G.took_us < 70000, 1);
	G.ca = (int32_t)MV_FOREVER; G.cmd = C_EVENT;
	quiet(20);
	mv_signal(G.t, MV_SIG_BREAK);
	while (G.cmd) quiet(1);
	check("  Break while it waits: MV_EINTR", G.res, MV_EINTR);
	emu("EMU KEYS 20 20u\n");
	quiet(30);
	check("mv_event_peek: KEY_DOWN, not taken", cmd(&G, C_PEEK, 0, 0) == 1 && G.got.type == MV_EV_KEY_DOWN && G.got.key == 20, 1);
	check("  mv_event then gives it", next_type(&G) == MV_EV_KEY_DOWN && G.got.key == 20, 1);
	check("a struct mv_event of 12 bytes: 12 written", cmd(&G, C_SHORT, 0, 0), 1);
	empty(&G);
	check("mv_win_move: MV_EV_MOVE (640, 440)", cmd(&G, C_MOVE, 640, 440) == 0 && next_type(&G) == MV_EV_MOVE && G.got.x == 640 && G.got.y == 440, 1);
	check("mv_win_resize: MV_EV_RESIZE 110 x 90", cmd(&G, C_RESIZE, 110, 90) == 0 && next_type(&G) == MV_EV_RESIZE && G.got.w == 110 && G.got.h == 90, 1);
	empty(&G);
	a0 = A.n;
	check("G hides its window: it hears FOCUS_OUT", cmd(&G, C_HIDE, 0, 0) == 0 && next_type(&G) == MV_EV_FOCUS_OUT, 1);
	check("  the focus goes to A (topmost)", find(&A, a0, MV_EV_FOCUS_IN, -1, 500) >= 0, 1);
	check("  shown with 2: FOCUS_IN again", cmd(&G, C_SHOW2, 0, 0) == 0 && next_type(&G) == MV_EV_FOCUS_IN, 1);
	static struct cli H = { READ, 680, 20, 100, 60, MV_WIN_NOFOCUS };
	b0 = G.n;
	start(&H);
	quiet(20);
	check("a MV_WIN_NOFOCUS window: G keeps the focus", next_type(&G), 0);
	emu("EMU MOUSE 580 -100 1 0\n");   /* (730, 50): H */
	emu("EMU MOUSE 0 0 0 0\n");
	check("  a click in it: its BUTTON_DOWN, no focus for it", find(&H, 0, MV_EV_BUTTON_UP, -1, 500) >= 0 && count(&H, 0, MV_EV_FOCUS_IN, -1) == 0, 1);
	check("  G still has it", next_type(&G) == 0, 1);
	emu("EMU MOUSE 0 500 1 0\n");     /* (730, 550): the desktop */
	emu("EMU MOUSE 0 0 0 0\n");
	quiet(30);
	check("a click on the desktop: G loses the focus", next_type(&G), MV_EV_FOCUS_OUT);
	a0 = A.n; b0 = B.n;
	int g0 = G.n, h0 = H.n;
	(void)g0; (void)h0;
	emu("EMU KEYS 21 21u\n");
	quiet(30);
	check("  a key then goes to nobody", count(&A, a0, MV_EV_KEY_DOWN, -1) + count(&B, b0, MV_EV_KEY_DOWN, -1) + count(&H, h0, MV_EV_KEY_DOWN, -1) + (next_type(&G) == MV_EV_KEY_DOWN), 0);
	mv_task_kill(G.t); mv_task_kill(H.t);
	while (__mv_alive(G.t) || __mv_alive(H.t)) quiet(1);
	emu("EMU MOUSE -630 -450 1 0\n");  /* (100, 100): A, focused again */
	emu("EMU MOUSE 0 0 0 0\n");
	a0 = A.n;
	emu("EMU KEYS 57\n");             /* Caps held 0.8 s */
	quiet(800);
	emu("EMU KEYS 57u\n");
	find(&A, a0, MV_EV_KEY_UP, 57, 500);
	check("Caps held 0.8 s: on, once (no repeat)", (mv_mods() & MV_MOD_CAPS) && count(&A, a0, MV_EV_KEY_DOWN, 57) == 1, 1);
	emu("EMU KEYS 57 57u\n");
	for (int k = 0; k < 500 && (mv_mods() & MV_MOD_CAPS); k++) quiet(1);
	emu("EMU MOUSE -5000 -5000 0 0\n");   /* back to (0, 0) as before */
	for (int k = 0; k < 500 && __mv_wm_pointer[0]; k++) quiet(1);

	/* a client that never reads: mouse moves merge, its queue is bounded */
	static struct cli C = { NOREAD, 100, 400, 200, 150 };
	start(&C);
	emu("EMU MOUSE 150 450 0 0\n");
	for (int k = 0; k < 50; k++) emu("EMU MOUSE 1 0 0 0\n");
	for (int k = 0; k < 500 && __mv_wm_pointer[0] != 200; k++) quiet(1);
	emu("EMU KEYS 10 10u\n");        /* after the moves: in one interrupt the keys come first */
	quiet(30);
	drain(&C);
	check("51 moves while it did not read: one MOUSE_MOVE", count(&C, 0, MV_EV_MOUSE_MOVE, -1), 1);
	i = find(&C, 0, MV_EV_MOUSE_MOVE, -1, 0);
	check("  at the last place (100, 50)", i >= 0 && C.log[i].x == 100 && C.log[i].y == 50, 1);
	check("  and the key after them is there", find(&C, 0, MV_EV_KEY_DOWN, 10, 0) >= 0, 1);
	uint32_t l0 = __mv_wm_lost;
	for (int k = 0; k < 20; k++) emu("EMU KEYS 11 11u\n");
	struct mv_screen_info si = { sizeof si };
	for (int k = 0; k < 1000 && __mv_wm_lost - l0 < 44; k++) quiet(1);
	mv_screen_info(&si);
	check("60 events to a full queue: 44 lost, the server answers", __mv_wm_lost - l0 == 44 && si.w == 800, 1);
	int c0 = C.n;
	drain(&C);
	check("  it reads the 16 that fit", C.n - c0, 16);

	/* the repeat: a reader gets them; a client that does not read gets no flood */
	c0 = C.n;
	emu("EMU KEYS 12\n");
	quiet(1000);
	emu("EMU KEYS 12u\n");
	quiet(30);
	drain(&C);
	check("a key held 1 s, not read: one KEY_DOWN (no repeats piled up)", count(&C, c0, MV_EV_KEY_DOWN, 12), 1);
	emu("EMU MOUSE -100 -350 1 0\n");   /* (100, 100): A */
	emu("EMU MOUSE 0 0 0 0\n");
	a0 = A.n;
	for (int k = 0; k < 500 && find(&A, a0, MV_EV_FOCUS_IN, -1, 0) < 0; k++) quiet(1);
	emu("EMU KEYS 13\n");
	quiet(700);
	emu("EMU KEYS 13u\n");
	find(&A, a0, MV_EV_KEY_UP, 13, 500);
	int r = count(&A, a0, MV_EV_KEY_DOWN, 13);
	say("  repeats in 700 ms: %d\n", r - 1);
	check("a key held 0.7 s, read: repeats after 0.5 s, every 40 ms", r >= 4 && r <= 7, 1);

	/* a client in a busy loop, and the latency of a reader */
	static struct cli D = { BUSY, 500, 300, 100, 100 };
	start(&D);
	emu("EMU MOUSE 0 0 1 0\n");         /* A back on top, focused */
	emu("EMU MOUSE 0 0 0 0\n");
	quiet(50);
	uint32_t worst = 0;
	for (int k = 0; k < 10; k++) {
		a0 = A.n;
		uint32_t t0 = (uint32_t)mv_time_us();
		emu("EMU KEYS 14 14u\n");
		i = find(&A, a0, MV_EV_KEY_DOWN, 14, 500);
		uint32_t d = i >= 0 ? A.log[i].us - t0 : 999999;
		if (d > worst) worst = d;
	}
	say("cost: a key to a reader, a busy client beside: worst %lu us (with the debug line)\n", (unsigned long)worst);
	check("  a reader gets its keys with a busy client beside (< 30 ms)", worst < 30000, 1);
	check("  the busy one ran", D.drain > 1000, 1);
	mv_task_kill(D.t);

	/* one event per MV_SIG_WINDOW */
	static struct cli E = { ONEPERWAKE, 300, 300, 150, 100 };
	start(&E);
	emu("EMU KEYS 15 15u 16 16u\n");
	check("one event per wake: all of them come (MV_SIG_WINDOW stays)", find(&E, 0, MV_EV_KEY_UP, 16, 500) >= 0, 1);

	/* the focused program dies: the focus goes to the topmost other */
	mv_task_kill(E.t);
	while (__mv_alive(E.t)) quiet(1);
	a0 = A.n;
	for (int k = 0; k < 500 && find(&A, a0, MV_EV_FOCUS_IN, -1, 0) < 0; k++) quiet(1);
	check("E killed with the focus: A (topmost) gets it", find(&A, a0, MV_EV_FOCUS_IN, -1, 0) >= 0, 1);

	/* killed inside mv_event and with events queued, many times; the queues are reused */
	for (uint32_t k = 0; k < 40; k++) {
		struct mv_spawn sp = { sizeof sp, victim, 0, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "victim" };
		uint32_t g = victim_got;
		mv_tid_t v = mv_task_spawn(&sp);
		while (victim_got == g) { emu("EMU KEYS 17 17u\n"); quiet(5); }   /* each has a queue: 40 > 32 */
		emu("EMU KEYS 18 18u 18 18u\n");
		quiet(k % 7);
		mv_task_kill(v);
		while (__mv_alive(v)) quiet(1);
	}
	static struct cli F = { READ, 600, 50, 100, 100 };
	start(&F);
	emu("EMU KEYS 19 19u\n");
	check("after 40 killed: a new reader gets its keys", find(&F, 0, MV_EV_KEY_DOWN, 19, 500) >= 0, 1);
	for (int k = 0; k < 100 && __mv_wm_hw[0].x != 600; k++) quiet(1);
	check("  F (focused) on layer 0, the others baked, the desktop on 7", layers_on() == 2 && __mv_wm_hw[0].x == 600 && (__mv_wm_hw[7].ctrl & 1), 1);

	/* a program from /disk waits for a key; its exit code is the key */
	check("the fs task starts", __mv_fs_start(), 0);
	const char *av[] = { "winprog", "250", "250", "8080FF", "key", 0 };
	struct mv_exec x = { sizeof x, "/disk/winprog.mvx", av, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t p = mv_exec(&x);
	for (int k = 0; k < 3000 && __mv_wm_hw[0].x != 250; k++) quiet(1);   /* its window (focused) on layer 0 */
	say("  winprog: mv_exec %ld, layers %d\n", (long)p, layers_on());
	quiet(20);
	emu("EMU KEYS 28 28u\n");
	int32_t code = -1;
	check("winprog from /disk: its window gets the key 'y' (code 28)", (mv_proc_wait(p, &code, 3000000) == p) ? code : -1, 28);

	say("O4EV END %d WRONG\n", bad);
	__mv_wm_quit(0);
	mv_task_kill(A.t); mv_task_kill(B.t); mv_task_kill(C.t); mv_task_kill(F.t);
	__mv_fs_quit();
	return bad;
}
