/* О42 (sketch o42-dockmove.png; OS-API 100): the Dock's icons moved. Included by wm.c after the pins.
 * The left button on an item: released there - a click (О4.7, now on the release); moved DK_NEAR pixels - the icon is
 * lifted: on layer 0, carried by the vertical blanking as a dragged window (write_regs), its cell free, the others make
 * room. Released over the Dock: there, in dock.cfg too; a program not pinned is pinned by it. Carried off, a pinned one
 * is unpinned ("Remove from Dock" beside it). Esc: nothing changes. The trash stays. */
#define DK_NEAR 5
#define DK_OUT 32                       /* so far off the Dock: carried off */
static char dk_path[48];                /* its program's file, "": not known */
static mv_tid_t dk_proc;
static int dk_pinned, dk_can;           /* it may be moved: not a second copy of a pinned program, room for a pin, dock.cfg may be written */
static int32_t dk_px, dk_py, dk_gx, dk_gy, dk_n, dk_tw;   /* the press; the pointer in the icon; the icon's size; the tip's width */
static int dk_side;                     /* the tip: 0 none, 1 at the right, -1 at the left */

static int pins_shown(void) { int n = 0; while (n < napps && apps[n].pin >= 0) n++; return n; }
/* the pin of that path put before the pin next ("": after the last one shown; the missing files stay where they are), a new one
 * made; next 0: taken out. 1: done */
static int pin_place(const char *path, const char *next)
{
	static struct pin t;
	int i = pin_find(path), j = -1;
	if (i < 0) {
		if (!next || npins >= PIN_MAX || strlen(path) >= sizeof t.path) return 0;
		memset(&t, 0, sizeof t);
		strcpy(t.path, path);
		pin_read(&t);
	} else {
		t = pins[i];
		npins--;
		memmove(&pins[i], &pins[i + 1], sizeof pins[0] * (size_t)(npins - i));
	}
	dock_gen++;
	if (!next) { if (t.ic) free_later(t.ic); return 1; }
	if (*next) j = pin_find(next);
	if (j < 0) for (j = npins; j > 0 && !pins[j - 1].present; j--) ;
	memmove(&pins[j + 1], &pins[j], sizeof pins[0] * (size_t)(npins - j));
	pins[j] = t;
	npins++;
	return 1;
}
static void pin_move(const char *path, const char *next)   /* on the screen first, then in dock.cfg, read again: the user's other pins kept */
{
	if (!pins_ok || !pin_place(path, next)) return;
	dock_dirty = 1;
	update();
	uint32_t t0 = SYS_US;
	pins_keep = 1;
	pins_load();
	pins_keep = 0;
	if (pins_ok && pin_place(path, next)) pins_save();
	dock_update();
	dock_dirty = 1;
	__mv_wm_pin_us = SYS_US - t0;
}

static void dock_end(void)              /* nothing carried, nothing pressed */
{
	if (dk_surf) free_later(dk_surf);
	dk_surf = 0;
	if (dk_on) dock_dirty = 1;
	dk_on = dk_off = dk_an = 0;
	dk_item = -1;
}
static void dock_cancel(void) { if (dk_item >= 0) dock_end(); }

/* what is carried: the icon, at a side of it the tip; 0: no memory (as it was) */
static int dk_make(int side)
{
	struct dicon d = { .n = dk_n };
	static uint16_t ic[24 * 24];
	int32_t w = dk_n, h = dk_n, ix = 0, iy = 0, tw = 0;
	mv_surface_t *t = 0;
	uint16_t *p = 0;
	if (side && (t = tip_new(T(29, "Remove from Dock"), &tw)) != 0) {
		p = mv_alloc((uint32_t)tw * 20 * 2, 0);
		if (p) { w += 6 + tw; h += 14; iy = 14; if (side < 0) ix = 6 + tw; }
	}
	mv_surface_t *s = mv_surface_new((uint32_t)w, (uint32_t)h, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (s) {
		icon_of(dk_item, &d);
		mv_get(d.s, &(mv_rect_t){ 0, (int16_t)d.row, (int16_t)dk_n, (int16_t)dk_n }, ic, (uint32_t)dk_n * 2);
		mv_put(s, ix, iy, ic, (uint32_t)dk_n, (uint32_t)dk_n, (uint32_t)dk_n * 2, MV_FMT_ARGB4444);
		if (p) {                /* the blitter writes texts into RGB565 only: made there, turned here */
			mv_get(t, &(mv_rect_t){ 0, 0, (int16_t)tw, 20 }, p, (uint32_t)tw * 2);
			for (int32_t k = 0; k < tw * 20; k++) { uint16_t v = p[k]; p[k] = (uint16_t)(0xF000 | (v >> 4 & 0xF00) | (v >> 3 & 0xF0) | (v >> 1 & 0xF)); }
			mv_put(s, side < 0 ? 0 : dk_n + 6, 0, p, (uint32_t)tw, 20, (uint32_t)tw * 2, MV_FMT_ARGB4444);
		}
		if (dk_surf) free_later(dk_surf);
		dk_surf = s;
		dk_w = w; dk_h = h;
		dk_ox = ix + dk_gx; dk_oy = iy + dk_gy;
		dk_side = side;
		if (tw) dk_tw = tw;
	}
	if (p) mv_free(p);
	if (t) mv_surface_free(t);
	return s != 0;
}

static void dk_go(int slot, int off)    /* another free cell, or none: the others slide there from where they are now */
{
	if (slot == dk_slot && off == dk_off) return;
	int32_t o = DOCK_SIDE ? dock_y0 : dock_x0;
	int16_t f[WMAX + PIN_MAX];
	for (int a = 0; a < WMAX + PIN_MAX; a++) f[a] = -1;
	for (int k = 0; k < dock_n - 1; k++) {
		int a = dk_app(k);
		if (a >= 0 && a < napps) f[a] = (int16_t)(o + dk_at(a, DOCK_M + dock_p * k));
	}
	memcpy(dk_from, f, sizeof f);
	dk_slot = slot; dk_off = off;
	dk_an = 1; dk_el = 0; dk_t0 = SYS_US;
	dock_dirty = 1;
}
static void dk_follow(void)             /* the carried icon's middle: which cell, or off the Dock */
{
	int32_t x = cx - dk_gx + dk_n / 2, y = cy - dk_gy + dk_n / 2;
	int out = x < dock_x0 - DK_OUT || x >= dock_x0 + dock_w + DK_OUT || y < dock_y0 - DK_OUT || y >= dock_y0 + dock_h + DK_OUT;
	int np = pins_shown(), slot = dk_item, off = 0;
	if (dk_can && out) off = dk_pinned;
	else if (dk_can) {
		int32_t t = (DOCK_SIDE ? y - dock_y0 : x - dock_x0) - DOCK_M;
		int k = t < 0 ? 0 : (int)(t / dock_p);
		if (dk_pinned) slot = k < np ? k : np - 1;
		else if (k < np || (k == np && dk_item > np)) slot = k;   /* among the pinned, or right after them */
	}
	if (slot > dock_n - 2 && !off) slot = dk_item;
	dk_go(off ? dk_item : slot, off);
	int side = !off ? 0 : cx - dk_gx + dk_n + 6 + dk_tw > SW ? -1 : 1;
	if (side != dk_side) dk_make(side);
}
static void dock_press(int it)
{
	if (it < 0) return;
	dk_item = it; dk_px = cx; dk_py = cy;
	if (it >= napps) return;
	const struct dapp *a = &apps[it];
	dk_proc = a->proc; dk_pinned = a->pin >= 0; dk_path[0] = 0;
	if (dk_pinned) memcpy(dk_path, pins[a->pin].path, sizeof dk_path);
	else if (mv_proc_path(a->proc, dk_path, sizeof dk_path) < 0 || dk_path[0] != '/') dk_path[0] = 0;
	dk_can = pins_ok && dk_path[0] && (dk_pinned || (npins < PIN_MAX && pin_find(dk_path) < 0));
}
static void dock_drag(void)             /* the pointer moved, the button down */
{
	if (!dk_on) {
		int32_t dx = cx - dk_px, dy = cy - dk_py;
		if (dk_item >= napps || (dx < DK_NEAR && dx > -DK_NEAR && dy < DK_NEAR && dy > -DK_NEAR)) return;
		struct dicon d;
		int32_t x, y;
		dock_at_now(&x, &y);
		if (!dock_icon(dk_item, x, y, &d)) return;
		dk_n = d.n;
		dk_gx = dk_px - d.x; dk_gy = dk_py - d.y;
		dk_gx = dk_gx < 0 ? 0 : dk_gx >= dk_n ? dk_n - 1 : dk_gx;
		dk_gy = dk_gy < 0 ? 0 : dk_gy >= dk_n ? dk_n - 1 : dk_gy;
		dk_tw = 0;
		if (!dk_make(0)) { dock_end(); return; }
		if (tip_on) layer0_off();
		K_PUB->input->dlim = 0;
		dk_slot = dk_item; dk_off = dk_an = 0;
		dk_on = 1;
		dock_dirty = 1;
	}
	dk_follow();
}
static void dock_release(void)
{
	int it = dk_item;
	if (!dk_on) {
		dock_end();
		if (it < napps || dock_at(cx, cy) == it) dock_click(it);
		return;
	}
	int off = dk_off, moved = dk_slot != it, a = dk_app(dk_slot + 1);
	char next[48] = "";
	if (a >= 0 && a < napps && apps[a].pin >= 0) memcpy(next, pins[apps[a].pin].path, sizeof next);
	dock_end();
	if (off || moved) pin_move(dk_path, off ? 0 : next);
}
static void dk_find(void)               /* the Dock's programs changed meanwhile: where is it now; gone - nothing carried */
{
	if (dk_item < 0 || dk_item >= 200) return;
	int k = 0;
	while (k < napps && !(dk_pinned ? apps[k].pin >= 0 && path_eq(pins[apps[k].pin].path, dk_path) : apps[k].proc == dk_proc && apps[k].pin < 0)) k++;
	if (k == napps) { dock_end(); return; }
	dk_item = k;
	if (!dk_on) return;
	dk_slot = k; dk_off = dk_an = 0;
	dock_layout();
	dk_follow();
	dk_an = 0;                      /* the cells are others: no slide */
}
static void dk_tick(void)               /* the slide's next step */
{
	if (!dk_an) return;
	dk_el = SYS_US - dk_t0;
	if (dk_el >= DK_SLIDE_US) dk_an = 0;
	dock_dirty = 1;
}
/* the menu's rows: 1 back, 2 forward, 3 to the start */
static void dock_shift(int how)
{
	int k = 0, np = pins_shown();
	while (k < np && !path_eq(pins[apps[k].pin].path, dock_path)) k++;
	if (k == np || (how == 2 ? k == np - 1 : k == 0)) return;
	int b = how == 1 ? k - 1 : how == 2 ? k + 2 : 0;
	char next[48] = "";
	if (b < np) memcpy(next, pins[apps[b].pin].path, sizeof next);
	pin_move(dock_path, next);
}
uint32_t __mv_wm_dock_drag(void) { return dk_on ? 1u | (uint32_t)dk_off << 1 | (uint32_t)dk_an << 2 | (uint32_t)dk_slot << 8 : 0; }   /* the tests */
