/* О10.3 o10lang: mvscript's machine on the PC (os/script/msb.h) - no screen: each call written to stdout ("ui: ..."),
 * the events read from the file $BASIC_EVENTS, a line each:
 *   act W ID WHAT VALUE [X Y]   ui's action (WHAT: 1 press, 2 change, 3 edit, 4 enter, 6 sort, 7 context) on window W's
 *                               element ID (W: the windows in the order they opened, from 1; IDs as ui gives them)
 *   close W | menu W ID | resize W WIDTH HEIGHT
 *   answer N                    the open alert / file dialog answered (button N from 0; the file dialog: 0 chosen)
 *   path P                      the file dialog's path (then answer 0)
 *   idle MS                     nothing for MS (the clock goes on; a wait with less time takes its part)
 *   break                       Ctrl+C
 * At the end of the file: "ui: no more events" and Ctrl+C (the program stops). # lines: comments. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "msb.h"
#include "mvscript.h"

#define WMAX 16
#define EMAX 64
struct el { int32_t kind, value, nrows; char text[256]; };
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

msb_win *msb_open(const char *title, int32_t w, int32_t h, int resize)
{
	if (nw == WMAX || getenv("BASIC_NO_WINDOW")) { say("window «%s» refused", title); return NULL; }
	msb_win *x = &W[nw++];
	x->n = nw;
	x->open = 1;
	say("window %d «%s» %dx%d%s", x->n, title, (int)w, (int)h, resize ? " resize" : "");
	return x;
}
void msb_close(msb_win *w) { say("window %d closed", w->n); w->open = 0; }
int32_t msb_add(msb_win *w, const struct msb_item *it)
{
	if (w->ne == EMAX) return MS_ENOMEM;
	struct el *e = &w->e[w->ne++];
	memset(e, 0, sizeof *e);
	e->kind = it->kind;
	e->value = it->kind == MS_LIST || it->kind == MS_TABLE ? -1 : it->value;
	if (it->text) snprintf(e->text, sizeof e->text, "%s", it->text);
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
static msb_win *win_n(int n) { return n >= 1 && n <= nw && W[n - 1].open ? &W[n - 1] : NULL; }
int msb_wait(struct msb_ev *e, int32_t ms, msb_win *modal)
{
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
		*e = (struct msb_ev){ MSB_ACT, w, b, c, d, x, y };
		if ((c == 2 || c == 4 || c == 7) && el(w, b) && el(w, b)->kind != MS_BUTTON) el(w, b)->value = d;   /* the user's choice */
		if (modal) say("(input to window %d under a dialog: not given)", a), memset(e, 0, sizeof *e);
	} else if (sscanf(l, "close %d", &a) == 1 && (w = win_n(a))) *e = (struct msb_ev){ MSB_CLOSE, w, 0, 0, 0, 0, 0 };
	else if (sscanf(l, "menu %d %d", &a, &b) == 2 && (w = win_n(a))) *e = (struct msb_ev){ MSB_MENU, w, b, 0, 0, 0, 0 };
	else if (sscanf(l, "resize %d %d %d", &a, &b, &c) == 3 && (w = win_n(a))) *e = (struct msb_ev){ MSB_RESIZE, w, 0, 0, 0, b, c };
	else if (sscanf(l, "answer %d", &a) == 1 && modal) *e = (struct msb_ev){ MSB_ACT, modal, modal->dialog, MSB_ANSWER, a, 0, 0 };
	else if (!strncmp(l, "path ", 5)) snprintf(path, sizeof path, "%s", l + 5);
	else if (sscanf(l, "idle %d", &a) == 1) { idle_left = a; return msb_wait(e, ms, modal); }
	else if (!strcmp(l, "break")) return -1;
	else say("event «%s» not for now", l);
	return 1;
}
void msb_sync(void) { }
uint32_t msb_ms(void) { return now; }
void msb_app_name(const char *name) { if (name) say("name «%s»", name); else say("name: the file's"); }
