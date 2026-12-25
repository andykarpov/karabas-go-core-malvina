/* Malvina OS wm (О4.2, thin slice): the window server task and the wm slots (a built-in library, id 4).
 *
 * Only the server writes the registers of the hardware windows (they are write-only; it keeps a copy,
 * __mv_wm_hw). Each window has its own surface in video memory, made and owned by the server, drawn by
 * its program directly (gfx). О4.4: the focused window (and those above it, and the ones that cannot be
 * baked: not opaque RGB565, MV_WIN_LAYER) are on hardware layers 0..6 in z order; all others are baked
 * into the desktop on layer 7 with their shadows - the hardware's formula done by the CPU, rounded to
 * RGB565, each over what is under it (shadows stack: user, 2026-12-05). The desktop has two buffers: a
 * change is drawn into the hidden one from the windows' surfaces (only the damaged rectangle), then the
 * buffer and the layers change in one write of the registers just after a frame began (they are
 * latched at its end): a window going to a layer or back never shows half done. Decorations come after
 * their sketches are approved.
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
 * repeats only after the previous repeat was read.
 *
 * О4.7 frames and title bars (MV_WIN_DECOR, style B: docs/sketches/o4-frame.png, frame.h): the window's
 * surface is the outer one - a 1-pixel border, the title bar, the content - and the program gets a view of
 * the content. struct win x, y, w, h are the outer rectangle (layers, baking, shadows as before), ox, oy
 * where the content starts in it. Positions (open, move, MV_EV_MOVE) are the outer top-left; sizes (open,
 * resize, MV_EV_RESIZE) the content's; mouse events are in the content, the frame's are the server's. */
#include <string.h>
#include <strings.h>
#include "wm.h"
#include "gfx.h"
#include "locale.h"
#include "l10n.h"
#include "../kernel/kernel.h"
#include "../exec/libs.h"
#include "mv/hw.h"
#include "wmsrv.h"
#include "cursors.h"
#include "frame.h"
#include "desk.h"
#include "folder.h"
#include "groups.h"
#include "os/mvx2.h"
#include "os/mvx2info.h"
#include "dos.h"
#include "menu.h"
#include "autostart.h"
#include "snd.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#include "../ui/look.h"                 /* О7.4: the volume's popover drawn as ui draws its slider and check */
#include "../ui/dark.h"                 /* О27: their dark pairs */
#include "../pics/bootlook.h"           /* О8: the boot screen's bar and step */
#include "../gfx/mvp.h"                 /* О8: the wallpaper */
#pragma GCC diagnostic pop

mv_surface_t *__mv_surface_view(mv_surface_t *s, int32_t x, int32_t y, int32_t w, int32_t h);   /* gfx.c */

#define WMAX 32
#define LAYERS 6                        /* windows: at most 6 layers; one more for the menus (О4.7), 7 the desktop's */
#define WIN_TAG 0x40000000u
#define CLIP_MAX 65536                  /* О4.7: the clipboard's record at most */
#define CLIP_TYPE 64
#define FRAME_US 20000                  /* a frame and a bit: the registers written are latched by then */
#define WM_PRI 14                       /* above programs, below fs */

struct brect { int32_t x0, y0, x1, y1; };   /* x1, y1 excluded; empty: x1 <= x0 */
/* Б2.3: libc's memcmp goes byte by byte (-Os: ~60 clocks a byte on the 68000); the registers' 256 bytes were compared
 * on every update (~300 a second while programs start: 20 M clocks). Aligned words, n a multiple of 4. */
static int differ32(const void *a, const void *b, uint32_t n)
{
	const uint32_t *x = a, *y = b;
	for (n /= 4; n; n--) if (*x++ != *y++) return 1;
	return 0;
}
struct win {
	mv_tid_t owner;                 /* its process; 0: a free slot */
	uint32_t gen;
	mv_surface_t *surf;             /* the outer rectangle: what the layer shows, what is baked */
	mv_surface_t *all;              /* О27: its memory: with the normal title's height; with the small one surf is a view of its lower rows */
	int32_t x, y, w, h;
	uint32_t flags, format, alpha;
	int shown;
	mv_tid_t task;                  /* the task that opened it: its events go there */
	int layered;                    /* on a hardware layer (else baked into the desktop) */
	struct brect bk;                /* where it is baked now with its shadow (empty: not baked) */
	uint32_t cursor;                /* MV_CURSOR_* over it */
	mv_surface_t *cimg;             /* its own cursor (ARGB4444 32 x 32, the server's copy) or 0 */
	int16_t chx, chy;
	char title[64];
	mv_surface_t *view;             /* О4.7: the content the program draws (= surf when undecorated) */
	int32_t ox, oy;                 /* where the content starts in the outer rectangle */
	int32_t min_w, min_h;           /* MV_WIN_RESIZE limits of the content */
	uint8_t hot, press;             /* the frame's button under the pointer, pressed (Z_MIN ..), 0 */
	uint8_t mini;                   /* minimised: not shown, in the Dock */
	uint8_t maxed;                  /* maximised: where it was, outer x, y and content w, h */
	int32_t rx, ry, rw, rh;
	struct menu *menu;              /* О4.7: its menu (the server's copy) or 0 */
	uint32_t fseq;                  /* when it last got the focus */
	uint8_t opens;                  /* О6.2 (OS-API 61 о): it takes MV_EV_OPEN for its program */
	struct brect late;              /* О55: drawn again while it was covered: not in the desktop yet (the screen's coordinates) */
	uint8_t unseen;                 /* О55 (OS-API 102): the last MV_EV_VISIBLE it was sent said 0 */
	uint32_t fflags;                /* Н3.0 (OS-API 80): full screen (MV_WIN_FULLSCREEN in flags): its flags and content */
	int32_t fx, fy, fw, fh;         /* rectangle to go back to */
};
static struct win wins[WMAX];
static uint8_t zorder[WMAX];            /* slots, the topmost first */
static int nz;
static mv_port_t *wm_port;
static volatile int quit, keep_screen;
hw_win_t __mv_wm_hw[8];                 /* what the server wrote to the window registers (the tests) */
int __mv_wm_hw_pop;                     /* О15.2: layer 0 of __mv_wm_hw is the menu / tooltip / Alt+Tab (the windows have shadows too) */
static struct { mv_surface_t *s; uint64_t due; } dead[WMAX * 3];   /* surfaces freed a frame after their layer */

static uint32_t handle(int i) { return WIN_TAG | wins[i].gen << 8 | (uint32_t)i; }
static int win_of(uint32_t h, mv_tid_t proc)
{
	if ((h & 0xC0000000u) != WIN_TAG) return -1;
	int i = (int)(h & 0xFF);
	if (i >= WMAX || !wins[i].owner || wins[i].gen != (h >> 8 & 0x3FFFFF) || wins[i].owner != proc) return -1;
	return i;
}

static int focus = -1, hover = -1, grab = -1;   /* windows (slots): the keyboard's, under the pointer, holding the mouse */
static int drag = -1;                   /* О4.5: the window dragged (Alt + the left button) */
static void cursor_pick(void);
static void cursor_init(void);
static int32_t serve_sprite(const struct wm_req *q, mv_tid_t proc);
static int sprite_surface(const void *p, uint32_t *base);
static mv_tid_t spr_owner[4];           /* sprites 1 .. 3: the process that has it */
static mv_tid_t mtx_owner;              /* О25: the process that draws on the LED matrix (mv_matrix, in its own task) */
void __mv_stream_gc(void);              /* os/exec/stream.c */
static int32_t dox, doy;                /* the pointer in it */
static int32_t drag_lo = -32768, drag_hi = 32767;   /* О4.7: its y kept in the windows' field (dragged by the title) */
static int32_t fy0 = 0, fy1 = 600;      /* О4.7: the windows' field, rows fy0 .. fy1 - 1 (the desktop: between the top bar and the Dock) */
static int32_t flx0 = 0, flx1 = 800;    /* О27: its columns (the Dock at a side) */
static struct mv_look look = { sizeof look, 0, 0, MV_DOCK_BOTTOM, 0 };   /* О27 (OS-API 95) */
#define C(t) (look.dark ? t##_D : t)    /* a colour token (frame.h, desk.h, menu.h, look.h) in the theme (dark.h) */
#define TB_MAX DECO_TB
#define TB (look.small ? 20 : DECO_TB)  /* О27 (sketch o27-size.png): a title bar, its buttons */
static mv_surface_t *dsurf;             /* О27: the Dock on a layer of its own over the windows (dock_plan); 0: only in the desktop */
static int dock_over(int32_t x, int32_t y);
/* О42 (dockmove.h): a Dock item under the pressed button (apps[], 200 the trash), -1; lifted; its free cell; carried off: no cell */
static int dk_item = -1, dk_on, dk_slot, dk_off;
static mv_surface_t *dk_surf;           /* what is carried, on layer 0; the pointer in it; its size */
static int32_t dk_ox, dk_oy, dk_w, dk_h;
static void dock_cancel(void);
static void dk_find(void);
static int32_t drag_y(int32_t y) { return y < drag_lo ? drag_lo : y > drag_hi ? drag_hi : y; }
static int32_t drag_x0, drag_y0;        /* where it was: MV_EV_MOVE only if it moved */
static int rsz = -1, rsz_e;             /* О4.7: the window resized by its frame, the edges */
static int32_t rsz_px, rsz_py;
static int press_win = -1;              /* a frame's button pressed in it */
static mv_surface_t *base;              /* О4.7: the desktop drawn (the desktop's section below) */
static int desk_on;
static void mini_out(int i);
static void pins_load(void);
static void pins_free(void);
static void desk_draw_all(void);
static void minimise(int i);
static void app_raise(mv_tid_t p);
static int sw_on;                       /* О4.7: Alt+Tab shown (layer 0) */
struct menu;                            /* О4.7: the menus' section below */
static int mopen;                       /* 0, 1: the bar's menu open, 2: a context menu, 3: the server's (the sign's, the Dock's), 4: the volume's (О7.4) */
static int32_t mx, my, mw, mh;          /* layer 0: where, how big */
static mv_surface_t *msurf;             /* layer 0's surface: a menu or the Dock's tooltip; 0: the layer off */
static int mshadow;
static void bar_titles(void);
static void menu_close(void);
static void sys_do(uint32_t id);
static int32_t menu_icons(struct menu *d, mv_tid_t t);
struct menu;
static void menu_free(struct menu *m);
static void layer0_off(void);
static void menu_gone(int i);
struct wm_req;
static int32_t serve_menu(const struct wm_req *q, int i, mv_tid_t t);
static int32_t serve_clip(const struct wm_req *q, mv_tid_t t);
static void clip_clear(void);
static int32_t cx = 400, cy = 300;      /* the pointer */
static uint32_t cbuttons;               /* its buttons held */
static int alive_win(int i) { return i >= 0 && wins[i].owner && wins[i].shown; }

/* ---------------------------------------------------------------- О4.4 layers and the desktop */
#define SW 800
#define SH 600
#define SH_DX 4                         /* the hardware's shadow (src/emu/gpu.c shadow_at = the RTL) */
#define SH_DY 6
#define SH_IN 4
static const uint16_t sh_tab[10] = { 256, 230, 198, 164, 130, 98, 70, 45, 25, 10 };
static mv_surface_t *desk[2];           /* the desktop's buffers; desk[front] is on layer 7 */
static int front;
static uint32_t desk_bg = 0xFF203040u;  /* the desktop until its own sketch */
static uint32_t flip_frame;             /* SYS.FRAME when the registers were last written */
#define RSET 8
struct rset { int n; struct brect r[RSET]; };   /* disjoint rectangles (touching ones merged) */
static struct rset dmg, stale;          /* to draw again: now; what the hidden buffer still misses */
static uint8_t baked_order[WMAX];       /* the baked windows as last drawn, bottom first */
static int nbaked;
mv_surface_t *__mv_wm_desk;             /* the desktop shown (the tests read it) */
uint32_t __mv_wm_bakes;                 /* desktop redraws (the tests) */
uint32_t __mv_wm_click_us, __mv_wm_regs_us, __mv_wm_bake_us, __mv_wm_shadow_us;   /* the last button press handled, the last registers written (SYS.US) */

static int empty_r(const struct brect *r) { return r->x1 <= r->x0 || r->y1 <= r->y0; }
static void bound(struct brect *a, const struct brect *b)
{
	if (b->x0 < a->x0) a->x0 = b->x0;
	if (b->y0 < a->y0) a->y0 = b->y0;
	if (b->x1 > a->x1) a->x1 = b->x1;
	if (b->y1 > a->y1) a->y1 = b->y1;
}
/* b added to the set: merged with the ones it meets (their bounding box) until it meets none; a full set
 * becomes one box. Only the baked windows of a few places are drawn again, not the box around them. */
static void rect_add(struct rset *s, const struct brect *b)
{
	if (empty_r(b)) return;
	struct brect m = *b;
	for (int k = 0; k < s->n;) {
		const struct brect *o = &s->r[k];
		if (o->x0 <= m.x1 && m.x0 <= o->x1 && o->y0 <= m.y1 && m.y0 <= o->y1) {
			bound(&m, o);
			s->r[k] = s->r[--s->n];
			k = 0;
		} else k++;
	}
	if (s->n == RSET) {
		for (int k = 1; k < s->n; k++) bound(&s->r[0], &s->r[k]);
		bound(&s->r[0], &m);
		s->n = 1;
		return;
	}
	s->r[s->n++] = m;
}
static int bakeable(const struct win *w) { return w->format == MV_FMT_RGB565 && w->alpha == 255 && !(w->flags & MV_WIN_LAYER); }
static int bakeable_new(const struct mv_win_new *n) { return n->format == MV_FMT_RGB565 && (!n->alpha || n->alpha >= 255) && !(n->flags & MV_WIN_LAYER); }
static int need_layer_count(void)
{
	int n = 0;
	for (int i = 0; i < WMAX; i++) n += wins[i].owner && wins[i].shown && !bakeable(&wins[i]);
	return n;
}
static int layered_count(void)
{
	int n = 0;
	for (int i = 0; i < WMAX; i++) n += wins[i].owner && wins[i].shown && wins[i].layered;
	return n;
}
/* О55: is r (the screen's coordinates) of window i wholly under one opaque window above it? Its shadow does not count; a
 * dragged one neither: VBL moves it without update(). Nothing of r on the screen: yes too. */
static int covered(int i, struct brect r)
{
	if (r.x0 < 0) r.x0 = 0;
	if (r.y0 < 0) r.y0 = 0;
	if (r.x1 > SW) r.x1 = SW;
	if (r.y1 > SH) r.y1 = SH;
	if (empty_r(&r)) return 1;
	for (int k = 0; k < nz && zorder[k] != i; k++) {
		const struct win *c = &wins[zorder[k]];
		if (c->shown && zorder[k] != drag && c->format == MV_FMT_RGB565 && c->alpha == 255 &&
		    c->x <= r.x0 && c->y <= r.y0 && c->x + c->w >= r.x1 && c->y + c->h >= r.y1) return 1;
	}
	return 0;
}
/* window i drew r: baked, it is drawn again in the desktop - now, or (covered) when update() finds it is not covered any more */
static void drawn(int i, const struct brect *r)
{
	struct win *w = &wins[i];
	if (empty_r(&w->bk) || empty_r(r)) return;
	if (!covered(i, *r)) rect_add(&dmg, r);
	else if (empty_r(&w->late)) w->late = *r;
	else bound(&w->late, r);
}
static struct brect band(const struct win *w)   /* the window and its shadow (the hardware's reach) */
{
	if (w->flags & MV_WIN_SHADOW) return (struct brect){ w->x - 1, w->y, w->x + w->w + 9, w->y + w->h + 11 };
	return (struct brect){ w->x, w->y, w->x + w->w, w->y + w->h };
}

/* which windows are on layers: from the top down to the deepest that needs one (the focused one, one
 * that cannot be baked); at most 7 (more: the rest is baked as it can be) */
/* A window that needs a layer is never below the 7th shown window (the desktop is under all layers):
 * it is carried up to the 7th place. At most 7 need one (MV_EBUSY), so this ends. Layered: the shown
 * windows from the top down to the deepest that needs a layer, or the focused or dragged one if that still
 * fits. */
static void plan_layers(void)
{
	const int lim = LAYERS - (dsurf != 0);  /* О27: the Dock over the windows takes one */
	for (int again = 1; again;) {
		again = 0;
		int seen = 0, k7 = -1;
		for (int k = 0; k < nz; k++) {
			struct win *w = &wins[zorder[k]];
			if (!w->shown) continue;
			if (seen == lim - 1) k7 = k;
			if (seen >= lim && !bakeable(w)) {
				uint8_t i = zorder[k];
				memmove(&zorder[k7 + 1], &zorder[k7], (size_t)(k - k7));
				zorder[k7] = i;
				again = 1;
				break;
			}
			seen++;
		}
	}
	int deep = -1, seen = 0;
	for (int k = 0; k < nz; k++) {
		struct win *w = &wins[zorder[k]];
		if (!w->shown) continue;
		seen++;
		if (!bakeable(w) || ((zorder[k] == focus || zorder[k] == drag) && seen <= lim)) deep = k;
	}
	for (int k = 0; k < nz; k++) {
		struct win *w = &wins[zorder[k]];
		w->layered = w->shown && k <= deep;
	}
}

/* the shadow of window w baked into d inside r: the hardware's strength, darken, rounded to RGB565.
 * The strength depends on (dx, dy) only (an opaque window): 100 values, each with its darkening tables
 * made once (sh5: 5-bit channels, sh6: the green one in place) - no multiply per pixel. */
static uint8_t sh5[100][32];
static uint16_t sh6[100][64];
static uint8_t sh_on[100];
static inline uint32_t mul16(uint16_t a, uint16_t b)   /* gcc -m68000 calls __mulsi3 even for 16 x 16 */
{
	uint32_t r = a;
	__asm__("mulu.w %1,%0" : "+d"(r) : "dmi"(b));
	return r;
}
static void shadow_tables(void)
{
	for (int dy = 0; dy < 10; dy++)
		for (int dx = 0; dx < 10; dx++) {
			int i = dy * 10 + dx;
			uint16_t k = (uint16_t)((mul16(sh_tab[dy], 102) >> 8) * 256 >> 8);   /* window ALPHA 255 -> 256 */
			uint16_t st = (uint16_t)(mul16(sh_tab[dx], k) >> 8);
			sh_on[i] = st != 0;
			for (uint16_t v = 0; v < 64; v++) {
				uint16_t c = (uint16_t)(v << 2 | v >> 4);
				sh6[i][v] = (uint16_t)(((c - (mul16(c, st) >> 8)) >> 2) << 5);
				if (v < 32) { c = (uint16_t)(v << 3 | v >> 2); sh5[i][v] = (uint8_t)((c - (mul16(c, st) >> 8)) >> 3); }
			}
		}
}
static void bake_shadow(mv_surface_t *d, const struct win *w, const struct brect *r)
{
	struct brect b = band(w);
	if (b.x0 < r->x0) b.x0 = r->x0;
	if (b.y0 < r->y0) b.y0 = r->y0;
	if (b.x1 > r->x1) b.x1 = r->x1;
	if (b.y1 > r->y1) b.y1 = r->y1;
	if (empty_r(&b)) return;
	uint32_t t0 = SYS_US;
	uint16_t *p0 = mv_surface_lock(d);
	int32_t x0 = w->x + SH_DX + SH_IN, x1 = w->x + SH_DX + w->w - 1 - SH_IN;
	int32_t y0 = w->y + SH_DY + SH_IN, y1 = w->y + SH_DY + w->h - 1 - SH_IN;
	if (w->alpha < 255) {               /* О15.2: a see-through framed window: the strength times its ALPHA (HW.md) */
		uint16_t a = (uint16_t)(w->alpha + (w->alpha >> 7));
		for (int32_t y = b.y0; y < b.y1; y++) {
			if (y < w->y + 1) continue;
			int32_t dy = y < y0 ? y0 - y : y > y1 ? y - y1 : 0;
			if (dy >= 10) continue;
			uint16_t k = (uint16_t)(mul16((uint16_t)(mul16(sh_tab[dy], 102) >> 8), a) >> 8);
			uint16_t *row = p0 + (uint32_t)y * SW;
			int in_rows = y < w->y + w->h;
			for (int32_t x = b.x0; x < b.x1; x++) {
				if (in_rows && x >= w->x && x < w->x + w->w) { x = w->x + w->w - 1; continue; }
				int32_t dx = x < x0 ? x0 - x : x > x1 ? x - x1 : 0;
				if (dx >= 10) continue;
				uint16_t st = (uint16_t)(mul16(sh_tab[dx], k) >> 8), v = row[x];
				if (!st) continue;
				uint16_t r = (uint16_t)(v >> 11 << 3 | v >> 13), g = (uint16_t)((v >> 5 & 63) << 2 | (v >> 9 & 3)), bl = (uint16_t)((v & 31) << 3 | (v >> 2 & 7));
				r = (uint16_t)(r - (mul16(r, st) >> 8)); g = (uint16_t)(g - (mul16(g, st) >> 8)); bl = (uint16_t)(bl - (mul16(bl, st) >> 8));
				row[x] = (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | bl >> 3);
			}
		}
		mv_surface_unlock(d);
		__mv_wm_shadow_us += SYS_US - t0;
		return;
	}
	for (int32_t y = b.y0; y < b.y1; y++) {
		if (y < w->y + 1) continue;
		int32_t dy = y < y0 ? y0 - y : y > y1 ? y - y1 : 0;
		if (dy >= 10) continue;
		uint16_t *row = p0 + (uint32_t)y * SW;
		int in_rows = y < w->y + w->h;
		for (int32_t x = b.x0; x < b.x1; x++) {
			if (in_rows && x >= w->x && x < w->x + w->w) { x = w->x + w->w - 1; continue; }
			int32_t dx = x < x0 ? x0 - x : x > x1 ? x - x1 : 0;
			if (dx >= 10) continue;
			int i = (int)dy * 10 + (int)dx;
			if (!sh_on[i]) continue;
			const uint8_t *t5 = sh5[i];
			if (!dx) {                /* a run of the same strength: under the window */
				int32_t e = x1 + 1 < b.x1 ? x1 + 1 : b.x1;
				const uint16_t *t6 = sh6[i];
				for (; x < e; x++) { uint16_t v = row[x]; row[x] = (uint16_t)(t5[v >> 11] << 11 | t6[v >> 5 & 63] | t5[v & 31]); }
				x--;
				continue;
			}
			uint16_t v = row[x];
			row[x] = (uint16_t)(t5[v >> 11] << 11 | sh6[i][v >> 5 & 63] | t5[v & 31]);
		}
	}
	mv_surface_unlock(d);
	__mv_wm_shadow_us += SYS_US - t0;
}

/* О8: the boot ROM's boot screen (sketch o8-boot.png), shown as the desktop until it is on: the picture, then the clean
 * strip under the step (rows SH ..); the steps of the start drawn on it (__mv_wm_boot) */
mv_surface_t *__mv_surface_boot(uint32_t w, uint32_t h);
static mv_surface_t *bootpic;
static mv_surface_t *downpic;            /* О28: the last screen ("the power can be switched off"): alone on the screen while it is there */

/* the desktop d inside r again: the background, then the baked windows bottom first (shadow, content) */
static void bake(mv_surface_t *d, struct brect r)
{
	if (r.x0 < 0) r.x0 = 0;
	if (r.y0 < 0) r.y0 = 0;
	if (r.x1 > SW) r.x1 = SW;
	if (r.y1 > SH) r.y1 = SH;
	if (empty_r(&r)) return;
	mv_rect_t rr = { (int16_t)r.x0, (int16_t)r.y0, (int16_t)(r.x1 - r.x0), (int16_t)(r.y1 - r.y0) };
	if (base) mv_copy(d, r.x0, r.y0, base, &rr);   /* О4.7: the desktop drawn */
	else if (bootpic) mv_copy(d, r.x0, r.y0, bootpic, &rr);   /* О8: the start */
	else mv_fill(d, &rr, desk_bg);
	for (int k = nz - 1; k >= 0; k--) {
		struct win *w = &wins[zorder[k]];
		if (!w->shown || w->layered) continue;
		if (w->flags & MV_WIN_SHADOW) bake_shadow(d, w, &r);
		int32_t x0 = w->x > r.x0 ? w->x : r.x0, y0 = w->y > r.y0 ? w->y : r.y0;
		int32_t x1 = w->x + w->w < r.x1 ? w->x + w->w : r.x1, y1 = w->y + w->h < r.y1 ? w->y + w->h : r.y1;
		if (x1 > x0 && y1 > y0)
			mv_copy(d, x0, y0, w->surf, &(mv_rect_t){ (int16_t)(x0 - w->x), (int16_t)(y0 - w->y), (int16_t)(x1 - x0), (int16_t)(y1 - y0) });
	}
}

static void frame_begun(void)           /* right after the registers were latched: a whole frame to write */
{
	uint32_t f = SYS_FRAME;
	while (SYS_FRAME == f) mv_sleep_us(1000);
}

static void dock_at_now(int32_t *x, int32_t *y);
/* the registers: layered windows in z order on 0, 1, ...; the desktop on 7; written only if changed */
static void write_regs(void)
{
	hw_win_t n[8];
	memset(n, 0, sizeof n);
	int l = 0, dl = -1;
	if (downpic) {                  /* О28: nothing else */
		struct mv_surface_info in = { sizeof in };
		mv_surface_info(downpic, &in);
		n[7] = (hw_win_t){ (uint16_t)(1 | WIN_ALPHA(255)), 0, 0, SW, SH, 0, in.vram, (uint16_t)in.stride, { 0 } };
	}
	if (dk_on && !downpic) {        /* О42: a Dock icon carried; no menu then */
		struct mv_surface_info in = { sizeof in };
		mv_surface_info(dk_surf, &in);
		n[0] = (hw_win_t){ (uint16_t)(1 | MV_FMT_ARGB4444 << 1 | WIN_ALPHA(255)), (int16_t)(cx - dk_ox), (int16_t)(cy - dk_oy), (uint16_t)dk_w, (uint16_t)dk_h, 0, in.vram, (uint16_t)in.stride, { 0 } };
		l = 1; dl = 0;
	} else if (msurf && !downpic) {             /* О4.7: a menu or the tooltip on top; the windows under it */
		struct mv_surface_info in = { sizeof in };
		mv_surface_info(msurf, &in);
		n[0] = (hw_win_t){ (uint16_t)(1 | (mshadow ? WIN_SHADOW : 0) | WIN_ALPHA(255)), (int16_t)mx, (int16_t)my, (uint16_t)mw, (uint16_t)mh, 0, in.vram, (uint16_t)in.stride, { 0 } };
		l = 1;
	}
	if (dsurf && !downpic) {        /* О27: the Dock over the windows */
		struct mv_surface_info in = { sizeof in };
		mv_surface_info(dsurf, &in);
		int32_t dx, dy;
		dock_at_now(&dx, &dy);
		n[l++] = (hw_win_t){ (uint16_t)(1 | MV_FMT_ARGB4444 << 1 | WIN_ALPHA(255)), (int16_t)dx, (int16_t)dy, (uint16_t)in.w, (uint16_t)in.h, 0, in.vram, (uint16_t)in.stride, { 0 } };
	}
	for (int k = 0; k < nz && l < 7 && !downpic; k++) {   /* plan_layers: at most LAYERS, one less with the Dock */
		struct win *w = &wins[zorder[k]];
		if (!w->shown || !w->layered) continue;
		if (zorder[k] == drag) dl = l;
		struct mv_surface_info in = { sizeof in };
		mv_surface_info(w->surf, &in);
		n[l++] = (hw_win_t){ (uint16_t)(1 | w->format << 1 | (w->flags & MV_WIN_SHADOW ? WIN_SHADOW : 0) | WIN_ALPHA(w->alpha)),
		                     (int16_t)w->x, (int16_t)w->y, (uint16_t)w->w, (uint16_t)w->h, 0, in.vram, (uint16_t)in.stride, { 0 } };
	}
	if (desk[front] && !downpic) {
		struct mv_surface_info in = { sizeof in };
		mv_surface_info(desk[front], &in);
		n[7] = (hw_win_t){ (uint16_t)(1 | WIN_ALPHA(255)), 0, 0, SW, SH, 0, in.vram, (uint16_t)in.stride, { 0 } };
	}
	/* О4.5: the dragged layer's place is VBL's. The same layer as published: its x, y are not written (a
	 * late write here would be latched over VBL's); another one: the drag off, the registers, then on. */
	struct k_input *in = K_PUB->input;
	uint32_t want = dk_on && !dl ? 0x80000000u | (uint32_t)dk_ox << 12 | (uint32_t)dk_oy : drag >= 0 && dl >= 0 ? 0x80000000u | (uint32_t)dl << 24 | (uint32_t)(dox & 0xFFF) << 12 | (uint32_t)(doy & 0xFFF) : 0;
	uint32_t was = in->drag;
	int same = want && was == want;
	if (same) { n[dl].x = __mv_wm_hw[dl].x; n[dl].y = __mv_wm_hw[dl].y; }
	if (!differ32(n, __mv_wm_hw, sizeof n)) { if (!same) in->drag = want; return; }
	frame_begun();
	if (!same && was) in->drag = 0;  /* after the wait: VBL is a frame away, the drag is on again before it */
	for (int i = 0; i < 8; i++) {   /* CTRL last */
		volatile hw_win_t *v = &VID_WIN[i];
		if (!(same && i == dl)) { v->x = n[i].x; v->y = n[i].y; }
		v->w = n[i].w ? n[i].w : 1; v->h = n[i].h ? n[i].h : 1;
		v->base = n[i].base; v->stride = n[i].stride;
		v->ctrl = n[i].ctrl;
	}
	flip_frame = SYS_FRAME;
	__mv_wm_regs_us = SYS_US;
	memcpy(__mv_wm_hw, n, sizeof n);
	__mv_wm_hw_pop = msurf != 0;
	if (!same) in->drag = want;
}

/* after every change: which windows are layered, what of the desktop to draw again, then the hidden
 * buffer drawn and shown with the layers in one write */
static void desk_refresh(void);
static void dock_plan(void);
static void seen_tell(void);
static int push(int i, uint8_t type, int32_t a, int32_t b);
static void update(void)
{
	desk_refresh();
	dock_plan();
	cursor_pick();
	plan_layers();
	uint8_t now[WMAX];
	int n = 0;
	for (int k = nz - 1; k >= 0; k--) {
		struct win *w = &wins[zorder[k]];
		struct brect want = w->shown && !w->layered ? band(w) : (struct brect){ 0, 0, 0, 0 };
		if (!empty_r(&want)) now[n++] = zorder[k];
		if (differ32(&want, &w->bk, sizeof want)) { rect_add(&dmg, &w->bk); rect_add(&dmg, &want); w->bk = want; w->late = (struct brect){ 0, 0, 0, 0 }; }
		if (!empty_r(&w->late) && !covered(zorder[k], w->late)) { rect_add(&dmg, &w->late); w->late = (struct brect){ 0, 0, 0, 0 }; }   /* О55 */
	}
	/* two baked windows changed their order (no layer between): all of it again */
	int a = 0, b = 0;
	for (;;) {
		while (a < nbaked && !wins[baked_order[a]].owner) a++;
		while (a < nbaked && b < n && memchr(now, baked_order[a], (size_t)n) == 0) a++;
		while (b < n && memchr(baked_order, now[b], (size_t)nbaked) == 0) b++;
		if (a >= nbaked || b >= n) break;
		if (baked_order[a] != now[b]) { dmg.n = 0; rect_add(&dmg, &(struct brect){ 0, 0, SW, SH }); break; }
		a++; b++;
	}
	memcpy(baked_order, now, (size_t)n);
	nbaked = n;
	if (dmg.n && desk[0]) {
		while (SYS_FRAME == flip_frame) mv_sleep_us(1000);   /* the hidden buffer was shown until then */
		__mv_wm_bakes++;
		uint32_t t0 = SYS_US;
		__mv_wm_shadow_us = 0;
		for (int k = 0; k < stale.n; k++) {   /* what the last change drew: copied from the buffer shown */
			struct brect *o = &stale.r[k];
			int16_t x0 = (int16_t)(o->x0 < 0 ? 0 : o->x0), y0 = (int16_t)(o->y0 < 0 ? 0 : o->y0);
			int16_t x1 = (int16_t)(o->x1 > SW ? SW : o->x1), y1 = (int16_t)(o->y1 > SH ? SH : o->y1);
			if (x1 > x0 && y1 > y0) mv_copy(desk[front ^ 1], x0, y0, desk[front], &(mv_rect_t){ x0, y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0) });
		}
		for (int k = 0; k < dmg.n; k++) bake(desk[front ^ 1], dmg.r[k]);
		mv_sync();
		__mv_wm_bake_us = SYS_US - t0;
		stale = dmg;
		dmg.n = 0;
		front ^= 1;
		__mv_wm_desk = desk[front];
	}
	write_regs();
	seen_tell();
}
/* О55 (OS-API 102): MV_EV_VISIBLE to the MV_WIN_VISIBILITY windows whose state changed: 0 minimised or wholly covered, 1 seen
 * again. A window its program hid itself hears nothing. A full queue: said at a later round, never lost. */
static void seen_tell(void)
{
	for (int i = 0; i < WMAX; i++) {
		struct win *w = &wins[i];
		if (!w->owner || !(w->flags & MV_WIN_VISIBILITY) || !(w->shown || w->mini)) continue;
		uint8_t un = w->mini || covered(i, (struct brect){ w->x, w->y, w->x + w->w, w->y + w->h });
		if (un != w->unseen && push(i, MV_EV_VISIBLE, !un, 0)) w->unseen = un;
	}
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
	for (int k = 0; k < WMAX * 3; k++)
		if (!dead[k].s) { dead[k].s = s; dead[k].due = mv_time_us() + FRAME_US; return; }
	mv_sleep_us(FRAME_US);          /* full: wait the frame here */
	mv_surface_free(s);
}
static void free_due(int all)
{
	uint64_t now = mv_time_us();
	for (int k = 0; k < WMAX * 3; k++)
		if (dead[k].s && (all || now >= dead[k].due)) { mv_surface_free(dead[k].s); dead[k].s = 0; }
}

static void gone(int i);
static void icon_drop(mv_tid_t p);
static void pointer_check(void);
static void set_focus(int i);

static void surfaces_later(mv_surface_t *all, mv_surface_t *surf, mv_surface_t *view)
{
	if (view && view != surf) free_later(view);
	if (surf && surf != all) free_later(surf);
	if (all) free_later(all);
}
static void free_surfaces(struct win *w)   /* a frame later: the layer may show them until then */
{
	surfaces_later(w->all, w->surf, w->view);
	w->all = w->surf = w->view = 0;
}

/* a window goes: its layer first, its surface a frame later */
static void drop(int i)
{
	struct win *w = &wins[i];
	mv_tid_t was = w->owner;
	z_remove(i);
	w->owner = 0;
	icon_drop(was);
	rect_add(&dmg, &w->bk);         /* the desktop under it is drawn again */
	w->bk = w->late = (struct brect){ 0, 0, 0, 0 };
	if (w->mini) { mini_out(i); w->mini = 0; }
	free_surfaces(w);
	if (w->cimg) { free_later(w->cimg); w->cimg = 0; }   /* a frame later: the cursor shown is changed first */
	gone(i);
	if (w->menu) { menu_free(w->menu); w->menu = 0; }   /* after gone: its menu shut */
}

static uint32_t reaped_at = ~0u;
int32_t __mv_reap(mv_tid_t t, int32_t *code);   /* os/exec/stubs.S */
static void reap(void)                  /* the windows of ended processes */
{
	uint32_t e = K_PUB->ended;
	if (e == reaped_at) return;
	reaped_at = e;
	for (int i = 0; i < WMAX; i++)
		if (wins[i].owner && !__mv_alive(wins[i].owner)) drop(i);
	for (int k = 1; k < 4; k++)
		if (spr_owner[k] && !__mv_alive(spr_owner[k])) { spr_owner[k] = 0; VID_SPR[k].ctrl = 0; }
	mv_forbid();
	if (mtx_owner && !__mv_alive(mtx_owner)) { mtx_owner = 0; LINK_MTX_CTL = 9; }
	mv_tid_t me = K_PUB->tasks[mv_task_self() & 0xFF].process, done[8];
	int nd = 0;                     /* О29: the server's own tasks that ended ("wm start", "wm programs"): their slots free
	                                 * (a task of a process that never ends kept its slot until reaped: one per start) */
	for (int i = 0; i < K_TASKS && nd < 8; i++) {
		struct k_task *u = &K_PUB->tasks[i];
		if (u->state == T_DONE && u->process == me && u->id != me) done[nd++] = u->id;
	}
	mv_permit();
	for (int i = 0; i < nd; i++) __mv_reap(done[i], 0);
	if (nd == 8) reaped_at--;       /* more: again at the next round */
	__mv_stream_gc();               /* /dev/usb of a process that ended */
}

/* ---------------------------------------------------------------- О4.7 frames and title bars */
static mv_font_t *tfont;                /* Malvina Sans Bold 13; none (no disk yet): bars without text */
static uint64_t tfont_try;              /* no font: not tried again before this */
static int need_text;                   /* a title bar drawn without its text */
uint32_t __mv_wm_font_us;               /* the title font's load (the tests) */
static mv_surface_t *deco_glyphs;       /* the three button glyphs, A4, one under another */
static int hot_win = -1;                /* the window whose frame button is under the pointer */
enum { Z_NONE, Z_CONTENT, Z_TITLE, Z_MIN, Z_MAX, Z_CLOSE, Z_FRAME, Z_EDGE = 0x10 };
enum { E_L = 1, E_R = 2, E_T = 4, E_B = 8 };
#define EDGE_OUT 6                      /* the resize zone outside the border (О4.8: 3 too hard to catch on the board) */
#define CORNER 12                       /* this near a corner along an edge: both edges */
#define MIN_CW (3 * TB + 48)       /* a resized content at least: the buttons and some title */
#define MIN_CH 16
#define DCLICK_MS 400                   /* a double click on a title: the presses' entries this near in time */
static int decorated(const struct win *w) { return (w->flags & MV_WIN_DECOR) != 0; }
static int can_max(const struct win *w) { return (w->flags & MV_WIN_RESIZE) && !(w->flags & MV_WIN_DIALOG); }
static int nbuttons(const struct win *w) { return w->flags & MV_WIN_DIALOG ? 1 : can_max(w) ? 3 : 2; }   /* the title's buttons: a dialog only
                                         * "close", a window of one size no "maximise" (О26, sketch o26-autostart.png A) */
/* the buttons from the right: 0 close, then maximise, minimise; the kinds (0 minimise, 1 maximise, 2 close) by their place and back */
static int button_at(const struct win *w, int place) { return place == 0 ? 2 : place == 1 && can_max(w) ? 1 : 0; }
static int button_place(const struct win *w, int k) { return k == 2 ? 0 : k == 1 ? 1 : nbuttons(w) - 1; }
static int32_t outer_w(uint32_t flags, int32_t cw) { return flags & MV_WIN_DECOR ? cw + 2 : cw; }
static int32_t outer_h(uint32_t flags, int32_t ch) { return flags & MV_WIN_DECOR ? ch + TB + 2 : ch; }
static int32_t content_w(const struct win *w) { return decorated(w) ? w->w - 2 : w->w; }
static int32_t content_h(const struct win *w) { return decorated(w) ? w->h - TB - 2 : w->h; }

/* the surfaces of a window with content cw x ch: the outer one and the content's view (the same undecorated) */
static int32_t make_surfaces(uint32_t flags, uint32_t format, int32_t cw, int32_t ch, mv_surface_t **all, mv_surface_t **outer, mv_surface_t **view)
{
	int32_t ow = outer_w(flags, cw), oh = flags & MV_WIN_DECOR ? ch + TB_MAX + 2 : ch;
	if (cw <= 0 || ch <= 0 || ow > 2047 || oh > 2047) return MV_EINVAL;
	mv_surface_t *s = mv_surface_new((uint32_t)ow, (uint32_t)oh, format, MV_SURF_CLEAR);
	if (!s) return MV_ENOMEM;
	mv_surface_t *v = s, *o = s;
	if (flags & MV_WIN_DECOR) {
		v = __mv_surface_view(s, 1, 1 + TB_MAX, cw, ch);
		if (v && TB != TB_MAX) o = __mv_surface_view(s, 0, TB_MAX - TB, ow, outer_h(flags, ch));
		if (!v || !o) { if (v) mv_surface_free(v); mv_surface_free(s); return MV_ENOMEM; }
	}
	*all = s;
	*outer = o;
	*view = v;
	return 0;
}

static void damage(const struct win *w, int32_t x, int32_t y, int32_t cw, int32_t ch)   /* baked: drawn again */
{
	drawn((int)(w - wins), &(struct brect){ w->x + x, w->y + y, w->x + x + cw, w->y + y + ch });
}

/* button k (0 minimise, 1 maximise, 2 close) of window i: its cell, lit if under the pointer; fill: the
 * cell's background drawn (else the bar is just drawn) */
static void deco_cell(int i, int k, int fill)
{
	struct win *w = &wins[i];
	mv_surface_t *s = w->surf;
	int on = i == focus, hot = w->hot == Z_MIN + k;
	int32_t x = w->w - 1 - (button_place(w, k) + 1) * TB;
	if (hot || fill) mv_fill(s, &(mv_rect_t){ (int16_t)x, 1, TB, TB }, hot ? (k == 2 ? C(DECO_CLOSE_HOVER) : C(DECO_HOVER)) : on ? C(DECO_BAR) : C(DECO_BAR_OFF));
	if (deco_glyphs)
		mv_mask(s, x + (TB - 16) / 2, 1 + (TB - 16) / 2, deco_glyphs, &(mv_rect_t){ 0, (int16_t)(k * 16), 16, 16 }, hot && k == 2 ? 0xFFFFFFFFu : on ? C(DECO_ICON) : C(DECO_ICON_OFF));
	if (fill) damage(w, x, 1, TB, TB);
}

/* the frame of window i drawn into its surface (on a layer it shows at once; baked: drawn again) */
#define FPX(n) ((uint32_t)(look.small ? ((n) == 13 ? 11 : 10) : (n)))   /* О27: the small font: 11 for 13, 10 for 12 */
static void deco_paint(int i)
{
	if (i < 0) return;
	struct win *w = &wins[i];
	if (!w->owner || !decorated(w) || !w->surf) return;
	mv_surface_t *s = w->surf;
	int on = i == focus;
	mv_frame(s, &(mv_rect_t){ 0, 0, (int16_t)w->w, (int16_t)w->h }, on ? C(DECO_BORDER) : C(DECO_BORDER_OFF));
	mv_fill(s, &(mv_rect_t){ 1, 1, (int16_t)(w->w - 2), TB }, on ? C(DECO_BAR) : C(DECO_BAR_OFF));
	int32_t bx = w->w - 1 - nbuttons(w) * TB;
	for (int p = 0; p < nbuttons(w); p++) deco_cell(i, button_at(w, p), 0);
	if (!tfont && mv_time_us() >= tfont_try) {
		uint32_t t0 = SYS_US;
		tfont = mv_font_open(0, FPX(13), MV_FONT_BOLD);
		if (!tfont) tfont_try = mv_time_us() + 1000000;
		else __mv_wm_font_us = SYS_US - t0;
	}
	if (!tfont && w->title[0]) need_text = 1;
	if (tfont) {
		int32_t n = mv_text_fit(tfont, w->title, -1, bx - 18);
		mv_text(s, tfont, 10, TB - 6, w->title, n, on ? C(DECO_TEXT) : C(DECO_TEXT_OFF));
	}
	damage(w, 0, 0, w->w, w->h);
}

/* what is at (x, y): the window (topmost first) and the zone - its content, title, a button, its frame, an
 * edge to resize (MV_WIN_RESIZE: the border and EDGE_OUT pixels outside it; near a corner both edges; the content
 * is all the program's: no grip inside, О5 decision) */
static int hit(int32_t x, int32_t y, int *zone)
{
	*zone = Z_NONE;
	if (dock_over(x, y)) return -1; /* О27: the Dock over the windows: none there */
	for (int k = 0; k < nz; k++) {
		int i = zorder[k];
		struct win *w = &wins[i];
		if (!w->shown) continue;
		int in = x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h;
		int rs = decorated(w) && (w->flags & MV_WIN_RESIZE);
		if (!in && !(rs && x >= w->x - EDGE_OUT && x < w->x + w->w + EDGE_OUT && y >= w->y - EDGE_OUT && y < w->y + w->h + EDGE_OUT)) continue;
		if (!decorated(w)) { *zone = Z_CONTENT; return i; }
		if (rs) {
			int e = 0;
			if (x <= w->x) e |= E_L;
			if (x >= w->x + w->w - 1) e |= E_R;
			if (y <= w->y) e |= E_T;
			if (y >= w->y + w->h - 1) e |= E_B;
			if (e & (E_L | E_R)) { if (y < w->y + CORNER) e |= E_T; if (y >= w->y + w->h - CORNER) e |= E_B; }
			if (e & (E_T | E_B)) { if (x < w->x + CORNER) e |= E_L; if (x >= w->x + w->w - CORNER) e |= E_R; }
			if (e) { *zone = Z_EDGE | e; return i; }
		}
		int32_t bx = w->x + w->w - 1 - nbuttons(w) * TB;
		if (y > w->y && y < w->y + 1 + TB && x > w->x && x < w->x + w->w - 1)
			*zone = x >= bx ? Z_MIN + button_at(w, nbuttons(w) - 1 - (int)((x - bx) / TB)) : Z_TITLE;
		else if (x >= w->x + w->ox && x < w->x + w->ox + content_w(w) && y >= w->y + w->oy && y < w->y + w->oy + content_h(w))
			*zone = Z_CONTENT;
		else *zone = Z_FRAME;
		return i;
	}
	return -1;
}

static uint32_t edge_shape(int e)
{
	int h = e & (E_L | E_R), v = e & (E_T | E_B);
	if (h && v) return ((e & E_L) && (e & E_T)) || ((e & E_R) && (e & E_B)) ? MV_CURSOR_SIZE_D1 : MV_CURSOR_SIZE_D2;
	return h ? MV_CURSOR_SIZE_H : MV_CURSOR_SIZE_V;
}

static void sys_kick(void);
extern volatile mv_tid_t __mv_start_pid;   /* О29: os/exec/proc.c */
extern volatile uint32_t __mv_start_us;
static int sys_want;                    /* О29: the sign clicked while its task reads the programs: the menu when it is done */
static uint32_t sys_want_us;            /* since when (the hourglass after 0.3 s) */
int32_t __mv_wm_sys_wants;              /* the tests: the menu put off so */
#define CURSOR_START 9                  /* О29: cursors.h's last; OS-API 99: programs too, as MV_CURSOR_BUSY */
typedef char busy_is_start[CURSOR_START == MV_CURSOR_BUSY ? 1 : -1];
static void update(void);
/* window i to outer x, y with content cw x ch: new surfaces if the size changed (or forced: mv_win_resize) */
static int32_t place(int i, int32_t x, int32_t y, int32_t cw, int32_t ch, int force)
{
	if (i < 0) return MV_EINVAL;
	struct win *w = &wins[i];
	int sized = force || cw != content_w(w) || ch != content_h(w), moved = x != w->x || y != w->y;
	if (sized) {
		mv_surface_t *l, *s, *v, *ol = w->all, *os = w->surf, *ov = w->view;
		int32_t e = make_surfaces(w->flags, w->format, cw, ch, &l, &s, &v);
		if (e) return e;
		w->all = l; w->surf = s; w->view = v;
		w->w = outer_w(w->flags, cw); w->h = outer_h(w->flags, ch);
		w->x = x; w->y = y;
		deco_paint(i);
		update();                       /* the desktop and the layers no longer read the old surface */
		surfaces_later(ol, os, ov);
		push(i, MV_EV_RESIZE, cw, ch);
	}
	w->x = x; w->y = y;
	if (moved) push(i, MV_EV_MOVE, x, y);
	pointer_check();
	return 0;
}

static void resize_end(void)            /* the edges follow the pointer since the press, the limits kept */
{
	int i = rsz;
	rsz = -1;
	if (!alive_win(i)) return;
	struct win *w = &wins[i];
	int32_t dx = cx - rsz_px, dy = cy - rsz_py, x = w->x, y = w->y, cw = content_w(w), ch = content_h(w);
	int32_t mw = w->min_w > MIN_CW ? w->min_w : MIN_CW, mh = w->min_h > MIN_CH ? w->min_h : MIN_CH;
	if (rsz_e & E_L) { cw -= dx; x += dx; }
	if (rsz_e & E_R) cw += dx;
	if (rsz_e & E_T) { ch -= dy; y += dy; }
	if (rsz_e & E_B) ch += dy;
	if (y < fy0 && (rsz_e & E_T)) { ch -= fy0 - y; y = fy0; }   /* the edges dragged stay in the field */
	if ((rsz_e & E_B) && y + outer_h(w->flags, ch) > SH && y < SH) ch -= y + outer_h(w->flags, ch) - SH;   /* О27: under the Dock too */
	if (cw < mw) { if (rsz_e & E_L) x -= mw - cw; cw = mw; }
	if (ch < mh) { if (rsz_e & E_T) y -= mh - ch; ch = mh; }
	if (outer_w(w->flags, cw) > 2047) cw = 2047 - 2;
	if (outer_h(w->flags, ch) > 2047) ch = 2047 - TB - 2;
	if (!place(i, x, y, cw, ch, 0)) w->maxed = 0;
}

static void text_later(void)            /* no font when a title was drawn: tried again every second */
{
	if (!need_text || mv_time_us() < tfont_try) return;
	need_text = 0;
	for (int i = 0; i < WMAX; i++) deco_paint(i);
	if (desk_on) desk_draw_all();
}

/* maximise: a resizable decorated window over the whole field; again: back where it was */
static void maximise(int i)
{
	struct win *w = &wins[i];
	if (!decorated(w) || !can_max(w)) return;
	if (w->maxed) {
		if (!place(i, w->rx, w->ry, w->rw, w->rh, 0)) w->maxed = 0;
		return;
	}
	int32_t rx = w->x, ry = w->y, rw = content_w(w), rh = content_h(w);
	if (place(i, flx0, fy0, flx1 - flx0 - 2, fy1 - fy0 - TB - 2, 0)) return;   /* no memory: as it was */
	w->maxed = 1;
	w->rx = rx; w->ry = ry; w->rw = rw; w->rh = rh;
}

/* Н3.0 (OS-API 80): full screen on / off; MV_EV_RESIZE follows (place) */
static void hint_show(int i);
static int32_t full_set(int i, int on)
{
	struct win *w = &wins[i];
	int now = (w->flags & MV_WIN_FULLSCREEN) != 0;
	if (on == now) return 0;
	if (w->flags & MV_WIN_DIALOG) return MV_EINVAL;
	uint32_t f0 = w->flags;
	int32_t ox = w->ox, oy = w->oy, x = w->fx, y = w->fy, cw = w->fw, ch = w->fh;
	if (on) {
		w->fflags = f0; w->fx = w->x; w->fy = w->y; w->fw = content_w(w); w->fh = content_h(w);
		w->flags = (f0 & ~(MV_WIN_DECOR | MV_WIN_SHADOW)) | MV_WIN_FULLSCREEN;
		x = y = 0; cw = SW; ch = SH;
	} else w->flags = w->fflags & ~MV_WIN_FULLSCREEN;
	w->ox = w->flags & MV_WIN_DECOR ? 1 : 0; w->oy = w->flags & MV_WIN_DECOR ? 1 + TB : 0;
	int32_t e = place(i, x, y, cw, ch, 1);
	if (e) { w->flags = f0; w->ox = ox; w->oy = oy; return e; }   /* no memory: as it was */
	if (on && w->shown) { z_top(i); if (!(w->flags & MV_WIN_NOFOCUS)) set_focus(i); hint_show(i); }   /* over the others, the keys its */
	pointer_check();
	return 0;
}

static void deco_action(int i, int z)
{
	if (z == Z_CLOSE) push(i, MV_EV_CLOSE, 0, 0);
	else if (z == Z_MAX) maximise(i);
	else if (z == Z_MIN) minimise(i);   /* no desktop: nothing */
}

/* the frame button under the pointer lit (a pressed one only while the pointer is on it) */
static void deco_hot(void)
{
	int z = Z_NONE, i = (drag >= 0 || rsz >= 0 || grab >= 0 || dk_item >= 0) ? -1 : hit(cx, cy, &z);
	int h = i >= 0 && z >= Z_MIN && z <= Z_CLOSE ? z : 0;
	if (!h || (press_win >= 0 && (i != press_win || h != wins[i].press))) { i = -1; h = 0; }
	if (i == hot_win && (i < 0 || wins[i].hot == h)) return;
	if (hot_win >= 0 && wins[hot_win].owner && wins[hot_win].hot) { int k = wins[hot_win].hot - Z_MIN; wins[hot_win].hot = 0; deco_cell(hot_win, k, 1); }
	hot_win = i;
	if (i >= 0) { wins[i].hot = (uint8_t)h; deco_cell(i, h - Z_MIN, 1); }
}

struct mitem { char text[64]; uint32_t id, key; uint16_t flags; uint8_t level, mods; const uint16_t *src; uint8_t icon; };   /* icon: its row in isurf + 1, 0: none */
struct menu { int32_t n; mv_surface_t *isurf; struct mitem it[MV_MENU_ITEMS]; };   /* isurf: the items' icons, 16 x 16 each, one under another (ARGB4444) */
static struct menu dockm;               /* О6.1: the Dock's (the right button): a program's, its own (О27) */
static struct menu *mm;                 /* the open menu */
static int tip_item = -1, tip_on;       /* the Dock's tooltip shown; the item under the pointer, -1 */
static void look_load(void);

/* ---------------------------------------------------------------- О4.7 the desktop (sketches o4-desk.png B, o4-dock.png A) */
/* Off until __mv_wm_desktop(1) (the system's start; the tests): then the background, the top bar and the
 * Dock are drawn once into 'base', and the desktop is baked from it instead of one colour. The windows'
 * field becomes the rows between the bar and the Dock. A change (focus, the clock, the Dock's items)
 * draws its part of 'base' again and marks it damaged. */
#define TOPH (look.small ? 20 : 24)
#define BAR_TY (look.small ? 14 : 17)   /* its texts' baseline */
#define DOCK_H 32                       /* О4.8 (sketch o4-dock-small.png A): 32 thick, icons 24 (was 56, 40) */
#define DOCK_OFF 36                     /* its edge to the screen's: 4 pixels beyond it */
#define ITEM 32
#define DOCK_M 8                        /* О6.1 (correction 61, the user on the board): even cells - margins 8, */
#define DOCK_G 8                        /* the line in the middle of an 8 gap before the trash */
#define DOCK_SIDE (look.dock != MV_DOCK_BOTTOM)   /* О27 (sketch o27-dock.png): at the left or the right, its items one under another */
#define DISK_X (look.dock == MV_DOCK_RIGHT && !look.hide ? SW - 84 : SW - 44)   /* the volume's icon: its middle; its top at y 40 */
static void field_set(void)             /* the windows' field: without the Dock's strip 800 x 536 (760 x 576), all of it while the Dock hides */
{
	fy0 = TOPH; fy1 = SH; flx0 = 0; flx1 = SW;
	if (look.hide) return;
	if (look.dock == MV_DOCK_LEFT) flx0 = DOCK_OFF + 4;
	else if (look.dock == MV_DOCK_RIGHT) flx1 = SW - DOCK_OFF - 4;
	else fy1 = SH - DOCK_OFF - 4;
}
static int desk_on;
static mv_surface_t *base, *strip, *icons;   /* strip: the gradient under the Dock, kept; icons: ARGB4444 */
static mv_surface_t *wall;              /* О8: /disk/System/Wallpaper.mvp (MVP1, SW x SH) while the desktop is on; 0: the gradient */
static const char wall_file[] = "/disk/System/Wallpaper.mvp";
enum { IC_LOGO = 0, IC_DISK = 20, IC_WIN = 52, IC_TRASH = 76, IC_SD = 100, IC_WIN16 = 132, IC_TRASH16 = 148 };   /* rows of 'icons' (40 wide) */
extern volatile uint32_t __mv_fs_media;  /* fs (О6.2): the volumes with a medium, bit id - 1 */
static uint32_t sd2_shown;              /* SD2's icon on the desktop */
static mv_font_t *f_r13, *f_b12, *f_r12;
static mv_font_t *f_r14;               /* О8: the boot screen's step */
static int bar_dirty, dock_dirty;
static int32_t bar_minute = -1;
#define WM_NAME 64                      /* a program's name in the language: "Системный монитор" is 34 bytes of UTF-8 */
struct dapp { mv_tid_t proc; char name[WM_NAME]; int8_t pin; };   /* pin: its place in pins[], -1: not pinned; proc 0: a pin not running */
#define PIN_MAX 16
static struct dapp apps[WMAX + PIN_MAX];   /* the Dock's programs: the pinned ones (dock.cfg's order), then the others in the order their first window came */
static int napps;
const void *const __mv_wm_apps = apps;  /* the tests: the Dock's items (struct dapp), their number */
const int *const __mv_wm_napps = &napps;
/* О6.1 (OS-API 61): the programs pinned in the Dock, /disk/System/Settings/dock.cfg ("pin = <path>" a line, the server writes it) */
static struct pin {
	char path[48], name[WM_NAME];
	mv_surface_t *ic;               /* 24 x 40 ARGB4444 from the file's 48 x 48 (as a running one's): the 24 x 24, under it the 16 x 16; 0: the common icon */
	uint8_t present;                /* the file is an MVX2 program (a missing one stays in dock.cfg, not shown) */
	uint8_t start;                  /* started from the Dock: its slot in sys_run_tid + 1 (no second start until its window) */
} pins[PIN_MAX];
static mv_catalog_t *l10n_cat;          /* О6.3: wm's catalog (l10n_check) */
static void app_name(mv_tid_t p, char *out, uint32_t n);
static int sys_lit;                     /* the server's menu open: 1 the sign's (it lit), 2 the updates' (О24), 0 a Dock program's,
                                         * 3 the keymap's, 4 the clock's (О39) */
static uint32_t dock_gen;               /* Б2.3: + 1 when the pins or the names change (dock_update's key) */
static int npins, pins_ok;              /* pins_ok: dock.cfg read (or none yet): it may be written */
static uint8_t minis[WMAX];             /* minimised windows, in the order they were (correction 54: not in the Dock; its
                                         * program's icon brings the last one back) */
static int nmini;
static int32_t dock_x0, dock_y0, dock_w, dock_h, dock_n; /* as drawn: its rectangle, items drawn (apps, the trash) */
static int32_t dock_out = DOCK_OFF;     /* О27, hidden: how far beyond the edge it is now (0: all of it out on the screen) */
static int dock_open, dsurf_old;        /* hidden: called out; dsurf is to be drawn again */
static int32_t dock_p = ITEM;           /* О6.4 (o6-long.png B): its step, 24 (icons 16) when 32 do not fit */
uint32_t __mv_wm_desk_us;               /* the last redraw of the bar / the Dock into base (the tests) */
int32_t __mv_wm_clock_delta;            /* the tests: added to mv_clock (a fixed time on the frame) */

/* the programs' own icons (MVX2, correction 52): copied from the program's memory once, kept while it has a
 * window; a 48 x 88 ARGB4444 surface, the 48 x 48 at row 0 (Alt+Tab), at row 48 the Dock's 24 x 24: the 48
 * halved (each 2 x 2: alpha their mean, a colour the alpha-weighted mean, rounded); at row 72 the full Dock's
 * 16 x 16 (О6.4): the 48 by 3 x 3 the same way. s 0: the common one. */
const uint8_t *__mv_proc_icon(mv_tid_t p);
static struct { mv_tid_t proc; mv_surface_t *s; } ics[WMAX];
static uint8_t ic_tmp[MVX2_ICON_BYTES];
static void half24(const uint8_t *ic, uint8_t *h);
static void third16(const uint8_t *ic, uint8_t *h);
static mv_surface_t *app_icon(mv_tid_t p)
{
	int free_k = -1;
	for (int k = 0; k < WMAX; k++) {
		if (ics[k].proc == p) return ics[k].s;
		if (!ics[k].proc && free_k < 0) free_k = k;
	}
	if (free_k < 0) return 0;
	mv_forbid();                            /* its block goes with it: read while it cannot end */
	const uint8_t *src = __mv_proc_icon(p);
	if (src) for (uint32_t i = 0; i < MVX2_ICON_BYTES; i++) ic_tmp[i] = src[i];
	mv_permit();
	mv_surface_t *s = 0;
	if (src && (s = mv_surface_new(48, 88, MV_FMT_ARGB4444, MV_SURF_CLEAR)) != 0) {
		mv_put(s, 0, 0, ic_tmp, 48, 48, 96, MV_FMT_ARGB4444);
		uint8_t *h = ic_tmp + 48 * 48 * 2;      /* the 40 x 40's place: the Dock's 24 x 24 and 16 x 16 made there */
		half24(ic_tmp, h);
		mv_put(s, 0, 48, h, 24, 24, 48, MV_FMT_ARGB4444);
		third16(ic_tmp, h + 24 * 24 * 2);
		mv_put(s, 0, 72, h + 24 * 24 * 2, 16, 16, 32, MV_FMT_ARGB4444);
	}
	ics[free_k].proc = p; ics[free_k].s = s;
	return s;
}
/* Б2.3: a 16-bit divide and multiply in place of gcc's __udivsi3 / __mulsi3 / __divsi3 calls (a channel a pixel, k / 3:
 * 15 % of wm while programs start, their icons made) */
static inline uint32_t div16(uint32_t n, uint32_t d)    /* n / d: d < 65536, the quotient < 65536 */
{
	__asm__("divu.w %1,%0" : "+d"(n) : "d"(d));
	return n & 0xFFFF;
}
static void shrink(const uint8_t *ic, uint8_t *h, int f)   /* a 48 x 48 ARGB4444 (big-endian) by f x f (2, 3) */
{
	int n = 48 / f;
	uint32_t ff = (uint32_t)(f * f);
	for (int y = 0; y < n; y++)
		for (int x = 0; x < n; x++) {
			uint32_t sa = 0, sc[3] = { 0, 0, 0 };
			for (int ky = 0; ky < f; ky++)
				for (int kx = 0; kx < f; kx++) {
					const uint8_t *q = ic + ((f * y + ky) * 48 + f * x + kx) * 2;
					uint16_t a = q[0] >> 4;
					sa += a; sc[0] += mul16(q[0] & 15, a); sc[1] += mul16(q[1] >> 4, a); sc[2] += mul16(q[1] & 15, a);
				}
			uint32_t v = 0;
			if (sa) v = div16(sa + ff / 2, ff) << 12 | div16(sc[0] + sa / 2, sa) << 8 | div16(sc[1] + sa / 2, sa) << 4 | div16(sc[2] + sa / 2, sa);
			h[(y * n + x) * 2] = (uint8_t)(v >> 8); h[(y * n + x) * 2 + 1] = (uint8_t)v;
		}
}
static void half24(const uint8_t *ic, uint8_t *h) { shrink(ic, h, 2); }    /* into 24 x 24 */
static void third16(const uint8_t *ic, uint8_t *h) { shrink(ic, h, 3); }   /* into 16 x 16 */
static void icon_drop(mv_tid_t p)       /* its last window gone: its icon too */
{
	for (int i = 0; i < WMAX; i++) if (wins[i].owner == p) return;
	for (int k = 0; k < WMAX; k++)
		if (ics[k].proc == p) { if (ics[k].s) free_later(ics[k].s); ics[k].proc = 0; ics[k].s = 0; }
}

static int dockable(const struct win *w) { return w->owner && !(w->flags & MV_WIN_NOFOCUS) && (w->shown || w->mini); }
static int path_eq(const char *a, const char *b)   /* FAT: the letters' case does not matter (ASCII) */
{
	for (;; a++, b++) {
		char x = *a >= 'a' && *a <= 'z' ? (char)(*a - 32) : *a, y = *b >= 'a' && *b <= 'z' ? (char)(*b - 32) : *b;
		if (x != y) return 0;
		if (!x) return 1;
	}
}
static int pin_find(const char *path) { for (int i = 0; i < npins; i++) if (path_eq(pins[i].path, path)) return i; return -1; }
static int pin_of(mv_tid_t p)           /* the pin of a running program, -1 */
{
	char b[48];
	if (!npins || mv_proc_path(p, b, sizeof b) < 0) return -1;
	int i = pin_find(b);
	return i >= 0 && pins[i].present ? i : -1;
}
static void dock_update(void)           /* pinned first (running or not), then the programs with windows: new ones at the end, gone ones out */
{
	/* Б2.3: it ran on every update (~300 a second while programs start: 3.5 KB cleared and compared, 32 x 32 windows,
	 * a path a program): now only when what it reads changed - the windows' programs that are dockable, the pins */
	static uint32_t key[WMAX + 1];
	static int key_ok;
	int same = key_ok;
	for (int i = 0; i < WMAX; i++) {
		uint32_t v = dockable(&wins[i]) ? (uint32_t)wins[i].owner : 0;
		if (key[i] != v) { key[i] = v; same = 0; }
	}
	if (key[WMAX] != dock_gen) { key[WMAX] = dock_gen; same = 0; }
	key_ok = 1;
	if (same) return;
	static struct dapp n[WMAX + PIN_MAX];
	memset(n, 0, sizeof n);                 /* compared whole below: no stray bytes */
	int m = 0;
	for (int i = 0; i < npins; i++)
		if (pins[i].present) { n[m].proc = 0; n[m].pin = (int8_t)i; memcpy(n[m].name, pins[i].name, sizeof n[m].name); m++; }
	int pinned = m;
	for (int pass = 0; pass < 2; pass++)    /* the ones already there in their order, then the new ones */
		for (int k = 0; k < (pass ? WMAX : napps); k++) {
			mv_tid_t p = pass ? wins[k].owner : apps[k].proc;
			if (!p || (pass && !dockable(&wins[k]))) continue;
			int has = 0, j;
			for (int i = 0; i < WMAX && !has; i++) has = dockable(&wins[i]) && wins[i].owner == p;
			for (j = 0; j < m && n[j].proc != p; j++) ;
			if (!has || j < m) continue;
			int q = pin_of(p);
			for (j = 0; j < pinned && !(n[j].pin == q && !n[j].proc); j++) ;
			if (q >= 0 && j < pinned) { n[j].proc = p; pins[q].start = 0; continue; }   /* its pin: there (a second copy: on its own) */
			n[m].proc = p; n[m].pin = -1;
			app_name(p, n[m].name, sizeof n[m].name);
			m++;
		}
	int other = m != napps || memcmp(n, apps, sizeof n[0] * (size_t)m);
	memcpy(apps, n, sizeof n[0] * (size_t)m);
	napps = m;
	if (other) { dock_dirty = 1; dk_find(); }
}
static void mini_out(int i)             /* no longer in the Dock's minimised windows */
{
	for (int k = 0; k < nmini; k++)
		if (minis[k] == i) { memmove(&minis[k], &minis[k + 1], (size_t)(nmini - k - 1)); nmini--; dock_dirty = 1; return; }
}

static void fonts_desk(void)
{
	if (f_r13 && f_b12 && f_r12) return;
	if (mv_time_us() < tfont_try) { need_text = 1; return; }
	if (!f_r13) f_r13 = mv_font_open(0, FPX(13), 0);
	if (!f_b12) f_b12 = mv_font_open(0, FPX(12), MV_FONT_BOLD);
	if (!f_r12) f_r12 = mv_font_open(0, FPX(12), 0);
	if (!tfont) tfont = mv_font_open(0, FPX(13), MV_FONT_BOLD);
	if (!(f_r13 && f_b12 && f_r12 && tfont)) { tfont_try = mv_time_us() + 1000000; need_text = 1; }
}
static void text_at(mv_font_t *f, int32_t x, int32_t y, const char *s, mv_color_t c) { if (f) mv_text(base, f, x, y, s, -1, c); }
static void icon_at(int row, int n, int32_t x, int32_t y) { mv_blend(base, x, y, icons, &(mv_rect_t){ 0, (int16_t)row, (int16_t)n, (int16_t)n }); }

static int64_t now_s(void) { int64_t t = mv_clock() + __mv_wm_clock_delta; return t + mv_tz_offset(t); }   /* local: the zone only when the clock runs in UTC (О6.3) */
/* О7.4 OS-API 67 E (sketch o7-media.png E): the volume - a speaker left of the keymap while snd runs and its icon is on
 * (crossed out: muted or 0); a press opens a popover on layer 0 (mopen 4): "N %" / «без звука», a vertical slider,
 * «Без звука»; the wheel over the icon or the popover: ±5 %. Heard at once (mv_snd_master); written (mv_snd_set,
 * sound.cfg) on the slider's release, a check, the popover's close, 1 s after the last wheel notch. */
#define VOL_X0 (SW - 118)               /* the icon's place in the bar: x VOL_X0 .. VOL_X0 + 26 */
#define VOL_W 102                       /* the popover */
#define VOL_H 214
#define VOL_SA 43                       /* its slider: the knob's centre from y VOL_SB (0) up to VOL_SA (100 %) */
#define VOL_SB 155
#define VOL_SX (VOL_W / 2)
static int vol_on;                      /* the icon shown */
static struct mv_snd_cfg vcfg = { .size = sizeof vcfg };
static uint32_t vol_gen;
static mv_tid_t vol_task;
static int vol_drag, vol_dirty;         /* the knob held; a change not written yet */
static uint64_t vol_due;                /* when the wheel's change is written */
static mv_surface_t *vol_marks;         /* A4: the speaker, crossed, the check, the knob, its ring */
static int32_t vol_pct(void) { return (int32_t)((vcfg.master * 100 + 128) / 256); }
static void vol_commit(void);
extern volatile uint32_t __mv_snd_gen;   /* snd.c: +1 by each change of its settings */
static int hit(int32_t x, int32_t y, int *zone);
static int vol_hit(int32_t x, int32_t y) { int z; return desk_on && vol_on && y >= 0 && y < TOPH && x >= VOL_X0 && x < VOL_X0 + 26 && hit(x, y, &z) < 0; }
/* О24: the arrow of updates (sketch o24-store.png E), left of the volume: shown while updates.txt of Catalog.mvx names any
 * ("checked <UTC>[ off]", then a line each); a press: a menu of them, «Открыть каталог…». Once a day Catalog.mvx -check is
 * started (no window): only when the catalogue was opened once (the file is there) and its «раз в сутки» is on. */
#define UPD_DIR "/sd2/malvina/Packages"
#define UPD_FILE UPD_DIR "/updates.txt"
#define UPD_APP "/disk/Programs/Catalog.mvx"
#define UPD_SHOWN 8
static int upd_n, upd_off;              /* updates; the daily check off */
static int64_t upd_when;                /* asked last, 0: never */
static char upd_name[UPD_SHOWN][64];
uint32_t __mv_wm_upd_first_us = 60000000, __mv_wm_upd_again_us = 1800000000;    /* a check: so long after the start, not more often (the tests: less) */
static int32_t upd_x(void) { return vol_on ? VOL_X0 - 28 : VOL_X0; }
static int32_t marks_left(void);        /* О41: the leftmost mark's x (wxbar.h) */
static int32_t titles_end(void);        /* О41: the menu titles stop there */
static void wx_bar(void);
static void wx_key(uint32_t k);
static int upd_hit(int32_t x, int32_t y) { int z; return desk_on && upd_n && y >= 0 && y < TOPH && x >= upd_x() - 6 && x < upd_x() + 22 && hit(x, y, &z) < 0; }
/* О39 (sketch o39-bar.png): the keymap and the clock take the mouse. The keymap: a click - the next one (as the keys'
 * switch), the right button - a menu of those on (the current ticked), «Настройки клавиатуры…». The clock: a click - a
 * popover (mopen 5) of the time, the date and the month (◀ ▶, the wheel, «Сегодня»), the right button - a menu */
#define KM_X0 (SW - 96)                 /* the keymap's place: x KM_X0 .. KM_X0 + 32 */
#define CLK_X0 (SW - 62)                /* the clock's: to the screen's edge */
static int km_hit(int32_t x, int32_t y) { int z; return desk_on && y >= 0 && y < TOPH && x >= KM_X0 && x < KM_X0 + 32 && hit(x, y, &z) < 0; }
static int clk_hit(int32_t x, int32_t y) { int z; return desk_on && y >= 0 && y < TOPH && x >= CLK_X0 && hit(x, y, &z) < 0; }
static void km_menu(void);
static void clk_menu(void);
uint32_t __mv_wm_keysw(void);
static void keymap_next(void);
static void cal_open(void);
static void cal_tick(void);
static mv_surface_t *cal_bk;            /* О40: the calendar drawn here, then copied to the shown one: no half-drawn frame seen */
struct k_input_ev;
static void cal_mouse(const struct k_input_ev *m, int moved);
static int look_safe(void);
static void bar_draw(void)              /* the top bar: the sign, the focused program's name, the layout, the clock */
{
	fonts_desk();
	mv_fill(base, &(mv_rect_t){ 0, 0, SW, TOPH - 1 }, C(DESK_BAR));
	mv_fill(base, &(mv_rect_t){ 0, TOPH - 1, SW, 1 }, C(DESK_BAR_LINE));
	if (mopen == 3 && sys_lit == 1) mv_fill(base, &(mv_rect_t){ 0, 0, 32, TOPH - 1 }, C(MENU_ACC));   /* О6.1: the menu at the sign open */
	if (look.small) mv_blend(base, 8, 2, icons, &(mv_rect_t){ 24, IC_LOGO, 16, 16 });   /* its own small picture */
	else icon_at(IC_LOGO, DESK_LOGO_N, 6, 2);
	const char *name = "";
	if (focus >= 0 && wins[focus].owner)
		for (int k = 0; k < napps; k++) if (apps[k].proc == wins[focus].owner) name = apps[k].name;
	text_at(tfont, DESK_BAR_NAME_X, BAR_TY, name, C(DESK_BAR_TEXT));
	bar_titles();                   /* О4.7: its menu's titles */
	char km[8] = "?";
	mv_keymap_name((uint32_t)mv_keymap_current(), km, sizeof km);
	int km_lit = mopen == 3 && sys_lit == 3, clk_lit = mopen == 5 || (mopen == 3 && sys_lit == 4);   /* О39: their menus open */
	if (km_lit) mv_fill(base, &(mv_rect_t){ KM_X0, 0, 32, TOPH - 1 }, C(MENU_ACC));
	if (clk_lit) mv_fill(base, &(mv_rect_t){ CLK_X0, 0, SW - CLK_X0, TOPH - 1 }, C(MENU_ACC));
	text_at(f_b12, SW - 88, BAR_TY, km, km_lit ? 0xFFFFFFFFu : C(DESK_BAR_LAYOUT));     /* the keymap (locale, OS-API 59) */
	if (look_safe()) {                      /* О28: "Safe mode" beside the marks (sketch o28-safe.png) */
		const char *t = T(73, "Safe mode");
		int32_t w = mv_text_width(tfont, t, -1) + 16, x = marks_left() - 8 - w;
		mv_fill(base, &(mv_rect_t){ (int16_t)x, 3, (int16_t)w, (int16_t)(TOPH - 7) }, 0xFFE6A028u);
		text_at(tfont, x + 8, BAR_TY, t, 0xFFFFFFFFu);
	}
	wx_bar();                               /* О41: the weather */
	if (upd_n) {                            /* О24: the arrow down to a line */
		static const uint8_t wd[10] = { 2, 2, 2, 2, 2, 10, 8, 6, 4, 2 };
		int lit = mopen == 3 && sys_lit == 2;
		mv_color_t c = lit ? 0xFFFFFFFFu : C(DESK_UPD);
		int32_t y = look.small ? 3 : 5;
		int32_t x = upd_x();
		if (lit) mv_fill(base, &(mv_rect_t){ (int16_t)(x - 6), 0, 28, TOPH - 1 }, C(MENU_ACC));
		for (int k = 0; k < 10; k++) mv_fill(base, &(mv_rect_t){ (int16_t)(x + 8 - wd[k] / 2), (int16_t)(y + k), wd[k], 1 }, c);
		mv_fill(base, &(mv_rect_t){ (int16_t)(x + 1), (int16_t)(y + 12), 14, 2 }, c);
	}
	if (vol_on && vol_marks) {              /* О7.4: the volume */
		if (mopen == 4) mv_fill(base, &(mv_rect_t){ VOL_X0, 0, 26, TOPH - 1 }, C(MENU_ACC));
		int quiet = vcfg.mute || !vol_pct();
		mv_mask(base, VOL_X0 + 5, look.small ? 2 : 4, vol_marks, &(mv_rect_t){ 0, (int16_t)(quiet ? 16 : 0), 16, 16 }, mopen == 4 ? 0xFFFFFFFFu : C(DESK_BAR_TEXT));
	}
	int64_t t = now_s();
	int32_t m = (int32_t)((t / 60) % (24 * 60));
	if (m < 0) m += 24 * 60;
	char hm[6] = { (char)('0' + m / 600), (char)('0' + m / 60 % 10), ':', (char)('0' + m % 60 / 10), (char)('0' + m % 10), 0 };
	text_at(f_r13, SW - 56, BAR_TY, hm, clk_lit ? 0xFFFFFFFFu : C(DESK_BAR_TEXT));
	bar_minute = (int32_t)(t / 60);
	rect_add(&dmg, &(struct brect){ 0, 0, SW, TOPH });
}
static void label_at(int32_t cx, int32_t y, const char *s)   /* an icon's name: white on a soft dark box */
{
	if (!f_r12) return;
	int32_t tw = mv_text_width(f_r12, s, -1);
	mv_fill(base, &(mv_rect_t){ (int16_t)(cx - tw / 2 - 3), (int16_t)(y - 11), (int16_t)(tw + 6), 15 }, (mv_color_t)DESK_LABEL_A << 24);
	text_at(f_r12, cx - tw / 2, y, s, C(DESK_LABEL));
}
/* О42: while an icon is carried: the program in cell k (-1: the free one); the others slide to their cells */
#define DK_SLIDE_US 100000u
static int dk_an;                       /* sliding: since dk_t0, dk_el by now; from where, on the screen along the Dock (-1: at once) */
static uint32_t dk_t0, dk_el;
static int16_t dk_from[WMAX + PIN_MAX];
static int dk_app(int k)
{
	if (!dk_on) return k;
	if (!dk_off) { if (k == dk_slot) return -1; if (k > dk_slot) k--; }
	return k + (k >= dk_item);
}
static int32_t dk_at(int a, int32_t t)  /* program a's place along the Dock, its cell's: t */
{
	if (!dk_an || dk_from[a] < 0) return t;
	int32_t f = dk_from[a] - (DOCK_SIDE ? dock_y0 : dock_x0), hi = (DOCK_SIDE ? dock_h : dock_w) - dock_p;
	f += (t - f) * (int32_t)(dk_el >> 10) / (int32_t)(DK_SLIDE_US >> 10);
	return f < 0 ? 0 : f > hi ? hi : f;     /* a shorter Dock: inside it */
}
static void dock_layout(void)           /* its rectangle and step for the items it has */
{
	int32_t len = DOCK_SIDE ? SH - TOPH : SW, n = napps + 1 - (dk_on && dk_off), room = len - 2 * DOCK_M - DOCK_G;
	dock_p = n > room / ITEM ? 24 : ITEM;   /* О6.4: more than 24 items (a side: 17) - icons 16 a step 24; more than 32 (23): the last ones not shown */
	if (n > room / dock_p) n = room / dock_p;
	dock_n = n;
	int32_t l = DOCK_M + dock_p * n + DOCK_G + DOCK_M;
	if (DOCK_SIDE) {
		dock_w = DOCK_H; dock_h = l;
		dock_x0 = look.dock == MV_DOCK_LEFT ? DOCK_OFF - DOCK_H : SW - DOCK_OFF;
		dock_y0 = TOPH + (SH - TOPH - l) / 2;
	} else {
		dock_w = l; dock_h = DOCK_H;
		dock_x0 = (SW - l) / 2;
		dock_y0 = SH - DOCK_OFF;
	}
}
/* what it shows, at (x0, y0) of the target: icon k's surface and place in it (the programs, then the trash), its dot, the line */
struct dicon { mv_surface_t *s; int32_t row, n, x, y, dot; };
static void icon_of(int k, struct dicon *d)   /* program k's icon, d->n its size */
{
	int32_t ic = d->n;
	d->s = icons; d->row = ic == 24 ? IC_WIN : IC_WIN16;
	mv_surface_t *s = apps[k].proc ? app_icon(apps[k].proc) : 0;
	if (s) { d->s = s; d->row = ic == 24 ? 48 : 72; }
	else if (!apps[k].proc && pins[apps[k].pin].ic) { d->s = pins[apps[k].pin].ic; d->row = ic == 24 ? 0 : 24; }   /* a pin not running: from its file */
	d->dot = apps[k].proc != 0;             /* running */
}
static int dock_icon(int k, int32_t x0, int32_t y0, struct dicon *d)
{
	if (k >= dock_n) return 0;
	int trash = k == dock_n - 1 || k >= napps - (dk_on && dk_off), a = trash ? 0 : dk_app(k);
	int32_t t = DOCK_M + dock_p * k + (trash ? DOCK_G : 0), ic = dock_p == ITEM ? 24 : 16, off = (dock_p - ic) / 2;
	d->n = ic; d->dot = 0; d->s = 0;
	if (a < 0) return 1;                    /* О42: the free cell */
	if (!trash) t = dk_at(a, t);
	d->x = DOCK_SIDE ? x0 + 4 + (24 - ic) / 2 : x0 + t + off;
	d->y = DOCK_SIDE ? y0 + t + off : y0 + 3 + (24 - ic) / 2;
	if (trash) { d->s = icons; d->row = ic == 24 ? IC_TRASH : IC_TRASH16; }
	else icon_of(a, d);
	return 1;
}
static mv_rect_t dock_dot(const struct dicon *d, int32_t x0, int32_t y0)
{
	if (!DOCK_SIDE) return (mv_rect_t){ (int16_t)(d->x + d->n / 2 - 2), (int16_t)(y0 + 27), 4, 2 };
	return (mv_rect_t){ (int16_t)(x0 + (look.dock == MV_DOCK_LEFT ? 1 : 29)), (int16_t)(d->y + d->n / 2 - 2), 2, 4 };   /* at the screen's edge */
}
static mv_rect_t dock_line(int32_t x0, int32_t y0)   /* before the trash */
{
	int32_t t = DOCK_M + dock_p * (dock_n - 1) + DOCK_G / 2;
	return DOCK_SIDE ? (mv_rect_t){ (int16_t)(x0 + 6), (int16_t)(y0 + t), DOCK_H - 12, 1 } : (mv_rect_t){ (int16_t)(x0 + t), (int16_t)(y0 + 6), 1, DOCK_H - 12 };
}
static mv_rect_t strip_at(void) { return DOCK_SIDE ? (mv_rect_t){ (int16_t)dock_x0, TOPH, DOCK_H, SH - TOPH } : (mv_rect_t){ 0, (int16_t)dock_y0, SW, DOCK_H }; }
static void dock_draw(void)             /* the Dock: a program each (a dot: running; its windows minimised into it), a line, the trash */
{
	dock_layout();
	dsurf_old = 1;
	if (look.hide) return;          /* О27: only on its layer */
	mv_rect_t sr = strip_at();
	mv_copy(base, sr.x, sr.y, strip, &(mv_rect_t){ 0, 0, sr.w, sr.h });
	int32_t x0 = dock_x0, y = dock_y0, w = dock_w, h = dock_h;
	mv_color_t a = (mv_color_t)DESK_DOCK_A << 24 | (C(DESK_DOCK) & 0xFFFFFFu);
	mv_fill(base, &(mv_rect_t){ (int16_t)(x0 + 1), (int16_t)(y + 1), (int16_t)(w - 2), (int16_t)(h - 2) }, a);
	mv_fill(base, &(mv_rect_t){ (int16_t)x0, (int16_t)(y + 1), 1, (int16_t)(h - 2) }, a);
	mv_fill(base, &(mv_rect_t){ (int16_t)(x0 + w - 1), (int16_t)(y + 1), 1, (int16_t)(h - 2) }, a);
	mv_fill(base, &(mv_rect_t){ (int16_t)(x0 + 1), (int16_t)(y + h - 1), (int16_t)(w - 2), 1 }, a);
	mv_fill(base, &(mv_rect_t){ (int16_t)(x0 + 1), (int16_t)y, (int16_t)(w - 2), 1 }, C(DESK_DOCK_LINE));
	struct dicon d;
	for (int k = 0; dock_icon(k, x0, y, &d); k++) {
		if (!d.s) continue;
		mv_blend(base, d.x, d.y, d.s, &(mv_rect_t){ 0, (int16_t)d.row, (int16_t)d.n, (int16_t)d.n });
		mv_rect_t r = dock_dot(&d, x0, y);
		if (d.dot) mv_fill(base, &r, C(DESK_DOCK_DOT));
	}
	mv_rect_t l = dock_line(x0, y);
	if (napps) mv_fill(base, &l, C(DESK_DOCK_LINE));   /* no programs: only the trash */
	rect_add(&dmg, &(struct brect){ sr.x, sr.y, sr.x + sr.w, sr.y + sr.h });
}

/* ---------------------------------------------------------------- О27 the Dock over the windows (sketch o27-dock.png) */
/* In the desktop it is under every window. While a framed window lies over its place, or it is called out from beyond the
 * edge, the same picture goes on a hardware layer over the windows (under the menus), denser: the text under it must not
 * read. The blitter mixes only into RGB565, so that picture (ARGB4444) is made by the CPU, when it changed. A window
 * without a frame over its place (full screen, a game, the screenshot's veil) keeps it away; six windows that need layers
 * too. */
#define DOCK_A4 13                      /* 13 of 15 (the sketch: 226 of 256) */
uint32_t __mv_wm_dock_us;               /* its picture made (the tests) */
static inline uint16_t c4(mv_color_t c, uint32_t a) { return (uint16_t)(a << 12 | (c >> 20 & 15) << 8 | (c >> 12 & 15) << 4 | (c >> 4 & 15)); }
static void px_fill(uint16_t *p, const mv_rect_t *r, uint16_t v)
{
	for (int y = r->y; y < r->y + r->h; y++) for (int x = r->x; x < r->x + r->w; x++) p[(int32_t)mul16((uint16_t)y, (uint16_t)dock_w) + x] = v;
}
static mv_surface_t *dock_picture(void)
{
	uint32_t t0 = SYS_US;
	uint16_t *p = mv_alloc((uint32_t)(dock_w * dock_h) * 2, 0);
	mv_surface_t *s = p ? mv_surface_new((uint32_t)dock_w, (uint32_t)dock_h, MV_FMT_ARGB4444, 0) : 0;
	if (!s) { if (p) mv_free(p); return 0; }
	const uint16_t bg = c4(C(DESK_DOCK), DOCK_A4);
	px_fill(p, &(mv_rect_t){ 0, 0, (int16_t)dock_w, (int16_t)dock_h }, bg);
	px_fill(p, &(mv_rect_t){ 0, 0, (int16_t)dock_w, 1 }, c4(C(DESK_DOCK_LINE), 15));
	p[0] = p[dock_w - 1] = p[dock_w * (dock_h - 1)] = p[dock_w * dock_h - 1] = 0;   /* the corners, as in the desktop */
	struct dicon d;
	static uint16_t ic[24 * 24];
	for (int k = 0; dock_icon(k, 0, 0, &d); k++) {
		if (!d.s) continue;
		mv_get(d.s, &(mv_rect_t){ 0, (int16_t)d.row, (int16_t)d.n, (int16_t)d.n }, ic, (uint32_t)d.n * 2);
		const uint16_t *q = ic;
		for (int y = 0; y < d.n; y++) {
			uint16_t *o = p + (int32_t)mul16((uint16_t)(d.y + y), (uint16_t)dock_w) + d.x;
			for (int x = 0; x < d.n; x++, o++, q++) {
				uint16_t v = *q, a = v >> 12, b = (uint16_t)(15 - a);
				if (!a) continue;
				if (a == 15) { *o = v; continue; }
				uint16_t r = 0;
				for (int c = 8; c >= 0; c -= 4) r |= (uint16_t)(div16(mul16(v >> c & 15, a) + mul16(bg >> c & 15, b) + 7, 15) << c);
				*o = (uint16_t)((DOCK_A4 + (a > 7)) << 12 | r);
			}
		}
		mv_rect_t r = dock_dot(&d, 0, 0);
		if (d.dot) px_fill(p, &r, c4(C(DESK_DOCK_DOT), 15));
	}
	mv_rect_t l = dock_line(0, 0);
	if (napps) px_fill(p, &l, c4(C(DESK_DOCK_LINE), 15));
	mv_put(s, 0, 0, p, (uint32_t)dock_w, (uint32_t)dock_h, (uint32_t)dock_w * 2, MV_FMT_ARGB4444);
	mv_free(p);
	__mv_wm_dock_us = SYS_US - t0;
	return s;
}
static void dock_at_now(int32_t *x, int32_t *y)   /* its corner as shown (hidden: on its way) */
{
	int32_t o = look.hide ? dock_out : 0;
	*x = dock_x0 + (look.dock == MV_DOCK_LEFT ? -o : look.dock == MV_DOCK_RIGHT ? o : 0);
	*y = dock_y0 + (look.dock == MV_DOCK_BOTTOM ? o : 0);
}
static int dock_in(int32_t x, int32_t y)          /* (x, y) on the Dock as shown */
{
	int32_t dx, dy;
	if (!desk_on || (look.hide && !dsurf)) return 0;
	dock_at_now(&dx, &dy);
	return x >= dx && x < dx + dock_w && y >= dy && y < dy + dock_h;
}
static int dock_over(int32_t x, int32_t y) { return dsurf && dock_in(x, y); }
/* a window over its place: 1 a framed one (near, near: a dragged one is not yet there), 2 one without a frame: the Dock keeps away */
static int dock_met(int32_t near)
{
	int r = 0;
	for (int i = 0; i < WMAX; i++) {
		const struct win *w = &wins[i];
		if (!w->owner || !w->shown) continue;
		int32_t m = i == drag ? near : 0;
		if (w->x - m >= dock_x0 + dock_w || w->x + w->w + m <= dock_x0 || w->y - m >= dock_y0 + dock_h || w->y + w->h + m <= dock_y0) continue;
		if (!decorated(w)) return 2;
		r = 1;
	}
	return r;
}
static void dock_plan(void)             /* from update(): is it on its layer now */
{
	int want = 0;
	if (desk_on && need_layer_count() < LAYERS) {
		int m = dock_met(40);
		want = m < 2 && (look.hide ? dock_out < DOCK_OFF : m == 1);
	}
	mv_surface_t *o = dsurf;
	if (want && (!o || dsurf_old)) {
		mv_surface_t *n = dock_picture();
		if (n) { dsurf = n; dsurf_old = 0; if (o) free_later(o); }   /* no memory: as it was */
	} else if (!want && o) { dsurf = 0; free_later(o); }
	if (!o != !dsurf) pointer_check();
}
/* hidden: the pointer held at its edge calls it out, gone from it - back (sketch o27-dock.png 3, 4) */
#define DOCK_CALL_US 200000
#define DOCK_LEAVE_US 500000
#define DOCK_MOVE_US 150000
static void dock_tick(void)
{
	static uint64_t at, left, last;
	static int32_t from;
	uint64_t now = mv_time_us();
	if (!desk_on || !look.hide) { at = left = 0; dock_open = 0; dock_out = DOCK_OFF; return; }
	int edge = look.dock == MV_DOCK_LEFT ? cx <= 0 : look.dock == MV_DOCK_RIGHT ? cx >= SW - 1 : cy >= SH - 1;
	if (DOCK_SIDE && cy < TOPH) edge = 0;   /* the top bar's corner */
	if (!dock_open) {
		if (!edge || cbuttons || drag >= 0 || rsz >= 0 || mopen || sw_on || dock_met(0) > 1) at = 0;
		else if (!at) at = now;
		else if (now - at >= DOCK_CALL_US) { dock_open = 1; left = 0; from = dock_out; last = now; }
	} else {
		at = 0;
		int32_t g = DOCK_OFF - DOCK_H;  /* the gap to the edge is its too */
		int on = edge || dk_item >= 0 || (mopen == 3 && mm == &dockm) ||
		         (cx >= dock_x0 - g && cx < dock_x0 + dock_w + g && cy >= dock_y0 - g && cy < dock_y0 + dock_h + g);
		if (on) left = 0;
		else if (!left) left = now;
		if (dock_met(0) > 1) { dock_cancel(); dock_open = 0; dock_out = DOCK_OFF; return; }   /* a full screen came: at once */
		if (left && now - left >= DOCK_LEAVE_US) { dock_open = 0; from = dock_out; last = now; }
	}
	int32_t to = dock_open ? 0 : DOCK_OFF;
	if (dock_out == to) return;
	int32_t d = (int32_t)(now - last) / (DOCK_MOVE_US / DOCK_OFF) + 1;
	dock_out = dock_open ? (from > d ? from - d : 0) : from + d < DOCK_OFF ? from + d : DOCK_OFF;
}
/* the Dock's item at (x, y): 0 .. napps - 1 a program, 200 the trash, -1 none */
static int dock_at(int32_t x, int32_t y)
{
	if (!dock_in(x, y)) return -1;
	int32_t dx, dy;
	dock_at_now(&dx, &dy);
	int32_t t = (DOCK_SIDE ? y - dy : x - dx) - DOCK_M, l = (DOCK_SIDE ? dock_h : dock_w) - 2 * DOCK_M;
	if (t < 0 || t >= l) return -1;
	int32_t k = t / dock_p, shown_apps = napps < dock_n - 1 ? napps : dock_n - 1;
	if (k < shown_apps) return (int)k;
	int32_t x1 = t - shown_apps * dock_p - DOCK_G;
	if (x1 < 0) return -1;
	return x1 < dock_p ? 200 : -1;
}
static int32_t dock_mid(int it)         /* an item's middle along the Dock, on the screen */
{
	int32_t sa = napps < dock_n - 1 ? napps : dock_n - 1;
	return (DOCK_SIDE ? dock_y0 : dock_x0) + DOCK_M + (it < 100 ? dock_p * it : dock_p * sa + DOCK_G) + dock_p / 2;
}

static void desk_draw_all(void)
{
	if (wall) mv_copy(base, 0, TOPH, wall, &(mv_rect_t){ 0, TOPH, SW, SH - TOPH });
	else mv_gradient(base, &(mv_rect_t){ 0, TOPH, SW, SH - TOPH }, C(DESK_TOP), C(DESK_BOT));
	dock_layout();
	mv_rect_t sr = strip_at();
	if (strip) mv_copy(strip, 0, 0, base, &sr);
	fonts_desk();
	icon_at(IC_DISK, DESK_DISK_N, DISK_X - 16, 40);
	label_at(DISK_X, 40 + 46, T(1, "Disk"));   /* /disk (SD1's image) */
	sd2_shown = __mv_fs_media >> 1 & 1;     /* SD2 with a card (sketch o4-desk.png B) */
	if (sd2_shown) {
		icon_at(IC_SD, DESK_SD_N, DISK_X - 16, 110);
		label_at(DISK_X, 110 + 46, "SD2");
	}
	bar_draw();
	dock_draw();
	bar_dirty = dock_dirty = 0;
	rect_add(&dmg, &(struct brect){ 0, 0, SW, SH });
}
static void desk_refresh(void)          /* from update(): what changed, drawn into base */
{
	if (!desk_on) return;
	if ((__mv_fs_media >> 1 & 1) != sd2_shown) { desk_draw_all(); return; }   /* a card in / out: rare, all again */
	dock_update();
	if (now_s() / 60 != bar_minute) bar_dirty = 1;
	if (!bar_dirty && !dock_dirty) return;
	uint32_t t0 = SYS_US;
	if (bar_dirty) bar_draw();
	if (dock_dirty) dock_draw();
	bar_dirty = dock_dirty = 0;
	__mv_wm_desk_us = SYS_US - t0;
}
static void boot_bar(int part)          /* as the boot ROM draws it (src/sw/loader/loader.c pic_bar) */
{
	const int x = BOOT_BAR_X, y = BOOT_BAR_Y, w = BOOT_BAR_W;
	mv_fill(bootpic, &(mv_rect_t){ x + 1, y, w - 2, 8 }, BOOT_BAR_EDGE);
	mv_fill(bootpic, &(mv_rect_t){ x, y + 1, w, 6 }, BOOT_BAR_EDGE);
	mv_fill(bootpic, &(mv_rect_t){ x + 1, y + 1, w - 2, 6 }, BOOT_BAR_TRACK);
	int f = w * part / 100;
	for (int i = 1; i < f; i++) {
		int e = i == 1 || i == f - 1;
		mv_color_t c = 0xFF000000u;
		for (int k = 0; k < 24; k += 8) {
			int a = (int)(BOOT_BAR_L >> k & 255), b = (int)(BOOT_BAR_R >> k & 255);
			c |= (uint32_t)(a + (b - a) * i / (w - 1)) << k;
		}
		mv_fill(bootpic, &(mv_rect_t){ (int16_t)(x + i), (int16_t)(y + (e ? 2 : 1)), 1, (int16_t)(e ? 4 : 6) }, c);
	}
}
char __mv_wm_boot_ver[48];              /* О55: the version's line on the boot screen, as drawn (the tests) */
#define BOOT_VER_Y 424                  /* its baseline: between the motto and the bar (sketch o55-version.png) */
static void boot_version(void)          /* once: over the picture. The kernel's number: right for a system from the Catalogue too */
{
	if (__mv_wm_boot_ver[0] || !f_r14) return;
	struct mv_os_info oi = { .size = sizeof oi };
	mv_os_info(&oi);
	const uint32_t v[3] = { oi.version >> 8, oi.version & 255, oi.patch };
	char *o = __mv_wm_boot_ver, *e = o + sizeof __mv_wm_boot_ver - 12;   /* 12: a number whole */
	for (const char *f = T(165, "Version %s"); *f && o < e; f++) {
		if (f[0] != '%' || f[1] != 's') { *o++ = *f; continue; }
		f++;
		for (int k = 0; k < (oi.patch ? 3 : 2) && o < e; k++) {   /* 0.22, 0.21.2 */
			if (k) *o++ = '.';
			if (v[k] > 99) *o++ = (char)('0' + v[k] / 100 % 10);
			if (v[k] > 9) *o++ = (char)('0' + v[k] / 10 % 10);
			*o++ = (char)('0' + v[k] % 10);
		}
	}
	*o = 0;
	mv_text(bootpic, f_r14, (SW - mv_text_width(f_r14, __mv_wm_boot_ver, -1)) / 2, BOOT_VER_Y, __mv_wm_boot_ver, -1, BOOT_STEP_COL);
	rect_add(&dmg, &(struct brect){ 0, BOOT_VER_Y - 16, SW, BOOT_VER_Y + 8 });
}
static int32_t boot_step(int32_t k)     /* WM_BOOT: the bar on from the ROM's 60 %, the step under it */
{
	if (!bootpic || desk_on) return 0;
	if (k < WM_BOOT_SOUND || k > WM_BOOT_DESKTOP) return MV_EINVAL;
	mv_copy(bootpic, 0, BOOT_STRIP_Y, bootpic, &(mv_rect_t){ 0, SH, SW, BOOT_STRIP_H });
	boot_bar(k == WM_BOOT_SOUND ? 80 : 100);   /* О15.7: the bar ends full (was 75 / 90, never 100) */
	if (!f_r14) f_r14 = mv_font_open(0, 14, 0);
	boot_version();
	const char *t = k == WM_BOOT_SOUND ? T(42, "Sound\xe2\x80\xa6") : T(43, "Desktop\xe2\x80\xa6");
	if (f_r14) mv_text(bootpic, f_r14, (SW - mv_text_width(f_r14, t, -1)) / 2, BOOT_STEP_Y, t, -1, BOOT_STEP_COL);
	rect_add(&dmg, &(struct brect){ 0, BOOT_BAR_Y, SW, BOOT_STRIP_Y + BOOT_STRIP_H });
	return 0;
}

#define WALL_MAX 0x80000                /* the file: up to 512 KB (the wallpaper of os/pics: ~190 KB) */
static mv_surface_t *pic_load(const char *file)   /* an MVP1 picture of the screen's size; no file, a bad one: 0 */
{
	mv_surface_t *pic = 0;
	int32_t fd = mv_open(file, MV_O_RDONLY, 0);
	if (fd < 0) return 0;
	uint8_t *f = mv_alloc(WALL_MAX, 0);
	uint16_t *px = f ? mv_alloc((uint32_t)SW * SH * 2, 0) : 0;
	int32_t n = 0, k = 1;
	while (px && n < WALL_MAX && (k = mv_read(fd, f + n, (uint32_t)(WALL_MAX - n))) > 0) n += k;
	mv_close(fd);
	uint16_t w, h;
	if (px && k >= 0 && n < WALL_MAX && !mvp_info(f, (uint32_t)n, &w, &h) && w == SW && h == SH && !mvp_unpack(f, (uint32_t)n, px)) {
		pic = mv_surface_new(SW, SH, MV_FMT_RGB565, 0);
		if (pic) mv_put(pic, 0, 0, px, SW, SH, SW * 2, MV_FMT_RGB565);
	}
	if (px) mv_free(px);
	if (f) mv_free(f);
	return pic;
}
static int look_safe(void);
static void wall_load(void)             /* О8: the wallpaper, read and unpacked once per desktop on */
{
	if (!look_safe()) wall = pic_load(wall_file);   /* safe mode: the gradient */
}
/* О28: the last screen (sketch o28-power.png 6): the boot screen's picture, what to do under it. Without the picture (no
 * file, no memory) the boot screen's ground */
static int32_t down_screen(int32_t on)
{
	if (!on) {
		if (downpic) free_later(downpic);
		downpic = 0;
		return 0;
	}
	if (downpic) return 0;
	mv_surface_t *s = pic_load("/disk/System/Boot.mvp");
	if (!s) {
		if (!(s = mv_surface_new(SW, SH, MV_FMT_RGB565, 0))) return MV_ENOMEM;
		mv_fill(s, 0, BOOT_GROUND_BOT);
	}
	mv_font_t *big = mv_font_open(0, 20, MV_FONT_BOLD);
	if (!f_r14) f_r14 = mv_font_open(0, 14, 0);
	const char *t = T(71, "The power can be switched off"), *k = T(72, "Any key: start Malvina again");
	if (big) mv_text(s, big, (SW - mv_text_width(big, t, -1)) / 2, 484, t, -1, 0xFFFFFFFFu);
	if (f_r14) mv_text(s, f_r14, (SW - mv_text_width(f_r14, k, -1)) / 2, 512, k, -1, BOOT_STEP_COL);
	mv_sync();
	downpic = s;                    /* shown by the update after this request; no pointer (cursor_pick) */
	return 0;
}

/* ---------------------------------------------------------------- О27 the look (OS-API 95) */
/* /disk/System/Settings/look.cfg, only the server reads and writes it: "theme = light | dark", "font = normal | small",
 * "dock = bottom | left | right", "hide = 0 | 1"; '#' a remark; no file, an unknown word: the default. Safe mode: the
 * defaults, nothing written. */
static const char look_cfg[] = "/disk/System/Settings/look.cfg";
static int look_safe(void)
{
	struct mv_os_info oi = { sizeof oi };
	mv_os_info(&oi);
	return (oi.boot_flags & MV_BOOT_SAFE) != 0;
}
static void look_load(void)
{
	char t[512];
	look = (struct mv_look){ sizeof look, 0, 0, MV_DOCK_BOTTOM, 0 };
	int32_t fd = look_safe() ? -1 : mv_open(look_cfg, MV_O_RDONLY, 0);
	if (fd < 0) return;
	int32_t n = mv_read(fd, t, sizeof t - 1);
	mv_close(fd);
	if (n < 0) return;
	t[n] = 0;
	for (char *p = t, *nx; *p; p = nx) {
		size_t l = strcspn(p, "\r\n");
		nx = p[l] ? p + l + 1 : p + l;
		p[l] = 0;
		p += strspn(p, " \t");
		char *v = strchr(p, '=');
		if (*p == '#' || !v) continue;
		v += 1 + strspn(v + 1, " \t");
		if (!strncmp(p, "theme", 5)) look.dark = !strncmp(v, "dark", 4);
		else if (!strncmp(p, "font", 4)) look.small = !strncmp(v, "small", 5);
		else if (!strncmp(p, "dock", 4)) look.dock = !strncmp(v, "left", 4) ? MV_DOCK_LEFT : !strncmp(v, "right", 5) ? MV_DOCK_RIGHT : MV_DOCK_BOTTOM;
		else if (!strncmp(p, "hide", 4)) look.hide = *v == '1';
	}
}
static int32_t look_save(void)
{
	if (look_safe()) return 0;
	mv_mkdir("/disk/System", 0755);
	mv_mkdir("/disk/System/Settings", 0755);
	char t[160];
	strcpy(t, "# the look of the system (wm writes it)\ntheme = ");
	strcat(t, look.dark ? "dark" : "light");
	strcat(t, "\nfont = ");
	strcat(t, look.small ? "small" : "normal");
	strcat(t, "\ndock = ");
	strcat(t, look.dock == MV_DOCK_LEFT ? "left" : look.dock == MV_DOCK_RIGHT ? "right" : "bottom");
	strcat(t, look.hide ? "\nhide = 1\n" : "\nhide = 0\n");
	int32_t fd = mv_open(look_cfg, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return fd;
	int32_t r = mv_write(fd, t, (uint32_t)strlen(t));
	mv_close(fd);
	return r < 0 ? r : 0;
}
static mv_surface_t *strip_new(void) { return DOCK_SIDE ? mv_surface_new(DOCK_H, SH, MV_FMT_RGB565, 0) : mv_surface_new(SW, DOCK_H, MV_FMT_RGB565, 0); }
static int follows(mv_tid_t p) { return __mv_alive(p) && (K_PUB->tasks[p & 0xFF].flags & K_TF_LOOK); }
static int32_t look_set(const struct mv_look *l, int save)   /* at once, everywhere */
{
	if (!desk_on) return MV_EBUSY;
	if (l->dark == look.dark && l->small == look.small && l->dock == look.dock && l->hide == look.hide) return 0;
	const int dock = l->dock != look.dock || l->hide != look.hide, dark = l->dark != look.dark, small = l->small != look.small, over = dock || small;
	const int tb0 = TB;                     /* the title's height now, then (tb1) the new one */
	if (dock && DOCK_SIDE != (l->dock != MV_DOCK_BOTTOM)) {
		struct mv_look o = look;
		look = *l;
		mv_surface_t *n = strip_new();
		if (!n) { look = o; return MV_ENOMEM; }
		free_later(strip);
		strip = n;
	}
	mv_forbid();                            /* mv_look reads it whole */
	look = *l;
	look.size = sizeof look;
	mv_permit();
	const int tb1 = TB;
	if (small) { tfont = f_r13 = f_b12 = f_r12 = 0; tfont_try = 0; }   /* the fonts stay in gfx's cache */
	if (mopen) menu_close();                /* a program's while it is set by another */
	dock_cancel();
	if (tip_on) layer0_off();
	if (dock) { dock_open = 0; dock_out = DOCK_OFF; tip_item = -1; }
	field_set();
	desk_draw_all();
	for (int i = 0; small && i < WMAX; i++) {   /* the title's height: the content's memory as it is, the outer rectangle another view of it */
		struct win *w = &wins[i];
		if (!w->owner || !decorated(w)) continue;
		mv_surface_t *n = tb1 == TB_MAX ? w->all : __mv_surface_view(w->all, 0, TB_MAX - tb1, w->w, w->h - tb0 + tb1);
		if (!n) continue;               /* no memory for a view (a few bytes): the next resize makes it */
		if (w->surf != w->all) free_later(w->surf);
		w->surf = n;
		w->h += tb1 - tb0;
		w->oy = 1 + tb1;
		if (w->y >= 0 && w->y < fy0) w->y = fy0;
		if (!w->maxed) push(i, MV_EV_MOVE, w->x, w->y);
	}
	if (small || dark) for (int i = 0; i < WMAX; i++) deco_paint(i);
	if (over)
		for (int i = 0; i < WMAX; i++)  /* the maximised ones: over the new field, back where they were as before */
			if (wins[i].owner && wins[i].maxed && !(wins[i].flags & MV_WIN_FULLSCREEN))
				place(i, flx0, fy0, flx1 - flx0 - 2, fy1 - fy0 - TB - 2, 0);
	for (int i = 0; i < WMAX; i++) if (wins[i].owner && follows(wins[i].owner)) push(i, MV_EV_LOOK, 0, 0);
	return save ? look_save() : 0;
}

static int32_t desk_set(int on)
{
	if (on == desk_on) return 0;
	if (on) {
		base = mv_surface_new(SW, SH, MV_FMT_RGB565, 0);
		look_load();                    /* О27: look.cfg */
		strip = strip_new();
		icons = mv_surface_new(40, IC_TRASH16 + DESK_TRASH16_N, MV_FMT_ARGB4444, MV_SURF_CLEAR);
		if (!base || !strip || !icons) {
			if (base) mv_surface_free(base);
			if (strip) mv_surface_free(strip);
			if (icons) mv_surface_free(icons);
			base = strip = icons = 0;
			return MV_ENOMEM;
		}
		mv_put(icons, 0, IC_LOGO, desk_logo, DESK_LOGO_N, DESK_LOGO_N, DESK_LOGO_N * 2, MV_FMT_ARGB4444);
		mv_put(icons, 24, IC_LOGO, desk_logo16, 16, 16, 32, MV_FMT_ARGB4444);
		mv_put(icons, 0, IC_DISK, desk_disk, DESK_DISK_N, DESK_DISK_N, DESK_DISK_N * 2, MV_FMT_ARGB4444);
		mv_put(icons, 0, IC_WIN, desk_win, DESK_WIN_N, DESK_WIN_N, DESK_WIN_N * 2, MV_FMT_ARGB4444);
		mv_put(icons, 0, IC_TRASH, desk_trash, DESK_TRASH_N, DESK_TRASH_N, DESK_TRASH_N * 2, MV_FMT_ARGB4444);
		mv_put(icons, 0, IC_SD, desk_sd, DESK_SD_N, DESK_SD_N, DESK_SD_N * 2, MV_FMT_ARGB4444);
		mv_put(icons, 0, IC_WIN16, desk_win16, DESK_WIN16_N, DESK_WIN16_N, DESK_WIN16_N * 2, MV_FMT_ARGB4444);
		mv_put(icons, 0, IC_TRASH16, desk_trash16, DESK_TRASH16_N, DESK_TRASH16_N, DESK_TRASH16_N * 2, MV_FMT_ARGB4444);
		desk_on = 1;
		K_PUB->stage = 0;                       /* О47: the start is over (kernel/diag.c) */
		field_set();
		pins_load();                    /* О6.1: dock.cfg */
		dock_update();
		wall_load();
		desk_draw_all();
		sys_kick();                     /* the sign's programs read meanwhile */
		if (bootpic) { free_later(bootpic); bootpic = 0; }   /* О8: the start is over */
	} else {
		if (mopen && mopen != 2) menu_close();   /* the bar's, the sign's */
		if (!mopen) layer0_off();       /* the tooltip */
		dock_cancel();
		desk_on = 0;
		fy0 = 0; fy1 = SH; flx0 = 0; flx1 = SW;
		look = (struct mv_look){ sizeof look, 0, 0, MV_DOCK_BOTTOM, 0 };
		while (nmini) { struct win *w = &wins[minis[0]]; w->mini = 0; w->shown = 1; mini_out(minis[0]); }   /* no Dock: shown again */
		update();                       /* the desktop no longer read from base */
		free_later(base); free_later(strip); free_later(icons);
		if (wall) free_later(wall);
		wall = 0;
		pins_free();
		napps = 0;
		base = strip = icons = 0;
		rect_add(&dmg, &(struct brect){ 0, 0, SW, SH });
	}
	return 0;
}

/* minimise: hidden, into its program's Dock icon (correction 54); restore: shown, raised, focused (MV_EBUSY: no layer for it, still minimised) */
static void minimise(int i)
{
	struct win *w = &wins[i];
	if (!desk_on || !w->shown || w->mini || (w->flags & (MV_WIN_DIALOG | MV_WIN_FULLSCREEN))) return;
	w->mini = 1;
	w->shown = 0;
	if (focus == i) push(i, MV_EV_FOCUS_OUT, 0, 0);
	if (hover == i) push(i, MV_EV_LEAVE, 0, 0);
	minis[nmini++] = (uint8_t)i;
	dock_dirty = 1;
	gone(i);
}
static int32_t restore(int i)
{
	struct win *w = &wins[i];
	if (!w->mini) return 0;
	if (!bakeable(w) && need_layer_count() >= LAYERS) return MV_EBUSY;
	w->mini = 0;
	w->shown = 1;
	mini_out(i);
	z_top(i);
	if (!(w->flags & MV_WIN_NOFOCUS)) set_focus(i);
	pointer_check();
	return 0;
}
static void pin_start(int q);
static int run_path(const char *p, const char *arg);
static int sys_have(const char *p);
static int shot_key(void);
static int32_t app_send(const char *path, const char *arg);
static void app_open(const char *path, const char *arg);
static void desk_press(void);
static void dock_click(int it)
{
	if (it == 200) {                        /* the trash: Files on /disk's (О6.2 г; OS-API 61 о: the open Files go there) */
		app_open("/disk/Programs/Files.mvx", "/disk/.Trash");
		return;
	}
	if (it < 0 || it >= napps) return;
	if (apps[it].proc) app_raise(apps[it].proc);
	else pin_start(apps[it].pin);           /* a pin not running: started */
}
/* a program's windows up: its shown ones, as they lay, the topmost focused; all minimised: the last one back */
static void app_raise(mv_tid_t p)
{
	uint8_t l[WMAX];
	int n = 0, top = -1;
	for (int k = nz - 1; k >= 0; k--) if (wins[zorder[k]].owner == p && wins[zorder[k]].shown) l[n++] = zorder[k];
	for (int j = 0; j < n; j++) z_top(l[j]);   /* its shown windows raised, as they lay; the topmost focused */
	if (n) top = l[n - 1];
	if (top < 0) {                          /* all minimised: the last one back */
		for (int k = nmini - 1; k >= 0; k--) if (wins[minis[k]].owner == p) { restore(minis[k]); return; }
		return;
	}
	if (!(wins[top].flags & MV_WIN_NOFOCUS)) set_focus(top);
	pointer_check();
}

/* a title: at most 63 bytes, whole UTF-8 characters (one cut at the end is dropped) */
static void set_title(struct win *w, const char *t)
{
	strncpy(w->title, t, sizeof w->title - 1);
	w->title[sizeof w->title - 1] = 0;
	size_t n = strlen(w->title), k = n;
	while (k && ((uint8_t)w->title[k - 1] & 0xC0) == 0x80) k--;
	if (k && (uint8_t)w->title[k - 1] >= 0xC0) {
		uint8_t b = (uint8_t)w->title[k - 1];
		if (n - (k - 1) < (size_t)(b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4)) w->title[k - 1] = 0;
	}
}

static int32_t do_open(const struct mv_win_new *n0, const char *title, mv_tid_t proc, mv_tid_t task)
{
	struct mv_win_new nn = *n0;             /* О15.2: every framed window has the shadow (fullscreen drops it below) */
	if (nn.flags & MV_WIN_DECOR) nn.flags |= MV_WIN_SHADOW;
	const struct mv_win_new *n = &nn;
	if (n->w <= 0 || n->h <= 0 || n->w > 2047 || n->h > 2047 || n->format > MV_FMT_ARGB4444) return MV_EINVAL;
	if ((n->flags & MV_WIN_DECOR) && n->format != MV_FMT_RGB565) return MV_EINVAL;   /* the frame is RGB565 */
	int show = !(n->flags & MV_WIN_HIDDEN);
	if (show && !bakeable_new(n) && need_layer_count() >= LAYERS) return MV_EBUSY;
	int i;
	for (i = 0; i < WMAX && wins[i].owner; i++) ;
	if (i == WMAX) return MV_EMFILE;
	mv_surface_t *l, *s, *v;
	int full = (n->flags & MV_WIN_FULLSCREEN) && !(n->flags & MV_WIN_DIALOG);   /* Н3.0: x, y, w, h - where to go back */
	uint32_t fl = full ? (n->flags & ~(MV_WIN_DECOR | MV_WIN_SHADOW)) | MV_WIN_FULLSCREEN : n->flags & ~MV_WIN_FULLSCREEN;
	int32_t e = make_surfaces(fl, n->format, full ? SW : n->w, full ? SH : n->h, &l, &s, &v);
	if (e) return e;
	struct win *w = &wins[i];
	w->gen = (w->gen + 1) & 0x3FFFFF;
	w->owner = proc;
	w->all = l; w->surf = s; w->view = v;
	w->w = outer_w(n->flags, n->w); w->h = outer_h(n->flags, n->h);
	w->fflags = n->flags & ~MV_WIN_FULLSCREEN;
	w->min_w = n->min_w; w->min_h = n->min_h;
	w->hot = w->press = 0; w->maxed = 0; w->mini = 0; w->menu = 0; w->fseq = 0;
	w->x = n->x == MV_WIN_CENTER ? (flx1 - flx0 - w->w > 0 ? flx0 + (flx1 - flx0 - w->w) / 2 : (SW - w->w) / 2) : n->x;
	if ((n->flags & MV_WIN_DECOR) && n->x != MV_WIN_CENTER) {   /* О27: beside a Dock at a side, not under it */
		if (flx1 < SW && w->x < flx1 && w->x + w->w > flx1) w->x = flx1 - w->w > 0 ? flx1 - w->w : 0;
		if (flx0 > 0 && w->x >= 0 && w->x < flx0) w->x = flx0;
	}
	w->y = n->y == MV_WIN_CENTER ? (fy1 - fy0 - w->h > 0 ? fy0 + (fy1 - fy0 - w->h) / 2 : fy0) : n->y;
	w->fx = w->x; w->fy = w->y; w->fw = n->w; w->fh = n->h;
	if (full) { w->x = w->y = 0; w->w = SW; w->h = SH; }
	w->ox = fl & MV_WIN_DECOR ? 1 : 0; w->oy = fl & MV_WIN_DECOR ? 1 + TB : 0;
	w->flags = fl; w->format = n->format;
	w->alpha = n->alpha ? (n->alpha > 255 ? 255 : n->alpha) : 255;
	w->shown = show;
	w->task = task;
	set_title(w, title);
	w->bk = w->late = (struct brect){ 0, 0, 0, 0 };
	w->unseen = 0;
	w->cursor = MV_CURSOR_ARROW; w->cimg = 0;
	z_top(i);
	if (show && !(n->flags & MV_WIN_NOFOCUS)) set_focus(i);
	if (focus != i) deco_paint(i);  /* else set_focus did */
	if (full && show) hint_show(i);
	pointer_check();
	return (int32_t)handle(i);
}

/* copies of what the caller gave, read inside mv_forbid while it is alive */
struct copy { struct mv_win_new n; char text[64]; mv_color_t pal[256]; mv_rect_t r; int has_r; char path[256], arg[256]; int has_arg; };

static int32_t grab_screen(const struct wm_req *q, const struct copy *c, mv_tid_t proc, mv_tid_t t);
static int32_t app_rename(mv_tid_t p, const char *name);
static int32_t serve_win_at(const struct wm_req *q, mv_tid_t proc, mv_tid_t t);
static int32_t close_all(const struct wm_req *q, mv_tid_t proc, mv_tid_t t);
static int32_t serve(struct wm_req *q, struct copy *c, mv_tid_t proc, mv_tid_t t)
{
	if (q->m.type == WM_OPEN) return do_open(&c->n, c->text, proc, t);
	if (q->m.type == WM_QUIT) {
		desk_set(0);
		clip_clear();                   /* the server's memory goes with its task */
		if (!q->a) for (int i = 0; i < WMAX; i++) if (wins[i].owner) drop(i);
		quit = 1;
		keep_screen = q->a != 0;
		return 0;
	}
	if (q->m.type >= WM_SPR_GET && q->m.type <= WM_SPR_SET) return serve_sprite(q, proc);
	if (q->m.type == WM_DESK) return desk_set(q->a != 0);
	if (q->m.type == WM_BOOT) return boot_step(q->a);
	if (q->m.type == WM_CLIP_PUT || q->m.type == WM_CLIP_GET) return serve_clip(q, t);
	if (q->m.type == WM_APP_OPEN) return app_send(c->path, c->has_arg ? c->arg : 0);
	if (q->m.type == WM_GRAB) return grab_screen(q, c, proc, t);
	if (q->m.type == WM_WIN_AT) return serve_win_at(q, proc, t);
	if (q->m.type == WM_CLOSE_ALL) return close_all(q, proc, t);
	if (q->m.type == WM_DOWN) return down_screen(q->a);
	if (q->m.type == WM_APP_NAME) return app_rename(proc, c->has_arg ? c->arg : 0);
	if (q->m.type == WM_LOOK) return look_set(&(struct mv_look){ sizeof look, (uint32_t)q->a & 1, (uint32_t)q->a >> 8 & 1, (uint32_t)q->b & 3, (uint32_t)q->b >> 8 & 1 }, 1);
	if (q->m.type == WM_SCREEN) {
		uint32_t sf = 0;
		for (int k = 1; k < 4; k++) sf += !spr_owner[k];
		struct mv_screen_info si = { sizeof si, 800, 600, 60, 8, (uint32_t)(LAYERS - (dsurf != 0) - layered_count()), 4, sf, { (int16_t)flx0, (int16_t)fy0, (int16_t)(flx1 - flx0), (int16_t)(fy1 - fy0) } };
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
	case WM_OPENS:                  /* one window of a program takes them: the last one turned on */
		if (q->a) for (int k = 0; k < WMAX; k++) if (wins[k].owner == proc) wins[k].opens = 0;
		w->opens = q->a != 0;
		return 0;
	case WM_MENU: case WM_MENU_STATE: case WM_POPUP: return serve_menu(q, i, t);
	case WM_CURSOR:
		if (q->a > MV_CURSOR_BUSY && q->a != MV_CURSOR_NONE) return MV_EINVAL;   /* BUSY (OS-API 99) = wm's START (О29) */
		w->cursor = (uint32_t)q->a;
		return 0;
	case WM_CURSOR_IMG: {           /* the server's copy: the program may free or change its surface */
		static uint16_t px[32 * 32];
		if (!q->p) { if (w->cimg) free_later(w->cimg); w->cimg = 0; return 0; }
		int alive;                  /* the pixels the slot read, in the caller's memory: taken while it lives */
		mv_forbid();
		alive = __mv_alive(t);
		if (alive) memcpy(px, q->p, sizeof px);
		mv_permit();
		if (!alive) return MV_EINVAL;
		mv_surface_t *n = mv_surface_new(32, 32, MV_FMT_ARGB4444, 0);
		if (!n) return MV_ENOMEM;
		mv_put(n, 0, 0, px, 32, 32, 64, MV_FMT_ARGB4444);
		if (w->cimg) free_later(w->cimg);   /* a new surface: the record published keeps the old one a frame */
		w->cimg = n;
		w->chx = (int16_t)(q->a < 0 ? 0 : q->a > 31 ? 31 : q->a);
		w->chy = (int16_t)(q->b < 0 ? 0 : q->b > 31 ? 31 : q->b);
		return 0;
	}
	case WM_SURFACE: return (int32_t)w->view;
	case WM_UPDATE:                 /* on a layer: what it draws shows at once; baked: drawn again */
		if (w->bk.x1 > w->bk.x0) {
			int32_t cw = content_w(w), ch = content_h(w), bx = w->x + w->ox, by = w->y + w->oy;   /* in the content */
			mv_rect_t r = c->has_r ? c->r : (mv_rect_t){ 0, 0, (int16_t)cw, (int16_t)ch };
			int32_t x0 = bx + (r.x < 0 ? 0 : r.x), y0 = by + (r.y < 0 ? 0 : r.y);
			int32_t x1 = bx + (r.x + r.w > cw ? cw : r.x + r.w), y1 = by + (r.y + r.h > ch ? ch : r.y + r.h);
			if (x1 > x0 && y1 > y0) { struct brect b = { x0, y0, x1, y1 }; drawn(i, &b); }
		}
		return 0;
	case WM_MOVE:
		if (w->flags & MV_WIN_FULLSCREEN) { w->fx = q->a; w->fy = q->b; w->maxed = 0; return 0; }   /* Н3.0: where it goes back */
		w->x = q->a; w->y = q->b; push(i, MV_EV_MOVE, q->a, q->b); w->maxed = 0; pointer_check(); return 0;
	case WM_RESIZE:
		if (q->a <= 0 || q->b <= 0 || q->a > 2047 || q->b > 2047) return MV_EINVAL;
		w->maxed = 0;
		if (w->flags & MV_WIN_FULLSCREEN) { w->fw = q->a; w->fh = q->b; return 0; }
		return place(i, w->x, w->y, q->a, q->b, 1);
	case WM_SHOW:
		if (w->mini) {                /* minimised: hidden by its program, or back */
			if (q->a) return restore(i);
			w->mini = 0;
			mini_out(i);
			return 0;
		}
		if (q->a && !w->shown && !bakeable(w) && need_layer_count() >= LAYERS) return MV_EBUSY;
		w->shown = q->a != 0;
		if (q->a == 2) z_top(i);
		if (!w->shown) {          /* still there: it is told it lost the keyboard and the mouse */
			if (focus == i) push(i, MV_EV_FOCUS_OUT, 0, 0);
			if (hover == i) push(i, MV_EV_LEAVE, 0, 0);
			gone(i);
		}
		else if (q->a == 2 && !(w->flags & MV_WIN_NOFOCUS)) set_focus(i);
		pointer_check();
		return 0;
	case WM_FULL: return full_set(i, q->a != 0);
	case WM_TITLE: set_title(w, c->text); deco_paint(i); return 0;
	case WM_ALPHA: {
		uint32_t a = q->a > 255 ? 255 : (uint32_t)q->a;
		if (w->shown && bakeable(w) && a < 255 && need_layer_count() >= LAYERS) return MV_EBUSY;   /* it would need a 7th layer */
		w->alpha = a;
		return 0;
	}
	case WM_PALETTE: return 0;      /* CLUT8 windows: the palette of the focused one (О4.3, focus) */
	case WM_RECT: {
		mv_rect_t r = { (int16_t)w->x, (int16_t)w->y, (int16_t)w->w, (int16_t)w->h };
		mv_rect_t cr = { (int16_t)(w->x + w->ox), (int16_t)(w->y + w->oy), (int16_t)content_w(w), (int16_t)content_h(w) };
		mv_forbid();
		if (__mv_alive(t)) { if (q->out) *(mv_rect_t *)q->out = cr; if (q->out2) *(mv_rect_t *)q->out2 = r; }
		mv_permit();
		return 0;
	}
	}
	return MV_ENOSYS;
}

/* ---------------------------------------------------------------- О4.7 the clipboard (OS-API 51) */
/* One record: a type and up to 64 KB, in the server's memory; a new one replaces it; it outlives the
 * program that put it. The caller's memory is read and written inside mv_forbid while it is alive. */
static char clip_type[CLIP_TYPE];
static uint8_t *clip_data;
static uint32_t clip_len;
static void clip_clear(void) { if (clip_data) mv_free(clip_data); clip_data = 0; clip_len = 0; clip_type[0] = 0; }
static int32_t serve_clip(const struct wm_req *q, mv_tid_t t)
{
	if (q->m.type == WM_CLIP_PUT) {
		uint8_t *d = q->a ? mv_alloc((uint32_t)q->a, 0) : 0;
		if (q->a && !d) return MV_ENOMEM;
		int alive;
		char ty[CLIP_TYPE];
		mv_forbid();
		alive = __mv_alive(t);
		if (alive) { strncpy(ty, q->out2, CLIP_TYPE - 1); ty[CLIP_TYPE - 1] = 0; if (q->a) memcpy(d, q->p, (size_t)q->a); }
		mv_permit();
		if (!alive) { if (d) mv_free(d); return MV_EINVAL; }
		if (clip_data) mv_free(clip_data);
		clip_data = d; clip_len = (uint32_t)q->a;
		memcpy(clip_type, ty, CLIP_TYPE);
		return 0;
	}
	int32_t r;
	mv_forbid();
	if (!__mv_alive(t)) r = MV_EINVAL;
	else if (!clip_type[0] || strncmp(clip_type, q->out2, CLIP_TYPE)) r = MV_ENOENT;
	else {
		uint32_t n = clip_len < (uint32_t)q->b ? clip_len : (uint32_t)q->b;
		if (n) memcpy(q->out, clip_data, n);
		r = (int32_t)clip_len;
	}
	mv_permit();
	return r;
}

/* ---------------------------------------------------------------- О4.3 input, focus, events */
#define QMAX 32
#define QLEN 16
#define REPEAT_DELAY_US 500000
#define REPEAT_US 40000
struct wev {                            /* an event as queued (its text, if any, in qtext) */
	uint8_t type, button, buttons, text;   /* text: its qtext slot + 1, 0: none */
	uint16_t mods, key;
	uint32_t win, time_ms, ch;
	int16_t x, y, dx, dy, w, h;
};
struct evq { mv_tid_t task; uint8_t head, n, waits; struct wev ev[QLEN]; };   /* waits: in mv_event, nothing to take (О28) */
static struct evq qs[QMAX];
uint32_t __mv_wm_lost;                  /* events lost to full queues (the tests) */
static uint8_t keys[32];                /* HID keys held now */
static volatile uint32_t mods;
static uint16_t rep_key;
static uint64_t rep_due;
int32_t __mv_wm_pointer[2];             /* where the server has the pointer (the tests; the cursor is О4.5) */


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

/* О6.2 (OS-API 61 о): the texts of queued events (MV_EV_OPEN): a few for all the queues, freed when taken
 * (or when their task is gone) */
#define QTEXTS 8
static struct { mv_tid_t task; char s[256]; } qtext[QTEXTS];
static int text_slot(mv_tid_t t, const char *s)   /* under mv_forbid: its slot + 1, 0: none free */
{
	for (int k = 0; k < QTEXTS; k++)
		if (!qtext[k].task || !__mv_alive(qtext[k].task)) {
			qtext[k].task = t;
			strncpy(qtext[k].s, s, sizeof qtext[k].s - 1);
			qtext[k].s[sizeof qtext[k].s - 1] = 0;
			return k + 1;
		}
	return 0;
}
static uint32_t in_ms;                  /* != 0: the time of the input entry being handled */
static int push_ev(mv_tid_t t, struct wev *e)   /* 1: in the queue */
{
	e->time_ms = in_ms ? in_ms : (uint32_t)(mv_time_us() / 1000);
	mv_forbid();                    /* mv_event takes from the queue under mv_forbid */
	struct evq *q = __mv_alive(t) ? queue_of(t, 1) : 0;
	if (!q) { if (e->text) qtext[e->text - 1].task = 0; if (__mv_alive(t)) __mv_wm_lost++; mv_permit(); return 0; }
	if (e->type == MV_EV_MOUSE_MOVE && q->n) {
		struct wev *l = &q->ev[(q->head + q->n - 1) % QLEN];
		if (l->type == MV_EV_MOUSE_MOVE && l->win == e->win) {
			l->x = e->x; l->y = e->y; l->dx += e->dx; l->dy += e->dy; l->buttons = e->buttons; l->mods = e->mods;
			l->time_ms = e->time_ms;
			mv_permit();
			return 1;
		}
	}
	if (q->n == QLEN) { if (e->text) qtext[e->text - 1].task = 0; __mv_wm_lost += e->type != MV_EV_VISIBLE; mv_permit(); return 0; }
	q->ev[(q->head + q->n) % QLEN] = *e;
	q->n++;
	mv_signal(t, MV_SIG_WINDOW);
	mv_permit();
	return 1;
}

/* an event for window i; MOUSE_MOVE / ENTER / BUTTON / WHEEL: a, b unused, the pointer in its content */
static int push(int i, uint8_t type, int32_t a, int32_t b)
{
	if (i < 0 || !wins[i].owner) return 0;
	struct win *w = &wins[i];
	struct wev e = { type, 0, (uint8_t)cbuttons, 0, (uint16_t)mods, 0, handle(i), 0, 0,
	                 (int16_t)(cx - w->x - w->ox), (int16_t)(cy - w->y - w->oy), 0, 0, 0, 0 };
	if (type == MV_EV_MOVE) { e.x = (int16_t)a; e.y = (int16_t)b; }
	if (type == MV_EV_RESIZE) { e.w = (int16_t)a; e.h = (int16_t)b; }
	if (type == MV_EV_VISIBLE) e.key = (uint16_t)a;
	return push_ev(w->task, &e);
}

/* О6.2 (OS-API 61 о): arg to the window of program path that takes MV_EV_OPEN (mv_win_opens): sent, the window up
 * with the program's other windows (the topmost focused); its process, 0: none such (the caller starts the program) */
static int32_t app_send(const char *path, const char *arg)
{
	int i = -1;
	char b[256];
	for (int k = 0; k < WMAX && i < 0; k++)
		if (wins[k].owner && wins[k].opens && mv_proc_path(wins[k].owner, b, sizeof b) >= 0 && path_eq(b, path)) i = k;
	if (i < 0) return 0;
	if (arg) {
		mv_forbid();
		int s = text_slot(wins[i].task, arg);
		mv_permit();
		if (!s) { __mv_wm_lost++; return MV_EBUSY; }
		struct wev e = { MV_EV_OPEN, 0, 0, (uint8_t)s, (uint16_t)mods, 0, handle(i), 0, 0, 0, 0, 0, 0, 0, 0 };
		push_ev(wins[i].task, &e);
	}
	if (wins[i].mini) restore(i);
	else app_raise(wins[i].owner);  /* all its windows as they lay: a dialog of it stays above, focused */
	return wins[i].owner;
}
mv_tid_t __mv_wm_app_sent;              /* the last process mv_app_open sent to (the tests) */
int32_t __mv_wm_bar_minute(void) { return bar_minute; }
const char *__mv_wm_bar_name(void)      /* the top bar's program name (the tests: the language, О6.3) */
{
	const char *name = "";
	if (focus >= 0 && wins[focus].owner)
		for (int k = 0; k < napps; k++) if (apps[k].proc == wins[focus].owner) name = apps[k].name;
	return name;
}
const char *__mv_wm_text(uint32_t id, const char *def) { return T(id, def); }   /* wm's catalog (the tests) */   /* the top bar's clock: minutes since 1970, local (the tests) */
int __mv_wm_menu_open(void) { return mopen; }   /* 0 none, 1 the bar's, 2 a context menu (the tests) */
int __mv_wm_titled(const char *t)        /* windows with that title (the tests) */
{
	int n = 0;
	for (int k = 0; k < WMAX; k++) n += wins[k].owner && !strcmp(wins[k].title, t);
	return n;
}
int __mv_wm_title_rect(const char *t, int32_t r[4])   /* Б1.1: the outer x, y, w, h of the shown window with that title
                                         * (a window off its own layer too; the tests), 0: none */
{
	for (int k = 0; k < WMAX; k++)
		if (wins[k].owner && wins[k].shown && !strcmp(wins[k].title, t)) { r[0] = wins[k].x; r[1] = wins[k].y; r[2] = wins[k].w; r[3] = wins[k].h; return 1; }
	return 0;
}
const char *__mv_wm_opens_title(mv_tid_t p)   /* the title of p's window that takes MV_EV_OPEN, 0: none (the tests) */
{
	for (int k = 0; k < WMAX; k++) if (wins[k].owner == p && wins[k].opens) return wins[k].title;
	return 0;
}
static void app_open(const char *path, const char *arg)   /* the server's own: sent, or started */
{
	if (!sys_have(path)) return;
	int32_t r = app_send(path, arg);
	if (r > 0) __mv_wm_app_sent = r;
	else if (r == 0) run_path(path, arg);
}
static void desk_press(void)
{
	static uint32_t ms;
	static int last = -1;
	int v = cx >= DISK_X - 30 && cx < DISK_X + 30 ? (cy >= 40 && cy < 92 ? 0 : sd2_shown && cy >= 110 && cy < 162 ? 1 : -1) : -1;
	if (v >= 0 && v == last && in_ms - ms < DCLICK_MS) { last = -1; app_open("/disk/Programs/Files.mvx", v ? "/sd2" : "/disk"); return; }
	last = v; ms = in_ms;
}

/* ---------------------------------------------------------------- О4.7 menus (OS-API 50; sketches o4-toolkit.png B, o4-menu.png B) */
/* A window's menu (copied here): its titles in the top bar while it, or the last focused window of its
 * process with a menu, is focused; a context menu (mv_menu_popup). Either open on layer 0 (the windows'
 * layers start at 1 then) with the hardware shadow; a submenu in the menu's place ("‹" back). An open
 * menu takes the mouse and the keys; the focus stays. The Dock's tooltip uses the same layer. */
static struct menu popm;                /* the context menu */
static struct menu sysm;                /* О6.1: the menu at the sign (the server's own) */
static int mwin = -1;                   /* whose menu (its MV_EV_MENU) */
static int mtitle;                      /* the bar's: the open title's item */
static int msub = -1;                   /* the item whose submenu is shown in the menu's place, -1: none */
static int mhot = -1;                   /* the row lit, -1: none */
static int mfresh;                      /* the button that opened it still down: its release chooses or keeps it open */
static int16_t mrow[MV_MENU_ITEMS + 2]; /* the rows: an item, -2 the submenu's header (back), -3 a line */
static int mrows;
static int mtop, mscr, micon;           /* OS-API 61: the first row shown, 1: scrolled (taller than the screen: arrows), 1: rows with icons */
static uint64_t mscr_t;                 /* the last scroll by an arrow (held under the pointer) */
int32_t __mv_wm_menu_top;               /* mtop (the tests) */
static int32_t mpx, mpy;                /* a context menu asked here (the screen) */
static mv_surface_t *menu_marks;        /* A4: check, right, left */
static int32_t bar_tx[8], bar_tw[8], bar_ti[8], bar_tn;   /* the bar's titles as drawn: x, width, the item */
static uint32_t fseq;                   /* focus order (a window's last focus) */
static uint8_t eaten[32];               /* keys the menus took (a shortcut, F10, a key in an open menu): their KEY_UP dropped too */
static uint64_t tip_t;
uint32_t __mv_wm_menu_us, __mv_wm_hover_us;   /* the last menu drawn, the last lit row changed (the tests) */

static int msrc(void)                   /* whose menu the bar shows: the focused window's or its process's */
{
	if (focus < 0 || !wins[focus].owner) return -1;
	if (wins[focus].menu) return focus;
	int b = -1;
	for (int i = 0; i < WMAX; i++)
		if (wins[i].owner == wins[focus].owner && wins[i].menu && (b < 0 || wins[i].fseq > wins[b].fseq)) b = i;
	return b;
}
static void bar_titles(void)            /* the bar's titles: drawn into base after the program's name */
{
	bar_tn = 0;
	int s = msrc();
	if (s < 0 || !f_r13) return;
	const char *name = "";
	for (int k = 0; k < napps; k++) if (apps[k].proc == wins[focus].owner) name = apps[k].name;
	int32_t x = DESK_BAR_NAME_X + (tfont ? mv_text_width(tfont, name, -1) : 0) + 10;
	const struct menu *m = wins[s].menu;
	for (int k = 0; k < m->n && bar_tn < 8; k++) {
		if (m->it[k].level) continue;
		int32_t w = mv_text_width(f_r13, m->it[k].text, -1) + 16;
		if (x + w > titles_end()) break;     /* the layout and the clock stay */
		int on = mopen == 1 && mtitle == k;
		if (on) mv_fill(base, &(mv_rect_t){ (int16_t)x, 0, (int16_t)w, TOPH - 1 }, C(MENU_ACC));
		mv_text(base, f_r13, x + 8, BAR_TY, m->it[k].text, -1, on ? 0xFFFFFFFFu : C(DESK_BAR_TEXT));
		bar_tx[bar_tn] = x; bar_tw[bar_tn] = w; bar_ti[bar_tn] = k; bar_tn++;
		x += w;
	}
}

static void key_text(const struct mitem *it, char *s)   /* "Ctrl+Shift+Z" */
{
	static const struct { uint8_t k; char n[6]; } nm[] = {
		{ 0x28, "Enter" }, { 0x29, "Esc" }, { 0x2A, "BkSp" }, { 0x2B, "Tab" }, { 0x2C, "Space" }, { 0x2D, "-" },
		{ 0x2E, "=" }, { 0x2F, "[" }, { 0x30, "]" }, { 0x33, ";" }, { 0x34, "'" }, { 0x36, "," }, { 0x37, "." },
		{ 0x38, "/" }, { 0x46, "PrtSc" }, { 0x49, "Ins" }, { 0x4A, "Home" }, { 0x4B, "PgUp" }, { 0x4C, "Del" }, { 0x4D, "End" }, { 0x4E, "PgDn" },
		{ 0x4F, "Right" }, { 0x50, "Left" }, { 0x51, "Down" }, { 0x52, "Up" },   /* words: the font's arrows are too small */
		{ 0x56, "\xE2\x88\x92" }, { 0x57, "+" } };   /* the keypad's − and + (О7.3 «Просмотр»: Крупнее, Мельче) */
	int n = 0;
	s[0] = 0;
	if (!it->key) return;
	static const struct { uint8_t m; char n[7]; } md[] = { { MV_MOD_CTRL, "Ctrl+" }, { MV_MOD_ALT, "Alt+" }, { MV_MOD_SHIFT, "Shift+" }, { MV_MOD_GUI, "Win+" } };
	for (int j = 0; j < 4; j++) if (it->mods & md[j].m) for (const char *p = md[j].n; *p; p++) s[n++] = *p;
	uint32_t k = it->key;
	if (k >= 0x04 && k <= 0x1D) s[n++] = (char)('A' + k - 0x04);
	else if (k >= 0x1E && k <= 0x27) s[n++] = (char)(k == 0x27 ? '0' : '1' + k - 0x1E);
	else if (k >= 0x3A && k <= 0x45) { uint32_t f = k - 0x39; s[n++] = 'F'; if (f > 9) s[n++] = '1'; s[n++] = (char)('0' + f % 10); }
	else for (unsigned j = 0; j < sizeof nm / sizeof nm[0]; j++) if (nm[j].k == k) for (const char *p = nm[j].n; *p; p++) s[n++] = *p;
	s[n] = 0;
}

static int mline(int r) { int k = mrow[r]; return k == -3 || (k >= 0 && (mm->it[k].flags & MV_MENU_SEP)); }
static int mon(int r) { int k = mrow[r]; return k == -2 || (k >= 0 && !(mm->it[k].flags & (MV_MENU_SEP | MV_MENU_OFF))); }
static void menu_rows(void)
{
	mrows = 0;
	if (msub >= 0) {                /* its items: the next level, up to an item of its own level (Б1.9: the sign's menu has 3) */
		int l = mm->it[msub].level;
		mrow[mrows++] = -2; mrow[mrows++] = -3;
		for (int k = msub + 1; k < mm->n && mm->it[k].level > l; k++) if (mm->it[k].level == l + 1) mrow[mrows++] = (int16_t)k;
		return;
	}
	for (int k = mopen == 1 ? mtitle + 1 : 0; k < mm->n && mm->it[k].level; k++)
		if (mm->it[k].level == 1) mrow[mrows++] = (int16_t)k;
}
#define MENU_RH (look.small ? 19 : 24) /* О27: a row of a menu */
#define MENU_TY (look.small ? 13 : 17)  /* its text's baseline */
#define MENU_IY (look.small ? 1 : 4)    /* its mark, icon */
static int32_t row_h(int r) { return mline(r) ? 8 : MENU_RH; }
static int32_t row_top(int r) { int32_t y = mscr ? 20 : 4; for (int j = mtop; j < r; j++) y += row_h(j); return y; }
static int row_shown(int r) { return r >= mtop && row_top(r) + row_h(r) <= mh - (mscr ? 20 : 4); }
static void menu_row(int r)             /* row r drawn on its background */
{
	mv_surface_t *s = msurf;
	if (!row_shown(r)) return;
	int32_t y = row_top(r), tx = micon ? 32 : 28;
	if (mline(r)) { mv_fill(s, &(mv_rect_t){ 8, (int16_t)(y + 4), (int16_t)(mw - 16), 1 }, C(MENU_SEP)); return; }
	int k = mrow[r], hot = r == mhot;
	if (hot) mv_gradient(s, &(mv_rect_t){ 3, (int16_t)y, (int16_t)(mw - 6), (int16_t)MENU_RH }, C(MENU_ACC_L), C(MENU_ACC));
	else mv_fill(s, &(mv_rect_t){ 3, (int16_t)y, (int16_t)(mw - 6), (int16_t)MENU_RH }, C(MENU_BG));
	if (k == -2) {
		if (menu_marks) mv_mask(s, 8, y + MENU_IY, menu_marks, &(mv_rect_t){ 0, 32, 16, 16 }, hot ? 0xFFFFFFFFu : C(MENU_BACK));
		if (tfont) mv_text(s, tfont, 28, y + MENU_TY, mm->it[msub].text, -1, hot ? 0xFFFFFFFFu : C(MENU_TEXT));
		return;
	}
	const struct mitem *it = &mm->it[k];
	mv_color_t tc = hot ? 0xFFFFFFFFu : it->flags & MV_MENU_OFF ? C(MENU_OFF) : C(MENU_TEXT);
	if ((it->flags & MV_MENU_CHECKED) && menu_marks) mv_mask(s, 6, y + MENU_IY, menu_marks, &(mv_rect_t){ 0, 0, 16, 16 }, tc);
	if (it->icon && mm->isurf) mv_blend(s, 8, y + MENU_IY, mm->isurf, &(mv_rect_t){ 0, (int16_t)(16 * (it->icon - 1)), 16, 16 });
	if (f_r13) mv_text(s, f_r13, tx, y + MENU_TY, it->text, -1, tc);
	if (it->flags & MV_MENU_SUB) { if (menu_marks) mv_mask(s, mw - 22, y + MENU_IY, menu_marks, &(mv_rect_t){ 0, 16, 16, 16 }, tc); }
	else if (it->key && f_r13) {
		char ks[32];
		key_text(it, ks);
		mv_text(s, f_r13, mw - 12 - mv_text_width(f_r13, ks, -1), y + MENU_TY, ks, -1, hot ? C(MENU_KEY_HOT) : C(MENU_OFF));
	}
}
static void menu_paint(void)
{
	uint32_t t0 = SYS_US;
	mv_fill(msurf, 0, C(MENU_BG));
	mv_frame(msurf, &(mv_rect_t){ 0, 0, (int16_t)mw, (int16_t)mh }, C(MENU_LINE));
	for (int r = 0; r < mrows; r++) menu_row(r);
	if (mscr) {                     /* the arrows: up while rows are above, down while below */
		int last = mtop;
		while (last < mrows && row_shown(last)) last++;
		for (int j = 0; j < 5; j++) {
			if (mtop > 0) mv_fill(msurf, &(mv_rect_t){ (int16_t)(mw / 2 - j), (int16_t)(9 + j), (int16_t)(2 * j + 1), 1 }, C(MENU_BACK));
			if (last < mrows) mv_fill(msurf, &(mv_rect_t){ (int16_t)(mw / 2 - j), (int16_t)(mh - 10 - j), (int16_t)(2 * j + 1), 1 }, C(MENU_BACK));
		}
	}
	__mv_wm_menu_top = mtop;
	__mv_wm_menu_us = SYS_US - t0;
}
static void menu_lit(int r)             /* another row lit: only the two rows drawn again (on screen: no flicker) */
{
	if (r == mhot) return;
	uint32_t t0 = SYS_US;
	int o = mhot;
	mhot = r;
	if (o >= 0) menu_row(o);
	if (r >= 0) menu_row(r);
	__mv_wm_hover_us = SYS_US - t0;
}
static void menu_scroll(int d)           /* OS-API 61: d rows down (- up), kept so the last row is still shown */
{
	if (!mscr || !d) return;
	int t = mtop + d, max = mrows;
	int32_t room = mh - 40, y = 0;      /* the rows' room between the arrows: the last top that shows the last row */
	while (max > 0 && y + row_h(max - 1) <= room) y += row_h(--max);
	if (t > max) t = max;
	if (t < 0) t = 0;
	if (t == mtop) return;
	mtop = t;
	menu_paint();
}
static void menu_see(int r)             /* a row lit by the keys: scrolled to it if hidden */
{
	if (!mscr || row_shown(r)) { menu_lit(r); return; }
	mhot = r;
	if (r < mtop) mtop = r;
	while (!row_shown(r) && mtop < r) mtop++;
	menu_paint();
}
static void menu_tick(void)             /* the pointer held on an arrow: a row each 60 ms */
{
	if (!mopen || !mscr || cx < mx || cx >= mx + mw) return;
	int d = cy >= my && cy < my + 20 ? -1 : cy >= my + mh - 20 && cy < my + mh ? 1 : 0;
	uint64_t now = mv_time_us();
	if (!d || now - mscr_t < 60000) return;
	mscr_t = now;
	int o = mtop;
	menu_scroll(d);
	if (mtop != o && mhot >= 0 && !row_shown(mhot)) mhot = -1;
}
static uint64_t hint_due;               /* Н3.0: the full screen's hint shown until then (0: none) */
static void layer0_off(void)
{
	if (msurf) free_later(msurf);
	if (cal_bk) free_later(cal_bk);
	msurf = 0; cal_bk = 0; tip_on = 0; hint_due = 0;
	if (mopen != 2 && popm.isurf) { free_later(popm.isurf); popm.isurf = 0; }   /* no context menu: its icons go (OS-API 61) */
	if (mopen != 3 && sysm.isurf) { free_later(sysm.isurf); sysm.isurf = 0; }   /* the sign's menu closed: the programs' icons go */
}
static int32_t menu_build(void)         /* the rows, the size, the place, a surface, drawn */
{
	fonts_desk();
	menu_rows();
	mtop = 0; mscr = 0; micon = 0;
	for (int r = 0; r < mrows; r++) if (mrow[r] >= 0 && mm->it[mrow[r]].icon && mm->isurf) micon = 1;
	int32_t w = 160, h = 8;
	for (int r = 0; r < mrows; r++) {
		h += row_h(r);
		if (mline(r)) continue;
		int k = mrow[r];
		int32_t tw = k == -2 ? (tfont ? mv_text_width(tfont, mm->it[msub].text, -1) : 0) : f_r13 ? mv_text_width(f_r13, mm->it[k].text, -1) : 0, kw = 0;
		if (k >= 0 && (mm->it[k].flags & MV_MENU_SUB)) kw = 30 - 12;
		else if (k >= 0 && mm->it[k].key && f_r13) { char ks[32]; key_text(&mm->it[k], ks); kw = 24 + mv_text_width(f_r13, ks, -1); }
		if ((micon ? 32 : 28) + tw + kw + 12 > w) w = (micon ? 32 : 28) + tw + kw + 12;
	}
	if (w > SW) w = SW;
	int32_t x = mopen == 1 ? mx : mpx, y = mopen == 1 ? TOPH - 1 : mpy;
	int dk = mopen == 3 && mm == &dockm, up = dk && !DOCK_SIDE;    /* О6.1: the Dock's menu above it: its room up to the top */
	int32_t room = up ? mpy : dk ? SH - TOPH - 8 : mopen != 2 ? SH - y - 4 : SH;   /* OS-API 61: taller - scrolled, arrows at the top and the bottom */
	if (h > room) { mscr = 1; h = room; if (mopen == 2) y = 0; }
	if (mopen == 1) for (int t = 0; t < bar_tn; t++) if (bar_ti[t] == mtitle) x = bar_tx[t];
	if (mopen == 3 && sys_lit >= 2) x = mpx - w;    /* О24: its right edge under the arrow; О39: the keymap's, the clock's */
	if (up) y = mpy - h;                    /* О6.1: the Dock's menu above it */
	if (dk && look.dock == MV_DOCK_RIGHT) x = mpx - w;   /* О27: beside it */
	if (mopen == 2 && msub < 0 && y + h > SH) y = y - h >= 0 ? y - h : SH - h;   /* no room under the pointer: above it */
	if (y + h > SH) y = SH - h;
	if (x + w > SW) x = SW - w;
	if (x < 0) x = 0;
	if (y < 0) y = 0;
	mv_surface_t *n = mv_surface_new((uint32_t)w, (uint32_t)h, MV_FMT_RGB565, 0);
	if (!n) return MV_ENOMEM;
	layer0_off();
	msurf = n; mshadow = 1;
	mx = x; my = y; mw = w; mh = h;
	menu_paint();
	return 0;
}
static void menu_first(void) { mhot = -1; for (int r = 0; r < mrows && mhot < 0; r++) if (mon(r) && mrow[r] != -2) mhot = r; }
static void push_menu(int i, uint32_t id)
{
	if (i < 0 || !wins[i].owner) return;
	struct wev e = { MV_EV_MENU, 0, (uint8_t)cbuttons, 0, (uint16_t)mods, 0, handle(i), 0, id, 0, 0, 0, 0, 0, 0 };
	push_ev(wins[i].task, &e);
}
static void menu_close(void)
{
	if (!mopen) return;
	int was = mopen, w = mwin;
	mopen = 0; msub = -1; mhot = -1; mwin = -1; mm = 0; mfresh = 0;
	layer0_off();
	if (was == 4) { vol_drag = 0; vol_commit(); }   /* О7.4: the volume's */
	if (was != 2) bar_dirty = 1;   /* the bar's, the sign's (3), the volume's (4) */
	else push_menu(w, 0);           /* a context menu closed with no choice */
	pointer_check();
}
static void menu_opened(void)           /* the pointer's window loses it; no tooltip */
{
	if (grab >= 0 && alive_win(grab))      /* the buttons held in it: released for it now (OS-API 50) */
		for (uint32_t b = 0; b < 3; b++)
			if (cbuttons & 1u << b) {
				struct win *w = &wins[grab];
				struct wev e = { MV_EV_BUTTON_UP, (uint8_t)(b + 1), 0, 0, (uint16_t)mods, 0, handle(grab), 0, 0,
				                 (int16_t)(cx - w->x - w->ox), (int16_t)(cy - w->y - w->oy), 0, 0, 0, 0 };
				push_ev(w->task, &e);
			}
	grab = -1;                      /* the menu has the mouse now */
	if (press_win >= 0) { wins[press_win].press = 0; press_win = -1; }
	if (alive_win(hover)) push(hover, MV_EV_LEAVE, 0, 0);
	hover = -1;
	tip_item = -1;
	rep_key = 0;                    /* the keys are the menu's */
}
static void menu_bar_open(int t, int keys)
{
	int s = msrc();
	if (s < 0 || t >= bar_tn || sw_on) return;
	mm = wins[s].menu; mwin = s; mtitle = bar_ti[t]; msub = -1; mhot = -1;
	mopen = 1;
	menu_opened();
	if (menu_build()) { mopen = 0; mm = 0; mwin = -1; return; }
	if (keys) { menu_first(); menu_paint(); }
	bar_dirty = 1;
}
static void menu_choose(int r)
{
	int k = mrow[r];
	if (k == -2) {                  /* back a level, its submenu's item lit */
		int b = msub, l = mm->it[b].level;
		msub = -1;
		if (l > 1) for (int j = b - 1; j >= 0 && msub < 0; j--) if (mm->it[j].level == l - 1) msub = j;   /* Б1.9: the submenu it is in */
		if (menu_build()) { menu_close(); return; }
		for (int j = 0; j < mrows; j++) if (mrow[j] == b) mhot = j;
		menu_paint();
		return;
	}
	if (k < 0 || !mon(r)) return;
	if (mm->it[k].flags & MV_MENU_SUB) {
		msub = k;
		if (menu_build()) { menu_close(); return; }
		menu_first();
		menu_paint();
		return;
	}
	int w = mwin;
	uint32_t id = mm->it[k].id;
	int was = mopen;                /* closed with a choice: no "none" event */
	mopen = 0; msub = -1; mhot = -1; mwin = -1; mm = 0; mfresh = 0;
	layer0_off();
	if (was != 2) bar_dirty = 1;
	if (was == 3) { update(); sys_do(id); }   /* О6.1: the server's menus (the sign's, the Dock's): gone from the screen before the work (files) */
	else push_menu(w, id);
	pointer_check();
}
static int menu_row_at(int32_t x, int32_t y)
{
	if (x < mx || x >= mx + mw || y < my + 4 || y >= my + mh - 4) return -1;
	for (int r = mtop; r < mrows && row_shown(r); r++)
		if (y >= my + row_top(r) && y < my + row_top(r) + row_h(r)) return mon(r) ? r : -1;
	return -1;
}
static int bar_title_at(int32_t x, int32_t y)
{
	if (!desk_on || y < 0 || y >= TOPH) return -1;
	for (int t = 0; t < bar_tn; t++) if (x >= bar_tx[t] && x < bar_tx[t] + bar_tw[t]) return t;
	return -1;
}
static void menu_mouse(const struct k_input_ev *m, int moved)
{
	if (m->wheel && mscr) { menu_scroll(-2 * m->wheel); moved = 1; }   /* + away from the user: up */
	int r = menu_row_at(cx, cy), t = mopen == 1 ? bar_title_at(cx, cy) : -1;
	if (moved) {
		if (t >= 0 && bar_ti[t] != mtitle) {   /* along the titles: another menu */
			mtitle = bar_ti[t]; msub = -1; mhot = -1;
			if (menu_build()) { menu_close(); return; }
			bar_dirty = 1;
		} else menu_lit(r);
	}
	uint32_t nb = m->buttons, ch = nb ^ cbuttons;
	for (uint32_t b = 0; b < 3 && mopen; b++) {
		if (!(ch & 1u << b)) continue;
		if ((nb >> b) & 1) {
			cbuttons |= 1u << b;
			int in = cx >= mx && cx < mx + mw && cy >= my && cy < my + mh;
			if (in) continue;       /* the release decides */
			if (t >= 0 && bar_ti[t] == mtitle && !mfresh) { menu_close(); continue; }   /* its title again: closed */
			if (t < 0) menu_close();   /* outside: closed, the press goes nowhere */
		} else {
			cbuttons &= ~(1u << b);
			if (r >= 0) menu_choose(r);
			else mfresh = 0;
		}
	}
	if (!mopen) cbuttons = nb;
}
static void vol_wheel(int32_t notches);
static void cal_key(uint32_t k);
static void menu_key(uint32_t k)
{
	if (mopen == 5) { cal_key(k); return; }   /* О39: the clock's popover */
	if (mopen == 6) { wx_key(k); return; }    /* О41: the weather's */
	if (mopen == 4) {                       /* О7.4: the volume's: Esc closes, ↑ ↓ ± 5 % */
		if (k == 0x29 || k == 0x28) menu_close();
		else if (k == 0x52 || k == 0x51) vol_wheel(k == 0x52 ? 1 : -1);
		return;
	}
	int d = k == 0x51 ? 1 : k == 0x52 ? -1 : 0;   /* down, up */
	if (k == 0x29) { menu_close(); return; }
	if (d && mrows) {
		int r = mhot;
		for (int j = 0; j < mrows; j++) {
			r = r < 0 ? (d > 0 ? 0 : mrows - 1) : (r + d + mrows) % mrows;
			if (mon(r)) break;
		}
		if (mon(r)) menu_see(r);
		return;
	}
	if (k == 0x28 || k == 0x58 || k == 0x2C) { if (mhot >= 0) menu_choose(mhot); return; }
	if (k == 0x4F && mhot >= 0 && mrow[mhot] >= 0 && (mm->it[mrow[mhot]].flags & MV_MENU_SUB)) { menu_choose(mhot); return; }
	if (k == 0x50 && msub >= 0) { menu_choose(0); return; }
	if ((k == 0x4F || k == 0x50) && mopen == 1 && bar_tn) {   /* right, left: the next title */
		int t = 0;
		for (int j = 0; j < bar_tn; j++) if (bar_ti[j] == mtitle) t = j;
		t = (t + (k == 0x4F ? 1 : bar_tn - 1)) % bar_tn;
		mtitle = bar_ti[t]; msub = -1;
		if (menu_build()) { menu_close(); return; }
		menu_first(); menu_paint();
		bar_dirty = 1;
	}
}
/* О7.4: the volume's popover and its behaviour (see VOL_X0) */
static void vol_paint(void)
{
	mv_surface_t *s = msurf;
	if (mopen != 4 || !s) return;
	mv_fill(s, 0, C(MENU_BG));
	mv_frame(s, &(mv_rect_t){ 0, 0, VOL_W, VOL_H }, C(MENU_LINE));
	char b[24];
	int32_t p = vol_pct();
	if (vcfg.mute) { strncpy(b, T(40, "muted"), sizeof b - 1); b[sizeof b - 1] = 0; }
	else { b[0] = 0; int32_t n = 0; if (p >= 100) b[n++] = (char)('0' + p / 100); if (p >= 10) b[n++] = (char)('0' + p / 10 % 10);
	       b[n++] = (char)('0' + p % 10); memcpy(b + n, "\xC2\xA0%", 4); }
	if (tfont) mv_text(s, tfont, (VOL_W - mv_text_width(tfont, b, -1)) / 2, 22, b, -1, C(MENU_TEXT));
	int32_t k = VOL_SB - p * (VOL_SB - VOL_SA) / 100;
	mv_fill(s, &(mv_rect_t){ VOL_SX - 2, VOL_SA, 4, VOL_SB - VOL_SA }, C(UI_GROOVE));
	mv_fill(s, &(mv_rect_t){ VOL_SX - 2, (int16_t)k, 4, (int16_t)(VOL_SB - k) }, C(UI_ACC));
	if (vol_marks) {
		mv_mask(s, VOL_SX - 7, k - 7, vol_marks, &(mv_rect_t){ 0, 48, 14, 14 }, C(UI_WHITE));
		mv_mask(s, VOL_SX - 7, k - 7, vol_marks, &(mv_rect_t){ 0, 62, 14, 14 }, C(UI_KNOB_LINE));
	}
	int32_t cy0 = VOL_H - 34;               /* «Без звука» */
	if (vcfg.mute) {
		mv_fill(s, &(mv_rect_t){ 10, (int16_t)cy0, 16, 16 }, C(UI_ACC));
		if (vol_marks) mv_mask(s, 10, cy0, vol_marks, &(mv_rect_t){ 0, 32, 16, 16 }, C(UI_WHITE));
	} else {
		mv_fill(s, &(mv_rect_t){ 10, (int16_t)cy0, 16, 16 }, C(UI_FIELD));
		mv_frame(s, &(mv_rect_t){ 10, (int16_t)cy0, 16, 16 }, C(UI_LINE));
	}
	if (f_r13) mv_text(s, f_r13, 34, cy0 + 13, T(41, "Mute"), -1, C(MENU_TEXT));
}
static void vol_commit(void)            /* the settings written (sound.cfg) */
{
	if (!vol_dirty) return;
	vol_dirty = 0;
	mv_snd_set(&vcfg);
	vol_gen = __mv_snd_gen;
}
static void vol_level(int32_t p)        /* a new level: heard at once; muted - unmuted (the user moved it) */
{
	if (p < 0) p = 0;
	if (p > 100) p = 100;
	uint32_t m = (uint32_t)p * 256 / 100;
	if (m == vcfg.master && !vcfg.mute) return;
	vcfg.master = m;
	if (vcfg.mute) { vcfg.mute = 0; vol_dirty = 1; vol_commit(); }   /* the mute: at once */
	else { mv_snd_master(m); vol_dirty = 1; }
	vol_gen = __mv_snd_gen;
	bar_dirty = 1;
	vol_paint();
}
static void vol_open(void)
{
	if (mopen || sw_on) return;
	mv_surface_t *n = mv_surface_new(VOL_W, VOL_H, MV_FMT_RGB565, 0);
	if (!n) return;
	mopen = 4; mm = 0; mwin = -1; msub = -1; mhot = -1; mfresh = 1; vol_drag = 0;
	menu_opened();
	layer0_off();
	msurf = n; mshadow = 1;
	mx = SW - 156; my = TOPH; mw = VOL_W; mh = VOL_H;
	vol_paint();
	bar_dirty = 1;
}
static void vol_wheel(int32_t notches)  /* + away from the user: louder */
{
	vol_level(vol_pct() + 5 * notches);
	vol_due = mv_time_us() + 1000000;
}
static void vol_mouse(const struct k_input_ev *m, int moved)
{
	int32_t x = cx - mx, y = cy - my;
	int in = x >= 0 && x < mw && y >= 0 && y < mh;
	if (m->wheel && (in || vol_hit(cx, cy))) vol_wheel(m->wheel);
	if (vol_drag && moved) vol_level((VOL_SB - y) * 100 / (VOL_SB - VOL_SA) + ((VOL_SB - y) * 100 % (VOL_SB - VOL_SA) * 2 >= VOL_SB - VOL_SA));
	uint32_t nb = m->buttons, ch = nb ^ cbuttons;
	for (uint32_t b = 0; b < 3 && mopen == 4; b++) {
		if (!(ch & 1u << b)) continue;
		if ((nb >> b) & 1) {
			cbuttons |= 1u << b;
			if (b) continue;
			if (!in) { if (!vol_hit(cx, cy) || !mfresh) menu_close(); continue; }   /* outside, its icon again: closed */
			if (x >= VOL_SX - 12 && x < VOL_SX + 12 && y >= VOL_SA - 9 && y < VOL_SB + 9) {   /* the slider: there, then dragged */
				vol_drag = 1;
				int32_t d = VOL_SB - y;
				vol_level(d * 100 / (VOL_SB - VOL_SA) + (d * 100 % (VOL_SB - VOL_SA) * 2 >= VOL_SB - VOL_SA));
			} else if (x >= 6 && x < VOL_W - 4 && y >= VOL_H - 38 && y < VOL_H - 14) {   /* «Без звука» */
				vcfg.mute = !vcfg.mute;
				vol_dirty = 1; vol_commit();
				bar_dirty = 1;
				vol_paint();
			}
		} else {
			cbuttons &= ~(1u << b);
			if (b == 0) mfresh = 0;
			if (b == 0 && vol_drag) { vol_drag = 0; vol_commit(); }
		}
	}
	if (!mopen) cbuttons = nb;
}
static void vol_check(void)             /* from input(): snd's settings changed (anyone), the wheel's change due */
{
	if (vol_dirty && !vol_drag && mopen != 4 && mv_time_us() >= vol_due) vol_commit();
	mv_tid_t t = K_PUB->snd_task;
	if (t == vol_task && __mv_snd_gen == vol_gen) return;
	if (vol_dirty || vol_drag) return;      /* ours not written yet: kept */
	vol_task = t; vol_gen = __mv_snd_gen;
	struct mv_snd_cfg c = { .size = sizeof c };
	int on = t && mv_snd_get(&c) == 0;
	if (on) vcfg = c;
	on = on && c.icon;
	if (on && !vol_marks && (vol_marks = mv_surface_new(16, 76, MV_FMT_A4, MV_SURF_CLEAR))) {
		mv_put(vol_marks, 0, 0, ui_tr_spk, 16, 16, 8, MV_FMT_A4);
		mv_put(vol_marks, 0, 16, ui_tr_spk0, 16, 16, 8, MV_FMT_A4);
		mv_put(vol_marks, 0, 32, ui_check, 16, 16, 8, MV_FMT_A4);
		mv_put(vol_marks, 0, 48, ui_knob, 14, 14, 7, MV_FMT_A4);
		mv_put(vol_marks, 0, 62, ui_knob_ring, 14, 14, 7, MV_FMT_A4);
	}
	if (!on && mopen == 4) menu_close();
	vol_on = on;
	bar_dirty = 1;
	vol_paint();
}
/* О39: the clock's popover (sketch o39-bar.png C-E): the time with its seconds, the date, the month shown (◀ ▶, the wheel,
 * ← →, PgUp / PgDn), its days from Monday, today lit; «Сегодня» back to this month (grey while it is shown). Esc, Enter, a
 * press outside or on the clock again: closed. */
#define CAL_W 236
#define CAL_H 292
#define CAL_TX 1                        /* the rows of the time (its seconds: copied alone) */
#define CAL_TY 1
#define CAL_TH 50
#define CAL_GX ((CAL_W - 7 * 30) / 2)   /* the days: 7 columns of 30, rows of 22 from y CAL_GY */
#define CAL_GY 128
#define CAL_BW 92                       /* «Сегодня» */
#define CAL_BX ((CAL_W - CAL_BW) / 2)
#define CAL_BY (CAL_H - 32)
static int32_t cal_y, cal_m;            /* the month shown */
static int64_t cal_shown = -1;          /* the second drawn */
static int64_t cal_day = -1;            /* the day drawn (a new one: all again) */
static int cal_hot;                     /* under the pointer: 1 ◀, 2 ▶, 3 «Сегодня», 0 none */
static mv_font_t *cal_font;             /* the time's (30 px), kept */
static void civil(int64_t days, int32_t *y, int32_t *m, int32_t *d)   /* days since 1970 -> the date (H. Hinnant) */
{
	int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
	int32_t doe = (int32_t)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
	*d = doy - (153 * mp + 2) / 5 + 1;
	*m = mp + (mp < 10 ? 3 : -9);
	*y = (int32_t)(yoe + era * 400) + (*m <= 2);
}
static int64_t days_of(int32_t y, int32_t m, int32_t d)
{
	y -= m <= 2;
	int32_t era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	return (int64_t)era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
static int64_t days_now(void) { int64_t t = now_s(); return t >= 0 ? t / 86400 : (t - 86399) / 86400; }
static const struct mv_tstr cal_wd[7] = { TS(80, "Monday"), TS(81, "Tuesday"), TS(82, "Wednesday"), TS(83, "Thursday"),
                                          TS(84, "Friday"), TS(85, "Saturday"), TS(86, "Sunday") };
static const struct mv_tstr cal_wd2[7] = { TS(87, "Mo"), TS(88, "Tu"), TS(89, "We"), TS(90, "Th"), TS(91, "Fr"), TS(92, "Sa"), TS(93, "Su") };
static const struct mv_tstr cal_of[12] = { TS(94, "January"), TS(95, "February"), TS(96, "March"), TS(97, "April"),   /* ru: of the month */
                                           TS(98, "May"), TS(99, "June"), TS(100, "July"), TS(101, "August"), TS(102, "September"),
                                           TS(103, "October"), TS(104, "November"), TS(105, "December") };
static const struct mv_tstr cal_mn[12] = { TS(106, "January"), TS(107, "February"), TS(108, "March"), TS(109, "April"),   /* ru: the month's name */
                                           TS(110, "May"), TS(111, "June"), TS(112, "July"), TS(113, "August"), TS(114, "September"),
                                           TS(115, "October"), TS(116, "November"), TS(117, "December") };
static void put_s(char **o, char *e, const char *s) { while (*s && *o < e) *(*o)++ = *s++; }
static void put_n(char **o, char *e, int32_t v, int w)   /* v in decimal, at least w digits */
{
	char t[12];
	int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v || n < w);
	while (n && *o < e) *(*o)++ = t[--n];
}
static void cal_fmt(char *b, uint32_t size, const char *f, int32_t y, int32_t m, int32_t d, int32_t wd)
{                                       /* %W the weekday, %M the month's (of), %N the month's name, %d, %Y */
	char *o = b, *e = b + size - 1;
	for (; *f && o < e; f++) {
		if (*f != '%' || !f[1]) { *o++ = *f; continue; }
		switch (*++f) {
		case 'W': put_s(&o, e, TT(cal_wd[wd])); break;
		case 'M': put_s(&o, e, TT(cal_of[m - 1])); break;
		case 'N': put_s(&o, e, TT(cal_mn[m - 1])); break;
		case 'd': put_n(&o, e, d, 1); break;
		case 'Y': put_n(&o, e, y, 1); break;
		default: *o++ = *f;
		}
	}
	*o = 0;
}
static void cal_arrow(mv_surface_t *s, int32_t cx, int32_t cy, int left, mv_color_t c)
{
	for (int k = 0; k < 4; k++)             /* a triangle: columns of 7, 5, 3, 1 */
		mv_fill(s, &(mv_rect_t){ (int16_t)(left ? cx + 1 - k : cx - 2 + k), (int16_t)(cy - 3 + k), 1, (int16_t)(7 - 2 * k) }, c);
}
static void cal_text(mv_surface_t *s, mv_font_t *f, int32_t cx, int32_t y, const char *t, mv_color_t c)   /* centred at cx */
{
	if (f) mv_text(s, f, cx - mv_text_width(f, t, -1) / 2, y, t, -1, c);
}
static void cal_paint_draw(mv_surface_t *s, int64_t t, int64_t dn);
static void cal_paint_n(int full)       /* full 0: the second only - the time's rows copied, if the day is the same */
{
	if (mopen != 5 || !msurf) return;
	int64_t t = now_s(), dn = days_now();
	if (!cal_bk) { cal_paint_draw(msurf, t, dn); cal_day = dn; return; }
	cal_paint_draw(cal_bk, t, dn);
	if (!full && dn == cal_day) mv_copy(msurf, CAL_TX, CAL_TY, cal_bk, &(mv_rect_t){ CAL_TX, CAL_TY, CAL_W - 2 * CAL_TX, CAL_TH });
	else mv_copy(msurf, 0, 0, cal_bk, 0);
	cal_day = dn;
}
static void cal_paint(void) { cal_paint_n(1); }
static void cal_paint_draw(mv_surface_t *s, int64_t t, int64_t dn)
{
	int32_t ty, tm, td, sec = (int32_t)(t - dn * 86400);
	civil(dn, &ty, &tm, &td);
	cal_shown = t;
	mv_color_t white = 0xFFFFFFFFu, wk = look.dark ? 0xFFD68C8Cu : 0xFFBE3C3Cu, other = look.dark ? 0xFF5A6478u : 0xFFB4BAC4u;   /* other months' days */
	mv_fill(s, 0, C(MENU_BG));
	mv_frame(s, &(mv_rect_t){ 0, 0, CAL_W, CAL_H }, C(MENU_LINE));
	char b[64], *o = b;
	put_n(&o, b + 63, sec / 3600, 2); *o++ = ':'; put_n(&o, b + 63, sec / 60 % 60, 2); *o++ = ':'; put_n(&o, b + 63, sec % 60, 2); *o = 0;
	cal_text(s, cal_font ? cal_font : tfont, CAL_W / 2, 40, b, C(MENU_TEXT));
	cal_fmt(b, sizeof b, T(118, "%W, %M %d, %Y"), ty, tm, td, (int32_t)((dn % 7 + 7 + 3) % 7));
	cal_text(s, f_r13, CAL_W / 2, 63, b, C(MENU_OFF));
	mv_fill(s, &(mv_rect_t){ 10, 74, CAL_W - 20, 1 }, C(MENU_SEP));
	cal_fmt(b, sizeof b, T(119, "%N %Y"), cal_y, cal_m, 1, 0);
	cal_text(s, tfont, CAL_W / 2, 95, b, C(MENU_TEXT));
	for (int k = 0; k < 2; k++) {
		int32_t ax = k ? CAL_W - 18 : 18;
		if (cal_hot == k + 1) mv_fill(s, &(mv_rect_t){ (int16_t)(ax - 10), 80, 21, 21 }, C(MENU_ACC));
		cal_arrow(s, ax, 90, !k, cal_hot == k + 1 ? white : C(MENU_TEXT));
	}
	for (int k = 0; k < 7; k++) cal_text(s, f_r12, CAL_GX + k * 30 + 15, 119, TT(cal_wd2[k]), k >= 5 ? wk : C(MENU_OFF));
	int64_t first = days_of(cal_y, cal_m, 1);
	int64_t d0 = first - (first % 7 + 7 + 3) % 7;   /* the Monday of its first week */
	for (int r = 0; r < 6; r++)
		for (int k = 0; k < 7; k++) {
			int64_t dd = d0 + r * 7 + k;
			int32_t y, m, d;
			civil(dd, &y, &m, &d);
			int32_t x = CAL_GX + k * 30, yy = CAL_GY + r * 22;
			mv_color_t c = m != cal_m ? other : k >= 5 ? wk : C(MENU_TEXT);
			if (dd == dn) { mv_fill(s, &(mv_rect_t){ (int16_t)(x + 2), (int16_t)(yy - 1), 26, 20 }, C(MENU_ACC)); c = white; }
			o = b; put_n(&o, b + 8, d, 1); *o = 0;
			cal_text(s, f_r12, x + 15, yy + 14, b, c);
		}
	int here = cal_y == ty && cal_m == tm;
	if (cal_hot == 3 && !here) mv_fill(s, &(mv_rect_t){ CAL_BX, CAL_BY, CAL_BW, 24 }, C(MENU_ACC));
	mv_frame(s, &(mv_rect_t){ CAL_BX, CAL_BY, CAL_BW, 24 }, here ? other : C(MENU_LINE));
	cal_text(s, f_r13, CAL_W / 2, CAL_BY + 17, T(120, "Today"), here ? other : cal_hot == 3 ? white : C(MENU_TEXT));
}
static void cal_today(void) { int32_t d; civil(days_now(), &cal_y, &cal_m, &d); }
static void cal_move(int32_t n)         /* n months on */
{
	int32_t k = cal_y * 12 + cal_m - 1 + n;
	if (k < 1970 * 12 || k > 2099 * 12 + 11) return;
	cal_y = k / 12; cal_m = k % 12 + 1;
	cal_paint();
}
uint32_t __mv_wm_cal_month(void) { return mopen == 5 ? (uint32_t)(cal_y * 100 + cal_m) : 0; }   /* the month shown (the tests) */
static void cal_open(void)
{
	if (mopen || sw_on) return;
	mv_surface_t *n = mv_surface_new(CAL_W, CAL_H, MV_FMT_RGB565, 0);
	if (!n) return;
	fonts_desk();
	if (!cal_font) cal_font = mv_font_open(0, look.small ? 24 : 30, 0);
	mopen = 5; mm = 0; mwin = -1; msub = -1; mhot = -1; mfresh = 1; cal_hot = 0;
	menu_opened();
	layer0_off();
	msurf = n; mshadow = 1;
	cal_bk = mv_surface_new(CAL_W, CAL_H, MV_FMT_RGB565, 0);   /* none: drawn straight */
	mx = SW - CAL_W - 4; my = TOPH; mw = CAL_W; mh = CAL_H;
	cal_today();
	cal_paint();
	bar_dirty = 1;
}
static int cal_at(int32_t x, int32_t y)  /* 1 ◀, 2 ▶, 3 «Сегодня», 0 */
{
	if (y >= 80 && y < 101 && x >= 8 && x < 29) return 1;
	if (y >= 80 && y < 101 && x >= CAL_W - 28 && x < CAL_W - 7) return 2;
	if (y >= CAL_BY && y < CAL_BY + 24 && x >= CAL_BX && x < CAL_BX + CAL_BW) return 3;
	return 0;
}
static void cal_mouse(const struct k_input_ev *m, int moved)
{
	int32_t x = cx - mx, y = cy - my;
	int in = x >= 0 && x < mw && y >= 0 && y < mh;
	if (m->wheel && in) cal_move(-m->wheel);       /* + away from the user: the month before */
	if (moved) { int h = in ? cal_at(x, y) : 0; if (h != cal_hot) { cal_hot = h; cal_paint(); } }
	uint32_t nb = m->buttons, ch = nb ^ cbuttons;
	for (uint32_t b = 0; b < 3 && mopen == 5; b++) {
		if (!(ch & 1u << b)) continue;
		if ((nb >> b) & 1) {
			cbuttons |= 1u << b;
			if (b) continue;
			if (!in) { if (!clk_hit(cx, cy) || !mfresh) menu_close(); continue; }   /* outside, the clock again: closed */
			int h = cal_at(x, y);
			if (h == 1 || h == 2) cal_move(h == 1 ? -1 : 1);
			else if (h == 3) { cal_today(); cal_paint(); }
		} else {
			cbuttons &= ~(1u << b);
			if (b == 0) mfresh = 0;
		}
	}
	if (!mopen) cbuttons = nb;
}
static void cal_key(uint32_t k)
{
	if (k == 0x29 || k == 0x28 || k == 0x58) menu_close();   /* Esc, Enter */
	else if (k == 0x50 || k == 0x4B) cal_move(-1);           /* ←, PgUp */
	else if (k == 0x4F || k == 0x4E) cal_move(1);            /* →, PgDn */
	else if (k == 0x4A) { cal_today(); cal_paint(); }        /* Home */
}
static void cal_tick(void) { if (mopen == 5 && now_s() != cal_shown) cal_paint_n(0); }   /* its seconds */
#include "wxbar.h"                      /* О41: the weather's mark and popover (mopen 6) */
/* a key with no menu open: F10 opens the bar's first menu; a shortcut of the bar's menu is MV_EV_MENU; 1: taken */
static int menu_hotkey(uint32_t k)
{
	int s = msrc();
	if (s < 0) return 0;
	if (k == 0x43 && !(mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_SHIFT | MV_MOD_GUI)) && desk_on && bar_tn && drag < 0 && rsz < 0
	    && (!(wins[focus].flags & MV_WIN_FULLSCREEN) || (wins[focus].fflags & MV_WIN_RESIZE))) {
		if ((wins[focus].flags & MV_WIN_FULLSCREEN) && full_set(focus, 0)) return 0;   /* Н3.0: back to the window first */
		menu_bar_open(0, 1);
		return 1;
	}
	if ((wins[focus].flags & MV_WIN_DIALOG) && !(mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI))) return 0;   /* a dialog (an alert, a
	                                         * name asked) takes its plain keys: Enter, Esc, Delete… are not the program's menu */
	const struct menu *m = wins[s].menu;
	for (int j = 0; j < m->n; j++) {
		const struct mitem *it = &m->it[j];
		if (it->level && it->key == k && it->mods == (mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_SHIFT | MV_MOD_GUI)) && !(it->flags & (MV_MENU_SEP | MV_MENU_OFF | MV_MENU_SUB))) {
			push_menu(s, it->id);
			return 1;
		}
	}
	return 0;
}
static void menu_gone(int i)            /* window i closed or hidden: its menu shut */
{
	if (mopen && mwin == i) menu_close();
	if (i == focus || wins[i].menu || (focus >= 0 && wins[i].owner == wins[focus].owner)) bar_dirty = 1;
}

/* ---------------------------------------------------------------- О6.1 the menu at the sign (OS-API 61; sketch o6-launch.png A) */
/* A click on the sign: "О Malvina", "Программы" (a submenu: the programs in /disk/Programs by their MVX2 name
 * and icon), "Файлы", "Настройки…" (О30: "Все программы…" gone, the user: Files and this submenu do it); an item whose program is not on the disk is grey. A
 * choice starts the program detached, from a task of the server's (the server does not wait for the load). */
#define SYS_PROGS 48
#define POWER_APP "/disk/System/Power.mvx"   /* О28: switching off, the safe mode's window (apps/power) */
enum { SYS_ABOUT = 1, SYS_ALL, SYS_FILES, SYS_SETTINGS, SYS_POWER, SYS_NONE = 99, SYS_PROG = 100, DOCK_NEW = 301, DOCK_PIN, DOCK_CLOSE, DOCK_AUTO, DOCK_PLACE, DOCK_HIDE = DOCK_PLACE + 3, DOCK_BACK, DOCK_FWD, DOCK_FIRST, UPD_OPEN = 400,
       KM_SEL = 500, KM_SET = 540, CLK_CAL, CLK_SET };   /* О39: KM_SEL + a keymap's index */
static const char *const sys_paths[] = { 0, "/disk/Programs/Settings.mvx", 0 /* SYS_ALL: gone (О30) */, "/disk/Programs/Files.mvx", "/disk/Programs/Settings.mvx", POWER_APP };
static char sys_name[SYS_PROGS][WM_NAME], sys_file[SYS_PROGS][48];
static uint16_t sys_ic[SYS_PROGS][256];
static int sys_n;
uint32_t __mv_wm_sys_us;                /* the last menu at the sign built: the disk read and drawn (the tests) */
static int sys_have(const char *p) { struct mv_stat st = { sizeof st }; return mv_stat(p, &st) == 0; }
static uint16_t sys_def[256];           /* a program without its own icon: the common one (desk_win 24 x 24) at 16 x 16 */
static void def16(void)                 /* each 3 x 3 into 2 x 2, the weights 2:1 / 1:2 each way; a colour weighted by alpha */
{
	static const uint8_t wt[2][3] = { { 2, 1, 0 }, { 0, 1, 2 } };
	for (int y = 0; y < 16; y++)
		for (int x = 0; x < 16; x++) {
			uint32_t sa = 0, sc[3] = { 0, 0, 0 };
			for (int j = 0; j < 3; j++)
				for (int i = 0; i < 3; i++) {
					uint32_t w = (uint32_t)wt[y & 1][j] * wt[x & 1][i];
					if (!w) continue;
					uint16_t p = desk_win[(y / 2 * 3 + j) * 24 + x / 2 * 3 + i];
					uint32_t a = (p >> 12) * w;
					sa += a; sc[0] += a * (p >> 8 & 15); sc[1] += a * (p >> 4 & 15); sc[2] += a * (p & 15);
				}
			sys_def[y * 16 + x] = !sa ? 0 : (uint16_t)((sa + 4) / 9 << 12 | (sc[0] + sa / 2) / sa << 8 | (sc[1] + sa / 2) / sa << 4 | (sc[2] + sa / 2) / sa);
		}
}
static uint32_t sys_sig;                /* the directory's entries as last read (names, sizes, times); 0 = never */
#define SYS_OWN 3                       /* О44 (OS-API 101): the groups written in the programs, MVX2_G_* 1..3: sys_gname[0..2], no directory */
#define SYS_GROUPS (SYS_OWN + 4)        /* and Б1.9: the directories in /disk/Programs: submenus of "Программы" (sketches b19-menu.png A, o44-groups.png Б) */
static char sys_gdir[SYS_GROUPS][16], sys_gname[SYS_GROUPS][WM_NAME];
static uint8_t sys_gic[SYS_GROUPS];     /* its icon: 0 the folder, k + 1 desk_group16[k] */
static uint8_t sys_grp[SYS_PROGS];      /* a program's submenu: 0 none (the list itself), g + 1 sys_gname[g] */
static int sys_gn;
static int sys_card;                    /* О23.4: a pass over /sd2/malvina/Programs: its files under the names of /disk/Programs (fs reads
                                         * them so, the card's first); what is on both: once */
static void group_name(int g, const char *s)
{
	size_t n = strlen(s);
	if (n > WM_NAME - 1) { n = WM_NAME - 1; while (n && ((uint8_t)s[n] & 0xC0) == 0x80) n--; }
	memcpy(sys_gname[g], s, n); sys_gname[g][n] = 0;
}
static uint32_t sys_entries(const char *dir, int g, int list)   /* a pass over a directory: its signature; list: the programs read too;
                                         * g < 0: /disk/Programs (its directories passed too), else the directory sys_gdir[g] */
{
	uint32_t sig = 0x4D565832u;
	struct mv_dirent de = { sizeof de };
	char sub[SYS_GROUPS][16];
	int ns = 0;
	size_t dl = strlen(dir);
	char real[64] = "/sd2/malvina";
	strcpy(real + 12, dir + 5);             /* dir: "/disk/Programs", one directory (< 40) more */
	int32_t d = mv_opendir(sys_card ? real : dir);
	if (d < 0) return 0;
	while (mv_readdir(d, &de) == 0) {
		size_t l = strlen(de.name);
		uint32_t h = 2166136261u;
		for (size_t i = 0; i < l; i++) h = (h ^ (uint8_t)de.name[i]) * 16777619u;
		if ((de.mode & MV_S_IFMT) == MV_S_IFDIR) {   /* a directory of programs: one level only */
			if (g < 0 && de.name[0] != '.' && l < sizeof sub[0] && ns < SYS_GROUPS) memcpy(sub[ns++], de.name, l + 1);
			continue;
		}
		if (l < 5 || (strcmp(de.name + l - 4, ".mvx") && strcmp(de.name + l - 4, ".MVX")) || dl + 1 + l + 1 > sizeof sys_file[0]) continue;
		sig += h ^ (uint32_t)de.bytes * 2654435761u ^ (uint32_t)de.mtime;   /* a sum: the order of the entries does not matter */
		if (!list || sys_n >= SYS_PROGS) continue;
		char *f = sys_file[sys_n];
		memcpy(f, dir, dl); f[dl] = '/';
		memcpy(f + dl + 1, de.name, l + 1);
		int had = 0;
		for (int i = 0; i < sys_n && !had; i++) had = !strcasecmp(sys_file[i], f);
		if (had) continue;
		int32_t info = mvx2_info(f, sys_name[sys_n], sizeof sys_name[0], sys_ic[sys_n], 0);
		if (info < 0) continue;         /* not a program */
		int any = 0;
		for (int i = 0; i < 256 && !any; i++) any = sys_ic[sys_n][i] != 0;
		if (!any) { static int def_made; if (!def_made) { def16(); def_made = 1; } memcpy(sys_ic[sys_n], sys_def, sizeof sys_def); }   /* no icon of its own */
		int own = MVX2_INFO_GROUP(info);        /* О44: its own group; a directory's program: the directory's; a group not known here: none */
		sys_grp[sys_n] = (uint8_t)(g < 0 && own <= SYS_OWN ? own : g + 1);
		int k = sys_n++;                /* in by name */
		while (k > 0 && strcmp(sys_name[k - 1], sys_name[k]) > 0) {
			char tn[WM_NAME], tf[48];
			uint16_t ti[256];
			uint8_t tg = sys_grp[k];
			memcpy(tn, sys_name[k], WM_NAME); memcpy(sys_name[k], sys_name[k - 1], WM_NAME); memcpy(sys_name[k - 1], tn, WM_NAME);
			memcpy(tf, sys_file[k], 48); memcpy(sys_file[k], sys_file[k - 1], 48); memcpy(sys_file[k - 1], tf, 48);
			memcpy(ti, sys_ic[k], 512); memcpy(sys_ic[k], sys_ic[k - 1], 512); memcpy(sys_ic[k - 1], ti, 512);
			sys_grp[k] = sys_grp[k - 1]; sys_grp[k - 1] = tg;
			k--;
		}
	}
	mv_close(d);
	for (int j = 0; j < ns; j++) {          /* the directories, after: one directory open at a time */
		char p[40];
		size_t l = strlen(sub[j]);
		uint32_t h = 2166136261u;
		for (size_t i = 0; i < l; i++) h = (h ^ (uint8_t)sub[j][i]) * 16777619u;
		memcpy(p, dir, dl); p[dl] = '/'; memcpy(p + dl + 1, sub[j], l + 1);
		int gi = -1;
		for (int i = 0; list && i < sys_gn; i++) if (!strcasecmp(sys_gdir[i], sub[j])) gi = i;
		if (list && gi < 0 && sys_gn < SYS_GROUPS) {
			gi = sys_gn++;
			memcpy(sys_gdir[gi], sub[j], l + 1);
			sys_gic[gi] = 0;
			const char *nm = sub[j];        /* its name; "Games" in the catalog's language, with its icon */
			if (!strcmp(sub[j], "Games") || !strcmp(sub[j], "GAMES")) { nm = T(44, "Games"); sys_gic[gi] = 1; }
			if (!strcasecmp(sub[j], "Demos")) { nm = T(166, "Demos"); sys_gic[gi] = 5; }   /* О57.10 */
			group_name(gi, nm);
		}
		sig += h * 2654435761u ^ sys_entries(p, gi < 0 ? SYS_GROUPS : gi, list && gi >= 0);
	}
	return sig | 1;
}
int32_t __mv_wm_sys_reads;              /* the programs' files read again (the tests) */
static uint32_t sys_both(int list)      /* /disk/Programs, then the card's */
{
	uint32_t a = sys_entries("/disk/Programs", -1, list);
	sys_card = 1;
	uint32_t b = sys_entries("/disk/Programs", -1, list);
	sys_card = 0;
	return a | b ? (a + b * 3) | 1 : 0;
}
static void sys_scan(void)              /* the programs: the .mvx files of /disk/Programs and of its directories, by name; read again only
                                         * when their entries changed (OS-API 61; a FAT directory's own time stays when files come and go:
                                         * the entries' names, sizes, times) */
{
	uint32_t sig = sys_both(0);
	if (!sig) { sys_n = 0; sys_gn = 0; sys_sig = 0; return; }
	if (sig == sys_sig) return;
	sys_n = 0; sys_gn = SYS_OWN;            /* the programs' own groups first (MVX2_G_*'s order), then the directories */
	group_name(MVX2_G_INTERNET - 1, T(162, "Internet"));
	group_name(MVX2_G_MEDIA - 1, T(163, "Multimedia"));
	group_name(MVX2_G_UTILITIES - 1, T(164, "Utilities"));
	for (int i = 0; i < SYS_OWN; i++) { sys_gdir[i][0] = 0; sys_gic[i] = (uint8_t)(i + 2); }
	sys_sig = sys_both(1);
	for (int a = 1; a < sys_gn; a++)        /* all of them by their shown names */
		for (int b = a; b > 0 && strcmp(sys_gname[b - 1], sys_gname[b]) > 0; b--) {
			char t[WM_NAME];
			memcpy(t, sys_gname[b], WM_NAME); memcpy(sys_gname[b], sys_gname[b - 1], WM_NAME); memcpy(sys_gname[b - 1], t, WM_NAME);
			memcpy(t, sys_gdir[b], 16); memcpy(sys_gdir[b], sys_gdir[b - 1], 16); memcpy(sys_gdir[b - 1], t, 16);
			uint8_t ti = sys_gic[b]; sys_gic[b] = sys_gic[b - 1]; sys_gic[b - 1] = ti;
			for (int k = 0; k < sys_n; k++) sys_grp[k] = (uint8_t)(sys_grp[k] == b + 1 ? b : sys_grp[k] == b ? b + 1 : sys_grp[k]);
		}
	__mv_wm_sys_reads++;
}
/* the list read by a task of its own (the user, 2026-12-20: the first menu took seconds): after the desktop came on and after
 * another language; the menu waits for it if it is not done yet. Only while no menu is open: the menu's items point into it */
static volatile int sys_busy;
static volatile uint32_t sys_gen;       /* another language meanwhile: its names are old */
int32_t __mv_wm_sys_bg;                 /* the lists read by the task (the tests) */
uint32_t __mv_wm_sys_stack;             /* the deepest its stack went (the tests) */
int32_t __mv_wm_sys_hold;               /* the tests: the task waits so long first (us; the menu opened meanwhile) */
static int32_t sys_bg(void *arg)
{
	(void)arg;
	if (__mv_wm_sys_hold) mv_sleep_us((uint32_t)__mv_wm_sys_hold);
	for (;;) {                              /* another language meanwhile: again, with its names */
		uint32_t g = sys_gen;
		sys_scan();
		if (g == sys_gen) break;
		sys_sig = 0;
	}
	__mv_wm_sys_bg++;
	struct mv_task_info ti = { sizeof ti };
	if (mv_task_info(mv_task_self(), &ti) == 0) __mv_wm_sys_stack = ti.stack_used;   /* the tests: its 8 KB enough */
	sys_busy = 0;
	return 0;
}
static void sys_kick(void)
{
	if (sys_busy || mopen) return;
	sys_busy = 1;
	struct mv_spawn sp = { sizeof sp, sys_bg, 0, 8192, MV_PRI_NORMAL, { 0 }, "wm programs" };
	if (mv_task_spawn(&sp) <= 0) sys_busy = 0;
}
static void sys_item(const char *text, uint32_t id, uint16_t flags, uint8_t level, const uint16_t *icon)
{
	struct mitem *it = &sysm.it[sysm.n++];
	memset(it, 0, sizeof *it);
	if (text) { size_t l = strlen(text); if (l > 63) { l = 63; while (l && ((uint8_t)text[l] & 0xC0) == 0x80) l--; } memcpy(it->text, text, l); }
	it->id = id; it->flags = flags; it->level = level; it->src = icon;
}
static void sys_open_as(int fresh)      /* fresh: just read by the task (not compared again: a list that keeps changing
                                         * would put it off for ever) */
{
	if (mopen || sw_on) return;
	uint32_t t0 = SYS_US;
	uint32_t sig = sys_busy || fresh ? sys_sig : sys_both(0);
	if (!sys_busy && sig != sys_sig) sys_kick();   /* changed: its task reads them again; wm goes on meanwhile */
	if (sys_busy) { sys_want = 1; sys_want_us = SYS_US; __mv_wm_sys_wants++; return; }
	if (sig != sys_sig) sys_scan();         /* no task (no memory): read here */
	sysm.n = 0;
	sys_item(T(10, "About Malvina"), SYS_ABOUT, sys_have(sys_paths[SYS_ABOUT]) ? 0 : MV_MENU_OFF, 1, 0);
	sys_item(0, 0, MV_MENU_SEP, 1, 0);
	sys_item(T(11, "Programs"), 0, MV_MENU_SUB, 1, 0);
	for (int g = 0; g < sys_gn; g++) {      /* Б1.9: the groups and directories first, each a submenu (not one without programs) */
		int any = 0;
		for (int k = 0; k < sys_n && !any; k++) any = sys_grp[k] == g + 1;
		if (!any) continue;
		sys_item(sys_gname[g], 0, MV_MENU_SUB, 2, sys_gic[g] ? desk_group16[sys_gic[g] - 1] : desk_folder16);
		for (int k = 0; k < sys_n; k++) if (sys_grp[k] == g + 1) sys_item(sys_name[k], SYS_PROG + (uint32_t)k, 0, 3, sys_ic[k]);
	}
	for (int k = 0; k < sys_n; k++) if (!sys_grp[k]) sys_item(sys_name[k], SYS_PROG + (uint32_t)k, 0, 2, sys_ic[k]);
	if (!sys_n) sys_item(T(12, "no programs"), SYS_NONE, MV_MENU_OFF, 2, 0);
	sys_item(0, 0, MV_MENU_SEP, 1, 0);
	sys_item(T(14, "Files"), SYS_FILES, sys_have(sys_paths[SYS_FILES]) ? 0 : MV_MENU_OFF, 1, 0);
	sys_item(T(15, "Settings…"), SYS_SETTINGS, sys_have(sys_paths[SYS_SETTINGS]) ? 0 : MV_MENU_OFF, 1, 0);
	if (sys_have(POWER_APP)) {              /* О28; a disk without it (the tests): no such item */
		sys_item(0, 0, MV_MENU_SEP, 1, 0);
		sys_item(T(70, "Switch off…"), SYS_POWER, 0, 1, 0);
	}
	if (menu_icons(&sysm, mv_task_self())) for (int k = 0; k < sysm.n; k++) sysm.it[k].icon = 0;   /* no memory: no icons */
	mm = &sysm; mwin = -1; mopen = 3; msub = -1; mhot = -1; sys_lit = 1;
	mpx = 0; mpy = TOPH - 1;
	menu_opened();
	if (menu_build()) { mopen = 0; mm = 0; return; }
	bar_dirty = 1;
	__mv_wm_sys_us = SYS_US - t0;
}
static void sys_open(void) { sys_open_as(0); }
mv_tid_t __mv_wm_sys_last;              /* the last program started from it (the tests) */
const char *__mv_wm_sys_arg;            /* its argument (the tests) */
int32_t __mv_wm_sys_started;            /* programs started by the server: the sign's menu, the Dock (the tests) */
#define RUNS 8
static char sys_run_path[RUNS][48];     /* the tasks' paths (a ring: a task copies its own before the next) */
static const char *sys_run_arg[RUNS];   /* 0 or sys_run_buf[k] */
static char sys_run_buf[RUNS][256];
static volatile mv_tid_t sys_run_tid[RUNS];   /* -1: starting, then the process (0: it did not start) */
const char *const *__mv_wm_run_env;     /* Б1.7: the tests' environment for the programs the server starts (wm has none) */
static int32_t sys_run(void *arg)
{
	int k = (int)(intptr_t)arg;
	char p[48];
	memcpy(p, sys_run_path[k], sizeof p);
	const char *av[3] = { p, sys_run_arg[k], 0 };
	struct mv_exec x = { sizeof x, p, av, __mv_wm_run_env, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	int32_t r = mv_exec(&x);
	if (r > 0) { __mv_wm_sys_last = r; __mv_wm_sys_arg = sys_run_arg[k]; }
	sys_run_tid[k] = r > 0 ? r : 0;
	return r < 0 ? r : 0;
}
static int run_path(const char *p, const char *arg)   /* a program started detached from a task of the server's: its slot + 1, 0 */
{
	static int ring;
	int k = ring++ % RUNS;
	memcpy(sys_run_path[k], p, sizeof sys_run_path[0]);
	sys_run_path[k][sizeof sys_run_path[0] - 1] = 0;
	if (arg) { strncpy(sys_run_buf[k], arg, sizeof sys_run_buf[0] - 1); sys_run_buf[k][sizeof sys_run_buf[0] - 1] = 0; }
	sys_run_arg[k] = arg ? sys_run_buf[k] : 0;
	sys_run_tid[k] = -1;
	struct mv_spawn sp = { sizeof sp, sys_run, (void *)(intptr_t)k, 8192, MV_PRI_NORMAL, { 0 }, "wm start" };
	if (mv_task_spawn(&sp) <= 0) { sys_run_tid[k] = 0; return 0; }
	__mv_wm_sys_started++;
	return k + 1;
}
static void int2_text(char *o, uint32_t size, const char *f, int a, int b);
static void upd_open(void)              /* О24: the menu at the arrow */
{
	if (mopen || sw_on) return;
	char t[40];
	int2_text(t, sizeof t, T(50, "Updates: %d"), upd_n, 0);
	sysm.n = 0;
	sys_item(t, 0, MV_MENU_OFF, 1, 0);
	sys_item(0, 0, MV_MENU_SEP, 1, 0);
	for (int k = 0; k < upd_n && k < UPD_SHOWN; k++) sys_item(upd_name[k], UPD_OPEN, 0, 1, 0);
	if (upd_n > UPD_SHOWN) sys_item("…", UPD_OPEN, 0, 1, 0);
	sys_item(0, 0, MV_MENU_SEP, 1, 0);
	sys_item(T(51, "Open the catalogue…"), UPD_OPEN, 0, 1, 0);
	mm = &sysm; mwin = -1; mopen = 3; msub = -1; mhot = -1; sys_lit = 2;
	mpx = upd_x() + 40; mpy = TOPH - 1;
	menu_opened();
	if (menu_build()) { mopen = 0; mm = 0; return; }
	bar_dirty = 1;
}
static void km_menu(void)               /* О39: the right button on the keymap: those on, the current ticked */
{
	if (mopen || sw_on) return;
	struct mv_locale_cfg lc = { sizeof lc };
	mv_locale_get(&lc);
	int32_t n = mv_keymap_count(), c = mv_keymap_current();
	sysm.n = 0;
	for (int32_t k = 0; k < n && k < KM_SET - KM_SEL && sysm.n < 24; k++) {
		if (k && !(lc.keymaps >> k & 1)) continue;   /* EN always */
		char nm[8] = "", tt[48] = "", t[64], *o = t;
		mv_keymap_name((uint32_t)k, nm, sizeof nm);
		if (k) mv_keymap_title((uint32_t)k, tt, sizeof tt);
		else put_s(&(char *){ tt }, tt + 47, T(125, "English (US)"));   /* built in: its title here (as Settings) */
		put_s(&o, t + 63, nm); put_s(&o, t + 63, "  "); put_s(&o, t + 63, tt); *o = 0;
		sys_item(t, KM_SEL + (uint32_t)k, k == c ? MV_MENU_CHECKED : 0, 1, 0);
	}
	sys_item(0, 0, MV_MENU_SEP, 1, 0);
	{
		uint32_t sw = __mv_wm_keysw();
		char t[64], *o = t;
		put_s(&o, t + 63, T(124, "Switch:")); put_s(&o, t + 63, " ");
		put_s(&o, t + 63, sw == MV_KEYSW_CAPS ? "Caps Lock" : sw == MV_KEYSW_ALT_SHIFT ? "Alt+Shift" : "Ctrl+Shift"); *o = 0;
		sys_item(t, 0, MV_MENU_OFF, 1, 0);
	}
	sys_item(T(123, "Keyboard settings…"), KM_SET, sys_have(sys_paths[SYS_SETTINGS]) ? 0 : MV_MENU_OFF, 1, 0);
	mm = &sysm; mwin = -1; mopen = 3; msub = -1; mhot = -1; sys_lit = 3;
	mpx = KM_X0 + 46; mpy = TOPH - 1;
	menu_opened();
	if (menu_build()) { mopen = 0; mm = 0; return; }
	bar_dirty = 1;
}
static void clk_menu(void)              /* О39: the right button on the clock */
{
	if (mopen || sw_on) return;
	sysm.n = 0;
	sys_item(T(121, "Calendar"), CLK_CAL, 0, 1, 0);
	sys_item(0, 0, MV_MENU_SEP, 1, 0);
	sys_item(T(122, "Date and time settings…"), CLK_SET, sys_have(sys_paths[SYS_SETTINGS]) ? 0 : MV_MENU_OFF, 1, 0);
	mm = &sysm; mwin = -1; mopen = 3; msub = -1; mhot = -1; sys_lit = 4;
	mpx = SW - 4; mpy = TOPH - 1;
	menu_opened();
	if (menu_build()) { mopen = 0; mm = 0; return; }
	bar_dirty = 1;
}
static void upd_read(void)
{
	static char b[1024];
	int was = upd_n;
	upd_n = upd_off = 0;
	upd_when = 0;
	int32_t fd = __mv_fs_media >> 1 & 1 ? mv_open(UPD_FILE, MV_O_RDONLY, 0) : -1, n = 0;
	if (fd >= 0) { n = mv_read(fd, b, sizeof b - 1); mv_close(fd); }
	if (n > 8 && !memcmp(b, "checked ", 8)) {
		b[n] = 0;
		char *s = b + 8;
		while (*s >= '0' && *s <= '9') upd_when = upd_when * 10 + (*s++ - '0');
		upd_off = !strncmp(s, " off", 4);
		while ((s = strchr(s, '\n')) && *++s) {
			if (upd_n < UPD_SHOWN) {
				const char *e = strchr(s, '\n');
				size_t l = e ? (size_t)(e - s) : strlen(s);
				if (l > 63) { l = 63; while (l && ((uint8_t)s[l] & 0xC0) == 0x80) l--; }
				memcpy(upd_name[upd_n], s, l);
				upd_name[upd_n][l] = 0;
			}
			upd_n++;
		}
	}
	if (upd_n != was) { bar_dirty = 1; if (mopen == 3 && sys_lit == 2) menu_close(); }
}
static mv_port_t *upd_port;             /* made at wm's start, kept */
static void upd_check(void)             /* from input(): the file changed, the card in / out, a day passed */
{
	static int media = -1, watched;
	static uint64_t look, since, asked;
	if (!desk_on) return;
	uint64_t now = mv_time_us();
	if (!since) since = now;
	int m = __mv_fs_media >> 1 & 1, again = 0;
	if (m != media) { media = m; watched = 0; look = now; again = 1; }
	if (!upd_port) return;
	for (struct mv_msg *q; (q = mv_msg_get(upd_port)); mv_free(q)) again = 1;
	if (m && !watched && now >= look) {     /* no such folder yet: asked again every 10 s */
		look = now + 10000000;
		if (mv_dir_watch(upd_port, 1, UPD_DIR) == 0) watched = again = 1;
	}
	if (again) upd_read();
	if (!upd_when || upd_off || now < (asked ? asked + __mv_wm_upd_again_us : since + __mv_wm_upd_first_us)) return;
	int64_t t = mv_clock();
	if (t >= upd_when && t - upd_when < 86400) return;
	asked = now;
	run_path(UPD_APP, "-check");
}
static void dock_do(uint32_t id);
static void sys_do(uint32_t id)
{
	const char *p = id >= SYS_PROG && id - SYS_PROG < (uint32_t)sys_n ? sys_file[id - SYS_PROG] : id >= SYS_ABOUT && id <= SYS_SETTINGS ? sys_paths[id] : 0;
	if (id == UPD_OPEN) { app_open(UPD_APP, 0); return; }
	if (id >= KM_SEL && id < KM_SET) { mv_keymap_select(id - KM_SEL); bar_dirty = 1; return; }   /* О39 */
	if (id == KM_SET || id == CLK_SET) { app_open(sys_paths[SYS_SETTINGS], id == KM_SET ? "kbd" : "time"); return; }
	if (id == CLK_CAL) { cal_open(); return; }
	if (id == SYS_POWER) { app_open(POWER_APP, ""); return; }   /* open already: brought up */
	if (id >= DOCK_NEW) { dock_do(id); return; }
	if (!p) return;
	run_path(p, id == SYS_ABOUT ? "about" : 0);
}

/* ---------------------------------------------------------------- О6.1 the Dock's pins (OS-API 61) */
static const char dock_cfg[] = "/disk/System/Settings/dock.cfg";
static uint16_t pin_big[48 * 48];
static uint8_t pin_half[24 * 24 * 2 + 16 * 16 * 2];
static void pins_free(void)
{
	for (int i = 0; i < npins; i++) if (pins[i].ic) free_later(pins[i].ic);
	npins = 0;
	dock_gen++;
}
/* О6.3: wm's texts (its catalog "wm", English built in) and the programs' names in the language (text 0 of each one's
 * catalog: mvx2_local_name); read again when locale's generation moves (a load: the start, a new language set) */
extern volatile uint32_t __mv_locale_gen;
static uint32_t l10n_gen;
static int l10n_ok;
static struct { mv_tid_t p; char name[WM_NAME]; } lnames[WMAX];   /* the running programs' names (a ring) */
static int nln, lnext;
/* О10.3 (OS-API 84): the names programs gave themselves (mv_app_name: a script's, its first window's title), before
 * their files'; a process that ended leaves its place */
static struct { mv_tid_t p; char name[WM_NAME]; } onames[WMAX];
static int32_t app_rename(mv_tid_t p, const char *name)
{
	int k, free_k = -1;
	for (k = 0; k < WMAX; k++) {
		if (onames[k].p && !__mv_alive(onames[k].p)) onames[k].p = 0;
		if (onames[k].p == p) break;
		if (!onames[k].p && free_k < 0) free_k = k;
	}
	if (k == WMAX) k = free_k;
	if (name && name[0]) {
		if (k < 0) return MV_EBUSY;
		uint32_t m = (uint32_t)strlen(name);
		if (m > WM_NAME - 1) { m = WM_NAME - 1; while (m && ((uint8_t)name[m] & 0xC0) == 0x80) m--; }   /* a whole character */
		memcpy(onames[k].name, name, m);
		onames[k].name[m] = 0;
		onames[k].p = p;
	} else if (k >= 0 && onames[k].p == p) onames[k].p = 0;
	for (int j = 0; j < nln; j++) if (lnames[j].p == p) lnames[j].p = 0;   /* read again */
	bar_dirty = dock_dirty = 1;
	dock_gen++;                             /* dock_update reads the names again */
	return 0;
}
static void app_name(mv_tid_t p, char *out, uint32_t n)   /* a running program's name in the language */
{
	for (int k = 0; k < WMAX; k++)
		if (onames[k].p == p && __mv_alive(p)) { strncpy(out, onames[k].name, n - 1); out[n - 1] = 0; return; }
	for (int k = 0; k < nln; k++) if (lnames[k].p == p) { strncpy(out, lnames[k].name, n - 1); out[n - 1] = 0; return; }
	mv_forbid();
	strncpy(out, __mv_alive(p) ? K_PUB->tasks[p & 0xFF].name : "", n - 1);
	mv_permit();
	out[n - 1] = 0;
	char path[300];
	if (mv_proc_path(p, path, sizeof path) >= 0) mvx2_local_name(path, out, n);
	lnames[lnext].p = p;
	strncpy(lnames[lnext].name, out, sizeof lnames[0].name - 1);
	lnames[lnext].name[sizeof lnames[0].name - 1] = 0;
	lnext = (lnext + 1) % WMAX;
	if (nln < WMAX) nln++;
}
static void l10n_check(void)
{
	if (l10n_ok && __mv_locale_gen == l10n_gen) return;
	l10n_ok = 1;
	l10n_gen = __mv_locale_gen;
	mv_cat_close(l10n_cat);
	l10n_cat = mv_cat_open("wm");
	nln = lnext = 0;
	sys_sig = 0;                            /* the sign's programs: read again with their names */
	sys_gen++;
	if (desk_on) sys_kick();
	for (int i = 0; i < npins; i++) if (pins[i].present) mvx2_info(pins[i].path, pins[i].name, sizeof pins[i].name, 0, 0);
	for (int k = 0; k < napps; k++) if (apps[k].proc) app_name(apps[k].proc, apps[k].name, sizeof apps[k].name);
	bar_dirty = dock_dirty = 1;
	dock_gen++;
	if (desk_on) desk_draw_all();
}
static void pin_read(struct pin *q)     /* its name and icon from its file */
{
	q->present = mvx2_info(q->path, q->name, sizeof q->name, 0, pin_big) >= 0;
	dock_gen++;
	q->ic = 0;
	int any = 0;
	for (int i = 0; i < 48 * 48 && !any; i++) any = pin_big[i] != 0;
	if (!q->present || !any) return;
	half24((const uint8_t *)pin_big, pin_half);
	third16((const uint8_t *)pin_big, pin_half + 24 * 24 * 2);
	if ((q->ic = mv_surface_new(24, 40, MV_FMT_ARGB4444, MV_SURF_CLEAR)) != 0) {
		mv_put(q->ic, 0, 0, pin_half, 24, 24, 48, MV_FMT_ARGB4444);
		mv_put(q->ic, 0, 24, pin_half + 24 * 24 * 2, 16, 16, 32, MV_FMT_ARGB4444);
	}
}
int32_t __mv_wm_pins_read;              /* dock.cfg read (the tests) */
static void pins_parse(void)            /* the paths of dock.cfg into pins[] */
{
	pins_ok = 0;
	struct mv_os_info oi = { sizeof oi };
	mv_os_info(&oi);
	if (oi.boot_flags & MV_BOOT_SAFE) return;
	static char t[2048];
	int32_t fd = mv_open(dock_cfg, MV_O_RDONLY, 0), n = 0;
	if (fd == MV_ENOENT) { pins_ok = 1; return; }   /* none yet: written at the first pin */
	if (fd < 0) return;                     /* another error (no /disk): the file is not touched */
	n = mv_read(fd, t, sizeof t - 1);
	mv_close(fd);
	if (n < 0) return;
	t[n] = 0;
	__mv_wm_pins_read++;
	for (char *l = t; *l; ) {
		char *e = l;
		while (*e && *e != '\n') e++;
		char *nx = *e ? e + 1 : e;
		*e = 0;
		while (*l == ' ' || *l == '\t') l++;
		if (!strncmp(l, "pin", 3)) {
			char *v = l + 3;
			while (*v == ' ' || *v == '\t') v++;
			if (*v == '=') {
				v++;
				while (*v == ' ' || *v == '\t') v++;
				size_t vl = strlen(v);
				while (vl && (v[vl - 1] == ' ' || v[vl - 1] == '\t' || v[vl - 1] == '\r')) v[--vl] = 0;
				if (v[0] == '/' && vl < sizeof pins[0].path && npins < PIN_MAX && pin_find(v) < 0) {
					memset(&pins[npins], 0, sizeof pins[0]);
					memcpy(pins[npins].path, v, vl + 1);
					npins++;
				}
			}
		}
		l = nx;
	}
	pins_ok = 1;
}
static int pins_keep;                   /* О42: only the order changes: the names and the icons already read stay (40 ms a program) */
static void pins_load(void)             /* dock.cfg: "pin = <path>" lines; '#' a remark; safe mode: none, nothing written */
{
	static struct pin old[PIN_MAX];
	int on = npins;
	memcpy(old, pins, sizeof old[0] * (size_t)on);
	if (pins_keep) { npins = 0; dock_gen++; }
	else { pins_free(); for (int i = 0; i < on; i++) old[i].ic = 0; }
	pins_parse();
	for (int i = 0; i < npins; i++) {
		int k = 0;
		while (k < on && !path_eq(old[k].path, pins[i].path)) k++;
		if (k < on && pins_keep) { char p[48]; memcpy(p, pins[i].path, sizeof p); pins[i] = old[k]; memcpy(pins[i].path, p, sizeof p); old[k].ic = 0; continue; }
		pin_read(&pins[i]);
		if (k < on) pins[i].start = old[k].start;   /* starting: still */
	}
	for (int k = 0; k < on; k++) if (old[k].ic) free_later(old[k].ic);
}
static int32_t pins_save(void)
{
	if (!pins_ok) return MV_EBUSY;
	mv_mkdir("/disk/System", 0755);
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(dock_cfg, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return fd;
	static const char head[] = "# the programs pinned in the Dock, in order (wm writes it)\n";
	int32_t r = mv_write(fd, head, sizeof head - 1);
	for (int i = 0; i < npins && r >= 0; i++) {
		char l[64];
		size_t pl = strlen(pins[i].path);
		memcpy(l, "pin = ", 6); memcpy(l + 6, pins[i].path, pl); l[6 + pl] = '\n';
		r = mv_write(fd, l, (uint32_t)(pl + 7));
	}
	mv_close(fd);
	return r < 0 ? r : 0;
}
uint32_t __mv_wm_pin_us;                /* the last pin set: dock.cfg read, changed, written (the tests) */
static void pin_set(const char *path, int on)   /* read again, changed, written: the user's other pins kept */
{
	uint32_t t0 = SYS_US;
	pins_load();
	if (!pins_ok) return;
	int i = pin_find(path);
	if (on && i < 0 && npins < PIN_MAX && strlen(path) < sizeof pins[0].path) {
		memset(&pins[npins], 0, sizeof pins[0]);
		strcpy(pins[npins].path, path);
		pin_read(&pins[npins]);
		npins++;
	} else if (!on && i >= 0) {
		if (pins[i].ic) free_later(pins[i].ic);
		memmove(&pins[i], &pins[i + 1], sizeof pins[0] * (size_t)(npins - i - 1));
		npins--;
		dock_gen++;
	} else return;
	pins_save();
	dock_update();
	dock_dirty = 1;
	__mv_wm_pin_us = SYS_US - t0;
}
static void pin_start(int q)
{
	if (q < 0 || q >= npins) return;
	int k = pins[q].start;                  /* started already: its window not yet there */
	if (k && (sys_run_tid[k - 1] < 0 || (sys_run_tid[k - 1] > 0 && __mv_alive(sys_run_tid[k - 1])))) return;
	pins[q].start = (uint8_t)run_path(pins[q].path, 0);
}
/* the right button on a Dock program: "Новое окно" (the file started again; OS-API 61's "Открыть новое окно" is 34 bytes, the items 31), "Закреплён в Dock" (a mark),
 * "Запускать при старте" (a mark, О26: autostart.cfg), "Закрыть все окна" (MV_EV_CLOSE to each); no file known (a program
 * of the OS image's pack): all but the last grey */
static char dock_path[48];
static struct as_list autos;            /* autostart.cfg as last read */
static mv_tid_t dock_proc;
static mv_surface_t *tip_new(const char *name, int32_t *w);
static void update(void);
#include "dockmove.h"
static void dock_item(const char *text, uint32_t id, uint16_t flags)
{
	struct mitem *it = &dockm.it[dockm.n++];
	memset(it, 0, sizeof *it);
	size_t l = strlen(text);
	if (l > 63) { l = 63; while (l && ((uint8_t)text[l] & 0xC0) == 0x80) l--; }   /* a whole character */
	memcpy(it->text, text, l);
	it->id = id; it->flags = flags; it->level = 1;
}
static void dock_menu_open(int32_t at)   /* dockm, from that point along the Dock */
{
	mm = &dockm; mwin = -1; mopen = 3; msub = -1; mhot = -1; sys_lit = 0;
	mpx = look.dock == MV_DOCK_LEFT ? dock_x0 + dock_w + 4 : look.dock == MV_DOCK_RIGHT ? dock_x0 - 4 : at;
	mpy = DOCK_SIDE ? at : dock_y0 - 4;
	menu_opened();
	if (menu_build()) { mopen = 0; mm = 0; }
}
static void dock_menu(int it)
{
	if (mopen || sw_on) return;
	dockm.n = 0;
	if (it < 0 || it >= napps) {            /* О27: its empty places, the line, the trash: where it is, hidden or not */
		dock_item(T(60, "At the bottom"), DOCK_PLACE + MV_DOCK_BOTTOM, look.dock == MV_DOCK_BOTTOM ? MV_MENU_CHECKED : 0);
		dock_item(T(61, "At the left"), DOCK_PLACE + MV_DOCK_LEFT, look.dock == MV_DOCK_LEFT ? MV_MENU_CHECKED : 0);
		dock_item(T(62, "At the right"), DOCK_PLACE + MV_DOCK_RIGHT, look.dock == MV_DOCK_RIGHT ? MV_MENU_CHECKED : 0);
		dock_item("", 0, MV_MENU_SEP);
		dock_item(T(63, "Hide beyond the edge"), DOCK_HIDE, look.hide ? MV_MENU_CHECKED : 0);
		dock_menu_open(DOCK_SIDE ? cy : cx);
		return;
	}
	struct dapp *a = &apps[it];
	dock_proc = a->proc;
	dock_path[0] = 0;
	if (a->pin >= 0) memcpy(dock_path, pins[a->pin].path, sizeof dock_path);
	else if (mv_proc_path(a->proc, dock_path, sizeof dock_path) < 0 || dock_path[0] != '/') dock_path[0] = 0;
	int pinned = dock_path[0] && pin_find(dock_path) >= 0;
	dock_item(T(20, "New window"), DOCK_NEW, dock_path[0] ? 0 : MV_MENU_OFF);
	dock_item(T(21, "Keep in Dock"), DOCK_PIN, (uint16_t)((dock_path[0] && pins_ok ? 0 : MV_MENU_OFF) | (pinned ? MV_MENU_CHECKED : 0)));
	int au = pins_ok && as_load(&autos) == 0;   /* pins_ok: not in safe mode */
	dock_item(T(23, "Open at startup"), DOCK_AUTO, (uint16_t)((dock_path[0] && au ? 0 : MV_MENU_OFF) | (au && dock_path[0] && as_find(&autos, dock_path) >= 0 ? MV_MENU_CHECKED : 0)));
	dock_item(T(22, "Close all windows"), DOCK_CLOSE, dock_proc ? 0 : MV_MENU_OFF);
	int mv = a->pin >= 0 && pins_ok, back = mv && it > 0 ? 0 : MV_MENU_OFF;   /* О42: a pinned one's place */
	dock_item("", 0, MV_MENU_SEP);
	dock_item(DOCK_SIDE ? T(26, "Move up") : T(24, "Move left"), DOCK_BACK, (uint16_t)back);
	dock_item(DOCK_SIDE ? T(27, "Move down") : T(25, "Move right"), DOCK_FWD, mv && it < pins_shown() - 1 ? 0 : MV_MENU_OFF);
	dock_item(T(28, "Move to the start"), DOCK_FIRST, (uint16_t)back);
	dock_menu_open(dock_mid(it) - dock_p / 2);
}
static void dock_do(uint32_t id)
{
	if (id >= DOCK_PLACE && id <= DOCK_HIDE) {
		struct mv_look l = look;
		if (id == DOCK_HIDE) l.hide = !l.hide; else l.dock = id - DOCK_PLACE;
		look_set(&l, 1);
		return;
	}
	if (id >= DOCK_BACK && id <= DOCK_FIRST) { dock_shift((int)(id - DOCK_BACK) + 1); return; }
	if (id == DOCK_NEW && dock_path[0]) {
		int q = pin_find(dock_path);
		if (q >= 0 && !dock_proc) pin_start(q);
		else run_path(dock_path, 0);
	} else if (id == DOCK_PIN && dock_path[0]) pin_set(dock_path, pin_find(dock_path) < 0);
	else if (id == DOCK_AUTO && dock_path[0]) { if (as_load(&autos) == 0) as_set(&autos, dock_path, as_find(&autos, dock_path) < 0); }
	else if (id == DOCK_CLOSE && dock_proc)
		for (int i = 0; i < WMAX; i++) if (wins[i].owner == dock_proc && (wins[i].shown || wins[i].mini)) push(i, MV_EV_CLOSE, 0, 0);
}

/* О26: the programs of autostart.cfg, once, from the task that starts the system (after the desktop); one after another: the
 * next when the one before has a window, ended, or after 3 s, so they lie in the list's order. Safe mode: none. The number started */
int32_t __mv_sys_fell(void);             /* os/dos/dos.c */
int32_t __mv_wm_autostart(void)
{
	static struct as_list l;                /* not 'autos': the server's own */
	struct mv_os_info oi = { sizeof oi };
	mv_os_info(&oi);
	if (oi.boot_flags & MV_BOOT_SAFE) {     /* О28: its window instead */
		if (sys_have(POWER_APP)) run_path(POWER_APP, "safe");
		return 0;
	}
	if (__mv_sys_fell() && sys_have(POWER_APP)) run_path(POWER_APP, "fell");       /* О31: the new system did not start, this is the one before */
	if (as_load(&l)) return 0;
	int32_t n = 0;
	for (int32_t i = 0; i < l.n; i++) {
		const char *av[] = { l.path[i], 0 };
		struct mv_exec x = { sizeof x, l.path[i], av, __mv_wm_run_env, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
		mv_tid_t p = mv_exec(&x);
		if (p <= 0) continue;           /* no such file, not a program, no memory: the others go on */
		n++;
		for (int k = 0, up = 0; k < 300 && !up && __mv_alive(p); k++) {
			mv_sleep_us(10000);
			for (int j = 0; j < WMAX; j++) if (wins[j].owner == p && wins[j].shown) up = 1;
		}
		if (__mv_start_pid == p) __mv_start_pid = 0;   /* О29: one without a window keeps no pointer "starting" */
	}
	return n;
}

/* the Dock's tooltip: the item's name after 0.5 s under the pointer (sketch o4-dock.png A) */
/* Н3.0 (OS-API 80): "Full screen · F11 - back to the window" at the top for 3 s (a window F11 brings back) */
static void hint_show(int i)
{
	if (!(wins[i].fflags & MV_WIN_RESIZE) || mopen || sw_on) return;
	fonts_desk();
	if (!f_r13) return;
	const char *t = T(45, "Full screen · F11 — back to the window");
	int32_t tw = mv_text_width(f_r13, t, -1), w = tw + 28;
	mv_surface_t *s = mv_surface_new((uint32_t)w, 28, MV_FMT_RGB565, 0);
	if (!s) return;
	mv_fill(s, 0, HINT_BG);
	mv_text(s, f_r13, 14, 19, t, -1, 0xFFFFFFFFu);
	layer0_off();
	msurf = s; mshadow = 0; tip_on = 1; tip_item = -1;
	mx = (SW - w) / 2; my = 10; mw = w; mh = 28;
	hint_due = mv_time_us() + 3000000;
}
static mv_surface_t *tip_new(const char *name, int32_t *pw)   /* a tip's picture, 20 high */
{
	fonts_desk();
	if (!f_r12) return 0;
	int32_t w = mv_text_width(f_r12, name, -1) + 12;
	mv_surface_t *s = mv_surface_new((uint32_t)w, 20, MV_FMT_RGB565, 0);
	if (!s) return 0;
	mv_fill(s, 0, C(MENU_TIP));
	mv_fill(s, &(mv_rect_t){ 1, 0, (int16_t)(w - 2), 1 }, C(MENU_LINE));
	mv_fill(s, &(mv_rect_t){ 1, 19, (int16_t)(w - 2), 1 }, C(MENU_LINE));
	mv_fill(s, &(mv_rect_t){ 0, 1, 1, 18 }, C(MENU_LINE));
	mv_fill(s, &(mv_rect_t){ (int16_t)(w - 1), 1, 1, 18 }, C(MENU_LINE));
	mv_text(s, f_r12, 6, 14, name, -1, C(MENU_TIP_TEXT));
	*pw = w;
	return s;
}
static void tip_check(void)
{
	if (hint_due) {
		if (mv_time_us() >= hint_due && !mopen) layer0_off();
		return;
	}
	int z, it = desk_on && !mopen && !sw_on && !cbuttons && drag < 0 && rsz < 0 && hit(cx, cy, &z) < 0 ? dock_at(cx, cy) : -1;
	if (it != tip_item) { tip_item = it; tip_t = mv_time_us(); if (tip_on) layer0_off(); }
	if (it < 0 || tip_on || mopen || mv_time_us() - tip_t < 500000) return;
	int32_t c = dock_mid(it), w;
	mv_surface_t *s = tip_new(it < 100 ? apps[it].name : T(2, "Trash"), &w);
	if (!s) return;
	int32_t x = c - (w - 12) / 2 - 6;
	if (DOCK_SIDE) x = look.dock == MV_DOCK_LEFT ? dock_x0 + dock_w + 6 : dock_x0 - 6 - w;   /* О27: beside the item */
	if (x + w > SW) x = SW - w;
	if (x < 0) x = 0;
	layer0_off();
	msurf = s; mshadow = 0; tip_on = 1;
	mx = x; my = DOCK_SIDE ? c - 10 : dock_y0 - 26; mw = w; mh = 20;
}

static void menu_free(struct menu *m)
{
	if (!m) return;
	if (m->isurf) free_later(m->isurf);
	mv_free(m);
}
/* OS-API 61: the items' icons (in the caller's memory) copied into one surface of the server's */
static int32_t menu_icons(struct menu *d, mv_tid_t t)
{
	if (d->isurf) { free_later(d->isurf); d->isurf = 0; }
	int n = 0;
	for (int k = 0; k < d->n; k++) { d->it[k].icon = 0; if (d->it[k].src) n++; }
	if (!n) return 0;
	uint16_t *px = mv_alloc((uint32_t)n * 512, 0);
	if (!px) return MV_ENOMEM;
	int alive, j = 0;
	mv_forbid();
	alive = __mv_alive(t);
	for (int k = 0; alive && k < d->n; k++)
		if (d->it[k].src) { memcpy(px + 256 * j, d->it[k].src, 512); d->it[k].icon = (uint8_t)++j; }
	mv_permit();
	for (int k = 0; k < d->n; k++) d->it[k].src = 0;
	if (alive) {
		d->isurf = mv_surface_new(16, (uint32_t)(16 * n), MV_FMT_ARGB4444, 0);
		if (d->isurf) mv_put(d->isurf, 0, 0, px, 16, (uint32_t)(16 * n), 32, MV_FMT_ARGB4444);
		else for (int k = 0; k < d->n; k++) d->it[k].icon = 0;   /* no video memory: no icons */
	}
	mv_free(px);
	return alive ? 0 : MV_EINVAL;
}
/* the requests' part: the items as the slot packed them (in the caller's memory, read while it lives) */
static int32_t menu_copy(struct menu *d, const struct wm_req *q, mv_tid_t t)
{
	int alive;
	mv_forbid();
	alive = __mv_alive(t);
	if (alive) { d->n = q->a; memcpy(d->it, q->p, (size_t)q->a * sizeof d->it[0]); }
	mv_permit();
	if (!alive) return MV_EINVAL;
	return menu_icons(d, t);
}
static int32_t serve_menu(const struct wm_req *q, int i, mv_tid_t t)
{
	struct win *w = &wins[i];
	if (q->m.type == WM_MENU) {
		if (mopen && mwin == i && mm == w->menu) menu_close();
		if (!q->a) { menu_free(w->menu); w->menu = 0; bar_dirty = 1; return 0; }
		if (!w->menu) w->menu = mv_alloc(sizeof *w->menu, MV_MEM_CLEAR);
		if (!w->menu) return MV_ENOMEM;
		int32_t e = menu_copy(w->menu, q, t);
		if (e) { menu_free(w->menu); w->menu = 0; }
		bar_dirty = 1;
		return e;
	}
	if (q->m.type == WM_MENU_STATE) {
		int hit_ = 0;
		for (int j = 0; w->menu && j < w->menu->n; j++)
			if (w->menu->it[j].id == (uint32_t)q->a && w->menu->it[j].level) {
				w->menu->it[j].flags = (uint16_t)((w->menu->it[j].flags & ~(MV_MENU_OFF | MV_MENU_CHECKED)) | (q->b & (MV_MENU_OFF | MV_MENU_CHECKED)));
				hit_ = 1;
			}
		if (!hit_) return MV_ENOENT;
		if (mopen == 1 && mm == w->menu) {   /* shown: drawn again (a lit row that went grey is not lit) */
			if (mhot >= 0 && !mon(mhot)) mhot = -1;
			menu_paint();
		}
		return 0;
	}
	/* WM_POPUP */
	if (mopen || sw_on || drag >= 0 || rsz >= 0 || dk_item >= 0) return MV_EBUSY;   /* a window, a Dock icon dragged or resized: not now */
	if (!w->shown) return MV_EINVAL;
	if (tip_on) layer0_off();       /* before the copy: with no menu open it takes the old icons (OS-API 61) */
	int32_t e = menu_copy(&popm, q, t);
	if (e) return e;
	mm = &popm; mwin = i; mopen = 2; msub = -1; mhot = -1;
	mpx = w->x + w->ox + q->c; mpy = w->y + w->oy + q->d;
	mfresh = cbuttons != 0;
	menu_opened();
	e = menu_build();
	if (e) { mopen = 0; mm = 0; mwin = -1; }
	return e;
}

/* the slots' part, in the caller's task: the items checked and packed (texts copied, cut to 31 bytes) */
static int32_t menu_pack(const struct mv_menu_item *items, uint32_t n, struct mitem *o, int popup)
{
	if (n > MV_MENU_ITEMS || (n && !items) || (popup && !n)) return MV_EINVAL;
	int titles = 0;
	for (uint32_t k = 0; k < n; k++) {
		const struct mv_menu_item *s = &items[k];
		struct mitem *d = &o[k];
		int sep = s->flags & MV_MENU_SEP;
		memset(d, 0, sizeof *d);
		if (s->level > 2 || (popup && !s->level)) return MV_EINVAL;
		if (!s->level && ++titles > 8) return MV_EINVAL;
		if (s->level && !popup && !titles) return MV_EINVAL;                 /* an item before any title */
		if (s->level == 2 && !(k && (o[k - 1].level == 2 || (o[k - 1].level == 1 && (o[k - 1].flags & MV_MENU_SUB))))) return MV_EINVAL;
		if (s->level == 2 && (s->flags & MV_MENU_SUB)) return MV_EINVAL;      /* one level of submenus */
		if (s->level && !sep && !(s->flags & MV_MENU_SUB) && !s->id) return MV_EINVAL;
		if (!sep && !s->text) return MV_EINVAL;
		d->id = s->id; d->key = s->key; d->mods = (uint8_t)(s->mods & 0x0F); d->level = s->level;
		d->flags = (uint16_t)(s->flags & (MV_MENU_SEP | MV_MENU_OFF | MV_MENU_CHECKED | MV_MENU_SUB));
		if (sep) continue;
		d->src = s->level ? s->icon : 0;   /* a title has none */
		size_t l = strlen(s->text);
		if (l > 63) { l = 63; while (l && ((uint8_t)s->text[l] & 0xC0) == 0x80) l--; }   /* a whole character */
		memcpy(d->text, s->text, l);
		d->text[l] = 0;
	}
	return 0;
}
/* ---------------------------------------------------------------- О4.7 Alt+Tab (OS-API 51; sketch o4-dock.png C) */
/* The programs with windows by their last focus, on layer 0 in the middle: Tab (with Alt held) the next,
 * Shift+Tab back, Alt released - its windows up (as its Dock icon), Esc - nothing. */
#define SW_MAX 7                        /* icons shown (720 pixels) */
static int sw_n, sw_sel;
static mv_tid_t sw_proc[WMAX];
static char sw_name[WMAX][32];
static mv_surface_t *icon48;            /* the common icon, 48 x 48 ARGB4444 */
uint32_t __mv_wm_switch_us;             /* the switcher drawn (the tests) */

/* a name under its icon: whole UTF-8 characters, "…" after a cut one, at most SW_NAME pixels */
#define SW_CELL 100
#define SW_NAME 92
static void sw_label(mv_surface_t *s, mv_font_t *f, int32_t cx, const char *n, mv_color_t c)
{
	int32_t len = (int32_t)strlen(n), tw = mv_text_width(f, n, len);
	if (tw > SW_NAME) {
		int32_t ew = mv_text_width(f, "…", -1);
		while (len > 0 && tw + ew > SW_NAME) {
			do len--; while (len > 0 && ((uint8_t)n[len] & 0xC0) == 0x80);
			tw = mv_text_width(f, n, len);
		}
		mv_text(s, f, cx - (tw + ew) / 2, 86, n, len, c);
		mv_text(s, f, cx - (tw + ew) / 2 + tw, 86, "…", -1, c);
		return;
	}
	mv_text(s, f, cx - tw / 2, 86, n, len, c);
}
/* a format of two %d (a catalog's text) with its numbers: no printf in the server */
static void int2_text(char *o, uint32_t size, const char *f, int a, int b)
{
	uint32_t n = 0;
	int v[2] = { a, b }, k = 0;
	for (; *f && n + 12 < size; f++) {
		if (f[0] == '%' && f[1] == 'd' && k < 2) {
			char t[12];
			int i = 0;
			uint32_t x = (uint32_t)(v[k] < 0 ? -v[k] : v[k]);
			do t[i++] = (char)('0' + x % 10); while ((x /= 10) && i < 11);
			if (v[k++] < 0) o[n++] = '-';
			while (i) o[n++] = t[--i];
			f++;
		} else o[n++] = *f;
	}
	o[n] = 0;
}
static void sw_draw(void)
{
	uint32_t t0 = SYS_US;
	fonts_desk();
	int m = sw_n < SW_MAX ? sw_n : SW_MAX, first = sw_sel < SW_MAX ? 0 : sw_sel - (SW_MAX - 1);
	int more = sw_n > SW_MAX, pad = more ? 18 : 0;   /* О6.4 (o6-long.png B): triangles at the sides, "N of M" below */
	int32_t w = SW_CELL * m + 20 + 2 * pad, h = more ? 124 : 110;
	mv_surface_t *s = mv_surface_new((uint32_t)w, (uint32_t)h, MV_FMT_RGB565, 0);
	if (!s) return;
	mv_fill(s, 0, C(DESK_SW_BG));
	mv_fill(s, &(mv_rect_t){ 1, 0, (int16_t)(w - 2), 1 }, C(DESK_SW_LINE));
	mv_fill(s, &(mv_rect_t){ 1, (int16_t)(h - 1), (int16_t)(w - 2), 1 }, C(DESK_SW_LINE));
	mv_fill(s, &(mv_rect_t){ 0, 1, 1, (int16_t)(h - 2) }, C(DESK_SW_LINE));
	mv_fill(s, &(mv_rect_t){ (int16_t)(w - 1), 1, 1, (int16_t)(h - 2) }, C(DESK_SW_LINE));
	for (int k = 0; k < m; k++) {           /* a cell 100 wide: the icon and the name in its middle */
		int32_t x = 10 + pad + k * SW_CELL;
		int on = first + k == sw_sel;
		if (on) mv_fill(s, &(mv_rect_t){ (int16_t)(x + 4), 8, SW_CELL - 8, 94 }, C(DESK_SW_SEL));
		mv_surface_t *ic = app_icon(sw_proc[first + k]);
		if (ic) mv_blend(s, x + (SW_CELL - 48) / 2, 16, ic, &(mv_rect_t){ 0, 0, 48, 48 });
		else if (icon48) mv_blend(s, x + (SW_CELL - DESK_WIN48_N) / 2, 16, icon48, 0);
		mv_font_t *f = on ? tfont : f_r13;
		if (f) sw_label(s, f, x + SW_CELL / 2, sw_name[first + k], on ? C(DESK_SW_TEXT) : C(DESK_SW_DIM));
	}
	if (more) {
		for (int side = 0; side < 2; side++) {   /* light: more that way; the sign of the rest: dim */
			int lit = side ? first + m < sw_n : first > 0;
			int32_t cx = side ? w - 14 : 14;
			for (int j = 0; j < 6; j++)
				mv_fill(s, &(mv_rect_t){ (int16_t)(side ? cx + 3 - j : cx - 3 + j), (int16_t)(55 - j), 1, (int16_t)(2 * j + 1) }, lit ? C(DESK_SW_TEXT) : C(DESK_SW_OFF));
		}
		char c[32];
		int2_text(c, sizeof c, T(30, "%d of %d"), sw_sel + 1, sw_n);
		if (f_r12) mv_text(s, f_r12, w - 10 - mv_text_width(f_r12, c, -1), h - 8, c, -1, C(DESK_SW_DIM));
	}
	layer0_off();
	msurf = s; mshadow = 1;
	mx = (SW - w) / 2; my = (SH - h) / 2; mw = w; mh = h;
	__mv_wm_switch_us = SYS_US - t0;
}
static int sw_start(int back)
{
	if (drag >= 0 || rsz >= 0) return 0;
	if (mopen) menu_close();        /* the switcher instead */
	uint32_t rec[WMAX];
	sw_n = 0;
	for (int i = 0; i < WMAX; i++) {
		if (!dockable(&wins[i])) continue;
		int k;
		for (k = 0; k < sw_n && sw_proc[k] != wins[i].owner; k++) ;
		if (k == sw_n) { sw_proc[sw_n] = wins[i].owner; rec[sw_n++] = 0; }
		if (wins[i].fseq > rec[k]) rec[k] = wins[i].fseq;
	}
	for (int a = 1; a < sw_n; a++)        /* the last focused first */
		for (int b = a; b > 0 && rec[b] > rec[b - 1]; b--) {
			uint32_t r = rec[b]; rec[b] = rec[b - 1]; rec[b - 1] = r;
			mv_tid_t p = sw_proc[b]; sw_proc[b] = sw_proc[b - 1]; sw_proc[b - 1] = p;
		}
	if (!sw_n) return 0;
	mv_forbid();
	for (int k = 0; k < sw_n; k++) {
		strncpy(sw_name[k], __mv_alive(sw_proc[k]) ? K_PUB->tasks[sw_proc[k] & 0xFF].name : "", 31);
		sw_name[k][31] = 0;
	}
	mv_permit();
	sw_on = 1;
	tip_item = -1;
	sw_sel = sw_n > 1 ? (back ? sw_n - 1 : 1) : 0;
	sw_draw();
	return 1;
}
static void sw_done(int go)
{
	if (!sw_on) return;
	sw_on = 0;
	layer0_off();
	if (go && sw_sel < sw_n && __mv_alive(sw_proc[sw_sel])) app_raise(sw_proc[sw_sel]);
}
/* a key for the switcher: 1 taken */
static int sw_key(uint32_t k, int up)
{
	if (up) {
		if (sw_on && (k == 0xE2 || k == 0xE6) && !(mods & MV_MOD_ALT)) sw_done(1);
		return 0;                       /* the KEY_UPs go on (a taken key's is dropped by eaten[]) */
	}
	if (k == 0x2B && (mods & MV_MOD_ALT) && !(mods & (MV_MOD_CTRL | MV_MOD_GUI))) {
		int back = (mods & MV_MOD_SHIFT) != 0;
		if (!sw_on) sw_start(back);
		else if (sw_n) { sw_sel = (sw_sel + (back ? sw_n - 1 : 1)) % sw_n; sw_draw(); }
	} else if (sw_on && k < 0xE0) {
		if (k == 0x29) sw_done(0);      /* Esc */
	} else return 0;
	eaten[k >> 3] |= (uint8_t)(1u << (k & 7));
	return 1;
}

static int hit(int32_t x, int32_t y, int *zone);
static int win_at(int32_t x, int32_t y)  /* the window whose content is at (x, y) */
{
	int z, i = hit(x, y, &z);
	return z == Z_CONTENT ? i : -1;
}

static void set_focus(int i)
{
	if (i == focus) return;
	if (mopen) menu_close();        /* О4.7: a menu shuts with the focus's change */
	int old = focus;
	if (alive_win(old) && i >= 0 && (wins[old].flags & MV_WIN_FULLSCREEN) && wins[i].owner != wins[old].owner
	    && !((wins[old].flags | wins[i].flags) & MV_WIN_TOPMOST))
		full_set(old, 0);           /* Н3.0: another program's window: the full screen one back in its place */
	focus = i;
	if (i >= 0) wins[i].fseq = ++fseq;
	rep_key = 0;
	if (alive_win(old)) push(old, MV_EV_FOCUS_OUT, 0, 0);
	if (i >= 0) push(i, MV_EV_FOCUS_IN, 0, 0);
	if (old >= 0 && wins[old].owner) deco_paint(old);   /* the title bars' colours */
	bar_dirty = 1;                  /* the top bar's name */
	if (i >= 0) deco_paint(i);
}

static void pointer_check(void)        /* ENTER / LEAVE when what is under the pointer changed */
{
	if (drag >= 0 || rsz >= 0 || mopen || dk_item >= 0) return;   /* nobody gets the mouse while a window is dragged or resized, a menu is open */
	int u = grab >= 0 ? grab : win_at(cx, cy);
	if (u == hover) return;
	if (alive_win(hover)) push(hover, MV_EV_LEAVE, 0, 0);
	hover = u;
	if (u >= 0) push(u, MV_EV_ENTER, 0, 0);
}

/* window i went (closed, its program ended) or was hidden: focus to the topmost one that takes it */
static void gone(int i)
{
	if (drag == i) drag = -1;
	if (grab == i) grab = -1;
	if (rsz == i) rsz = -1;
	if (press_win == i) press_win = -1;
	if (hot_win == i) hot_win = -1;
	wins[i].hot = wins[i].press = 0;
	if (hover == i) hover = -1;
	if (focus == i) {
		focus = -1;
		bar_dirty = 1;                  /* no window next (no set_focus): the bar's name and titles gone (О4.8, the board) */
		rep_key = 0;
		for (int k = 0; k < nz; k++) {
			struct win *w = &wins[zorder[k]];
			if (w->owner && w->shown && !(w->flags & MV_WIN_NOFOCUS)) { set_focus(zorder[k]); break; }
		}
	}
	deco_paint(i);                  /* hidden: its title bar grey, no button lit (closed: nothing) */
	menu_gone(i);
	pointer_check();
}

/* the character of a key: locale's keymap (OS-API 59) */
static uint32_t key_char(uint32_t k, uint32_t m) { return mv_key_char(k, m); }
int32_t __mv_locale_load(void);         /* os/locale (О6.3) */

/* the next keymap of those on (locale.cfg's "keymaps"; EN always) */
static void keymap_next(void)
{
	struct mv_locale_cfg lc = { sizeof lc };
	mv_locale_get(&lc);
	int32_t n = mv_keymap_count(), c = mv_keymap_current();
	for (int32_t k = 1; k <= n; k++) {
		int32_t i = (c + k) % n;
		if (lc.keymaps >> i & 1) { mv_keymap_select((uint32_t)i); break; }
	}
	bar_dirty = 1;
}

/* the switch of the setting (О6.3): Ctrl+Shift / Alt+Shift - both pressed and one let go with no other key between
 * (so Ctrl+Shift+C / V of the terminal do not); Caps Lock - pressed (then it is no Caps Lock: key_event) */
static int chord;
uint32_t __mv_wm_keysw(void) { struct mv_locale_cfg lc = { sizeof lc }; return mv_locale_get(&lc) == 0 ? lc.keysw : MV_KEYSW_CTRL_SHIFT; }
static void keymap_chord(uint32_t k, int up)
{
	uint32_t sw = __mv_wm_keysw();
	if (sw == MV_KEYSW_CAPS) { if (k == 0x39 && !up) keymap_next(); chord = 0; return; }
	uint32_t m2 = sw == MV_KEYSW_ALT_SHIFT ? MV_MOD_ALT : MV_MOD_CTRL, no = sw == MV_KEYSW_ALT_SHIFT ? MV_MOD_CTRL | MV_MOD_GUI : MV_MOD_ALT | MV_MOD_GUI;
	int cs = sw == MV_KEYSW_ALT_SHIFT ? k == 0xE2 || k == 0xE6 || k == 0xE1 || k == 0xE5 : k == 0xE0 || k == 0xE1 || k == 0xE4 || k == 0xE5;
	if (!up) {
		chord = cs && (mods & (m2 | MV_MOD_SHIFT)) == (m2 | MV_MOD_SHIFT) && !(mods & no);
		return;
	}
	if (!chord || !cs) return;
	chord = 0;
	keymap_next();
}

static void key_event(uint16_t v)
{
	uint32_t k = v & 0xFF;
	int up = (v & 0x8000) != 0;
	if (up) keys[k >> 3] &= (uint8_t)~(1u << (k & 7)); else keys[k >> 3] |= (uint8_t)(1u << (k & 7));
	if (!up) sys_want = 0;          /* О29: typed meanwhile: the menu put off would take the keys */
	if (k >= 0xE0 && k <= 0xE7) {
		static const uint8_t bit[4] = { MV_MOD_CTRL, MV_MOD_SHIFT, MV_MOD_ALT, MV_MOD_GUI };
		uint32_t b = bit[k & 3], other = k ^ 4;
		if (up && !(keys[other >> 3] & (1u << (other & 7)))) mods &= ~b;
		if (!up) mods |= b;
	}
	if (k == 0x39 && !up && __mv_wm_keysw() != MV_KEYSW_CAPS) mods ^= MV_MOD_CAPS;
	keymap_chord(k, up);
	if (dk_on && !up && k < 0xE0) {  /* О42: a Dock icon carried: Esc puts it back, the others wait */
		if (k == 0x29) dock_cancel();
		eaten[k >> 3] |= (uint8_t)(1u << (k & 7));
		return;
	}
	if (k == 0x46 && !up && desk_on && shot_key()) { eaten[k >> 3] |= (uint8_t)(1u << (k & 7)); return; }   /* Б1.7: PrtSc */
	if (sw_key(k, up)) return;      /* О4.7: Alt+Tab */
	if (up && (eaten[k >> 3] >> (k & 7) & 1)) { eaten[k >> 3] &= (uint8_t)~(1u << (k & 7)); return; }   /* О4.7: a key the menus took */
	if (k == 0x44 && !up && !mopen && focus >= 0 && drag < 0 && rsz < 0 && !(mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_SHIFT | MV_MOD_GUI))
	    && ((wins[focus].flags & MV_WIN_FULLSCREEN ? wins[focus].fflags : wins[focus].flags) & MV_WIN_RESIZE) && !(wins[focus].flags & MV_WIN_DIALOG)) {
		full_set(focus, !(wins[focus].flags & MV_WIN_FULLSCREEN));   /* Н3.0: F11 the server's for a resizable window */
		eaten[k >> 3] |= (uint8_t)(1u << (k & 7));
		return;
	}
	if (!up && k < 0xE0) {          /* the modifiers go on */
		int taken = 1;
		if (mopen) menu_key(k);
		else taken = focus >= 0 && menu_hotkey(k);
		if (taken) { eaten[k >> 3] |= (uint8_t)(1u << (k & 7)); return; }
	}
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
	if (!rep_key || focus < 0 || mopen || mv_time_us() < rep_due) return;
	rep_due = mv_time_us() + REPEAT_US;
	if (unread_key(wins[focus].task, rep_key)) return;
	key_again(rep_key);
}

static void mouse_event(const struct k_input_ev *m)
{
	int moved = m->x != cx || m->y != cy;
	cx = m->x; cy = m->y;                   /* the interrupt's pointer (the cursor shows it), from every entry */
	if (mopen || sw_on) dock_cancel();      /* О42: opened by a key while a Dock icon is pressed: the release is theirs */
	if (mopen == 4) { vol_mouse(m, moved); return; }   /* О7.4: the volume's popover */
	if (mopen == 5) { cal_mouse(m, moved); return; }   /* О39: the clock's */
	if (mopen == 6) { wx_mouse(m, moved); return; }    /* О41: the weather's */
	if (mopen) { menu_mouse(m, moved); return; }   /* О4.7: an open menu takes the mouse */
	if (moved || m->dx || m->dy) {
		if (drag >= 0) { wins[drag].x = cx - dox; wins[drag].y = drag_y(cy - doy); }
		if (dk_item >= 0) dock_drag();
		pointer_check();
		int t = grab >= 0 ? grab : hover;   /* both -1 while a window is dragged */
		if (t >= 0) {
			struct win *w = &wins[t];
			struct wev e = { MV_EV_MOUSE_MOVE, 0, (uint8_t)cbuttons, 0, (uint16_t)mods, 0, handle(t), 0, 0,
			                 (int16_t)(cx - w->x - w->ox), (int16_t)(cy - w->y - w->oy), m->dx, m->dy, 0, 0 };
			push_ev(w->task, &e);
		}
	}
	uint32_t nb = m->buttons, ch = nb ^ cbuttons;
	for (uint32_t b = 0; b < 3; b++) {
		if (!(ch & 1u << b)) continue;
		int down = (nb >> b) & 1;
		if (down) {
			if (!cbuttons) {        /* the first button: the window under the pointer gets the focus and the mouse */
				__mv_wm_click_us = SYS_US;
				sys_want = 0;           /* О29: another click: the menu put off is not wanted (the sign again: wanted again) */
				sw_done(0);             /* О4.7: a press shuts Alt+Tab, nothing chosen (Alt + it drags as before) */
				int z, u = hit(cx, cy, &z);
				if (u < 0 && desk_on && (cy < TOPH || dock_in(cx, cy))) {
					int t = bar_title_at(cx, cy);
					if (b == 0 && vol_hit(cx, cy)) vol_open();   /* О7.4: the volume */
					else if (b == 0 && upd_hit(cx, cy)) { upd_open(); mfresh = mopen; }   /* О24: the updates */
					else if (b == 0 && wx_hit(cx, cy)) { wx_open(); mfresh = mopen; }     /* О41: the weather */
					else if (b == 0 && t >= 0) { menu_bar_open(t, 0); mfresh = mopen; }   /* О4.7: a title of the bar's menu */
					else if (b == 0 && cy < TOPH && cx < 32) { sys_open(); mfresh = mopen; }   /* О6.1: the sign */
					else if (b < 2 && km_hit(cx, cy)) { if (b) km_menu(); else keymap_next(); mfresh = mopen; }   /* О39 */
					else if (b < 2 && clk_hit(cx, cy)) { if (b) clk_menu(); else cal_open(); mfresh = mopen; }
					else if (b == 0) dock_press(dock_at(cx, cy));   /* the bar, the Dock: the server's; the focus stays; О42: a click on the release */
					else if (b == 1 && cy >= TOPH) { dock_menu(dock_at(cx, cy)); mfresh = mopen; }   /* О6.1: a program's menu; О27: the Dock's */
					grab = -1;
					cbuttons |= 1u << b;
					continue;
				}
				if (u >= 0 && !(wins[u].flags & MV_WIN_NOFOCUS)) { if (zorder[0] != u) z_top(u); set_focus(u); }
				else if (u < 0) {
					set_focus(-1);
					if (desk_on && b == 0) desk_press();   /* О6.2: a volume's icon: Files on it (a double click) */
				}
				grab = z == Z_CONTENT ? u : -1;   /* the frame is the server's */
				int mov = u >= 0 && b == 0 && !(wins[u].flags & (MV_WIN_NOFOCUS | MV_WIN_FULLSCREEN));
				static int dc_win = -1;  /* the last press on a title: a second one soon after, near it, maximises */
				static uint32_t dc_ms;
				static int32_t dc_x, dc_y;
				int title = mov && z == Z_TITLE && !(mods & MV_MOD_ALT);
				if (title && dc_win == u && in_ms - dc_ms < DCLICK_MS && cx - dc_x < 5 && dc_x - cx < 5 && cy - dc_y < 5 && dc_y - cy < 5) {
					dc_win = -1;
					maximise(u);
				} else if (mov && (((mods & MV_MOD_ALT) && !(z & Z_EDGE)) || z == Z_TITLE)) {
					/* Alt + the left button anywhere in it (OS-API 46) or the title: the window is dragged */
					if (title) { dc_win = u; dc_ms = in_ms; dc_x = cx; dc_y = cy; }
					if (hover >= 0 && alive_win(hover)) push(hover, MV_EV_LEAVE, 0, 0);
					hover = -1;
					int32_t hi = SH - wins[u].h > fy0 ? SH - wins[u].h : fy0;   /* all of it on the screen (О27: under the Dock too); taller: its top at the field's */
					drag_lo = title ? fy0 : -32768; drag_hi = title ? hi : 32767;
					K_PUB->input->dlim = title ? 0x80000000u | (uint32_t)hi << 16 | (uint32_t)fy0 : 0;   /* before the drag word */
					drag = u; dox = cx - wins[u].x; doy = cy - wins[u].y;
					drag_x0 = wins[u].x; drag_y0 = wins[u].y;
					grab = -1;
				} else if (mov && z >= Z_MIN && z <= Z_CLOSE) { press_win = u; wins[u].press = (uint8_t)z; }
				else if (mov && (z & Z_EDGE)) {
					if (hover >= 0 && alive_win(hover)) push(hover, MV_EV_LEAVE, 0, 0);
					hover = -1;
					rsz = u; rsz_e = z & 15; rsz_px = cx; rsz_py = cy;
				}
			}
			cbuttons |= 1u << b;
		} else cbuttons &= ~(1u << b);
		if (drag >= 0) {
			if (!cbuttons) {        /* the drag ends where the release was */
				int i = drag;
				drag = -1;
				wins[i].x = cx - dox; wins[i].y = drag_y(cy - doy);
				if (wins[i].x != drag_x0 || wins[i].y != drag_y0) { wins[i].maxed = 0; push(i, MV_EV_MOVE, wins[i].x, wins[i].y); }
				pointer_check();
			}
			continue;
		}
		if (dk_item >= 0) { if (!cbuttons) { dock_release(); pointer_check(); } continue; }
		if (rsz >= 0) { if (!cbuttons) resize_end(); continue; }
		if (press_win >= 0) {
			if (!cbuttons) {        /* a frame button: done if released on it */
				int i = press_win, z0 = wins[i].press, z;
				press_win = -1;
				wins[i].press = 0;
				if (alive_win(i) && hit(cx, cy, &z) == i && z == z0) deco_action(i, z);
			}
			continue;
		}
		if (grab >= 0) {
			struct wev e = { down ? MV_EV_BUTTON_DOWN : MV_EV_BUTTON_UP, (uint8_t)(b + 1), (uint8_t)cbuttons, 0, (uint16_t)mods, 0, handle(grab), 0, 0,
			                 (int16_t)(cx - wins[grab].x - wins[grab].ox), (int16_t)(cy - wins[grab].y - wins[grab].oy), 0, 0, 0, 0 };
			push_ev(wins[grab].task, &e);
		}
		if (!cbuttons) { grab = -1; pointer_check(); }
	}
	if (m->wheel && drag < 0 && rsz < 0 && grab < 0 && vol_hit(cx, cy)) vol_wheel(m->wheel);   /* О7.4 */
	else if (m->wheel && drag < 0 && rsz < 0) {
		int t = grab >= 0 ? grab : win_at(cx, cy);
		if (t >= 0) {
			struct wev e = { MV_EV_WHEEL, 0, (uint8_t)cbuttons, 0, (uint16_t)mods, 0, handle(t), 0, 0,
			                 (int16_t)(cx - wins[t].x - wins[t].ox), (int16_t)(cy - wins[t].y - wins[t].oy), 0, m->wheel, 0, 0 };
			push_ev(wins[t].task, &e);
		}
	}
}

/* ---------------------------------------------------------------- О4.5 the cursor and the sprites */
static mv_surface_t *cur_surf;          /* the 7 shapes (cursors.h), one under another */
static int cur_rec = -1;                /* the record of K_PUB->input->ctab published, -1: none */
static int cur_next = CURSOR_N;         /* the next record for a window's own image */
int __mv_wm_no_cursor;                  /* the tests: no cursor (their frames are compared without it) */
uint32_t __mv_wm_shape;                 /* the tests: the shape picked last (also with no cursor drawn) */

/* what the cursor is now: dragging - MOVE; over a window - its own image or shape; else the arrow */
/* О29 (sketch o29-busy.png): a program started on its own (os/exec/proc.c) and no window of it shown yet, at most 10 s.
 * Two starts at once: the last one's mark (the first one's end may overwrite the second's -1: still at most 10 s) */
#define START_US 10000000u
typedef char start_last[CURSOR_START == CURSOR_N - 1 ? 1 : -1];
static int starting(void)
{
	mv_tid_t p = __mv_start_pid;
	if (!p) return 0;
	int on = (uint32_t)mv_time_us() - __mv_start_us < START_US && (p < 0 || __mv_alive(p));   /* -1: mv_exec reads it */
	for (int i = 0; on && i < WMAX; i++) if (wins[i].owner == p && wins[i].shown) on = 0;
	if (!on && __mv_start_pid == p) __mv_start_pid = 0;
	return on;
}
static void cursor_pick(void)
{
	struct k_input *in = K_PUB->input;
	int t = drag >= 0 || rsz >= 0 ? -1 : grab >= 0 ? grab : hover;
	uint32_t shape = drag >= 0 ? MV_CURSOR_MOVE : rsz >= 0 ? edge_shape(rsz_e) : t >= 0 ? wins[t].cursor : MV_CURSOR_ARROW;
	if (shape == MV_CURSOR_ARROW && !(t >= 0 && wins[t].cimg)) {
		if (sys_want && (uint32_t)(SYS_US - sys_want_us) > 300000u) shape = MV_CURSOR_WAIT;   /* О29: the menu waits */
		else if (starting()) shape = CURSOR_START;
	}
	if (t < 0 && drag < 0 && rsz < 0 && !mopen && !dk_on) {   /* О4.7: over a frame's edge, the size shape */
		int z;
		if (hit(cx, cy, &z) >= 0 && (z & Z_EDGE)) shape = edge_shape(z & 15);
	}
	__mv_wm_shape = shape;
	if (!cur_surf || __mv_wm_no_cursor || (shape >= CURSOR_N && !(t >= 0 && wins[t].cimg))
	    || (bootpic && !desk_on) || downpic) {  /* no pointer on the boot screen (О8), on the last one (О28) */
		in->cur = 0;
		cur_rec = -1;
		return;
	}
	int r;
	if (t >= 0 && wins[t].cimg) {   /* a record of its own; a published one is never rewritten */
		struct mv_surface_info si = { sizeof si };
		mv_surface_info(wins[t].cimg, &si);
		const struct k_cursor *o = cur_rec >= 0 ? &in->ctab[cur_rec] : 0;
		if (o && cur_rec >= CURSOR_N && o->base == si.vram && o->hx == wins[t].chx && o->hy == wins[t].chy) r = cur_rec;
		else {
			r = cur_next;
			if (r == cur_rec) r = r + 1 < K_CUR_N ? r + 1 : CURSOR_N;
			cur_next = r + 1 < K_CUR_N ? r + 1 : CURSOR_N;
			in->ctab[r] = (struct k_cursor){ si.vram, wins[t].chx, wins[t].chy };
		}
	} else r = (int)shape;
	cur_rec = r;
	in->cur = 0x80000000u | (uint32_t)r;
}

static void cursor_init(void)
{
	struct k_input *in = K_PUB->input;
	cur_surf = mv_surface_new(32, 32 * CURSOR_N, MV_FMT_ARGB4444, 0);
	if (!cur_surf) return;
	mv_put(cur_surf, 0, 0, cursor_img, 32, 32 * CURSOR_N, 64, MV_FMT_ARGB4444);
	struct mv_surface_info si = { sizeof si };
	mv_surface_info(cur_surf, &si);
	for (int k = 0; k < CURSOR_N; k++)
		in->ctab[k] = (struct k_cursor){ si.vram + (uint32_t)k * 32 * si.stride, cursor_hot[k][0], cursor_hot[k][1] };
	in->pos = (uint32_t)cx << 16 | (uint32_t)cy;
	in->screen = (uint32_t)SW << 16 | SH;   /* the pointer moves from here on */
}

static int sprite_surface(const void *p, uint32_t *base)   /* an ARGB4444 32 x 32 surface (in the caller's task) */
{
	struct mv_surface_info si = { sizeof si };
	mv_surface_info((mv_surface_t *)p, &si);
	if (si.format != MV_FMT_ARGB4444 || si.w != 32 || si.h != 32 || si.stride != 64) return 0;
	*base = si.vram;
	return 1;
}

static int32_t serve_sprite(const struct wm_req *q, mv_tid_t proc)
{
	int id = (int)q->a;
	if (q->m.type == WM_SPR_GET) {
		for (int k = 1; k < 4; k++) if (!spr_owner[k]) { spr_owner[k] = proc; return k; }
		return MV_EBUSY;
	}
	if (id < 1 || id > 3 || spr_owner[id] != proc) return MV_EINVAL;
	volatile hw_spr_t *v = &VID_SPR[id];
	if (q->m.type == WM_SPR_FREE) { spr_owner[id] = 0; v->ctrl = 0; return 0; }
	if (q->d) { v->base = (uint32_t)q->p; v->x = (int16_t)q->b; v->y = (int16_t)q->c; v->ctrl = 1; }   /* p: the base the slot found */
	else v->ctrl = 0;
	return 0;
}

static void input(void)
{
	struct k_input *r = K_PUB->input;
	while (r->tail != r->head) {
		struct k_input_ev e = r->ev[r->tail];
		r->tail = (uint16_t)((r->tail + 1) % K_INPUT_N);
		uint64_t now = mv_time_us();
		in_ms = (uint32_t)((now - (uint32_t)((uint32_t)now - e.us)) / 1000) | 1;
		if (e.type == K_IN_JOY) {       /* О25: never keys; not while a menu is open */
			struct wev v = { .type = MV_EV_JOY, .mods = (uint16_t)mods, .key = e.buttons, .win = focus < 0 ? 0 : handle(focus), .ch = e.key };
			if (focus >= 0 && !mopen) push_ev(wins[focus].task, &v);
		} else if (e.type == K_IN_KEY) key_event(e.key);
		else mouse_event(&e);
	}
	in_ms = 0;
	repeat();
	dock_tick();
	dk_tick();
	deco_hot();
	tip_check();
	menu_tick();
	vol_check();
	cal_tick();
	upd_check();
	wx_check();
	cursor_pick();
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
	upd_port = mv_port_create(0);
	wx_port = mv_port_create(0);
	if (!port) return MV_ENOMEM;
	VID_BACKCOL = 0x203040;
	shadow_tables();
	desk[0] = mv_surface_new(SW, SH, MV_FMT_RGB565, 0);
	desk[1] = mv_surface_new(SW, SH, MV_FMT_RGB565, 0);
	if (!desk[0] || !desk[1]) return MV_ENOMEM;
	bootpic = __mv_surface_boot(SW, SH + BOOT_STRIP_H);   /* О8: the boot ROM's screen goes on, now as the desktop */
	if (bootpic) {
		mv_copy(desk[0], 0, 0, bootpic, &(mv_rect_t){ 0, 0, SW, SH });
		mv_copy(desk[1], 0, 0, bootpic, &(mv_rect_t){ 0, 0, SW, SH });
	} else {
		mv_fill(desk[0], 0, desk_bg);
		mv_fill(desk[1], 0, desk_bg);
	}
	mv_sync();
	__mv_wm_desk = desk[front];
	cursor_init();
	deco_glyphs = mv_surface_new(16, 48, MV_FMT_A4, 0);
	if (deco_glyphs) mv_put(deco_glyphs, 0, 0, deco_icon, 16, 48, 8, MV_FMT_A4);
	icon48 = mv_surface_new(DESK_WIN48_N, DESK_WIN48_N, MV_FMT_ARGB4444, 0);
	if (icon48) mv_put(icon48, 0, 0, desk_win48, DESK_WIN48_N, DESK_WIN48_N, DESK_WIN48_N * 2, MV_FMT_ARGB4444);
	menu_marks = mv_surface_new(16, 48, MV_FMT_A4, 0);
	if (menu_marks) mv_put(menu_marks, 0, 0, menu_mark, 16, 48, 8, MV_FMT_A4);
	update();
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
		l10n_check();
		text_later();
		if (sys_want && !sys_busy) {    /* О29: the programs read: the menu put off */
			sys_want = 0;
			if (desk_on) sys_open_as(1);
		}
		update();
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
					if (q.m.type == WM_APP_OPEN) {   /* checked by the slot: both shorter than 256 */
						strcpy(c.path, q.p);
						c.has_arg = q.out2 != 0;
						if (c.has_arg) strcpy(c.arg, q.out2);
					}
					c.has_r = q.m.type == WM_UPDATE && q.p;
					if (c.has_r) c.r = *(const mv_rect_t *)q.p;
					if (q.m.type == WM_GRAB) { c.has_r = q.out2 != 0; if (c.has_r) c.r = *(const mv_rect_t *)q.out2; }
					if (q.m.type == WM_APP_NAME) {   /* checked by the slot: shorter than 256 */
						c.has_arg = q.p != 0;
						if (c.has_arg) strcpy(c.arg, q.p);
					}
				} else r = 0;
			}
			mv_permit();
			if (!r) { if (t) continue; break; }
			reap();
			input();
			int32_t res = (q.m.type == WM_OPEN && !q.p) ? MV_EINVAL : serve(&q, &c, proc, t);
			if (!quit) update();     /* the registers and the desktop as the answer says */
			answer(r, t, res);
			if (quit) break;
		}
	}
	mv_forbid();
	wm_port = 0;
	K_PUB->input_task = 0;
	mv_permit();
	K_PUB->input->cur = 0;          /* VBL takes the cursor off; the pointer stays where it is */
	K_PUB->input->drag = 0;
	for (int k = 1; k < 4; k++) { spr_owner[k] = 0; VID_SPR[k].ctrl = 0; }
	if (!keep_screen) free_due(1);
	mv_port_delete(port);
	return 0;
}

/* ---------------------------------------------------------------- О28 (OS-API 96) mv_close_all */
/* Every program but the caller's is asked as its own close button asks. A program with a dialog open: the dialog first, its
 * window when the dialog has gone (while a dialog is open most programs lose the close of the window under it). A dialog that
 * comes after is the program's question; gone, and the program still there 2 s later: "Cancel". */
static mv_tid_t cl_by;                  /* who follows it, 0: nobody */
static uint32_t cl_old[WMAX], cl_sent[WMAX];    /* handles: the dialogs open at the start, the windows asked */
static struct { mv_tid_t p; uint64_t gone; uint8_t asked; } cl_p[WMAX];   /* the programs that asked; gone: since when without the question
                                        * and idle (waiting for events: not writing what the answer said), 0: not so */
uint32_t __mv_wm_refuse_us = 2000000;
static int cl_mine(int i, mv_tid_t by) { return wins[i].owner && wins[i].owner != by && (wins[i].shown || wins[i].mini); }
static int32_t cl_ask(mv_tid_t p)       /* what it is to be sent now; its MV_CLOSING_* */
{
	int dlg = 0, question = 0, busy = 0, k;
	for (int z = 0; z < nz; z++) {          /* the topmost first */
		int i = zorder[z];
		if (wins[i].owner != p || !cl_mine(i, cl_by) || !(wins[i].flags & MV_WIN_DIALOG)) continue;
		if (cl_old[i] != handle(i)) question = 1;
		else if (!dlg && cl_sent[i] != handle(i)) { cl_sent[i] = handle(i); push(i, MV_EV_CLOSE, 0, 0); }
		dlg = 1;
	}
	for (int i = 0; i < WMAX; i++) {
		if (wins[i].owner != p || !cl_mine(i, cl_by)) continue;
		struct evq *q = queue_of(wins[i].task, 0);
		busy |= !q || !q->waits || q->n;
		if (!dlg && cl_sent[i] != handle(i)) { cl_sent[i] = handle(i); push(i, MV_EV_CLOSE, 0, 0); }
	}
	for (k = 0; k < WMAX && cl_p[k].p != p; k++) ;
	if (k == WMAX) {
		if (!question) return MV_CLOSING_WAIT;
		for (k = 0; k < WMAX - 1 && cl_p[k].p; k++) ;
		cl_p[k].p = p;
	}
	uint64_t now = mv_time_us();
	if (question) { cl_p[k].gone = 0; return MV_CLOSING_ASKS; }
	if (busy) { cl_p[k].gone = 0; return MV_CLOSING_WAIT; }   /* saving, say: the answer was not No */
	if (!cl_p[k].gone) cl_p[k].gone = now;
	return now - cl_p[k].gone >= __mv_wm_refuse_us ? MV_CLOSING_REFUSED : MV_CLOSING_WAIT;
}
static int32_t close_all(const struct wm_req *q, mv_tid_t proc, mv_tid_t t)
{
	if (q->a == MV_CLOSE_STOP) { if (cl_by == proc) cl_by = 0; return 0; }
	if (q->a == MV_CLOSE_START) {
		cl_by = proc;
		memset(cl_sent, 0, sizeof cl_sent);
		memset(cl_p, 0, sizeof cl_p);
		for (int i = 0; i < WMAX; i++) cl_old[i] = wins[i].owner ? handle(i) : 0;
	} else if (q->a != MV_CLOSE_POLL || cl_by != proc) return MV_EINVAL;
	struct mv_closing c = { sizeof c, 0, MV_CLOSING_WAIT, "" };
	int32_t n = 0;
	for (int i = 0; i < WMAX; i++) {
		int seen = !cl_mine(i, proc);
		for (int k = 0; k < i && !seen; k++) seen = cl_mine(k, proc) && wins[k].owner == wins[i].owner;
		if (seen) continue;
		uint32_t st = (uint32_t)cl_ask(wins[i].owner);
		n++;
		if (c.proc && st <= c.state) continue;
		c.proc = wins[i].owner; c.state = st;
		const char *nm = wins[i].title;
		for (int k = 0; k < napps; k++) if (apps[k].proc == c.proc) nm = apps[k].name;
		strncpy(c.name, nm, sizeof c.name - 1);
		if (strlen(nm) >= sizeof c.name) {      /* cut: not inside a character */
			size_t l = sizeof c.name - 1;
			while (l && ((uint8_t)nm[l] & 0xC0) == 0x80) l--;
			c.name[l] = 0;
		}
	}
	if (q->out) {
		mv_forbid();
		if (__mv_alive(t)) {
			struct mv_closing *o = q->out;
			uint32_t s = o->size < sizeof c ? o->size : sizeof c;
			c.size = s;
			memcpy(o, &c, s);
		}
		mv_permit();
	}
	return n;
}
static int32_t call(struct wm_req *r, uint32_t type);
int32_t mv_close_all(uint32_t op, struct mv_closing *c)
{
	if (op > MV_CLOSE_STOP || (c && c->size < 12)) return MV_EINVAL;
	struct wm_req q = { .a = (int32_t)op, .out = c };
	return call(&q, WM_CLOSE_ALL);
}
static int32_t __mv_wm_down(int32_t on) { struct wm_req q = { .a = on }; return call(&q, WM_DOWN); }
extern int32_t (*__mv_down_screen)(int32_t on);   /* os/exec/proc.c */

int32_t __mv_wm_start(void)
{
	if (wm_port) return 0;
	struct mv_spawn sp = { sizeof sp, wm_main, 0, 8192, WM_PRI, { 3, 0, 0 }, "wm" };   /* a system process */
	mv_tid_t t = mv_task_spawn(&sp);
	if (t < 0) return t;
	while (!wm_port && __mv_alive(t)) mv_sleep_us(1000);
	if (wm_port) __mv_down_screen = __mv_wm_down;
	if (wm_port) __mv_locale_load();        /* О6.3: the keymaps' files, locale.cfg (in the caller's task: dos calls) */
	return wm_port ? 0 : MV_ENOMEM;
}

/* ---------------------------------------------------------------- Б1.7 the screen as shown (OS-API 73) */
/* mv_screen_grab: there is no picture of the screen in memory (the compositor mixes the layers as it sends
 * them), so the server draws one as it bakes the desktop: the desktop drawn (the bar, the Dock), the windows
 * bottom first with their shadows (the hardware's strength; shadows stack, as baked), the menu layer, the
 * pointer if asked; a window of the caller is left out (its program hides nothing to take a picture). An
 * opaque RGB565 window is copied, an opaque ARGB4444 one blended (the blitter's BLEND = the hardware's mix);
 * another alpha mixed by the CPU a row at a time through SRAM (two surfaces may be in different banks);
 * CLUT8 (wm keeps no palette yet) grey by its index. Sprites 1 .. 3 (full-screen programs) are not drawn. */
static void grab_mix(mv_surface_t *g, const struct win *w, mv_surface_t *src, int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
	static uint16_t drow[SW], srow[SW];
	uint32_t a = w->alpha + (w->alpha >> 7);   /* A(ALPHA), 0 .. 256 */
	for (int32_t y = y0; y < y1; y++) {
		int32_t n = x1 - x0;
		mv_get(g, &(mv_rect_t){ (int16_t)x0, (int16_t)y, (int16_t)n, 1 }, drow, SW * 2);
		mv_get(src, &(mv_rect_t){ (int16_t)(x0 - w->x), (int16_t)(y - w->y), (int16_t)n, 1 }, srow, SW * 2);
		const uint8_t *s8 = (const uint8_t *)srow;
		for (int32_t i = 0; i < n; i++) {
			uint32_t d = drow[i], sr, sg, sb, al = a;
			if (w->format == MV_FMT_CLUT8) { sr = sg = sb = s8[i]; }
			else if (w->format == MV_FMT_ARGB4444) {
				uint32_t v = srow[i];
				sr = (v >> 8 & 15) * 17; sg = (v >> 4 & 15) * 17; sb = (v & 15) * 17;
				al = (a * ((v >> 12) * 17)) >> 8;
				al += al >> 7;
			} else {
				uint32_t v = srow[i];
				sr = (v >> 11) << 3 | (v >> 13); sg = (v >> 5 & 63) << 2 | (v >> 9 & 3); sb = (v & 31) << 3 | (v >> 2 & 7);
			}
			uint32_t dr = (d >> 11) << 3 | (d >> 13), dg = (d >> 5 & 63) << 2 | (d >> 9 & 3), db = (d & 31) << 3 | (d >> 2 & 7);
			dr = (sr * al + dr * (256 - al)) >> 8; dg = (sg * al + dg * (256 - al)) >> 8; db = (sb * al + db * (256 - al)) >> 8;
			drow[i] = (uint16_t)((dr >> 3) << 11 | (dg >> 2) << 5 | db >> 3);
		}
		mv_put(g, x0, y, drow, (uint32_t)n, 1, SW * 2, MV_FMT_RGB565);
	}
}
static void grab_win(mv_surface_t *g, const struct win *w, mv_surface_t *src, const struct brect *r)
{
	if (w->flags & MV_WIN_SHADOW) bake_shadow(g, w, r);
	int32_t x0 = w->x > r->x0 ? w->x : r->x0, y0 = w->y > r->y0 ? w->y : r->y0;
	int32_t x1 = w->x + w->w < r->x1 ? w->x + w->w : r->x1, y1 = w->y + w->h < r->y1 ? w->y + w->h : r->y1;
	if (x1 <= x0 || y1 <= y0) return;
	mv_rect_t from = { (int16_t)(x0 - w->x), (int16_t)(y0 - w->y), (int16_t)(x1 - x0), (int16_t)(y1 - y0) };
	if (w->alpha >= 255 && w->format == MV_FMT_RGB565) mv_copy(g, x0, y0, src, &from);
	else if (w->alpha >= 255 && w->format == MV_FMT_ARGB4444) mv_blend(g, x0, y0, src, &from);
	else grab_mix(g, w, src, x0, y0, x1, y1);
}
uint32_t __mv_wm_grab_us;               /* the last mv_screen_grab (the tests) */
static int32_t grab_screen(const struct wm_req *q, const struct copy *c, mv_tid_t proc, mv_tid_t t)
{
	struct mv_surface_info di = { sizeof di };
	mv_surface_t *d = (mv_surface_t *)q->p;
	if (!d || mv_surface_info(d, &di) || di.format != MV_FMT_RGB565) return MV_EINVAL;
	mv_rect_t rr = c->has_r ? c->r : (mv_rect_t){ 0, 0, SW, SH };
	struct brect r = { rr.x < 0 ? 0 : rr.x, rr.y < 0 ? 0 : rr.y, rr.x + rr.w > SW ? SW : rr.x + rr.w, rr.y + rr.h > SH ? SH : rr.y + rr.h };
	if (empty_r(&r)) return MV_EINVAL;
	uint32_t t0 = SYS_US;
	mv_surface_t *g = mv_surface_new(SW, SH, MV_FMT_RGB565, 0);
	if (!g) return MV_ENOMEM;
	mv_rect_t br = { (int16_t)r.x0, (int16_t)r.y0, (int16_t)(r.x1 - r.x0), (int16_t)(r.y1 - r.y0) };
	if (base) mv_copy(g, r.x0, r.y0, base, &br);
	else if (bootpic) mv_copy(g, r.x0, r.y0, bootpic, &br);
	else mv_fill(g, &br, desk_bg);
	for (int k = nz - 1; k >= 0; k--) {
		struct win *w = &wins[zorder[k]];
		if (w->shown && w->owner != proc) grab_win(g, w, w->surf, &r);
	}
	if (dsurf) {                    /* О27: the Dock over the windows */
		struct win m = { 0 };
		dock_at_now(&m.x, &m.y);
		m.w = dock_w; m.h = dock_h; m.alpha = 255; m.format = MV_FMT_ARGB4444;
		grab_win(g, &m, dsurf, &r);
	}
	if (msurf) {                    /* a menu, the tooltip, Alt+Tab */
		struct mv_surface_info mi = { sizeof mi };
		mv_surface_info(msurf, &mi);
		struct win m = { 0 };
		m.x = mx; m.y = my; m.w = mw; m.h = mh; m.alpha = 255; m.format = mi.format; m.flags = mshadow ? MV_WIN_SHADOW : 0;
		grab_win(g, &m, msurf, &r);
	}
	struct k_input *in = K_PUB->input;
	uint32_t cur = in->cur;
	if ((q->c & MV_GRAB_CURSOR) && (cur & 0x80000000u)) {
		int rec = (int)(cur & 15);
		const struct k_cursor *kc = &in->ctab[rec];
		mv_surface_t *cs = 0;
		int16_t row = 0;
		if (rec < CURSOR_N) { cs = cur_surf; row = (int16_t)(rec * 32); }
		else for (int i = 0; i < WMAX && !cs; i++) {
			struct mv_surface_info ci = { sizeof ci };
			if (wins[i].owner && wins[i].cimg && !mv_surface_info(wins[i].cimg, &ci) && ci.vram == kc->base) cs = wins[i].cimg;
		}
		if (cs) {
			int32_t px = (int32_t)(in->pos >> 16) - kc->hx, py = (int32_t)(in->pos & 0xFFFF) - kc->hy;
			struct win cw = { 0 };
			cw.x = px; cw.y = py - row; cw.w = 32; cw.h = 32 + row; cw.alpha = 255; cw.format = MV_FMT_ARGB4444;
			struct brect cr = r;            /* only the shape's own rows of the surface */
			if (cr.y0 < py) cr.y0 = py;
			if (cr.y1 > py + 32) cr.y1 = py + 32;
			if (!empty_r(&cr)) grab_win(g, &cw, cs, &cr);
		}
	}
	int alive;
	mv_forbid();
	alive = __mv_alive(t);
	mv_permit();
	if (alive) mv_copy(d, q->a, q->b, g, &br);
	mv_sync();
	mv_surface_free(g);
	__mv_wm_grab_us = SYS_US - t0;
	return alive ? 0 : MV_EINVAL;
}
static int32_t serve_win_at(const struct wm_req *q, mv_tid_t proc, mv_tid_t t)
{
	for (int k = 0; k < nz; k++) {
		const struct win *w = &wins[zorder[k]];
		if (!w->shown || w->owner == proc) continue;
		if (q->a < w->x || q->a >= w->x + w->w || q->b < w->y || q->b >= w->y + w->h) continue;
		char nm[WM_NAME];
		app_name(w->owner, nm, sizeof nm);
		mv_rect_t o = { (int16_t)w->x, (int16_t)w->y, (int16_t)w->w, (int16_t)w->h };
		uint32_t n = (uint32_t)q->c;
		mv_forbid();
		if (__mv_alive(t)) {
			if (q->out) *(mv_rect_t *)q->out = o;
			if (q->out2 && n) { strncpy(q->out2, nm, n - 1); ((char *)q->out2)[n - 1] = 0; }
		}
		mv_permit();
		return 0;
	}
	return MV_ENOENT;
}
/* PrtSc: the whole screen, Alt+PrtSc: the focused window, Shift+PrtSc: an area - the screenshot program does it
 * (started, or told by MV_EV_OPEN when running); 0: not taken (no program, other modifiers) */
static int shot_key(void)
{
	static const char prog[] = "/disk/Programs/Screenshot.mvx";
	uint32_t m = mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_SHIFT | MV_MOD_GUI);
	char a[48];
	if (!m) strcpy(a, "screen");
	else if (m == MV_MOD_SHIFT) strcpy(a, "area");
	else if (m == MV_MOD_ALT && focus >= 0 && wins[focus].shown) {
		const struct win *w = &wins[focus];
		char pp[48];
		if (mv_proc_path(w->owner, pp, sizeof pp) >= 0 && path_eq(pp, prog)) {
			strcpy(a, "window");        /* its own window in focus: hidden while it takes, so the window is picked */
			goto open;
		}
		char *p = a;
		strcpy(p, "window");
		int32_t v[4] = { w->x, w->y, w->w, w->h };
		for (int i = 0; i < 4; i++) {   /* " x y w h" */
			p += strlen(p);
			int32_t x = v[i];
			*p++ = ' ';
			if (x < 0) { *p++ = '-'; x = -x; }
			char t[12]; int n = 0;
			do { t[n++] = (char)('0' + x % 10); x /= 10; } while (x);
			while (n) *p++ = t[--n];
			*p = 0;
		}
	}
	else return 0;
open:
	if (!sys_have(prog)) return 0;
	app_open(prog, a);
	return 1;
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
mv_err_t __mv_wm_desktop(int32_t on) { struct wm_req r = { .a = on }; return call(&r, WM_DESK); }
mv_err_t __mv_wm_boot(int32_t step) { struct wm_req r = { .a = step }; return call(&r, WM_BOOT); }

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
void mv_win_update(mv_win_t *w, const mv_rect_t *rc) { struct wm_req r = { .win = (uint32_t)w, .p = rc }; call(&r, WM_UPDATE); }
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
	struct mv_event x;
	mv_forbid();
	struct evq *q = queue_of(self, 0);
	if (!q || q->task != self || !q->n) { mv_permit(); return 0; }
	w = q->ev[q->head];
	memset(&x, 0, sizeof x);
	if (w.text) {
		memcpy(x.text, qtext[w.text - 1].s, sizeof x.text);
		if (pop) qtext[w.text - 1].task = 0;
	}
	if (pop) {
		q->head = (uint8_t)((q->head + 1) % QLEN);
		q->n--;
		if (q->n) mv_signal(self, MV_SIG_WINDOW);
	}
	mv_permit();
	uint32_t n = e->size < sizeof x ? e->size : sizeof x;
	x.size = n; x.type = w.type; x.win = (mv_win_t *)w.win; x.time_ms = w.time_ms; x.mods = w.mods;
	x.x = w.x; x.y = w.y; x.dx = w.dx; x.dy = w.dy; x.w = w.w; x.h = w.h; x.key = w.key; x.ch = w.ch;
	x.button = w.button; x.buttons = w.buttons;
	if (w.type == MV_EV_MENU) { x.key = w.ch; x.ch = 0; }   /* the item's id */
	if (w.type == MV_EV_JOY) { x.buttons = w.ch; x.ch = 0; }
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
		struct evq *q = queue_of(mv_task_self(), 0);   /* О28: idle, for mv_close_all */
		if (q) q->waits = 1;
		uint32_t got = mv_wait(MV_SIG_WINDOW | MV_SIG_BREAK, left);
		if (q) q->waits = 0;
		if (got & MV_SIG_BREAK) return MV_EINTR;
	}
}
int32_t mv_event_peek(struct mv_event *e) { if (!e || e->size < 8) return MV_EINVAL; return take(e, 0); }
uint32_t mv_key_down(uint32_t key) { return key < 256 && (keys[key >> 3] >> (key & 7) & 1); }
uint32_t mv_mods(void) { return mods; }
uint32_t mv_joy(uint32_t port)          /* the registers themselves: right even if an event was lost */
{
	if (port < 2) return FEAT(FEAT_JOY) ? JOY_REG(port) & 0x1FFFu : 0;
	return port == MV_JOY_PANEL && FEAT(FEAT_BTN) ? BTN_REG & 0x3Fu : 0;
}
mv_err_t mv_matrix(const uint8_t *px, uint32_t bright)
{
	if (!FEAT(FEAT_MATRIX)) return MV_ENOSYS;
	if (bright > 16) return MV_EINVAL;
	mv_tid_t me = K_PUB->cur->process;
	mv_forbid();
	if (mtx_owner && mtx_owner != me && __mv_alive(mtx_owner)) { mv_permit(); return MV_EBUSY; }
	if (!px) {
		if (mtx_owner) LINK_MTX_CTL = 9;        /* dark, the level meter */
		mtx_owner = 0;
		mv_permit();
		return 0;
	}
	mtx_owner = me;
	for (int half = 0; half < 2; half++) for (int y = 0; y < 8; y++) {
		const uint8_t *p = px + 16 * y + 8 * half;
		uint32_t r = 0, g = 0;
		for (int x = 0; x < 8; x++) {
			if (p[x] == MV_LED_RED || p[x] == MV_LED_YELLOW) r |= 1u << x;
			if (p[x] == MV_LED_GREEN || p[x] == MV_LED_YELLOW) g |= 1u << x;
		}
		LINK_MTX_ROW = (uint16_t)((uint32_t)(half * 16 + y) << 8 | r);
		LINK_MTX_ROW = (uint16_t)((uint32_t)(half * 16 + 8 + y) << 8 | g);
	}
	LINK_MTX_CTL = (uint16_t)(2 | (bright ? 4 | (bright - 1) << 4 : 0));
	mv_permit();
	return 0;
}
mv_err_t mv_win_cursor(mv_win_t *w, uint32_t shape) { struct wm_req r = { .win = (uint32_t)w, .a = (int32_t)shape }; return call(&r, WM_CURSOR); }
mv_err_t mv_win_cursor_image(mv_win_t *w, mv_surface_t *s, int32_t hx, int32_t hy)
{
	/* the surface is read here, in the caller's task: a bad one is the caller's fault, not the server's */
	uint32_t base;
	if (!s) { struct wm_req r = { .win = (uint32_t)w }; return call(&r, WM_CURSOR_IMG); }
	if (!sprite_surface(s, &base)) return MV_EINVAL;
	uint16_t *px = mv_alloc(32 * 32 * 2, 0);
	if (!px) return MV_ENOMEM;
	mv_err_t e = mv_get(s, &(mv_rect_t){ 0, 0, 32, 32 }, px, 64);
	if (!e) { struct wm_req r = { .win = (uint32_t)w, .a = hx, .b = hy, .p = px }; e = call(&r, WM_CURSOR_IMG); }
	mv_free(px);
	return e;
}
mv_err_t mv_screen_mode(uint32_t w, uint32_t h) { (void)w; (void)h; return MV_ENOSYS; }
int32_t mv_sprite_get(void) { struct wm_req r = { 0 }; return call(&r, WM_SPR_GET); }
void mv_sprite_free(int32_t id) { struct wm_req r = { .a = id }; call(&r, WM_SPR_FREE); }
mv_err_t mv_sprite_set(int32_t id, mv_surface_t *s, int32_t x, int32_t y, int32_t show)
{
	uint32_t base = 0;
	if (show && (!s || !sprite_surface(s, &base))) return MV_EINVAL;
	struct wm_req r = { .a = id, .b = x, .c = y, .d = show, .p = (const void *)base };
	return call(&r, WM_SPR_SET);
}
mv_err_t mv_clip_put(const char *type, const void *data, uint32_t bytes)
{
	if (!type || !*type || strlen(type) > CLIP_TYPE - 1 || (bytes && !data) || bytes > CLIP_MAX) return MV_EINVAL;
	struct wm_req r = { .a = (int32_t)bytes, .p = data, .out2 = (void *)type };
	return call(&r, WM_CLIP_PUT);
}
int32_t mv_clip_get(const char *type, void *buf, uint32_t size)
{
	if (!type || (size && !buf)) return MV_EINVAL;
	struct wm_req r = { .b = (int32_t)size, .out = buf, .out2 = (void *)type };
	return call(&r, WM_CLIP_GET);
}
mv_err_t mv_win_menu(mv_win_t *w, const struct mv_menu_item *items, uint32_t n)
{
	struct mitem o[MV_MENU_ITEMS];
	if (!items) n = 0;
	int32_t e = menu_pack(items, n, o, 0);
	if (e) return e;
	struct wm_req r = { .win = (uint32_t)w, .a = (int32_t)n, .p = o };
	return call(&r, WM_MENU);
}
mv_err_t mv_win_opens(mv_win_t *w, int32_t on) { struct wm_req r = { .win = (uint32_t)w, .a = on != 0 }; return call(&r, WM_OPENS); }
int32_t mv_app_open(const char *path, const char *arg)
{
	if (!path || path[0] != '/' || strlen(path) > 255 || (arg && strlen(arg) > 255)) return MV_EINVAL;
	struct wm_req r = { .p = path, .out2 = (void *)arg };
	int32_t t = call(&r, WM_APP_OPEN);
	if (t) return t;                /* sent to its window, or an error */
	const char *av[3] = { path, arg, 0 };
	struct mv_exec x = { sizeof x, path, av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
mv_err_t mv_win_menu_state(mv_win_t *w, uint32_t id, uint32_t flags) { struct wm_req r = { .win = (uint32_t)w, .a = (int32_t)id, .b = (int32_t)flags }; return call(&r, WM_MENU_STATE); }
mv_err_t mv_menu_popup(mv_win_t *w, const struct mv_menu_item *items, uint32_t n, int32_t x, int32_t y)
{
	struct mitem o[MV_MENU_ITEMS];
	int32_t e = menu_pack(items, n, o, 1);
	if (e) return e;
	struct wm_req r = { .win = (uint32_t)w, .a = (int32_t)n, .c = x, .d = y, .p = o };
	return call(&r, WM_POPUP);
}
mv_err_t mv_screen_grab(mv_surface_t *dst, int32_t x, int32_t y, const mv_rect_t *r, uint32_t flags)
{
	if (!dst) return MV_EINVAL;
	struct wm_req q = { .p = dst, .a = x, .b = y, .c = (int32_t)flags, .out2 = (void *)r };
	return call(&q, WM_GRAB);
}
mv_err_t mv_app_name(const char *name)
{
	if (name && strlen(name) > 255) return MV_EINVAL;
	struct wm_req r = { .p = name };
	return call(&r, WM_APP_NAME);
}
/* О27: ui's: the look for the calling program: bit 0 dark, bit 1 small; 0 for one that never called mv_look */
uint32_t __mv_wm_look(void)
{
	return K_PUB->tasks[K_PUB->cur->process & 0xFF].flags & K_TF_LOOK ? look.dark | look.small << 1 : 0;
}
mv_err_t mv_look(struct mv_look *l)     /* О27: no request: the server's words, read whole under forbid */
{
	if (!l || l->size < 8) return MV_EINVAL;
	uint32_t n = l->size < sizeof look ? l->size : sizeof look;
	mv_forbid();
	K_PUB->tasks[K_PUB->cur->process & 0xFF].flags |= K_TF_LOOK;
	memcpy(l, &look, n);
	l->size = n;
	mv_permit();
	return 0;
}
mv_err_t mv_look_set(const struct mv_look *l)
{
	if (!l || l->size < sizeof look || l->dark > 1 || l->small > 1 || l->dock > MV_DOCK_RIGHT || l->hide > 1) return MV_EINVAL;
	struct wm_req q = { .a = (int32_t)(l->dark | l->small << 8), .b = (int32_t)(l->dock | l->hide << 8) };
	return call(&q, WM_LOOK);
}
mv_err_t mv_win_fullscreen(mv_win_t *w, int32_t on) { struct wm_req r = { .win = (uint32_t)w, .a = on != 0 }; return call(&r, WM_FULL); }
mv_err_t mv_win_at(int32_t x, int32_t y, mv_rect_t *outer, char *name, uint32_t size)
{
	struct wm_req q = { .a = x, .b = y, .c = (int32_t)size, .out = outer, .out2 = name };
	return call(&q, WM_WIN_AT);
}
