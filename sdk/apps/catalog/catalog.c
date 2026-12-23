/* Malvina OS (О24): /disk/Programs/Catalog.mvx, «Каталог программ» (the approved sketch docs/sketches/o24-store.png,
 * icon A). The programs of the signed catalogue (ccore.c) installed on SD2 over the image (os/dos/pkg.h), by the task of
 * cstore.c: the window is never held. Three tabs (F1 / F2 / F3): «Каталог» (the search, the kinds), «Обновления» (all
 * at once or one), «Установлено» (on SD2 / built in; an update taken away). The rows, the lower part and the status line
 * are drawn here, off the screen, then copied.
 * О32: «Файл», «Зеркало…» (docs/sketches/o32-mirror.png): another address is asked first, kept when its catalogue came.
 * "-check": no window: the catalogue asked when a day passed (wm starts it), updates.txt for the top bar. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "net.h"
#include "l10n.h"
#include "about.h"
#include "cstore.h"
#include "sysicon.h"             /* SYS_ICON: system.png as an icon of the catalogue (tools/mkcatalog.py --icon) */

static mv_catalog_t *l10n_cat;

#define CW 618                          /* the content (the sketch's window 620 x 500) */
#define CH 474
#define ROW 44
#define LOW 156                         /* from the list's end to the window's: the lower part (132), the status line */
#define LINE_H 24
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF646A74u, TD_DIM)
#define C_LINE TH(0xFF969EAAu, TD_LINE)
#define C_SEP TH(0xFFD6DAE0u, TD_SEP)
#define C_ROWSEP TH(0xFFE8EAEEu, 0xFF243048u)
#define C_SEL TH(0xFFD6E0F0u, TD_SEL)
#define C_ACC TH(0xFF384E88u, TD_ACC)
#define C_AMBER TH(0xFFBE6E14u, 0xFFE6A850u)
#define C_RED TH(0xFFBE2828u, 0xFFF08070u)

static mv_win_t *w;
static mv_ui_t *u;
static mv_font_t *r12, *b12, *r13, *b13, *b11;
static int32_t ww = CW, wh = CH;
static int quit, page, ru, kind; /* ru: the texts of the catalogue: 0 English, 1 Russian, 2 Ukrainian */        /* kind: 0 all, else CK_* + 1 */
static char find[64];
static struct mv_os_info oi = { .size = sizeof oi };
static int32_t e_tabs, e_find, e_kind, e_do1, e_do1p, e_do2, e_all, e_daily, e_run, e_take, e_hist, e_hist2, e_check;

static struct cs_set *S;                /* the catalogue shown; NULL: none yet */
static mv_surface_t *ic32, *ic48;       /* its icons, side by side in columns of 16 */
static int32_t row[CAT_MAX + 1], nrow, top; /* the tab's rows: packages of S */
static char sel[3][PKG_ID + 1];         /* each tab's chosen package */
static char queue[CAT_MAX + 1][PKG_ID + 1];
static char again[CAT_MAX + 1][PKG_ID + 1], missed[CAT_MAX + 1][PKG_ID + 1], waits[CAT_MAX + 1][PKG_ID + 1];
static int nagain, nmissed, nwaits, nnone, missed_e, in_row;   /* the queue goes on over a failure: tried twice; not done, the first one's error; by the next start; nnone: of the missed, not on the server */
static char ready[320];                 /* the system is there: a restart offered when the queue has ended */
static int nqueue, removing, busy_seen, asked;   /* asked: «Проверить» pressed: its failure is told */
static struct cs_view V;
static int64_t checked;
static mv_win_t *mw;                    /* О32: «Зеркало каталога»; NULL: closed */
static mv_win_t *hw;                    /* О34: «История изменений»; NULL: closed */
static int has_history(int k);
static mv_ui_t *mu;

/* ---------------------------------------------------------------- words */
static char dec_sign(void) { const char *d = T(1, "."); return d[0] ? d[0] : '.'; }
static const char *size_of(uint64_t v)
{
	static char b[4][24];
	static int k;
	k = (k + 1) & 3;
	if (v < 1000 * 1024) snprintf(b[k], sizeof b[k], "%lu %s", (unsigned long)((v + 1023) / 1024), T(2, "KB"));
	else {
		int gb = v >= 1000ull * 1024 * 1024;
		uint32_t t = (uint32_t)((v >> (gb ? 20 : 10)) * 10 / 1024);
		snprintf(b[k], sizeof b[k], "%lu%c%lu %s", (unsigned long)(t / 10), dec_sign(), (unsigned long)(t % 10), gb ? T(4, "GB") : T(3, "MB"));
	}
	return b[k];
}
static const char *when(void)           /* "today at 17:40" */
{
	static char b[80];
	char t[40];
	struct tm m;
	if (!checked) return T(5, "never checked");
	int64_t now = mv_clock() + mv_tz_offset(checked), at = checked + mv_tz_offset(checked), days = now / 86400 - at / 86400;
	time_t x = (time_t)at;
	gmtime_r(&x, &m);
	if (!days || days == 1) {
		snprintf(t, sizeof t, "%02d:%02d", m.tm_hour, m.tm_min);
		snprintf(b, sizeof b, days ? T(7, "checked yesterday at %s") : T(6, "checked today at %s"), t);
	} else {
		snprintf(t, sizeof t, ru ? "%02d.%02d.%d" : "%02d/%02d/%d", ru ? m.tm_mday : m.tm_mon + 1, ru ? m.tm_mon + 1 : m.tm_mday, m.tm_year + 1900);
		snprintf(b, sizeof b, T(8, "checked on %s"), t);
	}
	return b;
}

static const char *host(void) { static char b[CS_ADDR]; cat_host(cs_cfg.server, b, sizeof b); return b; }
static const char *mirror_name(void)
{
	return !strcmp(cs_cfg.server, CS_CDN) ? T(160, "karabas.uk through Cloudflare") : !strcmp(cs_cfg.server, CS_DIRECT) ? T(161, "karabas.uk directly") : host();
}

/* ---------------------------------------------------------------- the packages shown */
static char head[80];                  /* «Обновлений: 2, всего 109 КБ» */
static int state(int k) { return cat_state(&S->c.p[k], S->here[k].img, S->here[k].sd, oi.version); }
static const char *here_show(int k) { const struct cs_here *h = &S->here[k]; return h->sd > h->img ? h->sd_show : h->img_show; }
static int is_sys(int k) { return S && k >= 0 && k == S->sysk; }        /* О31: the row of the system */
static int fell(int k) { return is_sys(k) && S->sys->now.fell; }        /* the card's system did not come up: another one runs */
static int by_id(const char *id) { for (int k = 0; S && k < S->c.n; k++) if (!strcmp(S->c.p[k].id, id)) return k; return -1; }
static int queued(int k) { for (int i = 0; i < nqueue; i++) if (!strcmp(queue[i], S->c.p[k].id)) return 1; return 0; }
static int doing(int k) { return (V.op == CO_INSTALL || V.op == CO_REMOVE) && !strcmp(V.id, S->c.p[k].id); }
static int sel_at(void) { for (int i = 0; i < nrow; i++) if (!strcmp(S->c.p[row[i]].id, sel[page])) return i; return -1; }
static int sel_pkg(void) { int i = sel_at(); return i < 0 ? -1 : row[i]; }
static const char *program_of(int k)    /* what «Запустить» starts; NULL none */
{
	const struct cat_pkg *p = &S->c.p[k];
	for (int i = 0; i < p->nfiles; i++) {
		const char *f = S->c.file[p->file0 + i].place, *e = strrchr(f, '.');
		if (!strncmp(f, "Programs/", 9) && e && !strcmp(e, ".mvx")) return f;
	}
	return 0;
}
static int updates(uint32_t *bytes)
{
	int n = 0;
	if (bytes) *bytes = 0;
	for (int k = 0; S && k < S->c.n; k++) if (state(k) == CS_UPDATE) { n++; if (bytes) *bytes += S->c.p[k].bytes; }
	return n;
}
static void fill_rows(void)
{
	nrow = 0;
	for (int k = 0; S && k < S->c.n; k++) {
		const struct cat_pkg *p = &S->c.p[k];
		if (page == 0 && (is_sys(k) || (kind && p->kind != kind - 1) || !cat_find(p, find))) continue;     /* the system: not a program to choose */
		if (page == 1 && state(k) != CS_UPDATE) continue;
		if (page == 2 && !S->here[k].img && !S->here[k].sd) continue;
		row[nrow++] = k;
	}
	for (int i = 1; i < nrow; i++)          /* by name; on «Установлено» what is on the card first */
		for (int j = i; j > 0; j--) {
			int a = row[j - 1], b = row[j], sa = page == 2 && S->here[a].sd, sb = page == 2 && S->here[b].sd;
			if (!is_sys(b) &&               /* the system: read the last, shown the first */
			    (sa > sb || (sa == sb && cat_cmp(S->c.p[a].name[ru], S->c.p[b].name[ru]) <= 0))) break;
			row[j - 1] = b;
			row[j] = a;
		}
	if (sel_at() < 0) strcpy(sel[page], nrow ? S->c.p[row[0]].id : "");
}

/* ---------------------------------------------------------------- drawing */
static int32_t list_y(void) { return page == 2 ? 54 : 84; }
static int32_t list_h(void) { return wh - LOW - 10 - list_y(); }
static mv_surface_t *off(int32_t h)     /* a surface as wide as the window, h high at least */
{
	static mv_surface_t *s;
	static int32_t sw, sh;
	if (s && (sw != ww || sh < h)) { mv_surface_free(s); s = 0; }
	if (!s) { sw = ww; sh = h > CH ? h : CH; s = mv_surface_new((uint32_t)sw, (uint32_t)sh, MV_FMT_RGB565, 0); }
	return s;
}
static void show(mv_surface_t *s, int32_t x, int32_t y, int32_t wd, int32_t h)
{
	mv_surface_t *win = mv_win_surface(w);
	mv_rect_t r = { (int16_t)x, (int16_t)y, (int16_t)wd, (int16_t)h };
	if (win) mv_copy(win, x, y, s, &(mv_rect_t){ 0, 0, (int16_t)wd, (int16_t)h });
	mv_win_update(w, &r);
}
static void rtext(mv_surface_t *s, mv_font_t *f, int32_t rx, int32_t y, const char *t, uint32_t c) { mv_text(s, f, rx - mv_text_width(f, t, -1), y, t, -1, c); }
static void cut_text(mv_surface_t *s, mv_font_t *f, int32_t x, int32_t y, const char *t, int32_t wd, uint32_t c)        /* … when longer */
{
	if (mv_text_width(f, t, -1) <= wd) { mv_text(s, f, x, y, t, -1, c); return; }
	int32_t n = mv_text_fit(f, t, -1, wd - mv_text_width(f, "…", -1));
	mv_text(s, f, x + mv_text(s, f, x, y, t, n, c), y, "…", -1, c);
}
static void scroll_set(void)
{
	int32_t most = nrow * ROW - (list_h() - 2);
	if (top > most) top = most;
	if (top < 0) top = 0;
}
static void draw_list(void)
{
	int32_t lw = ww - 20, h = list_h();
	mv_surface_t *s = off(h);
	char t[120];
	if (!s || h < ROW) return;
	scroll_set();
	mv_fill(s, &(mv_rect_t){ 0, 0, (int16_t)lw, (int16_t)h }, C_WHITE);
	int cur = sel_at(), long_ = nrow * ROW > h - 2;
	int32_t rx = lw - (long_ ? 26 : 12);
	mv_clip(s, &(mv_rect_t){ 1, 1, (int16_t)(lw - 2), (int16_t)(h - 2) });
	for (int i = top / ROW; i < nrow && i * ROW - top < h; i++) {
		int k = row[i], st = state(k);
		const struct cat_pkg *p = &S->c.p[k];
		const struct cs_here *hr = &S->here[k];
		int32_t y = 1 + i * ROW - top;
		if (i == cur) {
			mv_fill(s, &(mv_rect_t){ 1, (int16_t)y, (int16_t)(lw - 2), ROW }, C_SEL);
			mv_fill(s, &(mv_rect_t){ 1, (int16_t)y, 3, ROW }, C_ACC);
		}
		if (ic32) mv_blend(s, 12, y + 6, ic32, &(mv_rect_t){ (int16_t)(32 * (k & 15)), (int16_t)(32 * (k >> 4)), 32, 32 });
		const char *a = "";
		mv_font_t *f = r12;
		uint32_t c = C_DIM;
		if (doing(k)) { a = V.op == CO_REMOVE ? T(10, "being removed…") : T(11, "being installed…"); f = b12; c = C_ACC; }
		else if (queued(k)) { a = T(12, "in the queue"); c = C_ACC; }
		else if (page == 1) { snprintf(t, sizeof t, "%s → %s", here_show(k), p->show); a = t; f = b12; c = C_TXT; }
		else if (page == 2) {
			if (fell(k)) { a = T(145, "the one on SD2 did not start"); c = C_AMBER; }
			else if (is_sys(k) && hr->sd > hr->img && S->sys->now.next != S->sys->now.run) { a = T(130, "on SD2, starts after a restart"); c = C_ACC; }
			else if (hr->sd > hr->img && hr->img) { snprintf(t, sizeof t, T(13, "on SD2, over the built-in %s"), hr->img_show); a = t; c = C_TXT; }
			else if (hr->sd) { a = T(14, "on SD2"); c = C_TXT; }
			else a = T(15, "built in");
		}
		else if (st == CS_UPDATE) { a = T(16, "an update"); f = b12; c = C_AMBER; }
		else if (st == CS_HAVE) a = T(17, "installed");
		else if (st == CS_OLD_OS) { snprintf(t, sizeof t, T(18, "needs Malvina %ld.%ld"), (long)(p->os >> 8), (long)(p->os & 255)); a = t; }
		int32_t aw = mv_text_width(f, a, -1), bw;
		char b[80];
		if (page == 1) snprintf(b, sizeof b, "%s", size_of(p->bytes));
		else snprintf(b, sizeof b, T(19, "version %s · %s"), page == 2 ? here_show(k) : p->show, size_of(p->bytes));
		bw = mv_text_width(r12, b, -1);
		rtext(s, f, rx, y + 18, a, c);
		rtext(s, r12, rx, y + 35, b, C_DIM);
		cut_text(s, b13, 54, y + 18, p->name[ru], rx - aw - 12 - 54, C_TXT);
		cut_text(s, r12, 54, y + 35, p->about[ru], rx - bw - 12 - 54, C_DIM);
		if (i != cur) mv_fill(s, &(mv_rect_t){ 8, (int16_t)(y + ROW - 1), (int16_t)(rx - 8 + 10), 1 }, C_ROWSEP);
	}
	if (!nrow) {
		const char *e = !S ? (V.op ? T(20, "The catalogue is being read…") : T(21, "No catalogue yet: press “Check”.")) :
			page == 0 ? T(22, "Nothing found.") : page == 1 ? T(23, "Everything is up to date.") : T(24, "Nothing is installed.");
		mv_text(s, r13, (lw - mv_text_width(r13, e, -1)) / 2, h / 2, e, -1, C_DIM);
	}
	if (long_) {                            /* the bar: shown and dragged here */
		int32_t th = (h - 4) * (h - 2) / (nrow * ROW), ty = 2 + (h - 4 - th) * top / (nrow * ROW - (h - 2));
		mv_fill(s, &(mv_rect_t){ (int16_t)(lw - 15), 1, 14, (int16_t)(h - 2) }, TH(0xFFECEEF2u, TD_SIDE));
		mv_fill(s, &(mv_rect_t){ (int16_t)(lw - 15), 1, 1, (int16_t)(h - 2) }, C_SEP);
		mv_fill(s, &(mv_rect_t){ (int16_t)(lw - 12), (int16_t)ty, 9, (int16_t)th }, TH(0xFFB4BCCCu, TD_THUMB));
	}
	mv_clip(s, 0);
	mv_frame(s, &(mv_rect_t){ 0, 0, (int16_t)lw, (int16_t)h }, C_LINE);
	show(s, 10, list_y(), lw, h);
	if (page != 1) return;                  /* the line over the updates */
	mv_fill(s, &(mv_rect_t){ 0, 0, 360, 24 }, C_PAGE);
	cut_text(s, b13, 2, 16, head, 356, C_TXT);
	show(s, 10, 52, 360, 24);
}
static int32_t para(mv_surface_t *s, int32_t x, int32_t y, const char *t, int32_t wd, int lines, uint32_t c)    /* wrapped at spaces */
{
	for (; *t && lines; lines--, y += 17) {
		int32_t n = mv_text_fit(r12, t, -1, wd), len = (int32_t)strlen(t);
		if (n < len) { int32_t k = n; while (k > 0 && t[k] != ' ') k--; if (k > 0) n = k; }
		if (n <= 0) break;
		if (lines == 1 && n < len) cut_text(s, r12, x, y, t, wd, c);
		else mv_text(s, r12, x, y, t, n, c);
		for (t += n; *t == ' '; t++) ;
	}
	return y;
}
static void draw_low(void)              /* about the chosen one; over the buttons' row */
{
	mv_surface_t *s = off(92);
	char t[320];
	int k = sel_pkg(), y0 = wh - LOW;
	if (!s) return;
	mv_fill(s, &(mv_rect_t){ 0, 0, (int16_t)ww, 92 }, C_PAGE);
	int bar = 0;
	if (k >= 0) {
		const struct cat_pkg *p = &S->c.p[k];
		const struct cs_here *h = &S->here[k];
		int busy = doing(k) && V.op == CO_INSTALL;
		int32_t x = 72;
		if (page == 1 && !busy && is_sys(k)) {
			const struct sysd *d = &S->sys->d;
			snprintf(t, sizeof t, T(131, "What is new in Malvina %s"), p->show);
			cut_text(s, b13, 12, 16, t, ww - 24, C_TXT);
			for (int i = 0; i < d->nnews; i++) {
				snprintf(t, sizeof t, "• %s", d->news[i][ru]);
				cut_text(s, r12, 12, 36 + 17 * i, t, ww - 24, C_TXT);
			}
			if (S->sys->now.fell == d->ver) snprintf(t, sizeof t, "%s", T(132, "It did not start last time; the version before works. It can be tried again."));
			else snprintf(t, sizeof t, "%s", T(133, "The version before stays: if the new one does not start, the system goes back to it by itself."));
			cut_text(s, r12, 12, 76, t, ww - 24, C_DIM);
		} else if (page == 1 && !busy) {
			snprintf(t, sizeof t, T(30, "What is new in “%s” %s"), p->name[ru], p->show);
			cut_text(s, b13, 12, 16, t, ww - 24, C_TXT);
			if (p->new_show) snprintf(t, sizeof t, T(183, "The last version for this system: %s needs Malvina %ld.%ld."), p->new_show, (long)(p->new_os >> 8), (long)(p->new_os & 255));
			para(s, 12, 36, p->new_show ? t : p->news[ru] ? p->news[ru] : p->about[ru], ww - 24, 3, C_TXT);
		} else {
			if (ic48) mv_blend(s, 12, 4, ic48, &(mv_rect_t){ (int16_t)(48 * (k & 15)), (int16_t)(48 * (k >> 4)), 48, 48 });
			snprintf(t, sizeof t, "%s %s", p->name[ru], page == 2 ? here_show(k) : p->show);
			cut_text(s, b13, x, 16, t, ww - x - 12, C_TXT);
			if (busy) {
				if (is_sys(k)) snprintf(t, sizeof t, T(144, "%s of %s fetched · the system"), size_of(V.done), size_of(V.total));
				else snprintf(t, sizeof t, T(31, "%s of %s · %s"), size_of(V.done), size_of(V.total), V.file);
				cut_text(s, r12, x, 36, t, ww - x - 12, C_TXT);
				if (is_sys(k)) cut_text(s, r12, x, 80, T(134, "You can go on working: the new version starts after a restart."), ww - x - 12, C_DIM);
				else mv_text(s, r12, x, 80, T(32, "The window can be used meanwhile. If the connection is lost, the rest is fetched later."), -1, C_DIM);
				bar = 1;
			} else if (page == 2) {
				if (is_sys(k)) {
					if (fell(k)) snprintf(t, sizeof t, T(146, "This version works. The one on SD2, %s, did not start: it can be taken away, or tried again in Updates."), S->sys->now.fell_show);
					else if (h->sd > h->img) snprintf(t, sizeof t, T(135, "The system is on SD2. If it is taken away, %s works after a restart."), S->sys->now.back.show);
					else snprintf(t, sizeof t, "%s", T(136, "The system is part of the image."));
				} else if (h->sd > h->img && h->img) snprintf(t, sizeof t, T(33, "The update is on SD2. Without it the version %s of the image works."), h->img_show);
				else if (h->sd) snprintf(t, sizeof t, "%s", T(34, "The program is on SD2. What you made in it stays when it is removed."));
				else snprintf(t, sizeof t, "%s", T(35, "The program is part of the image."));
				para(s, x, 34, t, ww - x - 12, 2, C_TXT);
			} else {
				int32_t y = para(s, x, 34, p->about[ru], ww - x - 12, 2, C_TXT);
				int st = state(k);
				if (st == CS_OLD_OS) snprintf(t, sizeof t, T(36, "It needs Malvina %ld.%ld, here is %ld.%ld."), (long)(p->os >> 8), (long)(p->os & 255), (long)(oi.version >> 8), (long)(oi.version & 255));
				else if (st == CS_HAVE) snprintf(t, sizeof t, "%s", h->sd > h->img ? T(37, "Installed on SD2.") : T(35, "The program is part of the image."));
				else snprintf(t, sizeof t, T(38, "It takes %s on SD2"), size_of(p->bytes));
				size_t at = strlen(t);          /* О34: an older version, the last for this system */
				if (at && t[at - 1] == '.') at--;
				if (p->new_show && st != CS_OLD_OS) snprintf(t + at, sizeof t - at, T(182, " · %s needs Malvina %ld.%ld"), p->new_show, (long)(p->new_os >> 8), (long)(p->new_os & 255));
				mv_text(s, r12, x, y + 6, t, -1, C_DIM);
			}
		}
	}
	if (bar) {                              /* in the same picture: no flicker */
		int32_t bw = ww - 92, f = V.total ? (int32_t)((uint64_t)(bw - 4) * V.done / V.total) : 0;
		mv_fill(s, &(mv_rect_t){ 72, 46, (int16_t)bw, 14 }, C_WHITE);
		mv_frame(s, &(mv_rect_t){ 72, 46, (int16_t)bw, 14 }, C_LINE);
		if (f > 0) mv_fill(s, &(mv_rect_t){ 74, 48, (int16_t)(f > bw - 4 ? bw - 4 : f), 10 }, C_ACC);
	}
	show(s, 0, y0, ww, 92);
}
static void draw_line(void)
{
	mv_surface_t *s = off(LINE_H);
	char t[400], r[80];
	if (!s) return;
	mv_fill(s, &(mv_rect_t){ 0, 0, (int16_t)ww, LINE_H }, C_PAGE);
	mv_fill(s, &(mv_rect_t){ 0, 0, (int16_t)ww, 1 }, C_SEP);
	if (V.op == CO_INSTALL) snprintf(t, sizeof t, T(40, "One program is being installed · in the queue: %ld"), (long)nqueue);
	else if (V.op == CO_CHECK || V.op == CO_TRY) snprintf(t, sizeof t, "%s", T(41, "The catalogue is being asked…"));
	else if (page == 1) snprintf(t, sizeof t, T(42, "The catalogue was %s · nothing is installed by itself"), when());
	else if (page == 2) {
		int n = 0;
		uint32_t b = 0;
		for (int k = 0; S && k < S->c.n; k++) if (S->here[k].sd) { n += !is_sys(k); b += S->c.p[k].bytes; }
		if (S && S->sysk >= 0 && S->here[S->sysk].sd) snprintf(t, sizeof t, T(137, "On SD2: the system, programs: %ld (%s) · the built-in ones cannot be removed"), (long)n, size_of(b));
		else snprintf(t, sizeof t, T(43, "Programs on SD2: %ld (%s) · the built-in ones cannot be removed"), (long)n, size_of(b));
	} else {
		if (V.room) snprintf(r, sizeof r, T(44, "free on SD2: %s"), size_of(V.room));
		else snprintf(r, sizeof r, "%s", T(45, "no SD2 card"));
		long n = S ? S->c.n - (S->sysk >= 0) : 0;
		if (!strcmp(cs_cfg.server, CS_CDN)) snprintf(t, sizeof t, T(46, "Programs in the catalogue: %ld · %s · %s"), n, when(), r);
		else {
			char m[CS_ADDR + 20];
			if (!strcmp(cs_cfg.server, CS_DIRECT)) snprintf(m, sizeof m, "%s", mirror_name());
			else snprintf(m, sizeof m, T(47, "from %s"), host());
			snprintf(t, sizeof t, T(48, "Programs in the catalogue: %ld · %s · %s · %s"), n, when(), m, r);
		}
	}
	cut_text(s, r12, 8, 16, t, ww - 16, C_DIM);
	show(s, 0, wh - LINE_H, ww, LINE_H);
}

/* ---------------------------------------------------------------- buttons, menus */
enum { M_CHECK = 10, M_CLOSE, M_DO, M_ALL, M_RUN, M_TAKE, M_P0, M_P1, M_P2, M_DAILY, M_MIRROR, M_HIST, M_ABOUT };
static struct mv_menu_item menu[24];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t key, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, key, mods, 0, 0 };
}
enum { D_NONE = 0, D_INSTALL, D_UPDATE, D_RUN, D_STOP, D_UNQUEUE };
static int act_of(int k)                /* what the button of «Каталог» / «Обновления» does */
{
	if (k < 0) return D_NONE;
	if (doing(k)) return V.op == CO_INSTALL ? D_STOP : D_NONE;
	if (queued(k)) return D_UNQUEUE;
	int st = state(k);
	return st == CS_NEW ? D_INSTALL : st == CS_UPDATE ? D_UPDATE : st == CS_HAVE && program_of(k) ? D_RUN : D_NONE;
}
static const char *act_name(int a)
{
	return a == D_UPDATE ? T(51, "Update") : a == D_RUN ? T(52, "Run") : a == D_STOP || a == D_UNQUEUE ? T(53, "Cancel") : T(50, "Install");
}
static int can_take(int k) { return k >= 0 && (S->here[k].sd || fell(k)) && !doing(k) && !queued(k) && !V.op && !nqueue; }
static void controls(void)
{
	static char tab2[40], was[40];
	uint32_t b;
	int k = sel_pkg(), n = updates(&b), a = act_of(k);
	const struct cs_here *h = k >= 0 ? &S->here[k] : 0;
	if (n) snprintf(tab2, sizeof tab2, "%s (%d)", T(61, "Updates"), n);
	else snprintf(tab2, sizeof tab2, "%s", T(61, "Updates"));
	if (strcmp(was, tab2)) { const char *tn[3] = { T(60, "Catalogue"), tab2, T(62, "Installed") }; mv_ui_items(u, e_tabs, tn, 3); strcpy(was, tab2); }
	if (n) snprintf(head, sizeof head, T(63, "Updates: %ld, %s in all"), (long)n, size_of(b));
	else snprintf(head, sizeof head, "%s", T(64, "No updates"));
	int blue = a == D_INSTALL || a == D_UPDATE || a == D_NONE;      /* «Установить»: Enter; «Запустить», «Отмена»: plain */
	mv_ui_text(u, blue ? e_do1 : e_do1p, act_name(a));
	mv_ui_show(u, e_do1, blue);
	mv_ui_show(u, e_do1p, !blue);
	mv_ui_enable(u, e_do1, a != D_NONE);
	mv_ui_text(u, e_do2, act_name(a == D_RUN || a == D_NONE ? D_UPDATE : a));
	mv_ui_enable(u, e_do2, a != D_NONE && a != D_RUN);
	mv_ui_enable(u, e_all, n > 0 && !nqueue && V.op != CO_INSTALL);
	mv_ui_text(u, e_take, h && ((h->sd > h->img && h->img) || fell(k)) ? T(55, "Take the update away") : T(54, "Remove…"));
	mv_ui_enable(u, e_take, can_take(k));
	mv_ui_enable(u, e_hist, has_history(k) && !hw);
	mv_ui_enable(u, e_hist2, has_history(k) && !hw);
	mv_ui_enable(u, e_run, k >= 0 && (h->img || h->sd) && !doing(k) && program_of(k));
	mv_ui_enable(u, e_check, !V.op);
	nmenu = 0;
	item(T(70, "File"), 1, 0, 0, 0, 0);
	item(T(71, "Check now"), M_CHECK, V.op ? MV_MENU_OFF : 0, 1, 0x15, MV_MOD_CTRL);
	item(T(79, "Mirror…"), M_MIRROR, V.op == CO_INSTALL || V.op == CO_REMOVE || nqueue || mw ? MV_MENU_OFF : 0, 1, 0, 0);
	item("", 90, MV_MENU_SEP, 1, 0, 0);
	item(T(72, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(73, "Program"), 2, 0, 0, 0, 0);
	item(act_name(a == D_RUN ? D_INSTALL : a), M_DO, a == D_NONE || a == D_RUN ? MV_MENU_OFF : 0, 1, 0, 0);
	item(T(56, "Update all"), M_ALL, n > 0 && !nqueue && V.op != CO_INSTALL ? 0 : MV_MENU_OFF, 1, 0, 0);
	item(T(52, "Run"), M_RUN, k >= 0 && (h->img || h->sd) && program_of(k) ? 0 : MV_MENU_OFF, 1, 0, 0);
	item(T(54, "Remove…"), M_TAKE, can_take(k) ? 0 : MV_MENU_OFF, 1, 0x4C, MV_MOD_CTRL);
	item("", 92, MV_MENU_SEP, 1, 0, 0);
	item(T(184, "History of changes…"), M_HIST, has_history(k) && !hw && !mw ? 0 : MV_MENU_OFF, 1, 0x0B, MV_MOD_CTRL);
	item(T(74, "View"), 3, 0, 0, 0, 0);
	item(T(60, "Catalogue"), M_P0, page == 0 ? MV_MENU_CHECKED : 0, 1, 0x3A, 0);
	item(T(61, "Updates"), M_P1, page == 1 ? MV_MENU_CHECKED : 0, 1, 0x3B, 0);
	item(T(62, "Installed"), M_P2, page == 2 ? MV_MENU_CHECKED : 0, 1, 0x3C, 0);
	item("", 91, MV_MENU_SEP, 1, 0, 0);
	item(T(65, "Check once a day"), M_DAILY, cs_cfg.daily ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item(T(75, "Help"), 4, 0, 0, 0, 0);
	item(T(76, "About"), M_ABOUT, 0, 1, 0, 0);
	mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void refresh(void)
{
	fill_rows();
	controls();
	draw_list();
	draw_low();
	draw_line();
}
static void see(int i)                  /* row i on the screen, chosen */
{
	if (!nrow) return;
	if (i < 0) i = 0;
	if (i >= nrow) i = nrow - 1;
	strcpy(sel[page], S->c.p[row[i]].id);
	if (i * ROW < top) top = i * ROW;
	if ((i + 1) * ROW - top > list_h() - 2) top = (i + 1) * ROW - (list_h() - 2);
	controls();
	draw_list();
	draw_low();
}
static void set_page(int p)
{
	page = p;
	top = 0;
	mv_ui_set(u, e_tabs, p);
	refresh();
}
static void build(void)
{
	struct mv_ui_item it = { .size = sizeof it };
#define ADD(kind_, fl_, x_, y_, w_, h_, pg_, text_) (it.kind = (kind_), it.flags = (fl_), it.x = (int16_t)(x_), it.y = (int16_t)(y_), \
	it.w = (int16_t)(w_), it.h = (int16_t)(h_), it.page = (uint8_t)(pg_), it.tabs = (int16_t)e_tabs, it.text = (text_), mv_ui_add(u, &it))
	e_tabs = ADD(MV_UI_TABS, MV_UI_WIDE, 10, 10, CW - 20, 28, 0, 0);
	const char *tn[3] = { T(60, "Catalogue"), T(61, "Updates"), T(62, "Installed") };
	mv_ui_items(u, e_tabs, tn, 3);
	ADD(MV_UI_OWN, MV_UI_WIDE | MV_UI_TALL, 10, 84, CW - 20, CH - LOW - 10 - 84, 1, 0);
	ADD(MV_UI_OWN, MV_UI_WIDE | MV_UI_TALL, 10, 84, CW - 20, CH - LOW - 10 - 84, 2, 0);
	ADD(MV_UI_OWN, MV_UI_WIDE | MV_UI_TALL, 10, 54, CW - 20, CH - LOW - 10 - 54, 3, 0);
	ADD(MV_UI_OWN, MV_UI_WIDE | MV_UI_BOTTOM, 0, CH - LOW, CW, 92, 0, 0);
	ADD(MV_UI_OWN, MV_UI_WIDE | MV_UI_BOTTOM, 0, CH - LINE_H, CW, LINE_H, 0, 0);
	it.hint = T(66, "Find");
	it.max = sizeof find - 1;
	e_find = ADD(MV_UI_FIELD, 0, 10, 50, 250, 0, 1, "");
	it.hint = 0;
	it.max = 0;
	e_kind = ADD(MV_UI_DROP, MV_UI_RIGHT, CW - 160, 50, 150, 0, 1, 0);
	const char *kn[5] = { T(80, "All kinds"), T(81, "Games"), T(82, "Applications"), T(83, "Network"), T(84, "System") };
	mv_ui_items(u, e_kind, kn, 5);
	ADD(MV_UI_OWN, 0, 10, 52, 360, 24, 2, 0);
	e_all = ADD(MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_DEFAULT, CW - 140, 50, 130, 0, 2, T(56, "Update all"));
	e_do1 = ADD(MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM | MV_UI_DEFAULT, CW - 130, CH - 60, 120, 0, 1, T(50, "Install"));
	e_do1p = ADD(MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM | MV_UI_HIDDEN, CW - 130, CH - 60, 120, 0, 1, T(52, "Run"));
	e_hist = ADD(MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM, CW - 310, CH - 60, 170, 0, 1, T(184, "History of changes…"));
	it.value = cs_cfg.daily;
	e_daily = ADD(MV_UI_CHECK, MV_UI_BOTTOM, 12, CH - 54, 300, 0, 2, T(65, "Check once a day"));
	it.value = 0;
	e_do2 = ADD(MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM, CW - 130, CH - 60, 120, 0, 2, T(51, "Update"));
	e_run = ADD(MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM, CW - 290, CH - 60, 120, 0, 3, T(52, "Run"));
	e_take = ADD(MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM, CW - 160, CH - 60, 150, 0, 3, T(54, "Remove…"));
	e_hist2 = ADD(MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM, CW - 470, CH - 60, 170, 0, 3, T(184, "History of changes…"));
	e_check = ADD(MV_UI_BUTTON, MV_UI_RIGHT, CW - 120, 6, 110, 0, 0, T(67, "Check"));      /* О50: in the row of the tabs, on every page */
#undef ADD
}

/* ---------------------------------------------------------------- orders */
static void tell(const char *t)
{
	const char *b[1] = { "OK" };
	mv_ui_alert(u, T(0, "Catalogue of programs"), t, b, 1);
}
static int32_t tell_mirror(const char *t)       /* with «Зеркало…»: the answer in ui_act */
{
	const char *b[2] = { "OK", T(79, "Mirror…") };
	return mv_ui_alert(u, T(0, "Catalogue of programs"), t, b, 2);
}
static void next_order(void)
{
	while (nqueue && !V.op) {
		int k = by_id(queue[0]);
		memmove(queue[0], queue[1], sizeof queue[0] * (size_t)--nqueue);
		if (k >= 0 && cs_order(CO_INSTALL, S, k)) { cs_look(&V); break; }
	}
}
static int in_ids(char (*l)[PKG_ID + 1], int n, const char *id) { for (int i = 0; i < n; i++) if (!strcmp(l[i], id)) return 1; return 0; }
static void put_id(char (*l)[PKG_ID + 1], int *n, const char *id) { if (*n <= CAT_MAX && !in_ids(l, *n, id)) snprintf(l[(*n)++], sizeof *l, "%s", id); }
static void done_with(const char *id, int e)    /* one of the queue ended: does the rest go on? */
{
	in_row = e == CSE_NET || e == CSE_DISK ? in_row + 1 : 0;
	if (e == CSE_OK) return;
	if (e == CSE_STOP) { nqueue = 0; return; }
	if (e == CSE_BUSY) { put_id(waits, &nwaits, id); return; }
	int halt = e == CSE_CARD || in_row >= 2;        /* no card; no connection: not each of the rest in its turn */
	if ((e == CSE_NET || e == CSE_SUM) && !halt && nqueue && nqueue <= CAT_MAX && !in_ids(again, nagain, id)) {     /* once more, after the others; the system stays the last */
		int at = is_sys(by_id(queue[nqueue - 1])) ? nqueue - 1 : nqueue;
		put_id(again, &nagain, id);
		memmove(queue[at + 1], queue[at], sizeof queue[0] * (size_t)(nqueue++ - at));
		snprintf(queue[at], sizeof queue[at], "%s", id);
		return;
	}
	if (!nmissed || halt) missed_e = e;
	nnone += e == CSE_NONE;                  /* asked and answered: the rest goes on, not tried again */
	put_id(missed, &nmissed, id);
	for (int i = 0; halt && i < nqueue; i++) put_id(missed, &nmissed, queue[i]);
	if (halt) nqueue = 0;
}
static const char *names(char (*l)[PKG_ID + 1], int n)  /* «Audius, Шахматы и ещё 3» */
{
	static char b[2][300];
	static int w;
	char *s = b[w ^= 1];
	int at = 0, show = n > 3 ? 2 : n;
	for (int i = 0; i < show; i++) {
		int k = by_id(l[i]);
		at += snprintf(s + at, sizeof b[0] - (size_t)at, "%s%s", i ? ", " : "", k >= 0 ? S->c.p[k].name[ru] : l[i]);
		if (at > 220) { show = i + 1; break; }
	}
	if (n == show) return s;
	static char m[340];
	snprintf(m, sizeof m, T(149, "%s and %ld more"), s, (long)(n - show));
	return m;
}
static int32_t ask_told, ask_mirror;
static void offer_restart(const char *t);
static void report(void)                /* the queue has ended: what was not done, in one message; then the restart */
{
	static char t[800];
	int e = missed_e, one = nmissed + nwaits == 1, at = 0, net = nmissed && (e == CSE_NET || e == CSE_NONE);
	t[0] = 0;
	if (nmissed && e == CSE_CARD) at = snprintf(t, sizeof t, "%s", T(107, "The SD2 card is out or cannot be written."));
	else if (nmissed && e == CSE_FULL) at = snprintf(t, sizeof t, "%s", T(108, "Not enough room on SD2."));
	else if (nmissed && e == CSE_DISK) at = snprintf(t, sizeof t, "%s", T(109, "The SD2 card gave an error."));
	else if (one && nmissed && e == CSE_NET) snprintf(t, sizeof t, T(105, "“%s” is not installed: the connection was lost.\nWhat was fetched stays: install it again later."), names(missed, 1));
	else if (one && nmissed && e == CSE_NONE) snprintf(t, sizeof t, T(162, "“%s” is not installed.\nThe mirror %s does not have its file yet."), names(missed, 1), host());
	else if (one && nmissed) snprintf(t, sizeof t, T(106, "“%s”: a file came damaged.\nIt was deleted, the version before is in its place."), names(missed, 1));
	else if (one) snprintf(t, sizeof t, T(110, "“%s” is running.\nIt will be done when Malvina starts next time."), names(waits, 1));
	int why = at;                           /* the window has 4 lines: the shortest that says it */
	if (!one && nmissed) {
		if (at) at += snprintf(t + at, sizeof t - (size_t)at, "\n");
		at += snprintf(t + at, sizeof t - (size_t)at, T(147, "Not installed: %s."), names(missed, nmissed));
		if (!why && !nwaits && nnone == nmissed) {
			t[at++] = '\n';
			snprintf(t + at, sizeof t - (size_t)at, T(163, "The mirror %s does not have these files yet."), host());
		} else if (!why && !nwaits) snprintf(t + at, sizeof t - (size_t)at, "\n%s", T(150, "What was fetched stays: try again later."));
	}
	if (!one && nwaits && !why) {
		if (at) at += snprintf(t + at, sizeof t - (size_t)at, "\n");
		snprintf(t + at, sizeof t - (size_t)at, T(148, "Running, ready after a restart: %s."), names(waits, nwaits));
	}
	nagain = nmissed = nwaits = nnone = in_row = 0;
	if (t[0]) {
		const char *b[1] = { "OK" };
		ask_told = net ? tell_mirror(t) : mv_ui_alert(u, T(0, "Catalogue of programs"), t, b, 1);
		if (ask_told > 0) return;       /* the restart after its answer */
	}
	if (ready[0]) { offer_restart(ready); ready[0] = 0; }
}
static void order(int k) { if (nqueue <= CAT_MAX) strcpy(queue[nqueue++], S->c.p[k].id); next_order(); refresh(); }
static void check_now(int told) { asked = told; if (cs_order(CO_CHECK, 0, 0)) { cs_look(&V); refresh(); } }
static void run(int k)
{
	char p[120];
	const char *f = k >= 0 ? program_of(k) : 0;
	if (!f) return;
	snprintf(p, sizeof p, "/disk/%s", f);
	if (mv_app_open(p, 0) < 0) tell(T(90, "The program did not start."));
}
static void act(int k)
{
	switch (act_of(k)) {
	case D_INSTALL: case D_UPDATE:
		if (!V.room && !V.op) { tell(T(91, "There is nowhere to install to: no SD2 card.\nPut the card in and press again.")); cs_order(CO_LOAD, 0, 0); return; }
		order(k);
		break;
	case D_RUN: run(k); break;
	case D_STOP: cs_stop(); break;
	case D_UNQUEUE:
		for (int i = 0; i < nqueue; i++)
			if (!strcmp(queue[i], S->c.p[k].id)) { memmove(queue[i], queue[i + 1], sizeof queue[0] * (size_t)(--nqueue - i)); break; }
		refresh();
		break;
	}
}
static int32_t ask_take, ask_again;
static void offer_restart(const char *t)
{
	const char *b[2] = { T(141, "Restart"), T(142, "Later") };
	ask_again = mv_ui_alert(u, T(0, "Catalogue of programs"), t, b, 2);
}
static int lost(void)                   /* the programs on SD2 that the system before does not run: its start takes them away */
{
	int hi = 0, lo = 0, n = 0;
	sscanf(S->sys->now.back.show, "%d.%d", &hi, &lo);
	for (int k = 0; k < S->c.n; k++) n += !is_sys(k) && S->here[k].sd && S->c.p[k].os > (hi << 8 | lo);
	return n;
}
static void take(int k)
{
	char t[240];
	if (!can_take(k) || ask_take > 0) return;
	const struct cs_here *h = &S->here[k];
	if (is_sys(k) && !fell(k) && lost()) {
		snprintf(t, sizeof t, T(143, "Take Malvina %s away?\nPrograms on SD2 that need it go too: %ld."), h->sd_show, (long)lost());
		const char *b[2] = { T(93, "Remove"), T(53, "Cancel") };
		ask_take = mv_ui_alert(u, T(55, "Take the update away"), t, b, 2);
		removing = k;
		return;
	}
	if (fell(k) || (h->sd > h->img && h->img)) { if (cs_order(CO_REMOVE, S, k)) { cs_look(&V); refresh(); } return; }    /* only the built-in again: not asked */
	snprintf(t, sizeof t, T(92, "Remove “%s”?\nWhat you made in it stays in Documents."), S->c.p[k].name[ru]);
	const char *b[2] = { T(93, "Remove"), T(53, "Cancel") };
	ask_take = mv_ui_alert(u, T(94, "Remove a program"), t, b, 2);
	removing = k;
}
static void icons_up(void)
{
	if (ic32) mv_surface_free(ic32);
	if (ic48) mv_surface_free(ic48);
	ic32 = ic48 = 0;
	if (!S || (!S->icons && S->sysk < 0)) return;
	uint32_t rows = (uint32_t)(S->c.n + 15) / 16;
	ic32 = mv_surface_new(512, 32 * rows, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	ic48 = mv_surface_new(768, 48 * rows, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	for (int k = 0; k < S->c.n; k++) {
		const uint8_t *p = is_sys(k) ? SYS_ICON : S->icons ? S->icons + k * CAT_ICON : 0;
		if (!p) continue;
		if (ic32) mv_put(ic32, 32 * (k & 15), 32 * (k >> 4), p, 32, 32, 64, MV_FMT_ARGB4444);
		if (ic48) mv_put(ic48, 48 * (k & 15), 48 * (k >> 4), p + 2048, 48, 48, 96, MV_FMT_ARGB4444);
	}
	free(S->icons);                         /* in the video memory now */
	S->icons = 0;
}
/* ---------------------------------------------------------------- О32: «Зеркало каталога» */
#define MW 458
#define MH 280
static int32_t m_r[3], m_own, m_bar, m_ok, m_no;
static int m_want, m_try;               /* an address to be asked when the task is free; being asked */
static uint64_t m_t0;
static char m_addr[CS_ADDR], m_msg[2][160];
static int m_bad;
static void mirror_msg(void)
{
	mv_surface_t *s = mv_win_surface(mw);
	int busy = m_want || m_try, h = busy ? 24 : 46;         /* the bar under it */
	if (!s) return;
	mv_fill(s, &(mv_rect_t){ 18, 188, MW - 36, (int16_t)h }, C_PAGE);
	cut_text(s, r12, 18, busy ? 206 : 200, m_msg[0], MW - 36, m_bad ? C_RED : C_TXT);
	cut_text(s, r12, 18, 217, busy ? "" : m_msg[1], MW - 36, C_TXT);
	mv_win_update(mw, &(mv_rect_t){ 18, 188, MW - 36, (int16_t)h });
}
static void mirror_text(void)           /* what ui does not know: gone whenever it draws the window (mv_ui_show too) */
{
	mv_surface_t *s = mv_win_surface(mw);
	if (!s) return;
	mv_fill(s, &(mv_rect_t){ 18, 12, MW - 36, 20 }, C_PAGE);        /* drawn again: not over itself */
	mv_fill(s, &(mv_rect_t){ MW - 218, 44, 200, 46 }, C_PAGE);
	mv_fill(s, &(mv_rect_t){ 42, 156, MW - 60, 20 }, C_PAGE);
	cut_text(s, b13, 18, 26, T(165, "Where the programs and updates are fetched from"), MW - 36, C_TXT);
	rtext(s, r12, MW - 18, 57, T(166, "the fastest as a rule"), C_DIM);
	rtext(s, r12, MW - 18, 85, T(167, "slower when the server is far"), C_DIM);
	cut_text(s, r12, 42, 170, T(168, "The catalogue's signature is checked from any address."), MW - 60, C_DIM);
	mirror_msg();
	mv_win_update(mw, 0);
}
static void mirror_draw(void) { mv_ui_draw(mu); mirror_text(); }
static int mirror_pick(void) { return mv_ui_get(mu, m_r[2]) > 0 ? 2 : mv_ui_get(mu, m_r[1]) > 0; }
static void mirror_state(void)          /* the elements by what is going on */
{
	int busy = m_want || m_try;
	for (int k = 0; k < 3; k++) mv_ui_enable(mu, m_r[k], !busy);
	mv_ui_enable(mu, m_own, !busy && mirror_pick() == 2);
	mv_ui_enable(mu, m_ok, !busy);
	mv_ui_show(mu, m_bar, busy);
	mirror_text();
}
static void mirror_fail(const char *t)
{
	m_bad = 1;
	snprintf(m_msg[0], sizeof m_msg[0], "%s", t);
	snprintf(m_msg[1], sizeof m_msg[1], T(169, "The one before stays: %s."), mirror_name());
	mirror_state();
	if (mirror_pick() == 2) mv_ui_focus(mu, m_own);
}
static void mirror_close(void)
{
	if (!mw) return;
	if (m_try) cs_stop();
	m_want = m_try = 0;
	mv_ui_free(mu);
	mv_win_close(mw);
	mu = 0;
	mw = 0;
	controls();
}
static void mirror_open(void)
{
	if (mw || hw || V.op == CO_INSTALL || V.op == CO_REMOVE || nqueue) return;
	mv_rect_t c;
	mv_win_rect(w, &c, 0);
	struct mv_win_new n = { sizeof n, T(164, "The catalogue's mirror"), c.x + (c.w - MW) / 2, c.y + (c.h - MH) / 2, MW, MH, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	if (!(mw = mv_win_open(&n))) return;
	if (!(mu = mv_ui_new(mw))) { mv_win_close(mw); mw = 0; return; }
	int at = !strcmp(cs_cfg.server, CS_CDN) ? 0 : !strcmp(cs_cfg.server, CS_DIRECT) ? 1 : 2;
	const char *rn[3] = { T(160, "karabas.uk through Cloudflare"), T(161, "karabas.uk directly"), T(170, "An address of your own") };
	struct mv_ui_item it = { .size = sizeof it };
#define ADD(kind_, fl_, x_, y_, w_, text_) (it.kind = (kind_), it.flags = (fl_), it.x = (int16_t)(x_), it.y = (int16_t)(y_), it.w = (int16_t)(w_), it.text = (text_), mv_ui_add(mu, &it))
	it.group = 1;
	for (int k = 0; k < 3; k++) { it.value = k == at; m_r[k] = ADD(MV_UI_RADIO, 0, 18, 44 + 28 * k, 0, rn[k]); }
	it.group = 0;
	it.value = 0;
	it.hint = T(171, "http://address/folder");
	it.max = CS_ADDR - 1;
	m_own = ADD(MV_UI_FIELD, 0, 42, 126, MW - 60, cs_cfg.own);
	it.hint = 0;
	it.max = 200;
	m_bar = ADD(MV_UI_PROGRESS, MV_UI_HIDDEN, 18, 214, MW - 36, "");
	it.max = 0;
	m_no = ADD(MV_UI_BUTTON, MV_UI_CANCEL, MW - 224, MH - 38, 90, T(53, "Cancel"));
	m_ok = ADD(MV_UI_BUTTON, MV_UI_DEFAULT, MW - 124, MH - 38, 110, T(172, "Apply"));
#undef ADD
	m_want = m_try = m_bad = 0;
	m_msg[0][0] = m_msg[1][0] = 0;
	mirror_state();
	mv_ui_focus(mu, m_r[at]);
	mirror_draw();
	controls();
}
static void mirror_apply(void)
{
	char t[256];
	int k = mirror_pick();
	mv_ui_text_get(mu, m_own, t, sizeof t);
	int r = k == 2 ? cat_addr(t, m_addr, sizeof m_addr) : CA_OK;
	if (k < 2) strcpy(m_addr, k ? CS_DIRECT : CS_CDN);
	if (r != CA_OK) { mirror_fail(r == CA_HTTPS ? T(173, "An http:// address is needed: https does not work here.") : T(174, "This is not an address: http://address/folder is needed.")); return; }
	if (k == 2) mv_ui_text(mu, m_own, m_addr);
	struct mv_net_status st = { .size = sizeof st };
	if (mv_net_status(&st) < 0 || !st.joined) { mirror_fail(T(175, "There is no network: it is set up in Settings.")); return; }
	if (V.op == CO_CHECK) cs_stop();        /* of the address before: not waited for */
	m_want = 1;
	m_bad = 0;
	m_t0 = mv_time_us();
	cat_host(m_addr, t, sizeof t);
	snprintf(m_msg[0], sizeof m_msg[0], T(176, "Fetching the catalogue from %s…"), t);
	mv_ui_set(mu, m_bar, 0);
	mirror_state();
}
static void mirror_done(int e)          /* CO_TRY ended */
{
	if (!mw || !m_try) return;              /* cancelled meanwhile */
	m_try = 0;
	if (e != CSE_OK) {
		mirror_fail(e == CSE_NONE ? T(177, "There is no catalogue at this address.") : e == CSE_SIG ? T(178, "The catalogue's signature is wrong.") : e == CSE_NEW ? T(179, "The catalogue is of a newer kind: update Malvina.")
			    : e == CSE_DISK ? T(104, "Not enough memory.") : T(180, "The address does not answer."));
		return;
	}
	strcpy(cs_cfg.server, m_addr);
	if (strcmp(m_addr, CS_CDN) && strcmp(m_addr, CS_DIRECT)) strcpy(cs_cfg.own, m_addr);
	cs_cfg_write();
	checked = mv_clock();
	cs_updates_put(S, checked, ru);
	mirror_close();
}
static void mirror_tick(void)
{
	if (m_want && !V.op && cs_try(m_addr)) { m_want = 0; m_try = 1; cs_look(&V); draw_line(); }
	if (!m_want && !m_try) return;
	uint32_t d = (uint32_t)((mv_time_us() - m_t0) / 100000);        /* 20 s: the time an answer is waited for */
	mv_ui_set(mu, m_bar, d > 195 ? 195 : (int32_t)d);
}
static void mirror_event(const struct mv_event *e)      /* 0: the time only */
{
	struct mv_ui_act a = { .size = sizeof a };
	if (e && e->type == MV_EV_CLOSE) { mirror_close(); return; }
	if (e && e->type == MV_EV_KEY_DOWN && (e->mods & MV_MOD_CTRL) && !(e->mods & (MV_MOD_ALT | MV_MOD_GUI))) {      /* the field's: ui leaves them to the program */
		uint32_t op = e->key == 0x04 ? MV_UI_ALL : e->key == 0x06 ? MV_UI_COPY : e->key == 0x1B ? MV_UI_CUT : e->key == 0x19 ? MV_UI_PASTE : e->key == 0x1D ? MV_UI_UNDO : 0;
		if (op) { mv_ui_edit(mu, op); return; }
	}
	int r = mv_ui_event(mu, e, &a);
	if (e && e->type == MV_EV_LOOK) mirror_draw();
	if (r != 1) return;
	if (a.what == MV_UI_PRESS && a.id == m_no) mirror_close();
	else if (a.what == MV_UI_PRESS && a.id == m_ok) mirror_apply();
	else if (a.what == MV_UI_CHANGE) {
		m_msg[0][0] = m_msg[1][0] = 0;
		mirror_state();
		if (a.id == m_r[2]) mv_ui_focus(mu, m_own);
	}
}

/* ---------------------------------------------------------------- О34: «История изменений» (docs/sketches/o34-changes.png) */
#define HW 540
#define HH 384
#define HL_H (HH - 12 - 50)                     /* the list's height */
#define HL_W (HW - 24)
#define HN 2400                                 /* lines at most */
static mv_ui_t *hu;
static mv_surface_t *hs;
static int32_t h_close, h_again;
static char h_id[PKG_ID + 1], h_cur[PKG_SHOW + 1];      /* whose; the version here (its mark) */
static int h_sys, h_want, h_busy, h_err, h_top, h_full; /* h_err: CSE_*, 1: damaged; 0 shown */
static char *h_text;
static struct chg H;
static struct { const char *t; int16_t n, y; int16_t v; uint8_t kind; } hl[HN];       /* kind 0: a version, 1: a change, 2: its next line */
static int hn;
static void hist_lay(void)                      /* the lines, wrapped */
{
	int32_t y = 10, wd = HL_W - 28 - 22;
	hn = 0;
	for (int v = 0; v < H.nv && hn < HN; v++) {
		hl[hn].t = H.v[v].show;
		hl[hn].v = (int16_t)v;
		hl[hn].kind = 0;
		hl[hn++].y = (int16_t)y;
		y += 20;
		for (int i = H.v[v].item0; i < H.v[v].item0 + H.v[v].n; i++) {
			const char *t = H.item[i][ru];
			for (int first = 1; *t && hn < HN; first = 0) {
				int32_t n = mv_text_fit(r12, t, -1, wd), len = (int32_t)strlen(t);
				if (n < len) { int32_t k = n; while (k > 0 && t[k] != ' ') k--; if (k > 0) n = k; }
				if (n <= 0) break;
				hl[hn].t = t;
				hl[hn].n = (int16_t)n;
				hl[hn].kind = first ? 1 : 2;
				hl[hn++].y = (int16_t)y;
				y += 17;
				for (t += n; *t == ' '; t++) ;
			}
		}
		y += 8;
	}
	h_full = y;
}
static void tag_at(mv_surface_t *s, int32_t x, int32_t y, const char *t, int warm)    /* a mark after a version's date */
{
	mv_font_t *f = b11 ? b11 : b12;
	int32_t w_ = mv_text_width(f, t, -1) + 8;
	mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)w_, 14 }, warm ? TH(0xFFFDF0DEu, TD_SEL) : TH(0xFFE8EEF8u, TD_SEL));
	mv_frame(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)w_, 14 }, warm ? TH(0xFFD28C3Cu, 0xFFE6A850u) : TH(0xFF788CAAu, TD_LINE));
	mv_text(s, f, x + 4, y + 11, t, -1, warm ? C_AMBER : C_ACC);
}
static void hist_draw(void)
{
	mv_surface_t *win = mv_win_surface(hw);
	if (!win || !hs) return;
	int32_t most = h_full - (HL_H - 2);
	if (h_top > most) h_top = most;
	if (h_top < 0) h_top = 0;
	mv_fill(hs, &(mv_rect_t){ 0, 0, HL_W, HL_H }, C_WHITE);
	mv_clip(hs, &(mv_rect_t){ 1, 1, HL_W - 2, HL_H - 2 });
	if (h_busy || h_want) {
		const char *t = T(191, "The history is being fetched…");
		mv_text(hs, r13, (HL_W - mv_text_width(r13, t, -1)) / 2, HL_H / 2, t, -1, C_DIM);
	} else if (h_err) {
		cut_text(hs, b13, 12, 24, h_err == CSE_NET ? T(188, "The history did not load: no connection.") : T(189, "The history did not load: the server does not have it."), HL_W - 24, C_TXT);
		para(hs, 12, 46, T(190, "It is fetched from the catalogue's server when it is opened; then it is kept on SD2."), HL_W - 24, 3, C_DIM);
	} else {
		int cur = -1;
		for (int v = 0; v < H.nv; v++) if (h_cur[0] && !strcmp(H.v[v].show, h_cur)) cur = v;
		for (int i = 0; i < hn; i++) {
			int32_t y = hl[i].y - h_top;
			if (y < -20 || y > HL_H) continue;
			if (hl[i].kind == 0) {
				const struct chg_ver *v = &H.v[hl[i].v];
				char d[16];
				if (ru) snprintf(d, sizeof d, "%.2s.%.2s.%.4s", v->date + 8, v->date + 5, v->date);
				else snprintf(d, sizeof d, "%s", v->date);
				int32_t x = 12 + mv_text(hs, b13, 12, y + 14, v->show, -1, C_TXT) + 8;
				x += mv_text(hs, r12, x, y + 14, d, -1, C_DIM) + 8;
				if (hl[i].v == cur) tag_at(hs, x, y + 3, h_sys ? T(194, "running") : T(193, "installed"), 0);
				else if (cur > hl[i].v) tag_at(hs, x, y + 3, T(192, "new"), 1);
			} else {
				if (hl[i].kind == 1) mv_text(hs, r12, 16, y + 13, "•", -1, C_DIM);
				mv_text(hs, r12, 28, y + 13, hl[i].t, hl[i].n, C_TXT);
			}
		}
		if (h_full > HL_H - 2) {
			int32_t th = (HL_H - 4) * (HL_H - 2) / h_full, ty = 2 + (HL_H - 4 - th) * h_top / (h_full - (HL_H - 2));
			mv_fill(hs, &(mv_rect_t){ HL_W - 15, 1, 14, HL_H - 2 }, TH(0xFFECEEF2u, TD_SIDE));
			mv_fill(hs, &(mv_rect_t){ HL_W - 15, 1, 1, HL_H - 2 }, C_SEP);
			mv_fill(hs, &(mv_rect_t){ HL_W - 12, (int16_t)ty, 9, (int16_t)th }, TH(0xFFB4BCCCu, TD_THUMB));
		}
	}
	mv_clip(hs, 0);
	mv_frame(hs, &(mv_rect_t){ 0, 0, HL_W, HL_H }, C_LINE);
	mv_copy(win, 12, 12, hs, &(mv_rect_t){ 0, 0, HL_W, HL_H });
	mv_win_update(hw, &(mv_rect_t){ 12, 12, HL_W, HL_H });
}
static void hist_state(void)
{
	mv_ui_show(hu, h_again, h_err && !h_busy && !h_want);
	mv_ui_draw(hu);
	hist_draw();
}
static void hist_close(void)
{
	if (!hw) return;
	if (h_busy) cs_stop();                  /* the task free at once: an install, a check need it */
	mv_ui_free(hu);
	mv_win_close(hw);
	if (hs) mv_surface_free(hs);
	free(h_text);
	h_text = 0;
	hs = 0;
	hu = 0;
	hw = 0;
	h_want = h_busy = 0;
	controls();
}
static int has_history(int k) { return S && k >= 0 && (is_sys(k) ? S->c.chg_bytes : S->c.p[k].chg_bytes) > 0; }
static void hist_open(int k)
{
	char t[120];
	if (hw || mw || !has_history(k)) return;
	mv_rect_t c;
	mv_win_rect(w, &c, 0);
	snprintf(t, sizeof t, T(186, "History of changes — %s"), is_sys(k) ? "Malvina" : S->c.p[k].name[ru]);
	struct mv_win_new n = { sizeof n, t, c.x + (c.w - HW) / 2, c.y + (c.h - HH) / 2, HW, HH, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	if (!(hw = mv_win_open(&n))) return;
	hs = mv_surface_new(HL_W, HL_H, MV_FMT_RGB565, 0);
	if (!hs || !(hu = mv_ui_new(hw))) { if (hs) mv_surface_free(hs); hs = 0; mv_win_close(hw); hw = 0; return; }
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = MV_UI_OWN;
	it.x = 12; it.y = 12; it.w = HL_W; it.h = HL_H;
	mv_ui_add(hu, &it);
	it.kind = MV_UI_BUTTON;
	it.flags = MV_UI_HIDDEN;
	it.x = HW - 12 - 100 - 8 - 120; it.y = HH - 38; it.w = 120; it.h = 0; it.text = T(187, "Try again");
	h_again = mv_ui_add(hu, &it);
	it.flags = MV_UI_DEFAULT | MV_UI_CANCEL;
	it.x = HW - 12 - 100; it.w = 100; it.text = T(185, "Close");
	h_close = mv_ui_add(hu, &it);
	snprintf(h_id, sizeof h_id, "%s", S->c.p[k].id);
	if (is_sys(k) && oi.patch) snprintf(h_cur, sizeof h_cur, "%ld.%ld.%ld", (long)(oi.version >> 8), (long)(oi.version & 255), (long)oi.patch);
	else if (is_sys(k)) snprintf(h_cur, sizeof h_cur, "%ld.%ld", (long)(oi.version >> 8), (long)(oi.version & 255));      /* the one running */
	else snprintf(h_cur, sizeof h_cur, "%s", S->here[k].img || S->here[k].sd ? here_show(k) : "");
	h_sys = is_sys(k);
	h_want = 1;
	h_err = h_top = hn = h_full = 0;
	hist_state();
	controls();
}
static void hist_done(int e)                    /* CO_CHANGES ended */
{
	uint32_t n;
	int kept;
	char *t = cs_changes_take(&n, &kept);
	if (!hw || !h_busy) { free(t); return; }
	h_busy = 0;
	free(h_text);
	h_text = t;
	h_err = !t ? (e == CSE_NET || e == CSE_STOP ? CSE_NET : CSE_NONE) : chg_open(t, n, &H) == CE_OK ? 0 : CSE_NONE;
	if (!h_err) hist_lay();
	hist_state();
}
static void hist_tick(void)
{
	int k = by_id(h_id);
	if (!h_want || V.op) return;
	if (k >= 0 && cs_changes(S, k)) { h_want = 0; h_busy = 1; cs_look(&V); }
	else { h_want = 0; h_err = CSE_NONE; hist_state(); }    /* gone from the catalogue read again, or no history now */
}
static void hist_event(const struct mv_event *e)
{
	struct mv_ui_act a = { .size = sizeof a };
	if (e && e->type == MV_EV_CLOSE) { hist_close(); return; }
	if (e && !h_err && !h_busy && !h_want) {        /* the list scrolled: the wheel, the keys, a click on the bar */
		int32_t pg = HL_H - 40, sc = 1;
		int key = e->type == MV_EV_KEY_DOWN && !(e->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) ? (int)e->key : 0;
		if (e->type == MV_EV_WHEEL) h_top -= e->dy * 51;
		else if (key == 0x52) h_top -= 17;
		else if (key == 0x51) h_top += 17;
		else if (key == 0x4B) h_top -= pg;
		else if (key == 0x4E) h_top += pg;
		else if (key == 0x4A) h_top = 0;
		else if (key == 0x4D) h_top = h_full;
		else if (e->type == MV_EV_BUTTON_DOWN && e->button == 1 && e->x >= 12 + HL_W - 15 && e->x < 12 + HL_W && e->y >= 12 && e->y < 12 + HL_H)
			h_top += e->y - 12 < HL_H / 2 ? -pg : pg;
		else sc = 0;
		if (sc) { hist_draw(); return; }
	}
	int r = mv_ui_event(hu, e, &a);
	if (e && e->type == MV_EV_LOOK) hist_state();
	if (r != 1 || a.what != MV_UI_PRESS) return;
	if (a.id == h_close) hist_close();
	else if (a.id == h_again) { h_want = 1; h_err = 0; hist_state(); }
}

static void tick(void)                  /* what the task did */
{
	struct cs_view was = V;
	cs_look(&V);
	struct cs_set *s = cs_take();
	if (s) {
		cs_free(S);
		S = s;
		if (S->sysk >= 0) S->c.p[S->sysk].about[0] = S->c.p[S->sysk].about[1] = S->c.p[S->sysk].about[2] = T(138, "The system: the desktop, the disks, the libraries");
		icons_up();
	}
	if (V.ended != busy_seen) {
		busy_seen = V.ended;
		int k = by_id(V.id), e = V.err;
		if (was.op == CO_CHECK) {
			if (e == CSE_OK) { checked = mv_clock(); cs_updates_put(S, checked, ru); }
			else if (mw) ;                  /* another address is being chosen: told there */
			else if (e == CSE_NET && asked) ask_mirror = tell_mirror(S ? T(100, "The catalogue did not open: no connection.\nThe one read before is shown.") : T(101, "The catalogue did not open: no connection.\nThe network is set up in Settings."));
			else if (e == CSE_NONE && asked) {
				static char t[240];
				snprintf(t, sizeof t, T(181, "The catalogue did not open:\nthe mirror %s does not have it."), host());
				ask_mirror = tell_mirror(t);
			}
			else if (e == CSE_SIG) tell(T(102, "The catalogue's signature is wrong.\nIt was not taken."));
			else if (e == CSE_NEW) tell(T(103, "The catalogue is of a newer kind.\nUpdate Malvina to open it."));
			else if (e == CSE_DISK) tell(T(104, "Not enough memory."));
		} else if (was.op == CO_TRY) mirror_done(e);
		else if (was.op == CO_CHANGES) hist_done(e);
		else if (was.op == CO_INSTALL || was.op == CO_REMOVE || V.id[0]) {
			if (S) { cs_here(S); cs_updates_put(S, 0, ru); }
			done_with(V.id, e);
			if (k < 0) ;
			else if (e == CSE_OK && is_sys(k) && was.op != CO_REMOVE) {
				snprintf(ready, sizeof ready, T(139, "Malvina %s is ready\nIt starts after a restart.\nThe system will close the programs and finish writing to the disks."), S->c.p[k].show);
			} else if (e == CSE_OK && is_sys(k) && S->sys->now.run && S->sys->now.next != S->sys->now.run) {      /* the one that runs is taken away */
				snprintf(ready, sizeof ready, T(140, "Malvina %s works after a restart.\nThe system will close the programs and finish writing to the disks."), S->here[k].sd ? S->here[k].sd_show : S->here[k].img_show);
			}
		}
		next_order();
		if (!V.op && !nqueue) report();
		refresh();
	} else if (s) refresh();
	else if (V.op == CO_INSTALL && (V.done / 4096 != was.done / 4096 || strcmp(V.file, was.file))) draw_low();
}
static void about(void)
{
	const char *const what[] = { T(120, "Programs for Malvina from karabas.uk."),
		T(78, "They are installed on SD2; the image does not change."), 0 };
	mv_about_show(&(struct mv_about){ .title = T(76, "About"), .name = T(0, "Catalogue of programs"), .version = T(77, "Version %s"), .what = what });
}

/* ---------------------------------------------------------------- the loop */
static void daily_set(void) { cs_cfg_write(); if (S && V.room) cs_updates_put(S, 0, ru); controls(); }  /* the top bar's check too */
static int by_esc;                      /* the event was Esc or the window's cross: as OK, not the last button */
static void ui_act(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_ANSWER) {
		if (ask_told > 0 && a->id == ask_told) {
			ask_told = 0;
			if (ready[0]) { offer_restart(ready); ready[0] = 0; }
			else if (a->value == 1 && !by_esc) mirror_open();
			return;
		}
		if (ask_mirror > 0 && a->id == ask_mirror) {
			ask_mirror = 0;
			if (a->value == 1 && !by_esc) mirror_open();
			return;
		}
		if (ask_again > 0 && a->id == ask_again) {
			ask_again = 0;
			if (a->value == 0) mv_app_open("/disk/System/Power.mvx", "restart");    /* 0.10: it asks what to do */
			return;
		}
		if (a->id != ask_take) return;
		ask_take = 0;
		if (a->value == 0 && S && removing < S->c.n && can_take(removing) && cs_order(CO_REMOVE, S, removing)) { cs_look(&V); refresh(); }
		return;
	}
	if (a->id == e_tabs && a->what == MV_UI_CHANGE) { set_page(a->value); return; }
	if (a->id == e_find && a->what == MV_UI_EDIT) { mv_ui_text_get(u, e_find, find, sizeof find); top = 0; refresh(); return; }
	if (a->id == e_kind && a->what == MV_UI_CHANGE) { kind = a->value; top = 0; refresh(); return; }
	if (a->id == e_daily && a->what == MV_UI_CHANGE) { cs_cfg.daily = a->value; daily_set(); return; }
	if (a->what != MV_UI_PRESS) return;
	if (a->id == e_do1 || a->id == e_do1p || a->id == e_do2) act(sel_pkg());
	else if (a->id == e_all) { for (int k = 0; S && k < S->c.n; k++) if (state(k) == CS_UPDATE && !doing(k) && !queued(k)) strcpy(queue[nqueue++], S->c.p[k].id); next_order(); refresh(); }
	else if (a->id == e_check) check_now(1);
	else if (a->id == e_run) run(sel_pkg());
	else if (a->id == e_take) take(sel_pkg());
	else if (a->id == e_hist || a->id == e_hist2) hist_open(sel_pkg());
}
static void menu_act(uint32_t id)
{
	struct mv_ui_act a = { .size = sizeof a, .what = MV_UI_PRESS };
	switch (id) {
	case M_CHECK: check_now(1); break;
	case M_CLOSE: quit = 1; break;
	case M_DO: act(sel_pkg()); break;
	case M_ALL: a.id = e_all; ui_act(&a); break;
	case M_RUN: run(sel_pkg()); break;
	case M_TAKE: take(sel_pkg()); break;
	case M_P0: case M_P1: case M_P2: set_page((int)(id - M_P0)); break;
	case M_DAILY: cs_cfg.daily = !cs_cfg.daily; mv_ui_set(u, e_daily, cs_cfg.daily); daily_set(); break;
	case M_MIRROR: mirror_open(); break;
	case M_HIST: hist_open(sel_pkg()); break;
	case M_ABOUT: about(); break;
	}
}
static int drag = -1;                   /* the bar held: where in the thumb */
static int in_list(const struct mv_event *e) { return e->x >= 10 && e->x < ww - 10 && e->y >= list_y() && e->y < list_y() + list_h(); }
static void drag_to(int32_t y)
{
	int32_t h = list_h(), th = (h - 4) * (h - 2) / (nrow * ROW), room = h - 4 - th;
	if (room > 0) top = (y - list_y() - 2 - drag) * (nrow * ROW - (h - 2)) / room;
	draw_list();
}
static int own(const struct mv_event *e)        /* 1: taken here */
{
	int32_t h = list_h(), full = nrow * ROW;
	switch (e->type) {
	case MV_EV_KEY_DOWN: {
		if (e->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) return 0;
		int i = sel_at(), pg = h / ROW;
		if (e->key == 0x52) see(i - 1);
		else if (e->key == 0x51) see(i + 1);
		else if (e->key == 0x4B) see(i - pg);
		else if (e->key == 0x4E) see(i + pg);
		else return 0;
		return 1;
	}
	case MV_EV_WHEEL:
		if (!in_list(e)) return 0;
		top -= e->dy * ROW;
		draw_list();
		return 1;
	case MV_EV_BUTTON_DOWN:
		if (e->button != 1 || !in_list(e)) return 0;
		mv_ui_focus(u, 0);
		if (full > h - 2 && e->x >= ww - 10 - 15) {
			int32_t th = (h - 4) * (h - 2) / full, ty = 2 + (h - 4 - th) * top / (full - (h - 2)), y = e->y - list_y();
			if (y < ty) { top -= h - ROW; draw_list(); }
			else if (y >= ty + th) { top += h - ROW; draw_list(); }
			else drag = y - ty;
			return 1;
		}
		{
			int i = (e->y - list_y() - 1 + top) / ROW;
			if (i >= 0 && i < nrow) see(i);
		}
		return 1;
	case MV_EV_MOUSE_MOVE:
		if (drag < 0) return 0;
		drag_to(e->y);
		return 1;
	case MV_EV_BUTTON_UP:
		if (drag < 0) return 0;
		drag = -1;
		return 1;
	}
	return 0;
}
static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r12, 0, 12, 0);
	th_font(&b12, 0, 12, MV_FONT_BOLD);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b11, 0, 11, MV_FONT_BOLD);
}
int main(int argc, char **argv)
{
	const char *l = mv_lang();
	ru = !strcmp(l, "ru") || !strcmp(l, "ol") ? 1 : !strcmp(l, "uk") || !strcmp(l, "zm") ? 2 : 0;
	if (argc > 1 && !strcmp(argv[1], "-check")) return cs_daily(ru);
	l10n_cat = mv_cat_open("catalog");
	mv_os_info(&oi);
	cs_cfg_read();
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Catalogue of programs"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 520, 380 };
	if (!(w = mv_win_open(&n)) || !(u = mv_ui_new(w)) || !cs_start()) return 1;
	checked = cs_checked();
	build();
	cs_order(CO_LOAD, 0, 0);
	cs_look(&V);
	mv_ui_draw(u);
	refresh();
	int loaded = 0, card = 0, stale = 0;
	mv_port_t *watch = mv_port_create(0);   /* the card put in, taken out */
	if (watch) mv_volume_watch(watch, 1);
	mv_port_t *dw = mv_port_create(0);      /* О34: the card's catalogue files: a check by another process (wm's "-check") */
	if (dw) mv_dir_watch(dw, 2, PKG_DIR);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		uint32_t t = mv_ui_timeout(u), mt = mw ? mv_ui_timeout(mu) : t, ht = hw ? mv_ui_timeout(hu) : t;
		if (mt < t) t = mt;
		if (ht < t) t = ht;
		int got = mv_event(&e, t < 100000 ? t : 100000) == 1;
		if (th_new()) { fonts(); mv_ui_draw(u); refresh(); if (mw) mirror_draw(); if (hw) { if (!h_err && h_text) hist_lay(); hist_state(); } }
		tick();
		for (struct mv_msg *m; watch && (m = mv_msg_get(watch)); mv_free(m)) { card = 1; if (dw) mv_dir_watch(dw, 2, PKG_DIR); }
		for (struct mv_msg *m; dw && (m = mv_msg_get(dw)); mv_free(m)) stale = 1;
		if (stale && loaded && !V.op && !mw && !hw) {     /* checked since it was read: the card's catalogue again (the list, the updates) */
			int64_t c = cs_checked();
			if (c == checked) stale = 0;
			else if (cs_order(CO_LOAD, 0, 0)) { stale = 0; checked = c; cs_look(&V); }
		}
		if (card && !V.op && cs_order(CO_LOAD, 0, 0)) { card = 0; cs_look(&V); }
		if (mw) mirror_tick();
		if (hw) hist_tick();
		if (!loaded && V.ended && !m_want && !m_try) {               /* the card's shown; older than a day: asked again at once */
			loaded = 1;
			int64_t now = mv_clock();
			if (!S || now < checked || now - checked >= 86400) check_now(!S);
		}
		by_esc = got && (e.type == MV_EV_CLOSE || (e.type == MV_EV_KEY_DOWN && e.key == 0x29));
		if (!got) { if (mw) mirror_event(0); if (hw) hist_event(0); if (mv_ui_event(u, 0, &a) == 1) ui_act(&a); continue; }
		if (mw && e.win == mw) { mirror_event(&e); continue; }
		if (hw && e.win == hw) { hist_event(&e); continue; }
		if ((mw || hw) && e.win == w) {         /* under it nothing is pressed */
			if (e.type == MV_EV_BUTTON_DOWN) mv_win_show(mw ? mw : hw, 2);
			if (e.type == MV_EV_BUTTON_DOWN || e.type == MV_EV_WHEEL || e.type == MV_EV_KEY_DOWN || e.type == MV_EV_CHAR || (e.type == MV_EV_MENU && e.key != M_CLOSE)) continue;
		}
		if (e.win == w) {
			if (e.type == MV_EV_CLOSE) { quit = 1; continue; }
			if (e.type == MV_EV_MENU && e.key >= M_CHECK && e.key <= M_ABOUT) { menu_act(e.key); continue; }
			if (e.type == MV_EV_RESIZE) {
				ww = e.w;
				wh = e.h;
				if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
				refresh();
				continue;
			}
			if (own(&e)) continue;
		}
		if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
	}
	mv_volume_watch(0, 0);
	if (dw) mv_dir_watch(dw, 0, 0);
	mirror_close();
	hist_close();
	cs_quit();
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
