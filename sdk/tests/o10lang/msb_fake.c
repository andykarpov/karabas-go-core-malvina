/* О10.3 o10lang: mvscript's machine on the PC (os/script/msb.h) - no screen: each call written to stdout ("ui: ..."),
 * the events read from the file $BASIC_EVENTS, a line each:
 *   act W ID WHAT VALUE [X Y]   ui's action (WHAT: 1 press, 2 change, 3 edit, 4 enter, 6 sort, 7 context) on window W's
 *                               element ID (W: the windows in the order they opened, from 1; IDs as ui gives them)
 *   close W | menu W ID | resize W WIDTH HEIGHT
 *   answer N                    the open alert / file dialog answered (button N from 0; the file dialog: 0 chosen)
 *   path P                      the file dialog's path (then answer 0)
 *   idle MS                     nothing for MS (the clock goes on; a wait with less time takes its part)
 *   break                       Ctrl+C
 *   mouse W ID WHAT BUTTON X Y  О10.4: on canvas ID (WHAT: 1 pressed, 2 dragged, 3 released), X Y in it
 *   key W ID MODS NAME          О10.4: a key to canvas ID (NAME: a letter or "LEFT" ...)
 * At the end of the file: "ui: no more events" and Ctrl+C (the program stops). # lines: comments.
 * О10.4: a canvas is a buffer of pixels here; changed ones are written at each wait: a small one (up to 48 x 24) as
 * letters ('.' white, a.. the colours, named under it), a bigger one as a sum of its pixels; text, pictures, sound:
 * their calls only. О11.2: one program's machine here (the statics); msb_new gives the same each time. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "msb.h"
#include "mvscript.h"

#define WMAX 16
#define EMAX 64
struct el { int32_t kind, value, nrows; char text[256]; int32_t cw, ch; uint32_t *px, bg; int dirty; };
struct msb_win { int n; int open; struct el e[EMAX]; int ne; int32_t dialog; };
static struct msb_win W[WMAX];
static int nw;
static uint32_t now;
static FILE *ev;
static int32_t idle_left;
static char path[300];
static int32_t dialogs = 1000;

static void say(const char *f, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void say(const char *f, ...)
{
	va_list ap;
	va_start(ap, f);
	fputs("ui: ", stdout);
	vprintf(f, ap);
	fputc('\n', stdout);
	va_end(ap);
	fflush(stdout);
}
static struct el *el(msb_win *w, int32_t id) { return id >= 1 && id <= w->ne ? &w->e[id - 1] : NULL; }

struct msb { int unused; };
static msb one;
msb *msb_new(void) { if (getenv("MV_CLOCK")) now = (uint32_t)atol(getenv("MV_CLOCK")); return &one; }   /* О11.3: the clock from there */
void msb_free(msb *M) { (void)M; }
msb_win *msb_open(msb *M, const char *title, int32_t w, int32_t h, int resize)
{
	(void)M;
	if (nw == WMAX || getenv("BASIC_NO_WINDOW")) { say("window «%s» refused", title); return NULL; }
	msb_win *x = &W[nw++];
	x->n = nw;
	x->open = 1;
	say("window %d «%s» %dx%d%s", x->n, title, (int)w, (int)h, resize ? " resize" : "");
	return x;
}
void msb_close(msb_win *w)
{
	say("window %d closed", w->n);
	w->open = 0;
	for (int i = 0; i < w->ne; i++) { free(w->e[i].px); w->e[i].px = NULL; }
}
int32_t msb_add(msb_win *w, const struct msb_item *it)
{
	if (w->ne == EMAX) return MS_ENOMEM;
	struct el *e = &w->e[w->ne++];
	memset(e, 0, sizeof *e);
	e->kind = it->kind;
	e->value = it->kind == MS_LIST || it->kind == MS_TABLE ? -1 : it->value;
	if (it->text) snprintf(e->text, sizeof e->text, "%s", it->text);
	if (it->kind == MS_CANVAS && it->w > 0 && it->h > 0) {   /* white, as on the machine */
		e->cw = it->w; e->ch = it->h; e->bg = 0xFFFFFF;
		e->px = malloc((size_t)it->w * (size_t)it->h * sizeof *e->px);
		if (!e->px) return MS_ENOMEM;
		for (int32_t i = 0; i < it->w * it->h; i++) e->px[i] = 0xFFFFFF;
	}
	say("%d.%d kind %d at %d,%d %dx%d flags %#x%s%s%s%s%s%s value %d min %d max %d page %d of %d group %d", w->n, w->ne,
	    (int)it->kind, (int)it->x, (int)it->y, (int)it->w, (int)it->h, (unsigned)it->flags, it->text ? " «" : "",
	    it->text ? it->text : "", it->text ? "»" : "", it->hint ? " hint «" : "", it->hint ? it->hint : "", it->hint ? "»" : "", (int)it->value,
	    (int)it->min, (int)it->max, (int)it->page, (int)it->tabs, (int)it->group);
	return w->ne;
}
int msb_set(msb_win *w, int32_t id, int32_t v) { el(w, id)->value = v; say("%d.%d value %d", w->n, (int)id, (int)v); return 0; }
int32_t msb_get(msb_win *w, int32_t id) { return el(w, id)->value; }
int msb_text(msb_win *w, int32_t id, const char *s)
{
	snprintf(el(w, id)->text, sizeof el(w, id)->text, "%s", s);
	say("%d.%d text «%s»", w->n, (int)id, s);
	return 0;
}
int32_t msb_text_get(msb_win *w, int32_t id, char *buf, int32_t size)
{
	struct el *e = el(w, id);
	snprintf(buf, (size_t)size, "%s", e->text);
	return (int32_t)strlen(e->text);
}
int msb_enable(msb_win *w, int32_t id, int on) { say("%d.%d enabled %d", w->n, (int)id, on); return 0; }
int msb_show(msb_win *w, int32_t id, int on) { say("%d.%d visible %d", w->n, (int)id, on); return 0; }
int msb_focus(msb_win *w, int32_t id) { say("%d.%d focus", w->n, (int)id); return 0; }
int msb_items(msb_win *w, int32_t id, const char *const *rows, int32_t n)
{
	struct el *e = el(w, id);
	e->nrows = n;
	if (e->value >= n) e->value = n ? n - 1 : (e->kind == MS_LIST || e->kind == MS_TABLE ? -1 : 0);
	char b[400] = "";
	for (int32_t i = 0; i < n; i++) {
		size_t k = strlen(b);
		if (k > sizeof b - 80) { snprintf(b + k, sizeof b - k, " | ..."); break; }
		snprintf(b + k, sizeof b - k, "%s%s", i ? " | " : "", rows[i]);
	}
	for (char *p = b; *p; p++) if (*p == '\t') *p = '>';
	say("%d.%d rows %d: %s", w->n, (int)id, (int)n, b);
	return 0;
}
int msb_columns(msb_win *w, int32_t id, const struct msb_col *c, int32_t n)
{
	char b[400] = "";
	for (int32_t i = 0; i < n; i++) {
		size_t k = strlen(b);
		snprintf(b + k, sizeof b - k, "%s%s %d%s", i ? " | " : "", c[i].title, (int)c[i].width, c[i].right ? " right" : "");
	}
	say("%d.%d columns %s", w->n, (int)id, b);
	return 0;
}
int msb_title(msb_win *w, const char *s) { say("window %d title «%s»", w->n, s); return 0; }
int msb_menu(msb_win *w, const struct msb_menu *m, int32_t n)
{
	char b[600] = "";
	for (int32_t i = 0; i < n; i++) {
		size_t k = strlen(b);
		if (m[i].sep) snprintf(b + k, sizeof b - k, " -");
		else snprintf(b + k, sizeof b - k, "%s%s#%u", m[i].level ? " " : (i ? " / " : ""), m[i].text, (unsigned)m[i].id);
		k = strlen(b);
		if (m[i].key) snprintf(b + k, sizeof b - k, "[%u+%u]", (unsigned)m[i].mods, (unsigned)m[i].key);
	}
	say("window %d menu %s", w->n, b);
	return 0;
}
int32_t msb_alert(msb_win *w, const char *title, const char *text, const char *const *buttons, int32_t n)
{
	if (getenv("BASIC_NO_ALERT")) { say("alert refused"); return MS_EBUSY; }
	char b[200] = "";
	for (int32_t i = 0; i < n; i++) { size_t k = strlen(b); snprintf(b + k, sizeof b - k, "%s%s", i ? "/" : "", buttons[i]); }
	char t[400];
	snprintf(t, sizeof t, "%s", text);
	for (char *p = t; *p; p++) if (*p == '\n') *p = '|';
	say("alert over %d «%s» «%s» [%s]", w->n, title, t, b);
	return w->dialog = ++dialogs;
}
int32_t msb_file(msb_win *w, int save, const char *p, const char *types)
{
	char t[256] = "";
	if (types) { snprintf(t, sizeof t, "%s", types); for (char *q = t; *q; q++) if (*q == '\t') *q = '>'; else if (*q == '\n') *q = ';'; }
	say("file dialog over %d %s «%s» types «%s»", w->n, save ? "save" : "open", p ? p : "(none)", t);
	path[0] = 0;
	return w->dialog = ++dialogs;
}
int32_t msb_file_path(msb_win *w, char *buf, int32_t size)
{
	(void)w;
	if (!path[0]) return -2;
	snprintf(buf, (size_t)size, "%s", path);
	return (int32_t)strlen(path);
}
/* О10.4: the canvases */
static struct el *cv(msb_win *w, int32_t id) { struct el *e = el(w, id); return e && e->px ? e : NULL; }
static void pix(struct el *e, int32_t x, int32_t y, uint32_t c)
{
	if (x >= 0 && y >= 0 && x < e->cw && y < e->ch) e->px[y * e->cw + x] = c;
	e->dirty = 1;
}
int msb_cls(msb_win *w, int32_t id, uint32_t rgb)
{
	struct el *e = cv(w, id);
	if (!e) return MS_EKIND;
	for (int32_t i = 0; i < e->cw * e->ch; i++) e->px[i] = rgb;
	e->bg = rgb;
	e->dirty = 1;
	return 0;
}
int msb_fill(msb_win *w, int32_t id, int32_t x, int32_t y, int32_t fw, int32_t fh, uint32_t rgb)
{
	struct el *e = cv(w, id);
	if (!e) return MS_EKIND;
	for (int32_t j = y; j < y + fh; j++) for (int32_t i = x; i < x + fw; i++) pix(e, i, j, rgb);
	e->dirty = 1;
	return 0;
}
int msb_plot(msb_win *w, int32_t id, int32_t x, int32_t y, uint32_t rgb)
{
	struct el *e = cv(w, id);
	if (!e) return MS_EKIND;
	pix(e, x, y, rgb);
	return 0;
}
int msb_line(msb_win *w, int32_t id, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t rgb)
{
	struct el *e = cv(w, id);
	if (!e) return MS_EKIND;
	int32_t dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, er = dx + dy;
	for (;;) {
		pix(e, x0, y0, rgb);
		if (x0 == x1 && y0 == y1) return 0;
		int32_t e2 = 2 * er;
		if (e2 >= dy) { er += dy; x0 += sx; }
		if (e2 <= dx) { er += dx; y0 += sy; }
	}
}
int msb_print(msb_win *w, int32_t id, int32_t x, int32_t y, const char *s, uint32_t rgb, int32_t px)
{
	if (!cv(w, id)) return MS_EKIND;
	say("%d.%d text %d,%d «%s» #%06x size %d", w->n, (int)id, (int)x, (int)y, s, (unsigned)rgb, (int)px);
	return 0;
}
static int exists(const char *p) { FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
int msb_image(msb_win *w, int32_t id, int32_t x, int32_t y, const char *p)
{
	if (!cv(w, id)) return MS_EKIND;
	say("%d.%d image %d,%d «%s»%s", w->n, (int)id, (int)x, (int)y, p, exists(p) ? "" : ": none");
	return exists(p) ? 0 : MS_EFILE;
}
int msb_save(msb_win *w, int32_t id, const char *p)   /* a PPM here (the machine: PNG) */
{
	struct el *e = cv(w, id);
	if (!e) return MS_EKIND;
	FILE *f = fopen(p, "wb");
	say("%d.%d save «%s»%s", w->n, (int)id, p, f ? "" : ": not written");
	if (!f) return MS_EFILE;
	fprintf(f, "P6\n%d %d\n255\n", (int)e->cw, (int)e->ch);
	for (int32_t i = 0; i < e->cw * e->ch; i++) { fputc((int)(e->px[i] >> 16), f); fputc((int)(e->px[i] >> 8 & 255), f); fputc((int)(e->px[i] & 255), f); }
	fclose(f);
	return 0;
}
int msb_canvas_focus(msb_win *w, int32_t id) { if (!cv(w, id)) return MS_EKIND; say("%d.%d keys to the canvas", w->n, (int)id); return 0; }
int msb_beep(msb *M, int32_t hz, int32_t ms) { (void)M; say("beep %d Hz %d ms", (int)hz, (int)ms); now += (uint32_t)ms; return 0; }
static int playing;
int msb_play(msb *M, const char *p)      /* as the machine: a .wav, .mod, .mid (.midi) that is there; its content not read */
{
	const char *x = strrchr(p, '.');
	int known = x && (!strcasecmp(x, ".wav") || !strcasecmp(x, ".mod") || !strcasecmp(x, ".mid") || !strcasecmp(x, ".midi"));
	msb_play_stop(M);
	say("play «%s»%s", p, !exists(p) ? ": none" : !known ? ": not a sound" : "");
	if (!exists(p) || !known) return MS_EFILE;
	playing = 1;
	return 0;
}
void msb_play_stop(msb *M) { (void)M; if (playing) say("play stop"); playing = 0; }
static void pictures(void)              /* the canvases changed since the last wait */
{
	for (int k = 0; k < nw; k++)
		for (int i = 0; i < W[k].ne; i++) {
			struct el *e = &W[k].e[i];
			if (!e->px || !e->dirty || !W[k].open) continue;
			e->dirty = 0;
			if (e->cw * e->ch > 48 * 24) {
				uint32_t h = 2166136261u;
				for (int32_t j = 0; j < e->cw * e->ch; j++) h = (h ^ e->px[j]) * 16777619u;
				say("%d.%d picture %dx%d: sum %08x", W[k].n, i + 1, (int)e->cw, (int)e->ch, (unsigned)h);
				continue;
			}
			uint32_t pal[26];
			int np = 0;
			say("%d.%d picture %dx%d:", W[k].n, i + 1, (int)e->cw, (int)e->ch);
			for (int32_t y = 0; y < e->ch; y++) {
				char row[64];
				for (int32_t x = 0; x < e->cw; x++) {
					uint32_t c = e->px[y * e->cw + x];
					int q;
					if (c == 0xFFFFFF) { row[x] = '.'; continue; }
					for (q = 0; q < np && pal[q] != c; q++) ;
					if (q == np && np < 26) pal[np++] = c;
					row[x] = q < 26 ? (char)('a' + q) : '?';
				}
				row[e->cw] = 0;
				printf("    %s\n", row);
			}
			for (int q = 0; q < np; q++) printf("    %c #%06x\n", 'a' + q, (unsigned)pal[q]);
		}
}

static msb_win *win_n(int n) { return n >= 1 && n <= nw && W[n - 1].open ? &W[n - 1] : NULL; }
int msb_wait(msb *M, struct msb_ev *e, int32_t ms, msb_win *modal)
{
	pictures();
	memset(e, 0, sizeof *e);
	if (idle_left) {
		int32_t d = ms >= 0 && ms < idle_left ? ms : idle_left;
		now += (uint32_t)d;
		idle_left -= d;
		return 1;
	}
	if (!ev) {
		const char *f = getenv("BASIC_EVENTS");
		if (!f || !(ev = fopen(f, "r"))) { say("no events"); return -1; }
	}
	char l[300];
	for (;;) {
		if (!fgets(l, sizeof l, ev)) { say("no more events"); return -1; }
		l[strcspn(l, "\n")] = 0;
		if (l[0] && l[0] != '#') break;
	}
	int a, b, c, d, x = 0, y = 0;
	msb_win *w;
	if (sscanf(l, "act %d %d %d %d %d %d", &a, &b, &c, &d, &x, &y) >= 4 && (w = win_n(a))) {
		*e = (struct msb_ev){ MSB_ACT, w, b, c, d, x, y, "" };
		if ((c == 2 || c == 4 || c == 7) && el(w, b) && el(w, b)->kind != MS_BUTTON) el(w, b)->value = d;   /* the user's choice */
		if (modal) say("(input to window %d under a dialog: not given)", a), memset(e, 0, sizeof *e);
	} else if (sscanf(l, "close %d", &a) == 1 && (w = win_n(a))) *e = (struct msb_ev){ MSB_CLOSE, w, 0, 0, 0, 0, 0, "" };
	else if (sscanf(l, "menu %d %d", &a, &b) == 2 && (w = win_n(a))) *e = (struct msb_ev){ MSB_MENU, w, b, 0, 0, 0, 0, "" };
	else if (sscanf(l, "resize %d %d %d", &a, &b, &c) == 3 && (w = win_n(a))) *e = (struct msb_ev){ MSB_RESIZE, w, 0, 0, 0, b, c, "" };
	else if (sscanf(l, "answer %d", &a) == 1 && modal) *e = (struct msb_ev){ MSB_ACT, modal, modal->dialog, MSB_ANSWER, a, 0, 0, "" };
	else if (sscanf(l, "mouse %d %d %d %d %d %d", &a, &b, &c, &d, &x, &y) == 6 && (w = win_n(a))) {
		*e = (struct msb_ev){ MSB_MOUSE, w, b, c, d, x, y, "" };
		if (modal) say("(input to window %d under a dialog: not given)", a), memset(e, 0, sizeof *e);
	} else if (sscanf(l, "key %d %d %d", &a, &b, &c) == 3 && (w = win_n(a)) && strrchr(l, ' ')) {
		*e = (struct msb_ev){ MSB_KEY, w, b, 0, c, 0, 0, "" };
		snprintf(e->key, sizeof e->key, "%s", strrchr(l, ' ') + 1);
		if (modal) say("(input to window %d under a dialog: not given)", a), memset(e, 0, sizeof *e);
	}
	else if (!strncmp(l, "path ", 5)) snprintf(path, sizeof path, "%s", l + 5);
	else if (sscanf(l, "idle %d", &a) == 1) { idle_left = a; return msb_wait(M, e, ms, modal); }
	else if (!strcmp(l, "break")) return -1;
	else say("event «%s» not for now", l);
	return 1;
}
void msb_sync(msb *M) { (void)M; pictures(); }
uint32_t msb_ms(void) { return now; }
void msb_app_name(const char *name) { if (name) say("name «%s»", name); else say("name: the file's"); }

/* О11.3: the system for Lua's module. sleep: the clock goes on; inkey: the keys of $MV_KEYS, one a call ("^[" Esc),
 * then none; the clipboard in memory; fetch: http://fake/X gives "fetched X", http://break Ctrl+C, others fail */
int msb_sleep(msb *M, int32_t ms) { (void)M; say("sleep %d ms", (int)ms); now += (uint32_t)ms; return 0; }
static int raw, keys_at;
int msb_inkey(msb *M, char *buf, int32_t size)
{
	(void)M;
	if (!raw) { raw = 1; say("tty raw"); }
	const char *k = getenv("MV_KEYS");
	if (!k || !k[keys_at] || size < 1) return 0;
	if (k[keys_at] == '^' && k[keys_at + 1] == '[') { keys_at += 2; buf[0] = 27; return 1; }
	buf[0] = k[keys_at++];
	return 1;
}
void msb_cooked(msb *M) { (void)M; if (raw) say("tty cooked"); raw = 0; }
void msb_termsize(int32_t *cols, int32_t *rows) { *cols = 80; *rows = 25; }
static char clip[256];
static int clip_has;
int32_t msb_clip_get(char *buf, int32_t size)
{
	if (!clip_has) return -2;
	snprintf(buf, (size_t)size, "%s", clip);
	return (int32_t)strlen(clip);
}
int msb_clip_put(const char *s, int32_t n)
{
	say("clipboard «%.*s»", (int)n, s);
	snprintf(clip, sizeof clip, "%.*s", (int)n, s);
	clip_has = 1;
	return 0;
}
void msb_sound(int kind) { say("sound %d", kind); }
int msb_fetch(msb *M, const char *url, char **body, int32_t *len, const char **why)
{
	(void)M;
	say("fetch «%s»", url);
	*body = 0;
	*len = 0;
	if (!strcmp(url, "http://break")) return MS_EBREAK;
	if (strncmp(url, "http://fake/", 12)) { *why = "no connection"; return MS_EFILE; }
	char *b = malloc(strlen(url) + 16);
	if (!b) { *why = "out of memory"; return MS_ENOMEM; }
	sprintf(b, "fetched %s", url + 12);
	*body = b;
	*len = (int32_t)strlen(b);
	return 0;
}
