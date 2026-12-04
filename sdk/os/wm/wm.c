/* Malvina OS wm (О4.2, thin slice): the window server task and the wm slots (a built-in library, id 4).
 *
 * Only the server writes the registers of the hardware windows (they are write-only; it keeps a copy,
 * __mv_wm_hw). Each window has its own surface in video memory, made and owned by the server, drawn by
 * its program directly (gfx). In this slice every shown window is on its own hardware layer, the
 * topmost on layer 0, at most 7 (layer 7 stays for the desktop): the baking into the desktop is О4.4,
 * decorations come after the sketches are approved.
 *
 * A handle is (generation << 8 | slot) | WIN_TAG, checked against the table and the caller's process
 * (as fd_of in fs). Windows belong to the process that opened them. When it ends, the server drops their
 * layers first and frees the surfaces a frame later (the registers are latched at the end of the
 * vertical blank: until then the hardware may still show them); a blitter operation still running on
 * one is the kernel's to wait for (a freed block stays taken while the blitter runs).
 *
 * О4.3 input: the kernel's INPUT interrupt fills a ring (K_PUB->input) and signals the server. Keys go to
 * the focused window, the mouse to the window under the pointer (or the one a button was pressed in,
 * until all are up). Events of a window go to the task that opened it: one bounded queue per task, in the
 * server's memory, taken by mv_event under mv_forbid. The server never waits for a client: a full queue
 * loses the new event (counted), mouse moves to the same window merge into the last unread one, a key
 * repeats only after the previous repeat was read. */
#include <string.h>
#include "wm.h"
#include "gfx.h"
#include "../kernel/kernel.h"
#include "../exec/libs.h"
#include "mv/hw.h"
#include "wmsrv.h"

#define WMAX 32
#define LAYERS 7                        /* 0 .. 6 for windows, 7 the desktop's */
#define WIN_TAG 0x40000000u
#define FRAME_US 20000                  /* a frame and a bit: the registers written are latched by then */
#define WM_PRI 14                       /* above programs, below fs */

struct win {
	mv_tid_t owner;                 /* its process; 0: a free slot */
	uint32_t gen;
	mv_surface_t *surf;
	int32_t x, y, w, h;
	uint32_t flags, format, alpha;
	int shown;
	mv_tid_t task;                  /* the task that opened it: its events go there */
	char title[64];
};
static struct win wins[WMAX];
static uint8_t zorder[WMAX];            /* slots, the topmost first */
static int nz;
static mv_port_t *wm_port;
static volatile int quit, keep_screen;
hw_win_t __mv_wm_hw[8];                 /* what the server wrote to the window registers (the tests) */
static struct { mv_surface_t *s; uint64_t due; } dead[WMAX * 2];   /* surfaces freed a frame after their layer */

static uint32_t handle(int i) { return WIN_TAG | wins[i].gen << 8 | (uint32_t)i; }
static int win_of(uint32_t h, mv_tid_t proc)
{
	if ((h & 0xC0000000u) != WIN_TAG) return -1;
	int i = (int)(h & 0xFF);
	if (i >= WMAX || !wins[i].owner || wins[i].gen != (h >> 8 & 0x3FFFFF) || wins[i].owner != proc) return -1;
	return i;
}

/* the registers from the table: shown windows in z order on layers 0, 1, ... */
static void apply(void)
{
	int l = 0;
	for (int k = 0; k < nz && l < LAYERS; k++) {
		struct win *w = &wins[zorder[k]];
		if (!w->shown) continue;
		struct mv_surface_info in = { sizeof in };
		mv_surface_info(w->surf, &in);
		hw_win_t r = { (uint16_t)(1 | w->format << 1 | (w->flags & MV_WIN_SHADOW ? WIN_SHADOW : 0) | WIN_ALPHA(w->alpha)),
		               (int16_t)w->x, (int16_t)w->y, (uint16_t)w->w, (uint16_t)w->h, 0, in.vram, (uint16_t)in.stride, { 0 } };
		__mv_wm_hw[l++] = r;
	}
	for (; l < 8; l++) memset(&__mv_wm_hw[l], 0, sizeof __mv_wm_hw[l]);
	for (int i = 0; i < 8; i++) {   /* CTRL last: a layer turned on sees its own address */
		volatile hw_win_t *v = &VID_WIN[i];
		v->ctrl = 0;
		v->x = __mv_wm_hw[i].x; v->y = __mv_wm_hw[i].y; v->w = __mv_wm_hw[i].w ? __mv_wm_hw[i].w : 1; v->h = __mv_wm_hw[i].h ? __mv_wm_hw[i].h : 1;
		v->base = __mv_wm_hw[i].base; v->stride = __mv_wm_hw[i].stride;
		v->ctrl = __mv_wm_hw[i].ctrl;
	}
}

static int shown_count(void)
{
	int n = 0;
	for (int i = 0; i < WMAX; i++) n += wins[i].owner && wins[i].shown;
	return n;
}

static void z_remove(int i)
{
	for (int k = 0; k < nz; k++)
		if (zorder[k] == i) { memmove(&zorder[k], &zorder[k + 1], (size_t)(nz - k - 1)); nz--; return; }
}
static void z_top(int i)
{
	z_remove(i);
	memmove(&zorder[1], &zorder[0], (size_t)nz);
	zorder[0] = (uint8_t)i;
	nz++;
}

static void free_later(mv_surface_t *s)
{
	for (int k = 0; k < WMAX * 2; k++)
		if (!dead[k].s) { dead[k].s = s; dead[k].due = mv_time_us() + FRAME_US; return; }
	mv_sleep_us(FRAME_US);          /* full: wait the frame here */
	mv_surface_free(s);
}
static void free_due(int all)
{
	uint64_t now = mv_time_us();
	for (int k = 0; k < WMAX * 2; k++)
		if (dead[k].s && (all || now >= dead[k].due)) { mv_surface_free(dead[k].s); dead[k].s = 0; }
}

static int focus = -1, hover = -1, grab = -1;   /* windows (slots): the keyboard's, under the pointer, holding the mouse */
static void gone(int i);
static void pointer_check(void);
static void set_focus(int i);
static void push(int i, uint8_t type, int32_t a, int32_t b);

/* a window goes: its layer first, its surface a frame later */
static void drop(int i)
{
	struct win *w = &wins[i];
	mv_surface_t *s = w->surf;
	z_remove(i);
	w->owner = 0;
	w->surf = 0;
	apply();
	free_later(s);
	gone(i);
}

static uint32_t reaped_at = ~0u;
static void reap(void)                  /* the windows of ended processes */
{
	uint32_t e = K_PUB->ended;
	if (e == reaped_at) return;
	reaped_at = e;
	for (int i = 0; i < WMAX; i++)
		if (wins[i].owner && !__mv_alive(wins[i].owner)) drop(i);
}

static int32_t do_open(const struct mv_win_new *n, const char *title, mv_tid_t proc, mv_tid_t task)
{
	if (n->w <= 0 || n->h <= 0 || n->w > 2047 || n->h > 2047 || n->format > MV_FMT_ARGB4444) return MV_EINVAL;
	int show = !(n->flags & MV_WIN_HIDDEN);
	if (show && shown_count() >= LAYERS) return MV_EBUSY;
	int i;
	for (i = 0; i < WMAX && wins[i].owner; i++) ;
	if (i == WMAX) return MV_EMFILE;
	mv_surface_t *s = mv_surface_new((uint32_t)n->w, (uint32_t)n->h, n->format, MV_SURF_CLEAR);
	if (!s) return MV_ENOMEM;
	struct win *w = &wins[i];
	w->gen = (w->gen + 1) & 0x3FFFFF;
	w->owner = proc;
	w->surf = s;
	w->w = n->w; w->h = n->h;
	w->x = n->x == MV_WIN_CENTER ? (800 - n->w) / 2 : n->x;
	w->y = n->y == MV_WIN_CENTER ? (600 - n->h) / 2 : n->y;
	w->flags = n->flags; w->format = n->format;
	w->alpha = n->alpha ? (n->alpha > 255 ? 255 : n->alpha) : 255;
	w->shown = show;
	w->task = task;
	strncpy(w->title, title, sizeof w->title - 1);
	w->title[sizeof w->title - 1] = 0;
	z_top(i);
	apply();
	if (show && !(n->flags & MV_WIN_NOFOCUS)) set_focus(i);
	pointer_check();
	return (int32_t)handle(i);
}

/* copies of what the caller gave, read inside mv_forbid while it is alive */
struct copy { struct mv_win_new n; char text[64]; mv_color_t pal[256]; };

static int32_t serve(struct wm_req *q, struct copy *c, mv_tid_t proc, mv_tid_t t)
{
	if (q->m.type == WM_OPEN) return do_open(&c->n, c->text, proc, t);
	if (q->m.type == WM_QUIT) {
		if (!q->a) for (int i = 0; i < WMAX; i++) if (wins[i].owner) drop(i);
		quit = 1;
		keep_screen = q->a != 0;
		return 0;
	}
	if (q->m.type == WM_SCREEN) {
		struct mv_screen_info si = { sizeof si, 800, 600, 60, 8, (uint32_t)(LAYERS - shown_count()), 4, 3, { 0, 0, 800, 600 } };
		mv_forbid();
		if (__mv_alive(t)) { struct mv_screen_info *o = q->out; uint32_t n = o->size < sizeof si ? o->size : sizeof si; si.size = n; memcpy(o, &si, n); }
		mv_permit();
		return 0;
	}
	int i = win_of(q->win, proc);
	if (i < 0) return MV_EINVAL;
	struct win *w = &wins[i];
	switch (q->m.type) {
	case WM_CLOSE: drop(i); return 0;
	case WM_SURFACE: return (int32_t)w->surf;
	case WM_UPDATE: return 0;       /* on a layer: what it draws shows at once (baked windows: О4.4) */
	case WM_MOVE: w->x = q->a; w->y = q->b; apply(); push(i, MV_EV_MOVE, q->a, q->b); pointer_check(); return 0;
	case WM_RESIZE: {
		if (q->a <= 0 || q->b <= 0 || q->a > 2047 || q->b > 2047) return MV_EINVAL;
		mv_surface_t *s = mv_surface_new((uint32_t)q->a, (uint32_t)q->b, w->format, MV_SURF_CLEAR);
		if (!s) return MV_ENOMEM;
		mv_surface_t *old = w->surf;
		w->surf = s; w->w = q->a; w->h = q->b;
		apply();
		free_later(old);
		push(i, MV_EV_RESIZE, q->a, q->b);
		pointer_check();
		return 0;
	}
	case WM_SHOW:
		if (q->a && !w->shown && shown_count() >= LAYERS) return MV_EBUSY;
		w->shown = q->a != 0;
		if (q->a == 2) z_top(i);
		apply();
		if (!w->shown) {          /* still there: it is told it lost the keyboard and the mouse */
			if (focus == i) push(i, MV_EV_FOCUS_OUT, 0, 0);
			if (hover == i) push(i, MV_EV_LEAVE, 0, 0);
			gone(i);
		}
		else if (q->a == 2 && !(w->flags & MV_WIN_NOFOCUS)) set_focus(i);
		pointer_check();
		return 0;
	case WM_TITLE: strncpy(w->title, c->text, sizeof w->title - 1); return 0;
	case WM_ALPHA: w->alpha = q->a > 255 ? 255 : (uint32_t)q->a; apply(); return 0;
	case WM_PALETTE: return 0;      /* CLUT8 windows: the palette of the focused one (О4.3, focus) */
	case WM_RECT: {
		mv_rect_t r = { (int16_t)w->x, (int16_t)w->y, (int16_t)w->w, (int16_t)w->h };
		mv_forbid();
		if (__mv_alive(t)) { if (q->out) *(mv_rect_t *)q->out = r; if (q->out2) *(mv_rect_t *)q->out2 = r; }
		mv_permit();
		return 0;
	}
	}
	return MV_ENOSYS;
}

/* ---------------------------------------------------------------- О4.3 input, focus, events */
#define QMAX 32
#define QLEN 16
#define REPEAT_DELAY_US 500000
#define REPEAT_US 40000
struct wev {                            /* an event as queued (struct mv_event without its text) */
	uint8_t type, button, buttons, pad;
	uint16_t mods, key;
	uint32_t win, time_ms, ch;
	int16_t x, y, dx, dy, w, h;
};
struct evq { mv_tid_t task; uint8_t head, n; struct wev ev[QLEN]; };
static struct evq qs[QMAX];
uint32_t __mv_wm_lost;                  /* events lost to full queues (the tests) */
static uint8_t keys[32];                /* HID keys held now */
static volatile uint32_t mods;
static int32_t cx = 400, cy = 300;      /* the pointer */
static uint32_t cbuttons;
static uint16_t rep_key;
static uint64_t rep_due;
int32_t __mv_wm_pointer[2];             /* where the server has the pointer (the tests; the cursor is О4.5) */

static int alive_win(int i) { return i >= 0 && wins[i].owner && wins[i].shown; }

static struct evq *queue_of(mv_tid_t t, int make)
{
	struct evq *f = 0;
	for (int k = 0; k < QMAX; k++) {
		if (qs[k].task == t) return &qs[k];
		if (!f && (!qs[k].task || !__mv_alive(qs[k].task))) f = &qs[k];
	}
	if (!make || !f) return 0;
	f->task = t; f->head = 0; f->n = 0;
	return f;
}

static uint32_t in_ms;                  /* != 0: the time of the input entry being handled */
static void push_ev(mv_tid_t t, struct wev *e)
{
	e->time_ms = in_ms ? in_ms : (uint32_t)(mv_time_us() / 1000);
	mv_forbid();                    /* mv_event takes from the queue under mv_forbid */
	struct evq *q = __mv_alive(t) ? queue_of(t, 1) : 0;
	if (!q) { if (__mv_alive(t)) __mv_wm_lost++; mv_permit(); return; }
	if (e->type == MV_EV_MOUSE_MOVE && q->n) {
		struct wev *l = &q->ev[(q->head + q->n - 1) % QLEN];
		if (l->type == MV_EV_MOUSE_MOVE && l->win == e->win) {
			l->x = e->x; l->y = e->y; l->dx += e->dx; l->dy += e->dy; l->buttons = e->buttons; l->mods = e->mods;
			l->time_ms = e->time_ms;
			mv_permit();
			return;
		}
	}
	if (q->n == QLEN) { __mv_wm_lost++; mv_permit(); return; }
	q->ev[(q->head + q->n) % QLEN] = *e;
	q->n++;
	mv_signal(t, MV_SIG_WINDOW);
	mv_permit();
}

/* an event for window i; MOUSE_MOVE / ENTER / BUTTON / WHEEL: a, b unused, the pointer in its content */
static void push(int i, uint8_t type, int32_t a, int32_t b)
{
	if (i < 0 || !wins[i].owner) return;
	struct win *w = &wins[i];
	struct wev e = { type, 0, (uint8_t)cbuttons, 0, (uint16_t)mods, 0, handle(i), 0, 0,
	                 (int16_t)(cx - w->x), (int16_t)(cy - w->y), 0, 0, 0, 0 };
	if (type == MV_EV_MOVE) { e.x = (int16_t)a; e.y = (int16_t)b; }
	if (type == MV_EV_RESIZE) { e.w = (int16_t)a; e.h = (int16_t)b; }
	push_ev(w->task, &e);
}

static int win_at(int32_t x, int32_t y)
{
	for (int k = 0; k < nz; k++) {
		struct win *w = &wins[zorder[k]];
		if (w->shown && x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h) return zorder[k];
	}
	return -1;
}

static void set_focus(int i)
{
	if (i == focus) return;
	int old = focus;
	focus = i;
	rep_key = 0;
	if (alive_win(old)) push(old, MV_EV_FOCUS_OUT, 0, 0);
	if (i >= 0) push(i, MV_EV_FOCUS_IN, 0, 0);
}

static void pointer_check(void)        /* ENTER / LEAVE when what is under the pointer changed */
{
	int u = grab >= 0 ? grab : win_at(cx, cy);
	if (u == hover) return;
	if (alive_win(hover)) push(hover, MV_EV_LEAVE, 0, 0);
	hover = u;
	if (u >= 0) push(u, MV_EV_ENTER, 0, 0);
}

/* window i went (closed, its program ended) or was hidden: focus to the topmost one that takes it */
static void gone(int i)
{
	if (grab == i) grab = -1;
	if (hover == i) hover = -1;
	if (focus == i) {
		focus = -1;
		rep_key = 0;
		for (int k = 0; k < nz; k++) {
			struct win *w = &wins[zorder[k]];
			if (w->owner && w->shown && !(w->flags & MV_WIN_NOFOCUS)) { set_focus(zorder[k]); break; }
		}
	}
	pointer_check();
}

/* the built-in EN keymap (US layout): a stand-in for locale's mv_key_char until О6 */
static uint32_t key_char(uint32_t k, uint32_t m)
{
	static const char lo[] = "abcdefghijklmnopqrstuvwxyz1234567890\n\033\b\t -=[]\\\\;'`,./";
	static const char hi[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\n\033\b\t _+{}||:\"~<>?";
	if (m & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI) || k < 0x04 || k > 0x38) return 0;
	int sh = (m & MV_MOD_SHIFT) != 0;
	if (k <= 0x1D && (m & MV_MOD_CAPS)) sh = !sh;
	return (uint8_t)(sh ? hi : lo)[k - 0x04];
}

static void key_event(uint16_t v)
{
	uint32_t k = v & 0xFF;
	int up = (v & 0x8000) != 0;
	if (up) keys[k >> 3] &= (uint8_t)~(1u << (k & 7)); else keys[k >> 3] |= (uint8_t)(1u << (k & 7));
	if (k >= 0xE0 && k <= 0xE7) {
		static const uint8_t bit[4] = { MV_MOD_CTRL, MV_MOD_SHIFT, MV_MOD_ALT, MV_MOD_GUI };
		uint32_t b = bit[k & 3], other = k ^ 4;
		if (up && !(keys[other >> 3] & (1u << (other & 7)))) mods &= ~b;
		if (!up) mods |= b;
	}
	if (k == 0x39 && !up) mods ^= MV_MOD_CAPS;
	if (focus < 0) return;
	struct wev e = { up ? MV_EV_KEY_UP : MV_EV_KEY_DOWN, 0, (uint8_t)cbuttons, 0, (uint16_t)mods, (uint16_t)k, handle(focus), 0, 0, 0, 0, 0, 0, 0, 0 };
	push_ev(wins[focus].task, &e);
	if (up) { if (k == rep_key) rep_key = 0; return; }
	uint32_t ch = key_char(k, mods);
	if (ch) { e.type = MV_EV_CHAR; e.ch = ch; push_ev(wins[focus].task, &e); }
	if (k < 0xE0 && k != 0x39) { rep_key = (uint16_t)k; rep_due = mv_time_us() + REPEAT_DELAY_US; }
}
static void key_again(uint32_t k)       /* a repeat: KEY_DOWN (and CHAR), the state as it is */
{
	struct wev e = { MV_EV_KEY_DOWN, 0, (uint8_t)cbuttons, 0, (uint16_t)mods, (uint16_t)k, handle(focus), 0, 0, 0, 0, 0, 0, 0, 0 };
	push_ev(wins[focus].task, &e);
	uint32_t ch = key_char(k, mods);
	if (ch) { e.type = MV_EV_CHAR; e.ch = ch; push_ev(wins[focus].task, &e); }
}

static int unread_key(mv_tid_t t, uint32_t k)   /* a KEY_DOWN of k still in t's queue */
{
	int r = 0;
	mv_forbid();
	struct evq *q = queue_of(t, 0);
	for (int j = 0; q && j < q->n; j++) {
		struct wev *e = &q->ev[(q->head + j) % QLEN];
		if (e->type == MV_EV_KEY_DOWN && e->key == k) r = 1;
	}
	mv_permit();
	return r;
}
static void repeat(void)
{
	if (!rep_key || focus < 0 || mv_time_us() < rep_due) return;
	rep_due = mv_time_us() + REPEAT_US;
	if (unread_key(wins[focus].task, rep_key)) return;
	key_again(rep_key);
}

static void mouse_event(const struct k_input_ev *m)
{
	if (m->dx || m->dy) {
		cx += m->dx; cy += m->dy;
		if (cx < 0) cx = 0;
		if (cx > 799) cx = 799;
		if (cy < 0) cy = 0;
		if (cy > 599) cy = 599;
		pointer_check();
		int t = grab >= 0 ? grab : hover;
		if (t >= 0) {
			struct win *w = &wins[t];
			struct wev e = { MV_EV_MOUSE_MOVE, 0, (uint8_t)cbuttons, 0, (uint16_t)mods, 0, handle(t), 0, 0,
			                 (int16_t)(cx - w->x), (int16_t)(cy - w->y), m->dx, m->dy, 0, 0 };
			push_ev(w->task, &e);
		}
	}
	uint32_t nb = m->buttons, ch = nb ^ cbuttons;
	for (uint32_t b = 0; b < 3; b++) {
		if (!(ch & 1u << b)) continue;
		int down = (nb >> b) & 1;
		if (down) {
			if (!cbuttons) {        /* the first button: the window under the pointer gets the focus and the mouse */
				int u = win_at(cx, cy);
				if (u >= 0 && !(wins[u].flags & MV_WIN_NOFOCUS)) { if (zorder[0] != u) { z_top(u); apply(); } set_focus(u); }
				else if (u < 0) set_focus(-1);
				grab = u;
			}
			cbuttons |= 1u << b;
		} else cbuttons &= ~(1u << b);
		if (grab >= 0) {
			struct wev e = { down ? MV_EV_BUTTON_DOWN : MV_EV_BUTTON_UP, (uint8_t)(b + 1), (uint8_t)cbuttons, 0, (uint16_t)mods, 0, handle(grab), 0, 0,
			                 (int16_t)(cx - wins[grab].x), (int16_t)(cy - wins[grab].y), 0, 0, 0, 0 };
			push_ev(wins[grab].task, &e);
		}
		if (!cbuttons) { grab = -1; pointer_check(); }
	}
	if (m->wheel) {
		int t = grab >= 0 ? grab : win_at(cx, cy);
		if (t >= 0) {
			struct wev e = { MV_EV_WHEEL, 0, (uint8_t)cbuttons, 0, (uint16_t)mods, 0, handle(t), 0, 0,
			                 (int16_t)(cx - wins[t].x), (int16_t)(cy - wins[t].y), 0, m->wheel, 0, 0 };
			push_ev(wins[t].task, &e);
		}
	}
}

static void input(void)
{
	struct k_input *r = K_PUB->input;
	while (r->tail != r->head) {
		struct k_input_ev e = r->ev[r->tail];
		r->tail = (uint16_t)((r->tail + 1) % K_INPUT_N);
		uint64_t now = mv_time_us();
		in_ms = (uint32_t)((now - (uint32_t)((uint32_t)now - e.us)) / 1000) | 1;
		if (e.type == K_IN_KEY) key_event(e.key);
		else mouse_event(&e);
	}
	in_ms = 0;
	repeat();
	__mv_wm_pointer[0] = cx; __mv_wm_pointer[1] = cy;
}

static void answer(struct wm_req *r, mv_tid_t t, int32_t result)
{
	mv_forbid();
	if (__mv_alive(t)) { r->result = result; r->done = 1; mv_signal(t, MV_SIG_WM); }
	mv_permit();
}

static int32_t wm_main(void *arg)
{
	(void)arg;
	mv_port_t *port = mv_port_create(0);
	if (!port) return MV_ENOMEM;
	VID_BACKCOL = 0x203040;         /* the desktop until О4.4 */
	apply();
	mv_forbid();
	wm_port = port;
	mv_permit();
	uint32_t pm = mv_port_signal(port);
	int32_t bit = mv_signal_alloc();
	uint32_t im = bit < 0 ? 0 : 1u << bit;
	mv_forbid();
	K_PUB->input_task = mv_task_self();     /* INPUT's interrupt signals wm from here on */
	K_PUB->input_mask = im;
	K_PUB->input->tail = K_PUB->input->head;   /* what came before wm (the boot) is nobody's */
	mv_permit();
	static struct copy c;
	while (!quit) {
		uint32_t to = FRAME_US;
		if (rep_key) { uint64_t now = mv_time_us(); to = rep_due <= now ? 0 : (rep_due - now < to ? (uint32_t)(rep_due - now) : to); }
		if (to) mv_wait(pm | im, to);
		input();
		free_due(0);
		reap();
		for (;;) {
			struct wm_req q, *r;
			mv_tid_t t = 0, proc = 0;
			mv_forbid();
			r = (struct wm_req *)mv_msg_get(port);
			if (r) {
				t = r->m.sender;
				if (__mv_alive(t)) {
					q = *r;
					proc = K_PUB->tasks[t & 0xFF].process;
					if (q.m.type == WM_OPEN && q.p) {
						memcpy(&c.n, q.p, sizeof c.n);
						c.text[0] = 0;
						if (c.n.title) { strncpy(c.text, c.n.title, sizeof c.text - 1); c.text[sizeof c.text - 1] = 0; }
					}
					if (q.m.type == WM_TITLE && q.p) { strncpy(c.text, q.p, sizeof c.text - 1); c.text[sizeof c.text - 1] = 0; }
				} else r = 0;
			}
			mv_permit();
			if (!r) { if (t) continue; break; }
			reap();
			input();
			int32_t res = (q.m.type == WM_OPEN && !q.p) ? MV_EINVAL : serve(&q, &c, proc, t);
			answer(r, t, res);
			if (quit) break;
		}
	}
	mv_forbid();
	wm_port = 0;
	K_PUB->input_task = 0;
	mv_permit();
	if (!keep_screen) free_due(1);
	mv_port_delete(port);
	return 0;
}

int32_t __mv_wm_start(void)
{
	if (wm_port) return 0;
	struct mv_spawn sp = { sizeof sp, wm_main, 0, 8192, WM_PRI, { 3, 0, 0 }, "wm" };   /* a system process */
	mv_tid_t t = mv_task_spawn(&sp);
	if (t < 0) return t;
	while (!wm_port && __mv_alive(t)) mv_sleep_us(1000);
	return wm_port ? 0 : MV_ENOMEM;
}

/* ---------------------------------------------------------------- the slots, in the caller's task */
static int32_t call(struct wm_req *r, uint32_t type)
{
	mv_forbid();
	mv_port_t *p = wm_port;
	if (!p) { mv_permit(); return MV_ENOSYS; }
	r->m.size = sizeof *r;
	r->m.reply = 0;
	r->m.type = type;
	r->done = 0;
	mv_signal_check(MV_SIG_WM);
	mv_msg_put(p, &r->m);
	mv_permit();
	while (!r->done) mv_wait(MV_SIG_WM, MV_FOREVER);
	return r->result;
}
static void set_errno(int32_t e) { K_PUB->cur->errno_ = -e; }

mv_err_t __mv_wm_quit(int32_t keep) { struct wm_req r = { .a = keep }; return call(&r, WM_QUIT); }

mv_win_t *mv_win_open(const struct mv_win_new *n)
{
	if (!n || n->size < sizeof *n) { set_errno(MV_EINVAL); return 0; }
	struct wm_req r = { .p = n };
	int32_t h = call(&r, WM_OPEN);
	if (h < 0) { set_errno(h); return 0; }
	return (mv_win_t *)(uint32_t)h;
}
void mv_win_close(mv_win_t *w) { struct wm_req r = { .win = (uint32_t)w }; call(&r, WM_CLOSE); }
mv_surface_t *mv_win_surface(mv_win_t *w)
{
	struct wm_req r = { .win = (uint32_t)w };
	int32_t s = call(&r, WM_SURFACE);
	return s < 0 && s > -256 ? 0 : (mv_surface_t *)s;
}
void mv_win_update(mv_win_t *w, const mv_rect_t *rc) { (void)rc; struct wm_req r = { .win = (uint32_t)w }; call(&r, WM_UPDATE); }
mv_err_t mv_win_move(mv_win_t *w, int32_t x, int32_t y) { struct wm_req r = { .win = (uint32_t)w, .a = x, .b = y }; return call(&r, WM_MOVE); }
mv_err_t mv_win_resize(mv_win_t *w, int32_t width, int32_t height) { struct wm_req r = { .win = (uint32_t)w, .a = width, .b = height }; return call(&r, WM_RESIZE); }
mv_err_t mv_win_show(mv_win_t *w, int32_t show) { struct wm_req r = { .win = (uint32_t)w, .a = show }; return call(&r, WM_SHOW); }
mv_err_t mv_win_title(mv_win_t *w, const char *title) { if (!title) return MV_EINVAL; struct wm_req r = { .win = (uint32_t)w, .p = title }; return call(&r, WM_TITLE); }
mv_err_t mv_win_rect(mv_win_t *w, mv_rect_t *content, mv_rect_t *outer) { struct wm_req r = { .win = (uint32_t)w, .out = content, .out2 = outer }; return call(&r, WM_RECT); }
mv_err_t mv_win_alpha(mv_win_t *w, uint32_t alpha) { struct wm_req r = { .win = (uint32_t)w, .a = (int32_t)alpha }; return call(&r, WM_ALPHA); }
mv_err_t mv_win_palette(mv_win_t *w, uint32_t first, uint32_t n, const mv_color_t *colors)
{ struct wm_req r = { .win = (uint32_t)w, .a = (int32_t)first, .b = (int32_t)n, .p = colors }; return call(&r, WM_PALETTE); }
void mv_screen_info(struct mv_screen_info *i) { if (!i || i->size < 8) return; struct wm_req r = { .out = i }; call(&r, WM_SCREEN); }

/* events: the caller's queue in the server's memory, under mv_forbid; MV_SIG_WINDOW stays set while
 * something is left in it (a program waiting for it with other bits takes one event per wake) */
static int take(struct mv_event *e, int pop)
{
	mv_tid_t self = mv_task_self();
	struct wev w;
	mv_forbid();
	struct evq *q = queue_of(self, 0);
	if (!q || q->task != self || !q->n) { mv_permit(); return 0; }
	w = q->ev[q->head];
	if (pop) {
		q->head = (uint8_t)((q->head + 1) % QLEN);
		q->n--;
		if (q->n) mv_signal(self, MV_SIG_WINDOW);
	}
	mv_permit();
	struct mv_event x;
	memset(&x, 0, sizeof x);
	uint32_t n = e->size < sizeof x ? e->size : sizeof x;
	x.size = n; x.type = w.type; x.win = (mv_win_t *)w.win; x.time_ms = w.time_ms; x.mods = w.mods;
	x.x = w.x; x.y = w.y; x.dx = w.dx; x.dy = w.dy; x.w = w.w; x.h = w.h; x.key = w.key; x.ch = w.ch;
	x.button = w.button; x.buttons = w.buttons;
	memcpy(e, &x, n);
	return 1;
}
int32_t mv_event(struct mv_event *e, uint32_t timeout_us)
{
	if (!e || e->size < 8) return MV_EINVAL;
	uint64_t end = timeout_us == MV_FOREVER ? 0 : mv_time_us() + timeout_us;
	for (;;) {
		if (take(e, 1)) return 1;
		uint32_t left = MV_FOREVER;
		if (timeout_us != MV_FOREVER) {
			uint64_t now = mv_time_us();
			if (now >= end) return 0;
			left = (uint32_t)(end - now);
		}
		if (mv_wait(MV_SIG_WINDOW | MV_SIG_BREAK, left) & MV_SIG_BREAK) return MV_EINTR;
	}
}
int32_t mv_event_peek(struct mv_event *e) { if (!e || e->size < 8) return MV_EINVAL; return take(e, 0); }
uint32_t mv_key_down(uint32_t key) { return key < 256 && (keys[key >> 3] >> (key & 7) & 1); }
uint32_t mv_mods(void) { return mods; }
mv_err_t mv_win_cursor(mv_win_t *w, uint32_t shape) { (void)w; (void)shape; return MV_ENOSYS; }
mv_err_t mv_win_cursor_image(mv_win_t *w, mv_surface_t *s, int32_t hx, int32_t hy) { (void)w; (void)s; (void)hx; (void)hy; return MV_ENOSYS; }
mv_err_t mv_screen_mode(uint32_t w, uint32_t h) { (void)w; (void)h; return MV_ENOSYS; }
int32_t mv_sprite_get(void) { return MV_EBUSY; }
void mv_sprite_free(int32_t id) { (void)id; }
mv_err_t mv_sprite_set(int32_t id, mv_surface_t *s, int32_t x, int32_t y, int32_t show) { (void)id; (void)s; (void)x; (void)y; (void)show; return MV_ENOSYS; }
mv_err_t mv_clip_put(const char *type, const void *data, uint32_t bytes) { (void)type; (void)data; (void)bytes; return MV_ENOSYS; }
int32_t mv_clip_get(const char *type, void *buf, uint32_t size) { (void)type; (void)buf; (void)size; return MV_ENOSYS; }
