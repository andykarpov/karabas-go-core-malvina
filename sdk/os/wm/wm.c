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
 * one is the kernel's to wait for (a freed block stays taken while the blitter runs). */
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

static int32_t do_open(const struct mv_win_new *n, const char *title, mv_tid_t proc)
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
	strncpy(w->title, title, sizeof w->title - 1);
	w->title[sizeof w->title - 1] = 0;
	z_top(i);
	apply();
	return (int32_t)handle(i);
}

/* copies of what the caller gave, read inside mv_forbid while it is alive */
struct copy { struct mv_win_new n; char text[64]; mv_color_t pal[256]; };

static int32_t serve(struct wm_req *q, struct copy *c, mv_tid_t proc, mv_tid_t t)
{
	if (q->m.type == WM_OPEN) return do_open(&c->n, c->text, proc);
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
	case WM_MOVE: w->x = q->a; w->y = q->b; apply(); return 0;
	case WM_RESIZE: {
		if (q->a <= 0 || q->b <= 0 || q->a > 2047 || q->b > 2047) return MV_EINVAL;
		mv_surface_t *s = mv_surface_new((uint32_t)q->a, (uint32_t)q->b, w->format, MV_SURF_CLEAR);
		if (!s) return MV_ENOMEM;
		mv_surface_t *old = w->surf;
		w->surf = s; w->w = q->a; w->h = q->b;
		apply();
		free_later(old);
		return 0;
	}
	case WM_SHOW:
		if (q->a && !w->shown && shown_count() >= LAYERS) return MV_EBUSY;
		w->shown = q->a != 0;
		if (q->a == 2) z_top(i);
		apply();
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
	static struct copy c;
	while (!quit) {
		mv_wait(pm, FRAME_US);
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
			int32_t res = (q.m.type == WM_OPEN && !q.p) ? MV_EINVAL : serve(&q, &c, proc, t);
			answer(r, t, res);
			if (quit) break;
		}
	}
	mv_forbid();
	wm_port = 0;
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

/* events, input, cursor, sprites, clipboard, the mode: О4.3 / О4.5 / later */
int32_t mv_event(struct mv_event *e, uint32_t timeout_us) { (void)e; mv_sleep_us(timeout_us == MV_FOREVER ? 1000000 : timeout_us); return 0; }
int32_t mv_event_peek(struct mv_event *e) { (void)e; return 0; }
uint32_t mv_key_down(uint32_t key) { (void)key; return 0; }
uint32_t mv_mods(void) { return 0; }
mv_err_t mv_win_cursor(mv_win_t *w, uint32_t shape) { (void)w; (void)shape; return MV_ENOSYS; }
mv_err_t mv_win_cursor_image(mv_win_t *w, mv_surface_t *s, int32_t hx, int32_t hy) { (void)w; (void)s; (void)hx; (void)hy; return MV_ENOSYS; }
mv_err_t mv_screen_mode(uint32_t w, uint32_t h) { (void)w; (void)h; return MV_ENOSYS; }
int32_t mv_sprite_get(void) { return MV_EBUSY; }
void mv_sprite_free(int32_t id) { (void)id; }
mv_err_t mv_sprite_set(int32_t id, mv_surface_t *s, int32_t x, int32_t y, int32_t show) { (void)id; (void)s; (void)x; (void)y; (void)show; return MV_ENOSYS; }
mv_err_t mv_clip_put(const char *type, const void *data, uint32_t bytes) { (void)type; (void)data; (void)bytes; return MV_ENOSYS; }
int32_t mv_clip_get(const char *type, void *buf, uint32_t size) { (void)type; (void)buf; (void)size; return MV_ENOSYS; }
