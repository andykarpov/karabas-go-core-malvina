/* Malvina Commander (О9.5): the line being edited and the dialogs (dlg.h). */
#include <string.h>
#include "dlg.h"
#include "keys.h"

/* ---------------------------------------------------------------- the line */
void le_set(struct le *l, const char *s, int all)
{
	size_t n = strlen(s);
	if (n >= LE_MAX) n = LE_MAX - 1;
	while (n && ((uint8_t)s[n] & 0xC0) == 0x80) n--;    /* not in the middle of a character */
	memcpy(l->s, s, n);
	l->s[n] = 0;
	l->n = l->c = (int)n;
	l->all = all && n;
}
static int prev_(const struct le *l, int i) { if (i > 0) i--; while (i > 0 && ((uint8_t)l->s[i] & 0xC0) == 0x80) i--; return i; }
static int next_(const struct le *l, int i) { if (i < l->n) i++; while (i < l->n && ((uint8_t)l->s[i] & 0xC0) == 0x80) i++; return i; }
static void cut(struct le *l, int a, int b) { memmove(l->s + a, l->s + b, (size_t)(l->n - b + 1)); l->n -= b - a; if (l->c > a) l->c = l->c >= b ? l->c - (b - a) : a; }
int le_key(struct le *l, uint32_t k)
{
	uint32_t m = k & K_MODS, b = k & ~K_MODS;
	if (b < K_KEY && !(m & (K_CTRL | K_ALT))) {
		if (b < 0x20) return 0;
		char u[4];
		int n = b < 0x80 ? (u[0] = (char)b, 1) : b < 0x800 ? (u[0] = (char)(0xC0 | b >> 6), u[1] = (char)(0x80 | (b & 63)), 2)
		        : (u[0] = (char)(0xE0 | b >> 12), u[1] = (char)(0x80 | (b >> 6 & 63)), u[2] = (char)(0x80 | (b & 63)), 3);
		if (l->all) { l->n = l->c = 0; l->s[0] = 0; l->all = 0; }
		if (l->n + n >= LE_MAX) return 1;
		memmove(l->s + l->c + n, l->s + l->c, (size_t)(l->n - l->c + 1));
		memcpy(l->s + l->c, u, (size_t)n);
		l->n += n; l->c += n;
		return 1;
	}
	if (m) return 0;
	switch (b) {
	case K_LEFT: l->c = l->all ? 0 : prev_(l, l->c); break;
	case K_RIGHT: l->c = l->all ? l->n : next_(l, l->c); break;
	case K_HOME: l->c = 0; break;
	case K_END: l->c = l->n; break;
	case K_BS: if (l->all) cut(l, 0, l->n); else if (l->c) cut(l, prev_(l, l->c), l->c); break;
	case K_DEL: if (l->all) cut(l, 0, l->n); else if (l->c < l->n) cut(l, l->c, next_(l, l->c)); break;
	default: return 0;
	}
	l->all = 0;
	return 1;
}
int le_draw(struct scr *s, int x, int y, int w, const struct le *l, int fg, int bg)
{
	int cc = 0;                             /* the caret's character */
	for (int i = 0; i < l->c; i++) if (((uint8_t)l->s[i] & 0xC0) != 0x80) cc++;
	int from = cc > w - 1 ? cc - (w - 1) : 0, k = from;   /* scrolled: the caret in sight */
	const char *t = l->s;
	while (k > 0 && *t) { t++; while (((uint8_t)*t & 0xC0) == 0x80) t++; k--; }
	sc_fill(s, x, y, w, 1, ' ', fg, bg);
	if (l->all) sc_put(s, x, y, t, w, 15, 4, 0);  /* selected */
	else sc_put(s, x, y, t, w, fg, bg, 0);
	return x + cc - from;
}

/* ---------------------------------------------------------------- the dialog */
void dlg_init(struct dlg *d, const char *title, int w) { memset(d, 0, sizeof *d); d->title = title; d->w = w; }
static struct dlg_row *add(struct dlg *d, int kind, const char *t, int fg, int attr)
{
	if (d->nrows >= DLG_ROWS) return 0;
	struct dlg_row *r = &d->row[d->nrows++];
	r->kind = (uint8_t)kind; r->fg = (uint8_t)fg; r->attr = (uint8_t)attr;
	size_t n = strlen(t);
	if (n >= sizeof r->t) n = sizeof r->t - 1;
	memcpy(r->t, t, n);
	r->t[n] = 0;
	return r;
}
void dlg_text(struct dlg *d, const char *t, int fg, int attr) { add(d, DR_TEXT, t, fg, attr); }
struct le *dlg_in(struct dlg *d, int k) { return k ? &d->more[k - 1] : &d->in; }
static struct dlg_row *input(struct dlg *d, const char *label, const char *t, int all)
{
	struct dlg_row *r = d->ni < DLG_IN ? add(d, DR_INPUT, label, 0, 0) : 0;
	if (!r) return 0;
	r->k = (uint8_t)d->ni++;
	le_set(dlg_in(d, r->k), t, all);
	return r;
}
void dlg_input(struct dlg *d, const char *t, int all) { input(d, "", t, all); }
void dlg_field(struct dlg *d, const char *label, int lw, const char *t, int hide)
{
	struct dlg_row *r = input(d, label, t, 1);
	if (r) { r->lw = (uint8_t)lw; r->hide = (uint8_t)hide; }
}
void dlg_check(struct dlg *d, const char *t, int on) { if (add(d, DR_CHECK, t, 0, 0)) d->check = on; }
void dlg_bar(struct dlg *d) { add(d, DR_BAR, "", 4, 0); }
static int has(const struct dlg *d, int kind) { for (int i = 0; i < d->nrows; i++) if (d->row[i].kind == kind) return 1; return 0; }
static int stops0(const struct dlg *d) { return d->ni + has(d, DR_CHECK); }
void dlg_buttons(struct dlg *d, const char *a, const char *b, const char *c, int def)
{
	d->btn[0] = a; d->btn[1] = b; d->btn[2] = c;
	d->nb = c ? 3 : b ? 2 : a ? 1 : 0;
	d->def = def;
	d->focus = has(d, DR_INPUT) ? 0 : stops0(d) + def;   /* an input: typed into first */
}
int dlg_on_button(const struct dlg *d) { int b = d->focus - stops0(d); return b >= 0 && b < d->nb ? b : -1; }
int dlg_key(struct dlg *d, uint32_t k)
{
	uint32_t m = k & K_MODS, b = k & ~K_MODS;
	int s0 = stops0(d), n = s0 + d->nb, on = dlg_on_button(d);
	int in_input = d->focus < d->ni, in_check = !in_input && has(d, DR_CHECK) && d->focus == s0 - 1;
	if (b == K_ESC || (b == K_F10 && !m)) return DLG_CANCEL;
	if (b == K_TAB) { d->focus = (d->focus + (m & K_SHIFT ? n - 1 : 1)) % n; return DLG_GOING; }
	if (b == K_ENTER && !m) return on >= 0 ? on : d->def;
	if (in_input && !(d->ni > 1 && !m && (b == K_UP || b == K_DOWN))) { le_key(dlg_in(d, d->focus), k); return DLG_GOING; }
	if (in_check && !m && b == ' ') { d->check = !d->check; return DLG_GOING; }
	if (on >= 0 && !m) {
		if (b == ' ') return on;
		if (b == K_LEFT && on > 0) d->focus--;
		if (b == K_RIGHT && on < d->nb - 1) d->focus++;
	}
	if (!m && (b == K_UP || b == K_DOWN)) d->focus = (d->focus + (b == K_UP ? n - 1 : 1)) % n;
	return DLG_GOING;
}
static struct le dots(const struct le *l)       /* a password: a dot a character */
{
	static const char dot[] = "\xE2\x80\xA2";
	struct le o;
	memset(&o, 0, sizeof o);
	for (int i = 0; i < l->n && o.n + 4 < LE_MAX; i++) {
		if (((uint8_t)l->s[i] & 0xC0) == 0x80) continue;
		memcpy(o.s + o.n, dot, 4);
		if (i < l->c) o.c += 3;
		o.n += 3;
	}
	o.all = l->all;
	return o;
}
static void shade(struct scr *s, int x, int y)  /* the shadow: the cell kept, dimmed */
{
	if (x < 0 || y < 0 || x >= s->cols || y >= s->rows) return;
	s->cell[y][x].fg = 8; s->cell[y][x].bg = 0; s->cell[y][x].attr = 0;
}
void dlg_draw(struct scr *s, const struct dlg *d)
{
	int w = d->w > s->cols - 4 ? s->cols - 4 : d->w, h = d->nrows + 5;
	int x = (s->cols - w) / 2, y = (s->rows - h) / 2 - 1, s0 = stops0(d), cur = 0, cx = 0, cy = 0;
	if (y < 0) y = 0;
	sc_fill(s, x - 1, y, w + 2, h, ' ', 0, 7);
	sc_fill(s, x, y, 1, 1, 0x2554, 0, 7); sc_fill(s, x + 1, y, w - 2, 1, 0x2550, 0, 7); sc_fill(s, x + w - 1, y, 1, 1, 0x2557, 0, 7);
	sc_fill(s, x, y + 1, 1, h - 2, 0x2551, 0, 7); sc_fill(s, x + w - 1, y + 1, 1, h - 2, 0x2551, 0, 7);
	sc_fill(s, x, y + h - 1, 1, 1, 0x255A, 0, 7); sc_fill(s, x + 1, y + h - 1, w - 2, 1, 0x2550, 0, 7); sc_fill(s, x + w - 1, y + h - 1, 1, 1, 0x255D, 0, 7);
	if (d->title) {
		char t[96];
		int n = 0;
		t[n++] = ' ';
		for (const char *p = d->title; *p && n < (int)sizeof t - 2; ) t[n++] = *p++;
		t[n++] = ' '; t[n] = 0;
		int tw = sc_width(t);
		if (tw > w - 2) tw = w - 2;
		sc_put(s, x + (w - tw) / 2, y, t, tw, 0, 7, SC_BOLD);
	}
	for (int i = 0; i < d->nrows; i++) {
		const struct dlg_row *r = &d->row[i];
		int ry = y + 2 + i, rw = w - 6;
		switch (r->kind) {
		case DR_TEXT: sc_put(s, x + 3, ry, r->t, rw, r->fg, 7, r->attr); break;
		case DR_INPUT:
		{
			const struct le *l = r->k ? &d->more[r->k - 1] : &d->in;
			struct le h, u = *l;
			if (d->focus != r->k) u.all = 0;        /* "all of it" is seen where the caret is */
			if (r->hide) { h = dots(&u); u = h; }
			if (r->lw) sc_put(s, x + 3, ry, r->t, r->lw, 0, 7, 0);
			int c = le_draw(s, x + 3 + r->lw, ry, rw - r->lw, &u, 0, 6);
			if (d->focus == r->k) { cx = c; cy = ry; cur = 1; }
			break;
		}
		case DR_CHECK: {
			int f = d->focus == s0 - 1;
			sc_put(s, x + 3, ry, d->check ? "[x]" : "[ ]", -1, f ? 15 : 0, f ? 4 : 7, 0);
			sc_put(s, x + 7, ry, r->t, rw - 4, 0, 7, 0);
			break;
		}
		case DR_BAR: {
			int on = d->bar * rw / 1000;
			sc_fill(s, x + 3, ry, on, 1, 0x2588, 4, 7);
			sc_fill(s, x + 3 + on, ry, rw - on, 1, 0x2591, 4, 7);
			break;
		}
		}
	}
	sc_fill(s, x, y + h - 3, 1, 1, 0x255F, 0, 7); sc_fill(s, x + 1, y + h - 3, w - 2, 1, 0x2500, 0, 7); sc_fill(s, x + w - 1, y + h - 3, 1, 1, 0x2562, 0, 7);
	int bw = 0;                             /* the buttons centred, 4 apart */
	for (int i = 0; i < d->nb; i++) bw += sc_width(d->btn[i]) + 4 + (i ? 4 : 0);
	int bx = x + (w - bw) / 2;
	int onb = dlg_on_button(d);
	for (int i = 0; i < d->nb; i++) {
		int f = d->focus == s0 + i || (onb < 0 && i == d->def);   /* from the input / the box: Enter is the default */
		sc_put(s, bx, y + h - 2, "[ ", -1, f ? 15 : 0, f ? 4 : 7, f);
		int k = sc_put(s, bx + 2, y + h - 2, d->btn[i], -1, f ? 15 : 0, f ? 4 : 7, f);
		sc_put(s, bx + 2 + k, y + h - 2, " ]", -1, f ? 15 : 0, f ? 4 : 7, f);
		bx += k + 8;
	}
	for (int yy = y + 1; yy <= y + h; yy++) { shade(s, x + w + 1, yy); shade(s, x + w + 2, yy); }
	for (int xx = x + 1; xx <= x + w + 2; xx++) shade(s, xx, y + h);
	sc_cursor(s, cx, cy, cur);
}
