/* Malvina Commander (О9.6): F9's menus, F2's user menu (mc.menu), the settings (mc.cfg). See menu.h. */
#include <string.h>
#include <stdio.h>
#include "menu.h"
#include "keys.h"

/* ---------------------------------------------------------------- F9: the bar and its drop-downs */
static int first(const struct menu *m, int w)
{
	for (int i = 0; i < m->ni[w]; i++) if (m->it[w][i].t) return i;
	return 0;
}
void menu_open(struct menu *m, int which)
{
	m->open = which;
	m->cur = first(m, which);
}
static void step(struct menu *m, int d)  /* to the next item (not a separator), round */
{
	int n = m->ni[m->open];
	for (int k = 0; k < n; k++) {
		m->cur = (m->cur + d + n) % n;
		if (m->it[m->open][m->cur].t) return;
	}
}
int menu_key(struct menu *m, uint32_t k)
{
	uint32_t md = k & K_MODS, b = k & ~K_MODS;
	if (m->open < 0) return MENU_CLOSED;
	if (md) return MENU_GOING;
	switch (b) {
	case K_ESC: case K_F9: case K_F10: m->open = -1; return MENU_CLOSED;
	case K_LEFT: menu_open(m, (m->open + m->n - 1) % m->n); break;
	case K_RIGHT: menu_open(m, (m->open + 1) % m->n); break;
	case K_UP: step(m, -1); break;
	case K_DOWN: step(m, 1); break;
	case K_HOME: m->cur = first(m, m->open); break;
	case K_END: m->cur = 0; step(m, -1); break;
	case K_ENTER: {
		int id = m->it[m->open][m->cur].id;
		m->open = -1;
		return id;
	}
	}
	return MENU_GOING;
}
static int bar_x(const struct menu *m, int w)    /* the menu's name on the bar: its column */
{
	int x = 2;
	for (int i = 0; i < w; i++) x += sc_width(m->name[i]) + 4;
	return x;
}
void menu_draw(struct scr *s, const struct menu *m)
{
	if (m->open < 0) return;
	sc_fill(s, 0, 0, s->cols, 1, ' ', 0, 6);
	for (int i = 0; i < m->n; i++) {
		int on = i == m->open, x = bar_x(m, i);
		sc_fill(s, x, 0, sc_width(m->name[i]) + 2, 1, ' ', on ? 15 : 0, on ? 0 : 6);
		sc_put(s, x + 1, 0, m->name[i], -1, on ? 15 : 0, on ? 0 : 6, 0);
	}
	const struct mi *it = m->it[m->open];
	int n = m->ni[m->open], tw = 0, kw = 0;
	for (int i = 0; i < n; i++) if (it[i].t) {
		int a = sc_width(it[i].t), b = sc_width(it[i].k);
		if (a > tw) tw = a;
		if (b > kw) kw = b;
	}
	int w = 1 + tw + 3 + kw + 1 + 2;        /* the frame: the mark, the text, 3 apart, the key, 1 */
	if (w > s->cols) { tw -= w - s->cols; w = s->cols; }   /* a narrow screen: the texts cut */
	if (tw < 1) tw = 1;
	int x = bar_x(m, m->open);
	if (x > s->cols - w - 1) x = s->cols - w - 1;   /* at the right edge: not past the screen */
	if (x < 1) x = 1;
	int l = x - 1, y = 1;
	sc_fill(s, l, y, 1, 1, 0x250C, 0, 7); sc_fill(s, l + 1, y, w - 2, 1, 0x2500, 0, 7); sc_fill(s, l + w - 1, y, 1, 1, 0x2510, 0, 7);
	for (int i = 0; i < n; i++) {
		int r = y + 1 + i;
		if (!it[i].t) { sc_fill(s, l, r, 1, 1, 0x251C, 0, 7); sc_fill(s, l + 1, r, w - 2, 1, 0x2500, 0, 7); sc_fill(s, l + w - 1, r, 1, 1, 0x2524, 0, 7); continue; }
		int on = i == m->cur, fg = on ? 15 : 0, bg = on ? 4 : 7;
		sc_fill(s, l, r, 1, 1, 0x2502, 0, 7); sc_fill(s, l + w - 1, r, 1, 1, 0x2502, 0, 7);
		sc_fill(s, x, r, w - 2, 1, ' ', fg, bg);
		if (it[i].on) sc_fill(s, x, r, 1, 1, 0x2022, fg, bg);
		sc_put(s, x + 1, r, it[i].t, tw, fg, bg, 0);
		int kn = sc_width(it[i].k);
		sc_put(s, x + w - 3 - kn, r, it[i].k, kn, fg, bg, 0);
	}
	int b = y + 1 + n;
	sc_fill(s, l, b, 1, 1, 0x2514, 0, 7); sc_fill(s, l + 1, b, w - 2, 1, 0x2500, 0, 7); sc_fill(s, l + w - 1, b, 1, 1, 0x2518, 0, 7);
	sc_cursor(s, 0, 0, 0);
}

/* ---------------------------------------------------------------- F2: mc.menu */
static uint32_t utf8(const char **p)    /* one character; a bad byte as itself */
{
	const uint8_t *s = (const uint8_t *)*p;
	uint32_t c = *s++;
	int need = c >= 0xF0 && c <= 0xF4 ? 3 : c >= 0xE0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
	if (c >= 0xF0) c &= 7; else if (c >= 0xE0) c &= 0x0F; else if (need) c &= 0x1F;
	for (; need; need--) {
		if ((*s & 0xC0) != 0x80) { c = *(const uint8_t *)*p; s = (const uint8_t *)*p + 1; break; }
		c = c << 6 | (*s++ & 0x3F);
	}
	*p = (const char *)s;
	return c;
}
static void cut(char *d, size_t n, const char *s, size_t l)   /* s[0..l) into d (n), cut on a character */
{
	if (l >= n) { l = n - 1; while (l && ((uint8_t)s[l] & 0xC0) == 0x80) l--; }
	memcpy(d, s, l);
	d[l] = 0;
}
int um_parse(struct um *u, const char *text)
{
	u->n = u->cur = u->top = 0;
	struct um_ent *e = 0;
	int over = 0;                           /* this item's commands too long: it is left out */
	for (const char *l = text; l && *l; ) {
		const char *nl = strchr(l, '\n'), *end = nl ? nl : l + strlen(l);
		while (end > l && (end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t')) end--;
		if (*l == ' ' || *l == '\t') {        /* a command of the item above */
			while (l < end && (*l == ' ' || *l == '\t')) l++;
			if (e && l < end && !over) {
				size_t have = strlen(e->cmd), add = (size_t)(end - l);
				if (have + (have ? 1 : 0) + add >= UM_CMD) over = 1;
				else {
					if (have) e->cmd[have++] = '\n';
					memcpy(e->cmd + have, l, add);
					e->cmd[have + add] = 0;
				}
			}
		} else if (l < end && *l != '#') {    /* an item: its key, its title */
			if (e && (over || !e->cmd[0])) u->n--;   /* the one before had no commands */
			e = 0;
			over = 0;
			if (u->n < UM_MAX) {
				e = &u->e[u->n++];
				const char *p = l;
				e->key = utf8(&p);
				while (p < end && (*p == ' ' || *p == '\t')) p++;
				if (p < end) cut(e->title, UM_TITLE, p, (size_t)(end - p));
				else cut(e->title, UM_TITLE, l, (size_t)(end - l));
				e->cmd[0] = 0;
			}
		}
		l = nl ? nl + 1 : 0;
	}
	if (e && (over || !e->cmd[0])) u->n--;
	return u->n;
}
int um_quote(char *out, size_t n, const char *s)
{
	size_t k = 0;
	if (k + 1 >= n) return -1;
	out[k++] = '\'';
	for (; *s; s++) {
		if (*s == '\'') {                   /* the quote closed, \', opened again */
			if (k + 4 >= n) return -1;
			memcpy(out + k, "'\\''", 4);
			k += 4;
		} else {
			if (k + 1 >= n) return -1;
			out[k++] = *s;
		}
	}
	if (k + 1 >= n) return -1;
	out[k++] = '\'';
	out[k] = 0;
	return (int)k;
}
int um_expand(const char *cmd, const struct um_ctx *c, char *out, size_t n)
{
	size_t k = 0;
	if (!n) return -1;
	for (const char *p = cmd; *p; p++) {
		if (*p == '%' && p[1]) {
			const char *v = 0;
			char w = p[1];
			if (w == '%') { if (k + 1 >= n) return -1; out[k++] = '%'; p++; continue; }
			if (w == 'f') v = c->f;
			else if (w == 'd') v = c->d;
			else if (w == 'D') v = c->D;
			if (w == 's' && c->ns > 0) {
				for (int i = 0; i < c->ns; i++) {
					if (i) { if (k + 1 >= n) return -1; out[k++] = ' '; }
					int q = um_quote(out + k, n - k, c->s[i]);
					if (q < 0) return -1;
					k += (size_t)q;
				}
				p++;
				continue;
			}
			if (w == 's') v = c->f;
			if (w == 'f' || w == 'd' || w == 'D' || w == 's') {
				int q = um_quote(out + k, n - k, v ? v : "");
				if (q < 0) return -1;
				k += (size_t)q;
				p++;
				continue;
			}
		}
		if (k + 1 >= n) return -1;
		out[k++] = *p;
	}
	out[k] = 0;
	return (int)k;
}
static uint32_t lower(uint32_t c)
{
	if (c >= 'A' && c <= 'Z') return c + 32;
	if (c >= 0x410 && c <= 0x42F) return c + 32;
	if (c >= 0x400 && c <= 0x40F) return c + 80;
	return c;
}
static int um_rows(const struct scr *s, const struct um *u)
{
	int v = s->rows - 8;
	if (v < 1) v = 1;
	return u->n < v ? u->n : v;
}
int um_key(struct um *u, uint32_t k)
{
	uint32_t md = k & K_MODS, b = k & ~K_MODS;
	if (md & (K_CTRL | K_ALT)) return MENU_GOING;
	if (b == K_ESC || b == K_F2 || b == K_F10) return MENU_CLOSED;
	if (!u->n) return MENU_GOING;
	switch (b) {
	case K_UP: u->cur = (u->cur + u->n - 1) % u->n; return MENU_GOING;
	case K_DOWN: u->cur = (u->cur + 1) % u->n; return MENU_GOING;
	case K_HOME: u->cur = 0; return MENU_GOING;
	case K_END: u->cur = u->n - 1; return MENU_GOING;
	case K_PGUP: u->cur = u->cur > 8 ? u->cur - 8 : 0; return MENU_GOING;
	case K_PGDN: u->cur = u->cur + 8 < u->n ? u->cur + 8 : u->n - 1; return MENU_GOING;
	case K_ENTER: return u->cur;
	}
	if (b < K_KEY && b > ' ')               /* an item's key: at once */
		for (int i = 0; i < u->n; i++) if (lower(u->e[i].key) == lower(b)) { u->cur = i; return i; }
	return MENU_GOING;
}
static void shade(struct scr *s, int x, int y)
{
	if (x < 0 || y < 0 || x >= s->cols || y >= s->rows) return;
	s->cell[y][x].fg = 8; s->cell[y][x].bg = 0; s->cell[y][x].attr = 0;
}
void um_draw(struct scr *s, struct um *u, const char *title, const char *hint)
{
	int vis = u->n ? um_rows(s, u) : 1, tw = 0;
	for (int i = 0; i < u->n; i++) { int a = sc_width(u->e[i].title); if (a > tw) tw = a; }
	int w = s->cols - 4 < 60 ? s->cols - 4 : 60, h = vis + 4;
	if (tw > (w - 8) * 3 / 5) tw = (w - 8) * 3 / 5;
	int x = (s->cols - w) / 2, y = (s->rows - h) / 2 - 1;
	if (y < 0) y = 0;
	if (u->cur < u->top) u->top = u->cur;
	if (u->cur >= u->top + vis) u->top = u->cur - vis + 1;
	sc_fill(s, x - 1, y, w + 2, h, ' ', 0, 7);
	sc_fill(s, x, y, 1, 1, 0x2554, 0, 7); sc_fill(s, x + 1, y, w - 2, 1, 0x2550, 0, 7); sc_fill(s, x + w - 1, y, 1, 1, 0x2557, 0, 7);
	sc_fill(s, x, y + 1, 1, h - 2, 0x2551, 0, 7); sc_fill(s, x + w - 1, y + 1, 1, h - 2, 0x2551, 0, 7);
	sc_fill(s, x, y + h - 1, 1, 1, 0x255A, 0, 7); sc_fill(s, x + 1, y + h - 1, w - 2, 1, 0x2550, 0, 7); sc_fill(s, x + w - 1, y + h - 1, 1, 1, 0x255D, 0, 7);
	char t[96];
	snprintf(t, sizeof t, " %s ", title);
	int n = sc_width(t);
	if (n > w - 2) n = w - 2;
	sc_put(s, x + (w - n) / 2, y, t, n, 0, 7, SC_BOLD);
	for (int i = 0; i < vis && u->top + i < u->n; i++) {
		const struct um_ent *e = &u->e[u->top + i];
		int on = u->top + i == u->cur, fg = on ? 15 : 0, bg = on ? 4 : 7, r = y + 2 + i, cw = w - 4 - 6 - tw;
		char k[8] = { 0 };
		uint32_t c = e->key;                    /* its key as UTF-8 */
		if (c < 0x80) k[0] = (char)c;
		else if (c < 0x800) { k[0] = (char)(0xC0 | c >> 6); k[1] = (char)(0x80 | (c & 0x3F)); }
		else { k[0] = (char)(0xE0 | c >> 12); k[1] = (char)(0x80 | (c >> 6 & 0x3F)); k[2] = (char)(0x80 | (c & 0x3F)); }
		sc_fill(s, x + 2, r, w - 4, 1, ' ', fg, bg);
		sc_put(s, x + 3, r, k, 1, fg, bg, 0);
		sc_put(s, x + 6, r, e->title, tw, fg, bg, 0);
		const char *nl = strchr(e->cmd, '\n');    /* its first command; more: "…" */
		int cl = nl ? (int)(nl - e->cmd) : (int)strlen(e->cmd);
		char cmd[UM_CMD + 4];
		snprintf(cmd, sizeof cmd, "%.*s%s", cl, e->cmd, nl ? " \xE2\x80\xA6" : "");
		if (cw > 0) sc_put(s, x + 8 + tw, r, cmd, cw, fg, bg, 0);
	}
	if (u->n > vis) {                       /* more than shown: where we are, on the right frame */
		sc_fill(s, x + w - 1, y + 2, 1, 1, u->top ? 0x2191 : 0x2551, 0, 7);
		sc_fill(s, x + w - 1, y + vis + 1, 1, 1, u->top + vis < u->n ? 0x2193 : 0x2551, 0, 7);
	}
	sc_put(s, x + 2, y + h - 2, hint, w - 4, 8, 7, 0);
	for (int yy = y + 1; yy <= y + h; yy++) { shade(s, x + w + 1, yy); shade(s, x + w + 2, yy); }
	for (int xx = x + 1; xx <= x + w + 2; xx++) shade(s, xx, y + h);
	sc_cursor(s, 0, 0, 0);
}
int um_default(char *out, size_t n, const char *const *t)
{
	static const char *const cmd[UM_NDEF][2] = { { "h", "tail -n 20 %f" }, { "m", "more %f" }, { "w", "wc %f" },
		{ "l", "lua %f" }, { "s", "sh %f" }, { "d", "df" }, { "c", "cp %f %f.bak" } };
	int k = snprintf(out, n, "%s\n", t[0]);
	for (int i = 0; i < UM_NDEF && k >= 0 && (size_t)k < n; i++)
		k += snprintf(out + k, n - (size_t)k, "%s %s\n\t%s\n", cmd[i][0], t[1 + i], cmd[i][1]);
	return k < 0 || (size_t)k >= n ? -1 : k;
}

/* ---------------------------------------------------------------- mc.cfg */
static const char *const SORTS[4] = { "name", "ext", "time", "size" };
void cfg_defaults(struct mcfg *c)
{
	memset(c, 0, sizeof *c);
	c->hidden = 1;
	c->remember = 1;
}
static int is(const char *a, size_t n, const char *b) { return strlen(b) == n && !memcmp(a, b, n); }
static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static int part(char *o, size_t n, const char *a, const char *b)        /* a..b with its %XX taken: 0 too long, broken */
{
	size_t k = 0;
	while (a < b) {
		int c = (uint8_t)*a++;
		if (c == '%') {
			if (b - a < 2 || hex(a[0]) < 0 || hex(a[1]) < 0) return 0;
			c = hex(a[0]) << 4 | hex(a[1]);
			a += 2;
		}
		if (c < 32 || k + 1 >= n) return 0;
		o[k++] = (char)c;
	}
	o[k] = 0;
	return 1;
}
static void ftp_parse(struct mcftp *f, const char *v, const char *end)
{
	struct mcftp t;
	const char *at = memchr(v, '@', (size_t)(end - v)), *h = at ? at + 1 : v, *sl = memchr(h, '/', (size_t)(end - h));
	const char *he = sl ? sl : end, *co = memchr(h, ':', (size_t)(he - h)), *pc = at ? memchr(v, ':', (size_t)(at - v)) : 0;
	memset(&t, 0, sizeof t);
	if (at && !part(t.user, sizeof t.user, v, pc ? pc : at)) return;
	if (pc && !part(t.pass, sizeof t.pass, pc + 1, at)) return;
	if (!part(t.host, sizeof t.host, h, co ? co : he) || !t.host[0]) return;
	if (co && !part(t.port, sizeof t.port, co + 1, he)) return;
	if (sl) {                                       /* a folder's "/" are its own */
		size_t k = 0;
		for (const char *p = sl; p < end; ) {
			const char *q = memchr(p + 1, '/', (size_t)(end - p - 1));
			if (!q) q = end;
			if (k + 2 >= sizeof t.dir) return;
			t.dir[k++] = '/';
			if (!part(t.dir + k, sizeof t.dir - k, p + 1, q)) return;
			k += strlen(t.dir + k);
			p = q;
		}
	}
	*f = t;
}
static int put_part(char *o, size_t n, const char *s, int slash)
{
	size_t k = 0;
	for (; *s; s++) {
		uint8_t c = (uint8_t)*s;
		int plain = (c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z') || strchr(".-_~", c) || c >= 0x80 || (slash && c == '/');
		if (k + 4 > n) return -1;
		if (plain) o[k++] = (char)c; else k += (size_t)snprintf(o + k, n - k, "%%%02X", c);
	}
	o[k] = 0;
	return (int)k;
}
void cfg_ftp_first(struct mcfg *c, const struct mcftp *f)
{
	struct mcftp t = *f;
	int k = 0;
	while (k < CFG_FTP - 1 && (strcmp(c->ftp[k].host, t.host) || strcmp(c->ftp[k].port, t.port) || strcmp(c->ftp[k].user, t.user))) k++;
	for (; k > 0; k--) c->ftp[k] = c->ftp[k - 1];
	c->ftp[0] = t;
}
void cfg_parse(struct mcfg *c, const char *text)
{
	for (const char *l = text; l && *l; ) {
		const char *nl = strchr(l, '\n'), *end = nl ? nl : l + strlen(l);
		while (l < end && (*l == ' ' || *l == '\t')) l++;
		const char *eq = memchr(l, '=', (size_t)(end - l));
		while (end > l && (end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t')) end--;
		if (eq && *l != '#') {
			const char *ke = eq, *v = eq + 1;
			while (ke > l && (ke[-1] == ' ' || ke[-1] == '\t')) ke--;
			while (v < end && (*v == ' ' || *v == '\t')) v++;
			size_t kn = (size_t)(ke - l), vn = end > v ? (size_t)(end - v) : 0;
			int side = is(l, kn, "left") || is(l, kn, "sort.left") ? 0 : 1;
			if ((is(l, kn, "left") || is(l, kn, "right")) && vn && vn < CFG_PATH && *v == '/') {
				memcpy(c->path[side], v, vn);
				c->path[side][vn] = 0;
			} else if (is(l, kn, "sort.left") || is(l, kn, "sort.right")) {
				for (int i = 0; i < 4; i++) if (is(v, vn, SORTS[i])) c->sort[side] = i;
			} else if ((is(l, kn, "hidden") || is(l, kn, "remember")) && vn == 1 && (*v == '0' || *v == '1')) {
				*(is(l, kn, "hidden") ? &c->hidden : &c->remember) = *v - '0';
			} else if (kn == 5 && !memcmp(l, "ftp.", 4) && l[4] >= '1' && l[4] < '1' + CFG_FTP) ftp_parse(&c->ftp[l[4] - '1'], v, end);
		}
		l = nl ? nl + 1 : 0;
	}
}
int cfg_format(const struct mcfg *c, char *out, size_t n)
{
	int k = snprintf(out, n, "# Malvina Commander: written by mc when it ends\n");
	if (c->remember && c->path[0][0] && k >= 0 && (size_t)k < n) k += snprintf(out + k, n - (size_t)k, "left = %s\n", c->path[0]);
	if (c->remember && c->path[1][0] && k >= 0 && (size_t)k < n) k += snprintf(out + k, n - (size_t)k, "right = %s\n", c->path[1]);
	if (k >= 0 && (size_t)k < n)
		k += snprintf(out + k, n - (size_t)k, "sort.left = %s\nsort.right = %s\nhidden = %d\nremember = %d\n",
			SORTS[c->sort[0] & 3], SORTS[c->sort[1] & 3], c->hidden ? 1 : 0, c->remember ? 1 : 0);
	for (int i = 0; i < CFG_FTP && k >= 0 && (size_t)k < n; i++) {
		const struct mcftp *f = &c->ftp[i];
		char u[200], p[200], d[800];
		if (!f->host[0] || put_part(u, sizeof u, f->user, 0) < 0 || put_part(p, sizeof p, f->pass, 0) < 0 || put_part(d, sizeof d, f->dir, 1) < 0) continue;
		k += snprintf(out + k, n - (size_t)k, "ftp.%d = %s%s%s%s%s%s%s%s\n", i + 1, u, p[0] ? ":" : "", p, u[0] ? "@" : "", f->host, f->port[0] ? ":" : "", f->port, d);
	}
	return k < 0 || (size_t)k >= n ? -1 : k;
}
