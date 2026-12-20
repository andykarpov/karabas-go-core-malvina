/* Malvina OS: /disk/Programs/Audius.mvx, «Audius» (Н3.3; the approved sketch n3-audius.png A..H): an unofficial client
 * of the Audius API (no key), played by the ZiFi32 module (mv_net_play MV_PLAY_URL, the fetches mv_net_fetch).
 * - The window opens over the work area (as «развернуть»), resizable; F11 / «Вид → Во весь экран»: wm's full screen
 *   (OS-API 80: the rows 52, the covers 44, the bar's 96).
 * - Tabs: «Популярное» (/tracks/trending, the period: week / month / all time), «Поиск» (/tracks/search; the field
 *   keeps the focus: letters go there), «Жанры» (51 and «Все жанры» in columns; Enter: the genre's popular). A track's
 *   artist (A): /users/{id}/tracks, «Назад» back. Lists of 20, the next 20 asked at the end of the list.
 * - The track list is the program's own (rows with a cover); the scroll bar is ui's. Enter / a double click plays.
 * - The bar: the cover, the title, the artist, ⏮ « ▶ » ⏭, the volume (MV_PLAY_VOLUME), the module's 16 bands, the
 *   place (a slider; « » ±10 s when the module says SEEKABLE: else grey, sketch H). A track: /tracks?id= right before
 *   (the stream URL is signed for a while), then its sources (the URL, its mirrors) one by one; a track that does not
 *   play: the next one (three in a row: stop).
 * - The net task (its own, as the Player's feeder): one fetch at a time (MV_EBUSY otherwise) - the stream first, then
 *   a list, then the covers of the rows in sight. Each answer carries its view's generation: a late one is dropped.
 * - Covers: 150x150 JPEG of the API, written to /ram (the RAM disk; else /disk/System/Temp), loaded fitted to 36 / 44
 *   / 72 / 96 (mv_image_load_ex) and kept as pixels in a cache of this run (au_cache).
 * - The menus' plain keys (Space, S, T, A, R, ← → Home + −) are wm's shortcuts: on «Поиск» the menu is set without
 *   them (the field takes the letters).
 * AUDIUS_API=<base> (Н3.4 tests: a server of their own); app_name "malvina". The texts: English, the catalog "audius"
 * (ru: apps/audius/ru.cat). The core (the answers, the requests, the hosts, the cache, the numbers): aucore.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "net.h"
#include "aucore.h"
#include "aicons.h"

static mv_catalog_t *l10n_cat;

#define API_BASE "https://discoveryprovider.audius.co/v1"
#define APP_NAME "malvina"
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)               /* ui's page (the bar too: ui's elements are redrawn on it) */
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_TEXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF606874u, TD_DIM)
#define C_OFF TH(0xFF969AA0u, TD_OFF)
#define C_ACC 0xFF3C5A8Cu
#define C_SUB_ON 0xFFD6DEECu             /* the sub line on a selected row */
#define C_LINE TH(0xFF969EAAu, TD_LINE)
#define C_COL_LINE TH(0xFFC8CCD2u, TD_SEP)
#define C_HEAD_TOP TH(0xFFFAFBFCu, 0xFF2E384Cu)
#define C_HEAD_BOT TH(0xFFE4E7ECu, 0xFF273144u)
#define C_BAR_LINE TH(0xFFC8CDD4u, TD_SEP)
#define C_NOPIC TH(0xFFE4E7ECu, 0xFF2E384Cu)
#define C_WARN_BG TH(0xFFFCF4E6u, 0xFF3A3222u)
#define C_WARN_LINE TH(0xFFE6BE78u, 0xFF8A6E3Cu)
#define C_METER 0xFF282C34u
#define C_GREEN 0xFF5AC86Eu
#define C_YELLOW 0xFFF0C846u
#define C_RED 0xFFE65A46u
#define STEP_MS 10000
#define CACHE_BYTES (512u * 1024u)
#define PIC_MAX (160u * 1024u)           /* a cover's JPEG at most */

static mv_win_t *w;
static mv_ui_t *u;
static mv_font_t *b13, *b14, *b15, *r13, *r12, *r11;
static int32_t W, H;                    /* the content */
static int full;                        /* wm's full screen */
static mv_sem_t *L;
static void lock(void) { if (L) mv_sem_obtain(L, MV_FOREVER); }
static void unlock(void) { if (L) mv_sem_release(L); }
static const char *base = API_BASE;

/* ---------------------------------------------------------------- the views */
enum { V_TOP, V_SEARCH, V_GENRE, V_ARTIST, V_N };       /* the lists; the genres' grid: tab 2 without a genre */
enum { T_TOP, T_SEARCH, T_GENRES };
struct view {
	struct au_list list;
	int32_t sel, top;                       /* the selected row, the first shown */
	size_t offset;                          /* the next page's */
	int more;                               /* a page was full: the next may have more */
	int loading, err;                       /* err: MV_E* of the last request, 1: a bad answer */
	uint32_t gen;
	int period, genre;                      /* V_TOP, V_GENRE */
	char query[128];                        /* V_SEARCH */
	char user_id[24], artist[128];          /* V_ARTIST */
	uint32_t followers, user_tracks;
	struct au_pic avatar;
	int has_avatar;
};
static struct view V[V_N];
static int tab = T_TOP;                  /* the active tab */
static int in_genre;                     /* tab 2: a genre's list, not the grid */
static int artist_on, artist_tab;        /* the artist's list over tab artist_tab */
static int gsel;                         /* the genres' grid: 0 all, 1.. au_genres[k - 1] */
static int period = AU_WEEK;
static struct view *cur(void)
{
	if (artist_on) return &V[V_ARTIST];
	return tab == T_TOP ? &V[V_TOP] : tab == T_SEARCH ? &V[V_SEARCH] : in_genre ? &V[V_GENRE] : 0;
}

/* ---------------------------------------------------------------- the net task's work (under L) */
static struct { int on; uint32_t gen; char url[AU_URL]; } jl[V_N];      /* a page of each list (one list's ask keeps the others') */
static struct { int on; uint32_t gen; char url[AU_URL]; } js;                      /* a track's stream */
#define CQ 24
static struct cjob { char key[48]; struct au_pic pic; int n; } cq[CQ];             /* covers, the first first */
static int ncq;
static char busy_key[48];
static struct au_cache cache;
static struct au_hosts hosts;            /* the net task's alone */
static volatile int net_quit, dirty;     /* dirty: an answer came (the window draws again) */
static mv_tid_t net_tid;
static uint32_t net_mask;
/* the stream's answer */
#define NSRC 4
static struct { int done; uint32_t gen; int err, n; char src[NSRC][AU_URL]; } sr;
static uint32_t stream_gen;

static uint8_t *fbuf;                    /* a cover's bytes */

struct sink { struct au_parse *p; uint8_t *b; uint32_t n, max; };
static int32_t fetch(const char *url, struct sink *k, const volatile int *stop)   /* 0, MV_E*, 1 a bad answer */
{
	struct mv_net_fetch f = { sizeof f, 0 };
	int32_t fd = -1;
	for (int t = 0; t < 30; t++) {          /* another program's fetch: a while */
		fd = mv_net_fetch(url, &f);
		if (fd != MV_EBUSY) break;
		mv_sleep_us(100000);
	}
	if (fd < 0) return fd;
	static uint8_t b[2048];
	int32_t r = 0;
	for (;;) {
		if (stop && *stop) { r = MV_EINTR; break; }
		int32_t n = mv_read(fd, b, sizeof b);
		if (n == 0) break;
		if (n < 0) { r = n; break; }
		if (k->p) au_parse_feed(k->p, b, (size_t)n);
		else if (k->b) {
			if (k->n + (uint32_t)n > k->max) { r = 1; break; }
			memcpy(k->b + k->n, b, (size_t)n);
			k->n += (uint32_t)n;
		}
	}
	mv_close(fd);
	return r;
}

static volatile int cover_stop;          /* a list or a stream asked: the cover's fetch dropped */
static const char *tmp_pic = "/ram/audius.jpg";
static uint8_t *decode(int n, uint32_t len, size_t *sz)   /* fbuf's JPEG fitted to n x n: [w h] RGB565 */
{
	int32_t fd = mv_open(tmp_pic, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0 && tmp_pic[1] == 'r') {      /* no RAM disk (no whole bank free) */
		tmp_pic = "/disk/System/Temp/audius.jpg";
		mv_mkdir("/disk/System/Temp", 0755);
		fd = mv_open(tmp_pic, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	}
	if (fd < 0) return 0;
	int32_t wr = mv_write(fd, fbuf, len);
	mv_close(fd);
	if (wr != (int32_t)len) return 0;
	struct mv_image_load il = { sizeof il, tmp_pic, MV_FMT_RGB565, (uint32_t)n, (uint32_t)n, 0, 0 };
	mv_surface_t *sf = mv_image_load_ex(&il);
	if (!sf) return 0;
	struct mv_surface_info si = { .size = sizeof si };
	mv_surface_info(sf, &si);
	*sz = 4 + si.w * si.h * 2;
	uint8_t *px = malloc(*sz);
	if (px) {
		px[0] = (uint8_t)(si.w >> 8); px[1] = (uint8_t)si.w; px[2] = (uint8_t)(si.h >> 8); px[3] = (uint8_t)si.h;
		if (mv_get(sf, &(mv_rect_t){ 0, 0, (int16_t)si.w, (int16_t)si.h }, px + 4, si.w * 2)) { free(px); px = 0; }
	}
	mv_surface_free(sf);
	return px;
}
/* a cover: its JPEG from the cache (another size asked before) or fetched from its sources, then decoded */
static void do_cover(struct cjob *c)
{
	uint8_t *px = 0;
	size_t sz = 0;
	uint32_t len = 0;
	char url[512], jkey[48];
	snprintf(jkey, sizeof jkey, "j%s", c->key);   /* "jaT3": the kind kept (a track's, a user's) */
	char *colon = strrchr(jkey, ':');
	if (colon) *colon = 0;
	const void *d;
	size_t dn = 0;
	lock();
	int have = fbuf && au_cache_get(&cache, jkey, &d, &dn);
	if (have && dn) { memcpy(fbuf, d, dn); len = (uint32_t)dn; }
	unlock();
	for (int k = 0; !have && fbuf; k++) {
		int h = au_pic_source(&c->pic, &hosts, 0, k, url, sizeof url);
		if (h < 0) break;
		struct sink s = { 0, fbuf, 0, PIC_MAX };
		cover_stop = 0;
		int32_t r = fetch(url, &s, &cover_stop);
		if (r == MV_EINTR) { lock(); busy_key[0] = 0; unlock(); return; }   /* asked again when in sight */
		au_host_result(&hosts, h, r == 0 ? AU_HR_OK : r == MV_ENOENT ? AU_HR_MISSING : AU_HR_FAIL);
		if (!r) { len = s.n; break; }
		if (r == MV_ENOENT || r == 1) break;
	}
	if (!have) {                            /* the JPEG kept for the other sizes (none: asked once) */
		lock();
		au_cache_put(&cache, jkey, fbuf, len);
		unlock();
	}
	if (len) px = decode(c->n, len, &sz);
	lock();
	au_cache_put(&cache, c->key, px, px ? sz : 0);
	busy_key[0] = 0;
	dirty = 1;
	unlock();
	free(px);
}

static void do_list(int vi, uint32_t gen, const char *url)
{
	struct au_list nl = { 0, 0, 0 };
	static struct au_parse p;
	au_parse_begin(&p, &nl, &hosts, 0);
	struct sink s = { &p, 0, 0, 0 };
	int32_t r = fetch(url, &s, 0);
	int e = au_parse_end(&p);
	lock();
	struct view *v = &V[vi];
	if (v->gen == gen) {
		v->loading = 0;
		if (r) v->err = r;
		else if (e) v->err = e == -2 ? MV_ENOMEM : 1;
		else {
			v->err = 0;
			for (size_t k = 0; k < nl.n; k++) {
				if (au_list_find(&v->list, nl.t[k].id) >= 0) continue;
				if (v->list.n == v->list.cap) {
					size_t c = v->list.cap ? v->list.cap * 2 : 20;
					struct au_track *t = realloc(v->list.t, c * sizeof *t);
					if (!t) break;
					v->list.t = t; v->list.cap = c;
				}
				v->list.t[v->list.n++] = nl.t[k];
			}
			v->offset += p.seen;
			v->more = p.seen >= AU_PAGE;
		}
		dirty = 1;
	}
	unlock();
	au_list_free(&nl);
}

static void do_stream(uint32_t gen, const char *url)
{
	struct au_list nl = { 0, 0, 0 };
	static struct au_parse p;
	static struct au_stream st;
	memset(&st, 0, sizeof st);
	au_parse_begin(&p, &nl, &hosts, &st);
	struct sink s = { &p, 0, 0, 0 };
	int32_t r = fetch(url, &s, 0);
	int e = au_parse_end(&p);
	au_list_free(&nl);
	lock();
	if (gen == stream_gen) {
		sr.done = 1; sr.gen = gen; sr.n = 0;
		sr.err = r ? r : e || !st.url[0] || st.cut ? 1 : 0;
		if (!sr.err)
			for (int k = 0; sr.n < NSRC && au_stream_source(&st, &hosts, k, sr.src[sr.n], AU_URL) >= 0; k++) sr.n++;
		if (!sr.n && !sr.err) sr.err = 1;
		dirty = 1;
	}
	unlock();
}

static int list_job(void)               /* under L: the shown list's first, -1 none */
{
	struct view *cv = cur();
	int ci = cv ? (int)(cv - V) : -1;
	if (ci >= 0 && jl[ci].on) return ci;
	for (int k = 0; k < V_N; k++) if (jl[k].on) return k;
	return -1;
}
static int32_t net_main(void *arg)
{
	(void)arg;
	int32_t bit = mv_signal_alloc();
	net_mask = bit >= 0 ? 1u << bit : 0;
	static char url[AU_URL];
	static struct cjob c;
	while (!net_quit) {
		int what = 0, vi = 0;
		uint32_t gen = 0;
		lock();
		if (js.on) { what = 1; gen = js.gen; memcpy(url, js.url, sizeof url); js.on = 0; }
		else if ((vi = list_job()) >= 0) { what = 2; gen = jl[vi].gen; memcpy(url, jl[vi].url, sizeof url); jl[vi].on = 0; }
		else if (ncq) {
			what = 3; c = cq[0];
			memmove(cq, cq + 1, (size_t)(--ncq) * sizeof cq[0]);
			snprintf(busy_key, sizeof busy_key, "%s", c.key);
		}
		unlock();
		if (what == 1) do_stream(gen, url);
		else if (what == 2) do_list(vi, gen, url);
		else if (what == 3) do_cover(&c);
		else mv_wait(net_mask, 1000000);
	}
	return 0;
}
static void net_kick(void) { if (net_tid && net_mask) mv_signal(net_tid, net_mask); }

/* a list's next page (or its first: v emptied before) */
static void ask_page(int vi)
{
	struct view *v = &V[vi];
	char *d = jl[vi].url;
	int n = -1;
	lock();
	switch (vi) {
	case V_TOP: n = au_req_trending(d, AU_URL, base, APP_NAME, period, -1, v->offset); break;
	case V_GENRE: n = au_req_trending(d, AU_URL, base, APP_NAME, period, v->genre, v->offset); break;
	case V_SEARCH: n = au_req_search(d, AU_URL, base, APP_NAME, v->query, v->offset); break;
	case V_ARTIST: n = au_req_user(d, AU_URL, base, APP_NAME, v->user_id, v->offset); break;
	}
	if (n >= 0) {
		jl[vi].on = 1; jl[vi].gen = v->gen;
		v->loading = 1; v->err = 0;
		cover_stop = 1;
	}
	unlock();
	net_kick();
}
static void reload(int vi)              /* the list from its start (a new period, query, genre, artist; R) */
{
	struct view *v = &V[vi];
	lock();
	v->gen++;
	au_list_free(&v->list);
	memset(&v->list, 0, sizeof v->list);
	v->sel = 0; v->top = 0; v->offset = 0; v->more = 0; v->err = 0;
	unlock();
	ask_page(vi);
}

/* ---------------------------------------------------------------- drawing */
static mv_surface_t *target;            /* drawn there (off the screen), then one copy */
static int32_t tox, toy;                /* target's place in the window */
static mv_surface_t *dst(void) { return target ? target : mv_win_surface(w); }
static void rect(int32_t x, int32_t y, int32_t ww, int32_t hh, mv_color_t c)
{
	mv_surface_t *sf = dst();
	if (sf && ww > 0 && hh > 0) mv_fill(sf, &(mv_rect_t){ (int16_t)(x - tox), (int16_t)(y - toy), (int16_t)ww, (int16_t)hh }, c);
}
static void frame(int32_t x, int32_t y, int32_t ww, int32_t hh, mv_color_t c)
{
	rect(x, y, ww, 1, c); rect(x, y + hh - 1, ww, 1, c); rect(x, y, 1, hh, c); rect(x + ww - 1, y, 1, hh, c);
}
static void put_icon(const uint16_t *px, int32_t x, int32_t y, int32_t n)
{
	mv_surface_t *sf = dst(), *ic = mv_surface_new((uint32_t)n, (uint32_t)n, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (sf && ic) { if (n == 16) th_put(ic, 0, 0, px, 16); else mv_put(ic, 0, 0, px, (uint32_t)n, (uint32_t)n, (uint32_t)n * 2, MV_FMT_ARGB4444); mv_blend(sf, x - tox, y - toy, ic, 0); }
	if (ic) mv_surface_free(ic);
}
static void text(mv_font_t *f, int32_t x, int32_t y, const char *t, mv_color_t c)
{
	mv_surface_t *sf = dst();
	if (sf && f && t) mv_text(sf, f, x - tox, y - toy, t, -1, c);
}
static int32_t twidth(mv_font_t *f, const char *t) { return f && t ? mv_text_width(f, t, -1) : 0; }
static void cut_str(mv_font_t *f, const char *t, int32_t maxw, char *b, size_t n)   /* "…" when longer */
{
	snprintf(b, n, "%s", t);
	if (twidth(f, b) > maxw) {
		int32_t k = (int32_t)strlen(b);
		while (k > 0 && (b[k] = 0, twidth(f, b) + twidth(f, "…") > maxw)) do k--; while (k > 0 && ((uint8_t)b[k] & 0xC0) == 0x80);
		snprintf(b + k, n - (size_t)k, "…");
	}
}
static void cut_text(mv_font_t *f, int32_t x, int32_t y, const char *t, int32_t maxw, mv_color_t c)
{
	char b[300];
	cut_str(f, t, maxw, b, sizeof b);
	text(f, x, y, b, c);
}
static void rtext(mv_font_t *f, int32_t xr, int32_t y, const char *t, mv_color_t c) { text(f, xr - twidth(f, t), y, t, c); }
/* an area drawn off the screen: begin, draw in the window's coordinates, end (one copy) */
static mv_surface_t *off_s;
static int32_t off_w, off_h;
/* redraw: the program's parts drawn first into whole (the window's size), copied to the window, ui's page then with
 * them as its own places (OS-API 82: kept as they are, ui's elements over them) */
static mv_surface_t *whole;
static int32_t whole_w, whole_h;
static int to_whole, nrec;
static mv_rect_t recs[24], own_r[24];   /* the parts drawn; as ui's own places (OS-API 82) */
static int nown = -1;
static int begin(int32_t x, int32_t y, int32_t ww, int32_t hh)
{
	if (ww <= 0 || hh <= 0) return 0;
	if (to_whole) {
		mv_rect_t r = { (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh };
		target = whole; tox = toy = 0;
		mv_clip(whole, &r);
		if (nrec < 24) recs[nrec++] = r;
		return 1;
	}
	if (!off_s || off_w < ww || off_h < hh) {
		if (off_s) mv_surface_free(off_s);
		off_w = ww > off_w ? ww : off_w; off_h = hh > off_h ? hh : off_h;
		off_s = mv_surface_new((uint32_t)off_w, (uint32_t)off_h, MV_FMT_RGB565, 0);
		if (!off_s) off_w = off_h = 0;
	}
	if (off_s) { target = off_s; tox = x; toy = y; mv_clip(off_s, &(mv_rect_t){ 0, 0, (int16_t)ww, (int16_t)hh }); }
	return 1;
}
static void end(int32_t ww, int32_t hh)
{
	if (to_whole) { mv_clip(whole, 0); target = 0; return; }
	if (target && mv_win_surface(w)) mv_copy(mv_win_surface(w), tox, toy, target, &(mv_rect_t){ 0, 0, (int16_t)ww, (int16_t)hh });
	if (target) mv_clip(target, 0);
	target = 0; tox = toy = 0;
}
static void spinner(int32_t cx, int32_t cy, int32_t r, int phase)   /* 8 dots, the darker turning */
{
	static const int8_t ox[8] = { 10, 7, 0, -7, -10, -7, 0, 7 }, oy[8] = { 0, 7, 10, 7, 0, -7, -10, -7 };
	for (int k = 0; k < 8; k++) {
		int s = (k - phase) & 7;
		uint32_t g = (uint32_t)(90 + 20 * s);
		rect(cx + ox[k] * r / 10 - 2, cy + oy[k] * r / 10 - 2, 4, 4, 0xFF000000u | g << 16 | (g + 4) << 8 | (g + 10));
	}
}
static void put_pic(const char *key, int32_t x, int32_t y, int32_t n)   /* a cover from the cache, or its grey place */
{
	const void *d = 0;
	size_t sz = 0;
	lock();
	int got = au_cache_get(&cache, key, &d, &sz) && sz > 4;
	mv_surface_t *sf = dst();
	if (got && sf) {
		const uint8_t *p = d;
		uint32_t pw = (uint32_t)p[0] << 8 | p[1], ph = (uint32_t)p[2] << 8 | p[3];
		if (pw <= (uint32_t)n && ph <= (uint32_t)n) {
			if (pw < (uint32_t)n || ph < (uint32_t)n) rect(x, y, n, n, C_NOPIC);
			mv_put(sf, x - tox + (n - (int32_t)pw) / 2, y - toy + (n - (int32_t)ph) / 2, p + 4, pw, ph, pw * 2, MV_FMT_RGB565);
		} else got = 0;
	}
	unlock();
	if (!got) rect(x, y, n, n, C_NOPIC);
}
static void art_key(char *k, size_t n, const struct au_track *t, int sz) { snprintf(k, n, "a%s:%d", t->id, sz); }
static void want_pic(const char *key, const struct au_pic *p, int sz)   /* under L: asked when not in the cache */
{
	const void *d;
	size_t s;
	if (!p->url[0] || ncq >= CQ || !strcmp(key, busy_key) || au_cache_get(&cache, key, &d, &s)) return;
	for (int k = 0; k < ncq; k++) if (!strcmp(cq[k].key, key)) return;
	snprintf(cq[ncq].key, sizeof cq[0].key, "%s", key);
	cq[ncq].pic = *p;
	cq[ncq].n = sz;
	ncq++;
}

/* ---------------------------------------------------------------- the layout */
static int32_t bar_h(void) { return full ? 120 : 96; }
static int32_t row_h(void) { return full ? 52 : 44; }
static int32_t cov_n(void) { return full ? 44 : 36; }
static int32_t ly0(void) { return 44 + (tab == T_SEARCH ? 38 : 0); }        /* the list's title row's top */
static int32_t list_y(void) { return ly0() + 30; }
static int32_t list_h(void) { return H - bar_h() - 10 - list_y(); }
static int32_t rows_vis(void) { int32_t n = (list_h() - 23) / row_h(); return n > 0 ? n : 1; }
static int genre_col(void) { return tab != T_GENRES || artist_on; }          /* the genre's list has no genre column */
#define GROWS 13                         /* the grid: 52 in 4 columns */
static int32_t grid_cols(void) { int32_t r = (list_h() - 2) / 24; return r >= GROWS ? 4 : (52 + r - 1) / (r > 0 ? r : 1); }
static int32_t grid_rows(void) { return (52 + grid_cols() - 1) / grid_cols(); }

/* ---------------------------------------------------------------- the ui */
static int32_t e_tabs, e_period, e_field, e_find, e_back, e_scroll, e_retry, e_prev, e_rew, e_play, e_ff, e_next, e_vol, e_pos, e_prog;
static int32_t vol = 200;               /* 0..256 */
static char query_text[128];
static size_t shown_n = (size_t)-1;   /* the list's length, its error as ui was built for */
static int shown_err = -1;

/* the playing track */
enum { P_NONE, P_ASK, P_CONN, P_PLAY, P_STOP };
static int pstate = P_NONE, paused;
static struct au_track pt;               /* a copy: the list may go */
static int ptv = -1;                     /* the view it came from */
static int32_t pfd = -1;
static int src_k, fails;
static struct mv_net_play zs;
static uint8_t zvis[20];
static uint32_t base_ms;                 /* the place at the last seek */
static int seek_pending, mdown;
static int32_t seek_to;
static uint64_t seek_at;
static char note[96];                    /* the bar's line instead of the place: why it stopped */
static int spin;                         /* the spinners' phase */

static int seekable(void) { return pfd >= 0 && pstate == P_PLAY && (zs.flags & MV_PLAY_F_SEEKABLE) && zs.length && pt.duration; }
static uint32_t dur_ms(void) { return pt.duration * 1000u; }
static uint32_t pos_ms(void)
{
	uint32_t p = base_ms + (zs.rate ? (uint32_t)((uint64_t)zs.played * 1000 / zs.rate) : 0);
	return dur_ms() && p > dur_ms() ? dur_ms() : p;
}
static uint32_t z_atten(uint32_t v)     /* 0..256 as 0.5 dB steps down (254: silence), as the Player's */
{
	if (!v) return 254;
	uint32_t g = 65536, n = 0;
	while (n < 253 && (g * 256 >> 16) > v) { g = g * 61870 >> 16; n++; }
	return n;
}

static const char *genre_name(int i);
static void ui_build(void);
static void redraw(void);
static void rebuild(void);
static int has_back(void);

static int nav_on[2];                   /* the previous / next track's buttons as last set */
static void nav_buttons(int all)        /* the previous / next track's: its list may come later (the week's again) */
{
	if (!e_prev) return;
	struct view *v = ptv >= 0 ? &V[ptv] : 0;
	int i = v ? au_list_find(&v->list, pt.id) : -1;
	int p = i > 0, n = i >= 0 && (size_t)i + 1 < v->list.n;
	if (all || p != nav_on[0]) mv_ui_enable(u, e_prev, p);
	if (all || n != nav_on[1]) mv_ui_enable(u, e_next, n);
	nav_on[0] = p; nav_on[1] = n;
}
static void buttons(void)
{
	if (!e_play) return;
	mv_ui_set(u, e_play, pstate == P_PLAY && !paused ? MV_UI_MARK_PAUSE : MV_UI_MARK_PLAY);
	int sk = seekable();
	mv_ui_enable(u, e_rew, sk);
	mv_ui_enable(u, e_ff, sk);
	mv_ui_enable(u, e_pos, sk);
	nav_buttons(1);
}

/* ---------------------------------------------------------------- the list title, the list, the grid */
static void head_note(char *b, size_t n)
{
	struct view *v = cur();
	char a[32], c[32];
	if (!v) { snprintf(b, n, "%s", T(40, "Enter: the genre's popular")); return; }
	if (artist_on) {
		char tr[48];
		snprintf(tr, sizeof tr, P(44, v->user_tracks, "%lu track", "%lu tracks"), (unsigned long)v->user_tracks);
		au_fmt_count(c, sizeof c, v->followers, T(41, "K"), T(42, "M"), *T(43, "."));
		snprintf(b, n, "%s · %s %s", tr, c, T(47, "followers"));
		return;
	}
	if (v == &V[V_SEARCH]) {
		if (v->list.n || !v->loading) snprintf(b, n, P(44, (uint32_t)v->list.n, "%lu track", "%lu tracks"), (unsigned long)v->list.n);
		else b[0] = 0;
		return;
	}
	if (!v->list.n) { b[0] = 0; return; }
	snprintf(b, n, "1–%lu", (unsigned long)v->list.n);
	if (v->more && v == &V[V_TOP]) {
		snprintf(a, sizeof a, "%s", b);
		snprintf(b, n, "%s · %s", a, T(51, "20 more at the list's end"));
	}
}
static void draw_head(void)
{
	int32_t y = ly0(), x = 10, cw = W - 20, x0 = has_back() ? 10 + 90 + 4 : 0;   /* the back button is ui's */
	if (!begin(x0, y, W - x0, 28)) return;
	rect(x0, y, W - x0, 28, C_PAGE);
	char t[300], nb[96];
	struct view *v = cur();
	int32_t tx = x + (has_back() ? 90 + 10 : 0);
	if (artist_on) {
		if (v->has_avatar) {
			char k[48];
			snprintf(k, sizeof k, "u%s:24", v->user_id);
			put_pic(k, tx, y + 2, 24);
			tx += 32;
		}
		snprintf(t, sizeof t, "%s", v->artist);
	} else if (tab == T_TOP) {
		snprintf(t, sizeof t, "%s", period == AU_WEEK ? T(13, "Popular this week") : period == AU_MONTH ? T(14, "Popular this month") : T(15, "Popular of all time"));
	} else if (tab == T_SEARCH) {
		if (v->query[0]) snprintf(t, sizeof t, T(16, "Found: «%s»"), v->query);
		else snprintf(t, sizeof t, "%s", T(17, "Search Audius"));
	} else if (in_genre) {
		snprintf(t, sizeof t, "%s — %s", v->genre < 0 ? T(18, "All genres") : genre_name(v->genre),
		         period == AU_WEEK ? T(52, "this week") : period == AU_MONTH ? T(53, "this month") : T(54, "all time"));
	} else snprintf(t, sizeof t, "%s", T(3, "Genres"));
	head_note(nb, sizeof nb);
	int32_t nw = twidth(r12, nb);
	cut_text(b15, tx, y + 18, t, x + cw - nw - 16 - tx, C_TEXT);
	rtext(r12, x + cw, y + 18, nb, C_DIM);
	end(W - x0, 28);
}
static void col_x(int32_t lw, int32_t *xt, int32_t *xg, int32_t *xl, int32_t *xp)   /* the columns' starts */
{
	int32_t rw = lw - 15;
	*xp = rw - 84; *xl = *xp - 64;
	*xg = genre_col() ? *xl - 130 : *xl;
	*xt = 34;
}
static void fmt_count(char *b, size_t n, uint32_t v) { au_fmt_count(b, n, v, T(41, "K"), T(42, "M"), *T(43, ".")); }
static void draw_box(int32_t lx, int32_t y, int32_t lw, const char *l1, const char *l2)   /* G: the message in the list */
{
	int32_t ex = lx + 50, ew = lw - 100;
	rect(ex, y, ew, 70, C_WARN_BG);
	frame(ex, y, ew, 70, C_WARN_LINE);
	put_icon(aglyph_warn, ex + 12, y + 12, 16);
	cut_text(b13, ex + 38, y + 25, l1, ew - 50, C_TEXT);
	cut_text(r13, ex + 38, y + 45, l2, ew - 50 - (e_retry ? 120 : 0), C_DIM);
}
static void err_lines(int e, const char **l1, const char **l2)
{
	static char b[96];
	switch (e) {
	case MV_ENODEV: case MV_ENOSYS: *l1 = T(60, "No ZiFi32: Audius is listened to through the ZiFi32 module"); *l2 = T(61, "It plugs into the board's expansion port."); return;
	case MV_ENETDOWN: *l1 = T(62, "No network: ZiFi32 is not on Wi-Fi"); *l2 = T(63, "The network is set up in «Settings», page «Network»."); return;
	case MV_ENOMEM: *l1 = T(64, "Not enough memory"); *l2 = T(65, "Close another program and try again."); return;
	default:
		*l1 = T(66, "Audius does not answer");
		snprintf(b, sizeof b, T(67, "Try again later (error %ld)."), (long)(e < 0 ? -e : 0xB2));
		*l2 = b;
	}
}
static void draw_list(void)
{
	struct view *v = cur();
	int32_t lx = 10, ly = list_y(), lw = W - 20, lh = list_h();
	if (lh < 40 || !begin(lx, ly, lw - 15, lh)) return;
	rect(lx, ly, lw - 15, lh, C_WHITE);
	if (!v) {                               /* the genres' grid (C) */
		int32_t cols = grid_cols(), rows = grid_rows(), gw = (lw - 15) / cols;
		for (int k = 0; k < 52; k++) {
			int32_t c = k / rows, r = k % rows, xx = lx + c * gw, yy = ly + 1 + r * 24;
			if (yy + 24 > ly + lh) continue;
			if (k == gsel) rect(xx + 1, yy, gw - 2, 24, C_ACC);
			cut_text(r13, xx + 10, yy + 17, k ? genre_name(k - 1) : T(18, "All genres"), gw - 14, k == gsel ? 0xFFFFFFFFu : C_TEXT);
		}
		frame(lx, ly, lw - 15, lh, C_LINE);
		end(lw - 15, lh);
		return;
	}
	int32_t xt, xg, xl, xp, rh = row_h(), cn = cov_n();
	col_x(lw, &xt, &xg, &xl, &xp);
	mv_surface_t *sf = dst();
	if (sf) mv_gradient(sf, &(mv_rect_t){ 0, 0, (int16_t)(lw - 15), 22 }, C_HEAD_TOP, C_HEAD_BOT);
	rect(lx, ly + 22, lw - 15, 1, C_LINE);
	const char *cn_[5] = { "#", T(20, "Title"), T(21, "Genre"), T(22, "Length"), T(23, "Plays") };
	int32_t cx_[5] = { 0, xt, xg, xl, xp };
	for (int k = 0; k < 5; k++) {
		if (k == 2 && !genre_col()) continue;
		text(r13, lx + cx_[k] + 8, ly + 16, cn_[k], TH(0xFF3C424Au, TD_MID));
		if (k) rect(lx + cx_[k], ly + 3, 1, 16, C_COL_LINE);
	}
	int32_t vis = (lh - 23) / rh, y = ly + 23;
	lock();
	int playing_here = pstate != P_NONE && ptv >= 0 && &V[ptv] == v;
	for (int32_t k = v->top; k < (int32_t)v->list.n && k < v->top + vis; k++, y += rh) {
		const struct au_track *t = &v->list.t[k];
		int on = k == v->sel;
		mv_color_t tc = on ? 0xFFFFFFFFu : C_TEXT, dc = on ? C_SUB_ON : C_DIM;
		if (on) rect(lx, y, lw - 15, rh, C_ACC);
		if (playing_here && !strcmp(t->id, pt.id)) put_icon(on ? aglyph_play_white : aglyph_play_acc, lx + 10, y + (rh - 14) / 2, 14);
		else { char s[12]; snprintf(s, sizeof s, "%ld", (long)k + 1); rtext(r12, lx + 26, y + rh / 2 + 5, s, dc); }
		char key[48];
		int art = (t->flags & AU_TF_ART) != 0;
		art_key(key, sizeof key, t, cn);
		unlock();
		if (art) put_pic(key, lx + 38, y + (rh - cn) / 2, cn);
		else rect(lx + 38, y + (rh - cn) / 2, cn, cn, C_NOPIC);
		lock();
		if (k >= (int32_t)v->list.n) break;      /* (the list does not shrink under L: only reload, by this task) */
		t = &v->list.t[k];                      /* the net task may have moved it (realloc) */
		int32_t tx = lx + 38 + cn + 10, tw = xg - 38 - cn - 14;
		cut_text(b13, tx, y + rh / 2 - 3, t->title, tw, tc);
		cut_text(r12, tx, y + rh / 2 + 13, t->artist, tw, dc);
		if (genre_col()) {
			int g = au_genre_index(t->genre);
			cut_text(r12, lx + xg + 8, y + rh / 2 + 5, g >= 0 ? genre_name(g) : t->genre, 130 - 12, dc);
		}
		char s[16];
		au_fmt_time(s, sizeof s, t->duration);
		rtext(r12, lx + xl + 64 - 8, y + rh / 2 + 5, s, dc);
		fmt_count(s, sizeof s, t->plays);
		rtext(r12, lx + xp + 84 - 8, y + rh / 2 + 5, s, dc);
	}
	int loading = v->loading, err = v->err, n = (int)v->list.n;
	unlock();
	if (loading && n && y + 30 <= ly + lh) {       /* D: the next 20 coming */
		spinner(lx + 30, y + 18, 7, spin);
		text(r12, lx + 48, y + 22, T(24, "Loading the next 20…"), C_DIM);
	} else if (loading && !n) {                     /* F */
		const char *l = T(25, "Loading the list…");
		int32_t tw2 = twidth(r13, l) + 30, cx = lx + (lw - 15 - tw2) / 2, cy = ly + 23 + (lh - 23) / 2;
		spinner(cx + 10, cy, 10, spin);
		text(r13, cx + 30, cy + 5, l, C_DIM);
	} else if (err) {                               /* G (a page after the first: the same box under the rows) */
		const char *l1, *l2;
		if (err == 1) { l1 = T(66, "Audius does not answer"); l2 = T(68, "Its answer could not be read."); }
		else err_lines(err, &l1, &l2);
		int32_t by = n ? (y + 6 + 70 <= ly + lh ? y + 6 : ly + lh - 76) : ly + 50;
		draw_box(lx, by, lw - 15, l1, l2);
	} else if (!n && v == &V[V_SEARCH]) {
		const char *l = v->query[0] ? T(26, "Nothing found") : T(27, "Type a title or an artist, then Enter");
		text(r13, lx + (lw - 15 - twidth(r13, l)) / 2, ly + 23 + (lh - 23) / 2, l, C_DIM);
	}
	frame(lx, ly, lw - 15, lh, C_LINE);
	end(lw - 15, lh);
	if (begin(lx + lw - 16, ly, 16, 1)) { rect(lx + lw - 16, ly, 16, 1, C_LINE); end(16, 1); }   /* the scroll bar's frame */
	if (begin(lx + lw - 16, ly + lh - 1, 16, 1)) { rect(lx + lw - 16, ly + lh - 1, 16, 1, C_LINE); end(16, 1); }
	if (begin(lx + lw - 1, ly, 1, lh)) { rect(lx + lw - 1, ly, 1, lh, C_LINE); end(1, lh); }
	lock();                                 /* the covers in sight (and the bar's) asked, the older asks dropped */
	ncq = 0;
	if (pstate != P_NONE && (pt.flags & AU_TF_ART)) { char k[48]; art_key(k, sizeof k, &pt, bar_h() - 24); want_pic(k, &pt.art, bar_h() - 24); }
	if (artist_on && v->has_avatar) { char k[48]; snprintf(k, sizeof k, "u%s:24", v->user_id); want_pic(k, &v->avatar, 24); }
	for (int32_t k = v->top; k < (int32_t)v->list.n && k < v->top + vis; k++)
		if (v->list.t[k].flags & AU_TF_ART) { char key[48]; art_key(key, sizeof key, &v->list.t[k], cn); want_pic(key, &v->list.t[k].art, cn); }
	unlock();
	net_kick();
	if (e_retry && err && !loading && !to_whole) mv_ui_enable(u, e_retry, 1);   /* over the box (G) */
}

/* ---------------------------------------------------------------- the bar */
#define ZB 16
static int32_t bar_y(void) { return H - bar_h(); }
static int32_t bar_tx(void) { return 12 + (bar_h() - 24) + 14; }
static int32_t meters_x(void) { return W - 12 - ZB * 9; }
static mv_color_t dim20(mv_color_t c)   /* 20 % of c over C_METER (the Player's LEDs) */
{
	uint32_t r = 0;
	for (int sh = 0; sh < 24; sh += 8) {
		uint32_t a = C_METER >> sh & 0xFF, b = c >> sh & 0xFF;
		r |= (a + (b - a) * 20 / 100) << sh;
	}
	return 0xFF000000u | r;
}
static mv_surface_t *lit;
static int32_t lit_h;
static uint8_t shown_v[ZB];
static void meters(int all)             /* all: drawn whole (off the screen, then one copy) */
{
	int32_t mh = full ? 52 : 40, x0 = meters_x(), y0 = bar_y() + 12;
	int b = all && begin(x0, y0, ZB * 9, mh);
	mv_surface_t *sf = dst();
	if (!sf) { if (b) end(ZB * 9, mh); return; }
	if (b) rect(x0, y0, ZB * 9, mh, C_PAGE);
	if (!lit || lit_h != mh) {
		if (lit) mv_surface_free(lit);
		lit_h = mh;
		if ((lit = mv_surface_new(7, (uint32_t)(2 * mh), MV_FMT_RGB565, 0))) {
			mv_fill(lit, 0, C_METER);
			for (int32_t j = 0; j < mh; j++) {
				if (j % 3 == 2) continue;
				mv_color_t c = j < mh * 7 / 10 ? C_GREEN : j < mh * 88 / 100 ? C_YELLOW : C_RED;
				mv_fill(lit, &(mv_rect_t){ 1, (int16_t)(mh - 1 - j), 5, 1 }, c);
				mv_fill(lit, &(mv_rect_t){ 1, (int16_t)(2 * mh - 1 - j), 5, 1 }, dim20(c));
			}
		}
	}
	if (all) memset(shown_v, 0xFF, sizeof shown_v);
	for (int k = 0; k < ZB; k++) {
		uint8_t lv = pstate == P_PLAY && !paused ? zvis[k] : 0;
		uint32_t v = lv <= 40 ? 0 : (uint32_t)(lv - 40) * 100 / 80;
		int32_t f = (int32_t)(mh * (v > 100 ? 100 : v) / 100), x = x0 + k * 9;
		if (shown_v[k] == f || !lit) continue;
		shown_v[k] = (uint8_t)f;
		if (f < mh) mv_copy(sf, x - tox, y0 - toy, lit, &(mv_rect_t){ 0, (int16_t)mh, 7, (int16_t)(mh - f) });
		if (f > 0) mv_copy(sf, x - tox, y0 + mh - f - toy, lit, &(mv_rect_t){ 0, (int16_t)(mh - f), 7, (int16_t)f });
	}
	if (b) end(ZB * 9, mh);
}
static void draw_times(void)            /* the time row (or the note, the connecting) */
{
	int32_t y = bar_y() + bar_h() - 22, tx = bar_tx();
	if (pstate == P_NONE && !note[0]) return;
	if (pstate == P_ASK || pstate == P_CONN || note[0]) {
		int32_t ww = note[0] ? W - 12 - tx : twidth(r12, T(30, "Connecting…")) + 24;
		if (!begin(tx, y - 8, ww, 20)) return;
		rect(tx, y - 8, ww, 20, C_PAGE);
		if (note[0]) text(r12, tx, y + 6, note, C_DIM);
		else {
			spinner(tx + 8, y + 1, 6, spin);
			text(r12, tx + 22, y + 6, T(30, "Connecting…"), C_DIM);
		}
		end(ww, 20);
		return;
	}
	char a[16], b[16];
	au_fmt_time(a, sizeof a, pos_ms() / 1000);
	au_fmt_time(b, sizeof b, pt.duration);
	if (begin(tx, y - 8, 40, 20)) { rect(tx, y - 8, 40, 20, C_PAGE); text(r12, tx, y + 6, a, C_DIM); end(40, 20); }
	if (begin(W - 12 - 44, y - 8, 44, 20)) { rect(W - 56, y - 8, 44, 20, C_PAGE); rtext(r12, W - 12, y + 6, b, C_DIM); end(44, 20); }
	if (e_pos && !to_whole && !seek_pending && dur_ms()) mv_ui_set(u, e_pos, (int32_t)((uint64_t)pos_ms() * 1000 / dur_ms()));
}
static void draw_bar(void)              /* the bar's own parts (ui's elements are drawn by ui) */
{
	int32_t y = bar_y(), bh = bar_h(), cn = bh - 24, tx = bar_tx();
	if (begin(0, y, W, 1)) { rect(0, y, W, 1, C_BAR_LINE); end(W, 1); }
	if (pstate == P_NONE && !note[0]) {
		if (begin(10, y + bh / 2 - 12, W - 20, 22)) {
			rect(10, y + bh / 2 - 12, W - 20, 22, C_PAGE);
			text(r13, 16, y + bh / 2 + 5, T(31, "Choose a track: Enter or a double click"), C_OFF);
			end(W - 20, 22);
		}
		return;
	}
	char key[48];
	art_key(key, sizeof key, &pt, cn);
	if (begin(12, y + 12, cn, cn)) {
		if (pt.flags & AU_TF_ART) put_pic(key, 12, y + 12, cn);
		else rect(12, y + 12, cn, cn, C_NOPIC);
		end(cn, cn);
	}
	if (begin(tx, y + 12, 210, 40)) {
		rect(tx, y + 12, 210, 40, C_PAGE);
		cut_text(full ? b14 : b13, tx, y + 28, pt.title, 206, C_TEXT);
		cut_text(r12, tx, y + 46, pt.artist, 206, C_DIM);
		end(210, 40);
	}
	if (begin(tx + 220 + 4 * 40 + 44 + 8, y + 19, 16, 16)) {
		rect(tx + 220 + 4 * 40 + 44 + 8, y + 19, 16, 16, C_PAGE);
		put_icon(vol ? aglyph_spk : aglyph_spk0, tx + 220 + 4 * 40 + 44 + 8, y + 19, 16);
		end(16, 16);
	}
	meters(1);
	draw_times();
}

/* ---------------------------------------------------------------- the whole window */
static int has_back(void) { return artist_on || (tab == T_GENRES && in_genre); }
/* the window drawn again, its ui built anew (build) or not: the program's parts drawn off the screen and copied
 * first, then ui's page (ui_build's mv_ui_items of the tabs draws it: no second mv_ui_draw) */
static void paint(int build)
{
	mv_surface_t *ws = mv_win_surface(w);
	if (ws && (!whole || whole_w != W || whole_h != H)) {
		if (whole) mv_surface_free(whole);
		whole = mv_surface_new((uint32_t)W, (uint32_t)H, MV_FMT_RGB565, 0);
		whole_w = whole ? W : 0; whole_h = whole ? H : 0;
	}
	if (ws && whole) {
		to_whole = 1; nrec = 0;
		draw_head(); draw_list(); draw_bar();
		to_whole = 0;
		/* the parts first, then ui's page (one copy, the parts kept as own places, OS-API 82): the window never
		 * blank; parts not as ui was built for: built again */
		for (int k = 0; k < nrec; k++) mv_copy(ws, recs[k].x, recs[k].y, whole, &recs[k]);
		if (build || nrec != nown || memcmp(recs, own_r, (size_t)nrec * sizeof recs[0])) ui_build();
		else mv_ui_draw(u);
		if (e_scroll) { struct view *cv = cur(); mv_ui_set(u, e_scroll, cv ? cv->top : 0); }
		if (e_pos && !seek_pending && dur_ms()) mv_ui_set(u, e_pos, (int32_t)((uint64_t)pos_ms() * 1000 / dur_ms()));
	} else {                                /* no video memory for it: as drawn */
		if (build) ui_build();
		mv_ui_draw(u);
		draw_head(); draw_list(); draw_bar();
	}
	mv_win_update(w, 0);                    /* «Повторить» over the box (G): ui's, over the own place */
}
static void redraw(void) { paint(0); }
static void rebuild(void) { paint(1); }
static void scroll_sync(void)           /* the scroll bar to the list */
{
	struct view *v = cur();
	if (e_scroll && !to_whole) mv_ui_set(u, e_scroll, v ? v->top : 0);
}

/* the ui's elements of the view (built again at a change of the view, the size, the bar's state, a page's coming) */
static void add(int32_t *id, uint16_t kind, uint16_t flags, int32_t x, int32_t y, int32_t ww, int32_t hh, const char *t, const char *hint, int32_t value, int32_t max, int32_t page)
{
	struct mv_ui_item it = { sizeof it, kind, flags, (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh, 0, 0, 0, t, hint, value, max, page, 0 };
	*id = mv_ui_add(u, &it);
	if (*id < 0) *id = 0;
}
static void ui_build(void)
{
	if (e_field) mv_ui_text_get(u, e_field, query_text, sizeof query_text);
	if (u) mv_ui_free(u);
	e_tabs = e_period = e_field = e_find = e_back = e_scroll = e_retry = 0;
	e_prev = e_rew = e_play = e_ff = e_next = e_vol = e_pos = e_prog = 0;
	if (!(u = mv_ui_new(w))) return;
	for (int k = 0; k < nrec; k++) {        /* OS-API 82: the parts just drawn are the program's: ui keeps them */
		int32_t id;
		add(&id, MV_UI_OWN, 0, recs[k].x, recs[k].y, recs[k].w, recs[k].h, "", 0, 0, 0, 0);
	}
	nown = nrec;
	memcpy(own_r, recs, sizeof recs);
	add(&e_tabs, MV_UI_TABS, 0, 10, 8, W - 20, 0, "", 0, tab, 0, 0);
	if (!artist_on && (tab == T_TOP || (tab == T_GENRES && in_genre))) {
		add(&e_period, MV_UI_DROP, 0, W - 10 - 150, 6, 150, 0, "", 0, period, 0, 0);
		const char *pn[3] = { T(10, "This week"), T(11, "This month"), T(12, "All time") };
		mv_ui_items(u, e_period, pn, 3);
	}
	if (tab == T_SEARCH) {
		add(&e_field, MV_UI_FIELD, 0, 10, 44 + 4, W - 20 - 110, 0, query_text, T(4, "Title or artist"), 0, 120, 0);
		add(&e_find, MV_UI_BUTTON, MV_UI_DEFAULT, W - 10 - 100, 44 + 3, 100, 0, T(5, "Find"), 0, 0, 0, 0);
	}
	if (has_back())
		add(&e_back, MV_UI_BUTTON, 0, 10, ly0(), 90, 0, artist_on ? T(6, "Back") : T(3, "Genres"), 0, MV_UI_MARK_LEFT, 0, 0);
	struct view *cv = cur();
	{
		int32_t lh = list_h(), vis = rows_vis(), max = cv ? (int32_t)cv->list.n - vis : 0;
		add(&e_scroll, MV_UI_SCROLL, 0, W - 10 - 15, list_y() + 1, 15, lh - 2, "", 0, cv ? cv->top : 0, max > 0 ? max : 0, cv ? vis : 1);
	}
	int32_t lw = W - 20 - 15, ey = list_y() + 50;
	add(&e_retry, MV_UI_BUTTON, cv && cv->err && !cv->loading ? 0 : MV_UI_HIDDEN, 10 + 50 + lw - 100 - 12 - 110, ey + 34, 110, 0, T(7, "Try again"), 0, 0, 0, 0);
	if (pstate != P_NONE || note[0]) {
		int32_t y = bar_y(), bx = bar_tx() + 220, by = y + 14;
		add(&e_prev, MV_UI_BUTTON, 0, bx, by, 34, 0, "", T(32, "Previous track (Ctrl+Left)"), MV_UI_MARK_PREV, 0, 0); bx += 40;
		add(&e_rew, MV_UI_BUTTON, 0, bx, by, 34, 0, "", T(33, "Back 10 s (Left)"), MV_UI_MARK_REW, 0, 0); bx += 40;
		add(&e_play, MV_UI_BUTTON, MV_UI_DEFAULT, bx, by, 44, 0, "", T(34, "Pause (Space)"), MV_UI_MARK_PAUSE, 0, 0); bx += 50;
		add(&e_ff, MV_UI_BUTTON, 0, bx, by, 34, 0, "", T(35, "Forward 10 s (Right)"), MV_UI_MARK_FF, 0, 0); bx += 40;
		add(&e_next, MV_UI_BUTTON, 0, bx, by, 34, 0, "", T(36, "Next track (Ctrl+Right)"), MV_UI_MARK_NEXT, 0, 0); bx += 40;
		struct mv_ui_item sv = { sizeof sv, MV_UI_SLIDER, 0, (int16_t)(bx + 30), (int16_t)(by + 3), 60, 0, 0, 0, 0, "", 0, vol, 256, 0, 0 };
		e_vol = mv_ui_add(u, &sv);
		if (e_vol < 0) e_vol = 0;
		int32_t tx = bar_tx(), ty = y + bar_h() - 22;
		if (pstate == P_PLAY) add(&e_pos, MV_UI_SLIDER, 0, tx + 40, ty - 7, W - 12 - 44 - tx - 40, 0, "", 0, 0, 1000, 0);
		else if (pstate != P_NONE && pstate != P_STOP && !note[0])
			add(&e_prog, MV_UI_PROGRESS, 0, tx + 22 + twidth(r12, T(30, "Connecting…")) + 10, ty - 6, 120, 0, "", 0, 0, 100, 0);
	}
	{                                       /* the tabs' items last: ui draws its whole page for them */
		const char *tn[3] = { T(1, "Popular"), T(2, "Search"), T(3, "Genres") };
		mv_ui_items(u, e_tabs, tn, 3);
	}
	if (e_field) mv_ui_focus(u, e_field);
	buttons();
}
static const char *genre_name(int i)     /* au_genres[i] in the language */
{
	switch (i) {
	case 0: return T(100, "Electronic");
	case 1: return T(101, "House");
	case 2: return T(102, "Techno");
	case 3: return T(103, "Tech House");
	case 4: return T(104, "Deep House");
	case 5: return T(105, "Trance");
	case 6: return T(106, "Drum & Bass");
	case 7: return T(107, "Dubstep");
	case 8: return T(108, "Trap");
	case 9: return T(109, "Hip-Hop/Rap");
	case 10: return T(110, "Pop");
	case 11: return T(111, "Rock");
	case 12: return T(112, "Alternative");
	case 13: return T(113, "Metal");
	case 14: return T(114, "Punk");
	case 15: return T(115, "Experimental");
	case 16: return T(116, "Ambient");
	case 17: return T(117, "Downtempo");
	case 18: return T(118, "Lo-Fi");
	case 19: return T(119, "Jazz");
	case 20: return T(120, "Funk");
	case 21: return T(121, "R&B/Soul");
	case 22: return T(122, "Disco");
	case 23: return T(123, "Electro");
	case 24: return T(124, "Future Bass");
	case 25: return T(125, "Future House");
	case 26: return T(126, "Progressive House");
	case 27: return T(127, "Tropical House");
	case 28: return T(128, "Hardstyle");
	case 29: return T(129, "Glitch Hop");
	case 30: return T(130, "Jungle");
	case 31: return T(131, "Moombahton");
	case 32: return T(132, "Dancehall");
	case 33: return T(133, "Reggae");
	case 34: return T(134, "Latin");
	case 35: return T(135, "World");
	case 36: return T(136, "Folk");
	case 37: return T(137, "Acoustic");
	case 38: return T(138, "Country");
	case 39: return T(139, "Blues");
	case 40: return T(140, "Classical");
	case 41: return T(141, "Soundtrack");
	case 42: return T(142, "Vaporwave");
	case 43: return T(143, "Hyperpop");
	case 44: return T(144, "Jersey Club");
	case 45: return T(145, "Devotional");
	case 46: return T(146, "Kids");
	case 47: return T(147, "Comedy");
	case 48: return T(148, "Spoken Word");
	case 49: return T(149, "Podcasts");
	case 50: return T(150, "Audiobooks");
	default: return i >= 0 && i < au_ngenres ? au_genres[i] : "";
	}
}

/* ---------------------------------------------------------------- playing */

static void play_close(void)
{
	if (pfd >= 0) { mv_close(pfd); pfd = -1; }
	memset(&zs, 0, sizeof zs);
	memset(zvis, 0, sizeof zvis);
	base_ms = 0;
	seek_pending = 0;
}
static void bar_again(void) { rebuild(); }
static void stop_note(const char *t)     /* stopped: why in the bar */
{
	play_close();
	pstate = P_STOP;
	paused = 0;
	snprintf(note, sizeof note, "%s", t ? t : "");
	bar_again();
}
static void play_pt(void)               /* pt from its start: its stream asked first */
{
	play_close();
	note[0] = 0;
	paused = 0;
	pstate = P_ASK;
	lock();
	stream_gen++;
	sr.done = 0;
	js.on = au_req_track(js.url, AU_URL, base, APP_NAME, pt.id) >= 0;
	js.gen = stream_gen;
	cover_stop = 1;
	unlock();
	net_kick();
	bar_again();
}
static void play_index(int vi, int32_t i)
{
	struct view *v = &V[vi];
	lock();
	int ok = i >= 0 && (size_t)i < v->list.n;
	if (ok) pt = v->list.t[i];
	unlock();
	if (!ok) return;
	ptv = vi;
	play_pt();
}
static int32_t pt_index(void) { return ptv >= 0 ? au_list_find(&V[ptv].list, pt.id) : -1; }
static void track_step(int d, int auto_)     /* ⏮ ⏭; auto_: the end / a failure (none after the last: stop) */
{
	int32_t i = pt_index();
	if (i < 0 || i + d < 0 || (size_t)(i + d) >= V[ptv].list.n) {
		if (auto_) stop_note(0);
		return;
	}
	play_index(ptv, i + d);
}
static void track_failed(int32_t e)
{
	const char *l1, *l2;
	if (e == MV_ENODEV || e == MV_ENOSYS || e == MV_ENETDOWN) { err_lines(e, &l1, &l2); fails = 0; stop_note(l1); return; }
	if (e == MV_EBUSY) { fails = 0; stop_note(T(37, "The ZiFi32's sound is busy: another program plays")); return; }
	if (++fails >= 3) { fails = 0; stop_note(T(38, "The tracks do not play: Audius or the network does not answer")); return; }
	track_step(1, 1);
}
static void open_src(void)
{
	while (src_k < sr.n) {
		int32_t fd = mv_net_play(MV_PLAY_URL, sr.src[src_k], 0);
		if (fd >= 0) {
			pfd = fd;
			mv_net_play_ctl(pfd, MV_PLAY_VOLUME, (int32_t)z_atten((uint32_t)vol));
			pstate = P_CONN;
			bar_again();
			return;
		}
		if (fd == MV_ENODEV || fd == MV_ENOSYS || fd == MV_ENETDOWN || fd == MV_EBUSY) { track_failed(fd); return; }
		src_k++;
	}
	track_failed(MV_EHOSTUNREACH);
}
static void seek(uint32_t ms)
{
	if (!seekable()) return;
	if (ms + 1000 > dur_ms()) ms = dur_ms() > 1000 ? dur_ms() - 1000 : 0;
	uint32_t b = (uint32_t)((uint64_t)ms * zs.length / dur_ms());
	if (mv_net_play_ctl(pfd, MV_PLAY_SEEK, (int32_t)b)) return;
	base_ms = ms;
	zs.played = 0;
	draw_times();
	mv_win_update(w, 0);
}
static void jump(int32_t d) { int32_t p = (int32_t)pos_ms() + d; seek(p < 0 ? 0 : (uint32_t)p); }
static void toggle(void)
{
	if (pstate == P_PLAY) {
		paused = !paused;
		mv_net_play_ctl(pfd, MV_PLAY_PAUSE, paused);
		buttons();
		meters(0);
		mv_win_update(w, 0);
	} else if (pstate == P_STOP) play_pt();
}
static void volume(int32_t v)
{
	int was = vol != 0;
	vol = v < 0 ? 0 : v > 256 ? 256 : v;
	if (pfd >= 0) mv_net_play_ctl(pfd, MV_PLAY_VOLUME, (int32_t)z_atten((uint32_t)vol));
	if (e_vol) mv_ui_set(u, e_vol, vol);
	if (was != (vol != 0) && e_vol) {
		int32_t x = bar_tx() + 220 + 4 * 40 + 44 + 8, y = bar_y() + 19;
		mv_fill(mv_win_surface(w), &(mv_rect_t){ (int16_t)x, (int16_t)y, 16, 16 }, C_PAGE);
		put_icon(vol ? aglyph_spk : aglyph_spk0, x, y, 16);
	}
	mv_win_update(w, 0);
}
static void z_tick(void)                /* every 100 ms: the stream's answer, the module's state, the bands */
{
	if (pstate == P_ASK) {
		lock();
		int done = sr.done && sr.gen == stream_gen, e = sr.err;
		unlock();
		if (!done) { draw_times(); mv_win_update(w, 0); return; }
		sr.done = 0;
		if (e) { track_failed(e == 1 ? MV_EHOSTUNREACH : e); return; }
		src_k = 0;
		open_src();
		return;
	}
	if (pfd < 0) return;
	uint8_t was_flags = zs.flags;
	zs.size = sizeof zs;
	if (mv_net_play_state(pfd, &zs)) return;
	if (zs.state == MV_PLAY_S_ERROR) {      /* this source broke: the next one */
		int32_t e = zs.error ? zs.error : MV_EIO;
		mv_close(pfd); pfd = -1;
		if (pstate == P_CONN && ++src_k < sr.n && e != MV_ECONNRESET) { open_src(); return; }
		play_close();
		track_failed(e);
		return;
	}
	if (zs.state == MV_PLAY_S_ENDED) { fails = 0; track_step(1, 1); return; }
	if (pstate == P_CONN) {
		if (zs.state == MV_PLAY_S_PLAY && !(zs.flags & MV_PLAY_F_CONNECTING)) { pstate = P_PLAY; fails = 0; bar_again(); return; }
		if (e_prog) mv_ui_set(u, e_prog, zs.buffered >= 65536 ? 100 : (int32_t)(zs.buffered * 100 / 65536));
		draw_times();
		mv_win_update(w, 0);
		return;
	}
	if ((was_flags ^ zs.flags) & MV_PLAY_F_SEEKABLE) buttons();
	draw_times();
	mv_win_update(w, &(mv_rect_t){ 0, (int16_t)bar_y(), (int16_t)W, (int16_t)bar_h() });   /* О15.8: the bar only */
}
/* О15.8: the meters on their own, every METER_US: the net task keeps the peaks since the last read (OS-API 87);
 * a band falls by METER_FALL (0.5 dB steps) a tick, so a short peak stays visible */
#define METER_US 40000
#define METER_FALL 5
static void meter_tick(void)
{
	uint8_t raw[20];
	if (pfd < 0) return;
	if (pstate == P_PLAY && !paused && !mv_net_play_vis(pfd, raw))
		for (int k = 0; k < 20; k++) zvis[k] = raw[k] >= zvis[k] ? raw[k] : zvis[k] > METER_FALL ? (uint8_t)(zvis[k] - METER_FALL) : 0;
	meters(0);                              /* paused, connecting: the bands down (only the changed ones drawn) */
	int32_t mh = full ? 52 : 40;
	mv_win_update(w, &(mv_rect_t){ (int16_t)meters_x(), (int16_t)(bar_y() + 12), ZB * 9, (int16_t)mh });
}

/* ---------------------------------------------------------------- the views' moves */
static void menu_set(void);
static void set_title(void)             /* «Audius — Популярное» (the sketch's titles) */
{
	char t[200];
	const char *v = artist_on ? V[V_ARTIST].artist : tab == T_TOP ? T(1, "Popular") : tab == T_SEARCH ? T(2, "Search")
	              : !in_genre ? T(3, "Genres") : V[V_GENRE].genre < 0 ? T(18, "All genres") : genre_name(V[V_GENRE].genre);
	snprintf(t, sizeof t, "Audius — %s", v);
	mv_win_title(w, t);
}
static void show_view(void)             /* after a change of the view: its list asked when it has none */
{
	set_title();
	struct view *v = cur();
	int vi = v ? (int)(v - V) : -1;
	if (v && !v->list.n && !v->loading && !v->err && (vi != V_SEARCH || v->query[0])) reload(vi);
	rebuild();
	menu_set();
}
static void set_tab(int t)
{
	artist_on = 0;
	tab = t;
	show_view();
}
static void set_period(int p)
{
	if (p == period) return;
	period = p;
	for (int vi = V_TOP; vi <= V_GENRE; vi += V_GENRE - V_TOP) {   /* the other one again when shown */
		lock();
		V[vi].gen++;
		au_list_free(&V[vi].list);
		memset(&V[vi].list, 0, sizeof V[vi].list);
		V[vi].sel = V[vi].top = 0; V[vi].offset = 0; V[vi].more = 0; V[vi].loading = 0; V[vi].err = 0;
		unlock();
	}
	show_view();
}
static void do_search(void)
{
	struct view *v = &V[V_SEARCH];
	char q[128];
	if (!e_field) return;
	mv_ui_text_get(u, e_field, q, sizeof q);
	char *s = q;
	while (*s == ' ') s++;
	for (size_t k = strlen(s); k && s[k - 1] == ' '; k--) s[k - 1] = 0;
	if (!*s) return;
	snprintf(v->query, sizeof v->query, "%s", s);
	reload(V_SEARCH);
	rebuild();
}
static void open_genre(void)
{
	V[V_GENRE].genre = gsel - 1;
	in_genre = 1;
	reload(V_GENRE);
	show_view();
}
static void open_artist(void)
{
	struct view *v = cur(), *a = &V[V_ARTIST];
	struct au_track t;
	int ok = 0;
	lock();
	if (v && v->sel >= 0 && (size_t)v->sel < v->list.n) { t = v->list.t[v->sel]; ok = 1; }
	unlock();
	if (!ok && pstate != P_NONE) { t = pt; ok = 1; }
	if (!ok || !t.user_id[0]) return;
	if (artist_on && !strcmp(a->user_id, t.user_id)) return;
	snprintf(a->user_id, sizeof a->user_id, "%s", t.user_id);
	snprintf(a->artist, sizeof a->artist, "%s", t.artist);
	a->followers = t.followers;
	a->user_tracks = t.user_tracks;
	a->avatar = t.avatar;
	a->has_avatar = (t.flags & AU_TF_AVATAR) != 0;
	if (!artist_on) artist_tab = tab;
	artist_on = 1;
	reload(V_ARTIST);
	show_view();
}
static int go_back(void)
{
	if (artist_on) { artist_on = 0; tab = artist_tab; show_view(); return 1; }
	if (tab == T_GENRES && in_genre) { in_genre = 0; show_view(); return 1; }
	return 0;
}
static void refresh(void)
{
	struct view *v = cur();
	if (v && (v != &V[V_SEARCH] || v->query[0])) { reload((int)(v - V)); rebuild(); }
}
static void retry(void)
{
	struct view *v = cur();
	if (!v) return;
	if (v->list.n) ask_page((int)(v - V));
	else reload((int)(v - V));
	shown_err = 0;
	rebuild();
}

/* the list's cursor: sel moved by d (kept in sight; at the end the next page asked) */
static void list_move(int32_t to)
{
	struct view *v = cur();
	if (!v) {                               /* the grid: down the columns */
		gsel = to < 0 ? 0 : to > 51 ? 51 : to;
		draw_list();
		mv_win_update(w, 0);
		return;
	}
	lock();
	int32_t n = (int32_t)v->list.n, vis = rows_vis();
	if (n) {
		v->sel = to < 0 ? 0 : to >= n ? n - 1 : to;
		if (v->sel < v->top) v->top = v->sel;
		if (v->sel >= v->top + vis) v->top = v->sel - vis + 1;
	}
	int need = n && v->sel >= n - 1 && v->more && !v->loading && !v->err;
	unlock();
	if (need) ask_page((int)(v - V));
	scroll_sync();
	draw_list();
	mv_win_update(w, 0);
}
static void list_scroll(int32_t top)
{
	struct view *v = cur();
	if (!v) return;
	lock();
	int32_t n = (int32_t)v->list.n, vis = rows_vis(), max = n - vis;
	v->top = top > max ? max : top;
	if (v->top < 0) v->top = 0;
	int need = v->top >= max && v->more && !v->loading && !v->err;
	unlock();
	if (need) ask_page((int)(v - V));
	scroll_sync();
	draw_list();
	mv_win_update(w, 0);
}
static void enter(void)
{
	struct view *v = cur();
	if (!v) { open_genre(); return; }
	if (v->sel >= 0 && (size_t)v->sel < v->list.n) { fails = 0; play_index((int)(v - V), v->sel); }
}
static uint32_t last_click;
static int32_t last_row = -1;
static int click(const struct mv_event *e)   /* a click on a row / a cell: 1 taken */
{
	int32_t lx = 10, ly = list_y(), lw = W - 20 - 15, lh = list_h();
	if (e->button != 1 || e->x < lx || e->x >= lx + lw || e->y < ly || e->y >= ly + lh) return 0;
	struct view *v = cur();
	int32_t row;
	if (!v) {
		int32_t cols = grid_cols(), rows = grid_rows(), gw = lw / cols, c = (e->x - lx) / gw, r = (e->y - ly - 1) / 24;
		if (r < 0 || r >= rows) return 1;
		row = c * rows + r;
		if (row > 51) return 1;
	} else {
		if (e->y < ly + 23) return 1;
		row = v->top + (e->y - ly - 23) / row_h();
		if (row >= (int32_t)v->list.n) return 1;
	}
	int dbl = row == last_row && e->time_ms - last_click < 450;
	last_click = e->time_ms; last_row = dbl ? -1 : row;
	list_move(row);
	if (dbl) enter();
	return 1;
}

/* ---------------------------------------------------------------- the menu */
enum { M_CLOSE = 1001, M_TOP, M_SEARCH, M_GENRES, M_WEEK, M_MONTH, M_ALL, M_ARTIST, M_REFRESH, M_FULL,
       M_PAUSE, M_STOP, M_BACK, M_FWD, M_START, M_PREV, M_NEXT, M_LOUDER, M_QUIETER, M_ABOUT };
static struct mv_menu_item menu[] = {   /* the texts at the start (the catalog's) */
	{ 0, 1, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_CLOSE, 0, 1, 0, 0x1A, MV_MOD_CTRL, 0, 0 },
	{ 0, 2, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_TOP, 0, 1, 0, 0x3A, 0, 0, 0 },           /* F1 */
	{ 0, M_SEARCH, 0, 1, 0, 0x3B, 0, 0, 0 },        /* F2 */
	{ 0, M_GENRES, 0, 1, 0, 0x3C, 0, 0, 0 },        /* F3 */
	{ 0, 91, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_WEEK, 0, 1, 0, 0, 0, 0, 0 },             /* T: on the period it goes to */
	{ 0, M_MONTH, 0, 1, 0, 0, 0, 0, 0 },
	{ 0, M_ALL, 0, 1, 0, 0, 0, 0, 0 },
	{ 0, 92, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_ARTIST, 0, 1, 0, 0x04, 0, 0, 0 },        /* A */
	{ 0, M_REFRESH, 0, 1, 0, 0x15, 0, 0, 0 },       /* R */
	{ 0, 93, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_FULL, 0, 1, 0, 0x44, 0, 0, 0 },          /* F11 (wm's own key: shown) */
	{ 0, 3, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_PAUSE, 0, 1, 0, 0x2C, 0, 0, 0 },         /* Space */
	{ 0, M_STOP, 0, 1, 0, 0x16, 0, 0, 0 },          /* S */
	{ 0, 94, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_BACK, 0, 1, 0, 0x50, 0, 0, 0 },          /* Left */
	{ 0, M_FWD, 0, 1, 0, 0x4F, 0, 0, 0 },           /* Right */
	{ 0, M_START, 0, 1, 0, 0x4A, 0, 0, 0 },         /* Home */
	{ 0, 95, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_PREV, 0, 1, 0, 0x50, MV_MOD_CTRL, 0, 0 },
	{ 0, M_NEXT, 0, 1, 0, 0x4F, MV_MOD_CTRL, 0, 0 },
	{ 0, 96, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_LOUDER, 0, 1, 0, 0x57, 0, 0, 0 },        /* keypad + (and = here) */
	{ 0, M_QUIETER, 0, 1, 0, 0x56, 0, 0, 0 },       /* keypad - (and - here) */
	{ 0, 4, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_ABOUT, 0, 1, 0, 0, 0, 0, 0 },
};
#define NMENU (sizeof menu / sizeof menu[0])
static void menu_texts(void)
{
	menu[0].text = T(70, "File");
	menu[1].text = T(71, "Close");
	menu[2].text = T(72, "View");
	menu[3].text = T(1, "Popular");
	menu[4].text = T(2, "Search");
	menu[5].text = T(3, "Genres");
	menu[7].text = T(10, "This week");
	menu[8].text = T(11, "This month");
	menu[9].text = T(12, "All time");
	menu[11].text = T(73, "Artist's tracks");
	menu[12].text = T(74, "Refresh the list");
	menu[14].text = T(75, "Full screen");
	menu[15].text = T(76, "Playback");
	menu[16].text = T(77, "Pause");
	menu[17].text = T(78, "Stop");
	menu[19].text = T(79, "Back 10 s");
	menu[20].text = T(80, "Forward 10 s");
	menu[21].text = T(81, "To the start");
	menu[23].text = T(82, "Previous track");
	menu[24].text = T(83, "Next track");
	menu[26].text = T(84, "Louder");
	menu[27].text = T(85, "Quieter");
	menu[28].text = T(86, "Help");
	menu[29].text = T(87, "About Audius");
}
static int plain_key(const struct mv_menu_item *m) { return m->level && m->key && !m->mods && (m->key < 0x3A || m->key > 0x45); }
static void menu_set(void)              /* the checks, the period's T; on «Поиск» the plain keys left to the field */
{
	static struct mv_menu_item m[NMENU];
	memcpy(m, menu, sizeof m);
	struct view *v = cur();
	int ptab = artist_on ? -1 : tab;
	m[3].flags = ptab == T_TOP ? MV_MENU_CHECKED : 0;
	m[4].flags = ptab == T_SEARCH ? MV_MENU_CHECKED : 0;
	m[5].flags = ptab == T_GENRES ? MV_MENU_CHECKED : 0;
	for (int k = 0; k < 3; k++) {
		m[7 + k].flags = period == k ? MV_MENU_CHECKED : 0;
		m[7 + k].key = (period + 1) % 3 == k ? 0x17 : 0;   /* T */
	}
	m[11].flags = (v && v->list.n) || pstate != P_NONE ? 0 : MV_MENU_OFF;
	m[12].flags = v ? 0 : MV_MENU_OFF;
	if (tab == T_SEARCH && !artist_on)
		for (unsigned k = 0; k < NMENU; k++) if (plain_key(&m[k])) m[k].key = 0;
	mv_win_menu(w, m, NMENU);
}
static void about(void);
static void menu_cmd(uint32_t id, int *quit)
{
	switch (id) {
	case M_CLOSE: *quit = 1; break;
	case M_TOP: set_tab(T_TOP); break;
	case M_SEARCH: set_tab(T_SEARCH); break;
	case M_GENRES: if (tab == T_GENRES && !artist_on && in_genre) in_genre = 0; set_tab(T_GENRES); break;
	case M_WEEK: set_period(AU_WEEK); break;
	case M_MONTH: set_period(AU_MONTH); break;
	case M_ALL: set_period(AU_ALLTIME); break;
	case M_ARTIST: open_artist(); break;
	case M_REFRESH: refresh(); break;
	case M_FULL: mv_win_fullscreen(w, !full); break;
	case M_PAUSE: toggle(); break;
	case M_STOP: if (pstate != P_NONE && pstate != P_STOP) stop_note(0); break;
	case M_BACK: jump(-STEP_MS); break;
	case M_FWD: jump(STEP_MS); break;
	case M_START: seek(0); break;
	case M_PREV: track_step(-1, 0); break;
	case M_NEXT: track_step(1, 0); break;
	case M_LOUDER: volume(vol + 16); break;
	case M_QUIETER: volume(vol - 16); break;
	case M_ABOUT: about(); break;
	}
}
/* the window's own keys (before ui): 1 taken */
static int key_cmd(const struct mv_event *e, int *quit)
{
	uint32_t k = e->key, m = e->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_SHIFT | MV_MOD_GUI);
	struct view *v = cur();
	int32_t sel = v ? v->sel : gsel, page = v ? rows_vis() : grid_rows();
	int search = tab == T_SEARCH && !artist_on;
	(void)quit;
	if (m == MV_MOD_SHIFT && !search && (k == 0x50 || k == 0x4F)) { jump(k == 0x50 ? -60000 : 60000); return 1; }
	if (m) return 0;
	switch (k) {
	case 0x52: list_move(sel - 1); return 1;            /* Up */
	case 0x51: list_move(sel + 1); return 1;            /* Down */
	case 0x4B: list_move(sel - page); return 1;         /* PgUp */
	case 0x4E: list_move(sel + page); return 1;         /* PgDn */
	case 0x2B: return 1;                                /* Tab: the focus stays (the field on «Поиск») */
	case 0x29: go_back(); return 1;                     /* Esc */
	case 0x28: case 0x58:                               /* Enter: a new query searched, else the row played */
		if (search && e_field) {
			char q[128];
			mv_ui_text_get(u, e_field, q, sizeof q);
			char *s = q;
			while (*s == ' ') s++;
			for (size_t j = strlen(s); j && s[j - 1] == ' '; j--) s[j - 1] = 0;
			if (*s && strcmp(s, V[V_SEARCH].query)) { do_search(); return 1; }
		}
		enter();
		return 1;
	case 0x2E: if (search) return 0; volume(vol + 16); return 1;   /* = + */
	case 0x2D: if (search) return 0; volume(vol - 16); return 1;   /* - */
	}
	return 0;
}

static void about(void)
{
	struct mv_win_new n = { sizeof n, T(87, "About Audius"), MV_WIN_CENTER, MV_WIN_CENTER, 440, 196, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	mv_ui_t *du = mv_ui_new(d);
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	int32_t ok = -1;
	if (du) {
		struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, MV_UI_DEFAULT, 440 - 96, 196 - 40, 80, 0, 0, 0, 0, "OK", 0, 0, 0, 0, 0 };
		ok = mv_ui_add(du, &it);
		mv_ui_draw(du);
	}
	mv_surface_t *sf = mv_win_surface(d);
	if (sf) {
		if (ic) { mv_put(ic, 0, 0, aicon48, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(sf, 16, 16, ic, 0); }
		mv_text(sf, b13, 80, 34, "Audius", -1, C_TEXT);
		mv_text(sf, r13, 80, 54, T(88, "An unofficial client of Audius (audius.co):"), -1, C_DIM);
		mv_text(sf, r13, 80, 72, T(89, "the music is Audius' artists', played by ZiFi32."), -1, C_DIM);
		mv_text(sf, r12, 80, 96, T(90, "Terms: audius.co/legal/terms-of-use"), -1, C_DIM);
		mv_text(sf, r12, 80, 112, T(97, "Privacy: audius.co/legal/privacy-policy"), -1, C_DIM);
		mv_text(sf, r12, 80, 136, "Malvina, 2026 · discoveryprovider.audius.co", -1, C_DIM);
		mv_win_update(d, 0);
	}
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int got = mv_event(&e, pfd >= 0 || pstate == P_ASK ? 100000 : du ? mv_ui_timeout(du) : MV_FOREVER) == 1;
		if (!got) z_tick();
		if (got && e.win != d) {
			if (e.type == MV_EV_CLOSE && e.win == w) break;
			continue;
		}
		if (got && e.type == MV_EV_CLOSE) break;
		if (got && e.type == MV_EV_KEY_DOWN && (e.key == 0x29 || e.key == 0x28)) break;
		if (du && mv_ui_event(du, got ? &e : 0, &a) == 1 && a.id == ok && a.what == MV_UI_PRESS) break;
	}
	if (ic) mv_surface_free(ic);
	if (du) mv_ui_free(du);
	mv_win_close(d);
	redraw();
}

/* ---------------------------------------------------------------- the loop */
static int busy(void)
{
	if (pstate == P_ASK || pstate == P_CONN || pstate == P_PLAY || dirty) return 1;
	for (int k = 0; k < V_N; k++) if (V[k].loading) return 1;
	return ncq || busy_key[0];
}
static void answers(void)               /* the net task's answers: drawn again */
{
	if (!dirty) return;
	dirty = 0;
	struct view *v = cur();
	size_t n = v ? v->list.n : 0;
	int er = v && v->err && !v->loading;
	if (n != shown_n || er != shown_err) {   /* the scroll bar's length, «Повторить» */
		shown_n = n; shown_err = er;
		rebuild(); menu_set();
		return;
	}
	draw_head();
	draw_list();
	nav_buttons(0);
	if (pstate != P_NONE) {
		int32_t cn = bar_h() - 24;
		char key[48];
		art_key(key, sizeof key, &pt, cn);
		if (pt.flags & AU_TF_ART) put_pic(key, 12, bar_y() + 12, cn);
	}
	mv_win_update(w, 0);
}

static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b14, 0, 14, MV_FONT_BOLD);
	th_font(&b15, 0, 15, MV_FONT_BOLD);
	th_font(&r13, 0, 13, 0);
	th_font(&r12, 0, 12, 0);
	th_font(&r11, 0, 11, 0);
}
int main(int argc, char **argv)
{
	(void)argc; (void)argv;
	l10n_cat = mv_cat_open("audius");
	const char *b = mv_getenv("AUDIUS_API");
	if (b && b[0]) base = b;
	au_cache_init(&cache, CACHE_BYTES);
	au_hosts_reset(&hosts);
	fbuf = malloc(PIC_MAX);
	menu_texts();
	th_take();
	fonts();
	struct mv_screen_info si = { .size = sizeof si };
	mv_screen_info(&si);
	int32_t ww = si.work.w > 0 ? si.work.w - 2 : 798, wh = si.work.h > 0 ? si.work.h - 24 - 2 : 512;
	struct mv_win_new n = { sizeof n, "Audius", si.work.w > 0 ? si.work.x : MV_WIN_CENTER, si.work.h > 0 ? si.work.y : MV_WIN_CENTER,
	                        ww, wh, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 0, 0 };
	if (!(w = mv_win_open(&n))) return 1;
	W = ww; H = wh;
	{
		mv_rect_t r;
		if (!mv_win_rect(w, &r, 0)) { W = r.w; H = r.h; }
	}
	for (int k = 0; k < V_N; k++) V[k].genre = -1;
	L = mv_sem_create();
	{
		struct mv_spawn sp = { sizeof sp, net_main, 0, 16384, MV_PRI_NORMAL - 1, { 0 }, "Audius net" };   /* a cover's decoding (0.8 s) under the window */
		mv_tid_t t = L ? mv_task_spawn(&sp) : -1;
		net_tid = t > 0 ? t : 0;
	}
	reload(V_TOP);
	ui_build();
	if (!u) return 1;
	set_title();
	menu_set();
	redraw();
	struct mv_event e = { .size = sizeof e };
	uint64_t last_tick = 0, last_meter = 0;
	int quit = 0;
	while (!quit) {
		uint32_t to = pstate == P_PLAY && !paused ? METER_US : busy() ? 100000 : 1000000, ut = mv_ui_timeout(u);
		if (ut < to) to = ut;
		int got = mv_event(&e, to) == 1;
		if (th_new()) { fonts(); if (lit) { mv_surface_free(lit); lit = 0; } rebuild(); }
		uint64_t now = mv_time_us();
		if (now - last_meter >= METER_US) { last_meter = now; meter_tick(); }
		if (now - last_tick >= 100000) {
			last_tick = now;
			spin = (spin + 1) & 7;
			z_tick();
			answers();
			struct view *v = cur();
			if (v && v->loading) { draw_list(); mv_win_update(w, 0); }   /* the spinner */
		}
		struct mv_ui_act a = { .size = sizeof a };
		if (!got) {
			if (mv_ui_event(u, 0, &a) == 1) goto act;
			if (seek_pending && !mdown && now - seek_at >= 300000) goto do_seek;
			continue;
		}
		if (e.win != w) continue;
		switch (e.type) {
		case MV_EV_CLOSE: quit = 1; continue;
		case MV_EV_MENU:                /* О16: a row of «За неделю» (ui's, 1..3; 0: closed, nothing picked) or the program's */
			if (e.key >= M_CLOSE) { menu_cmd(e.key, &quit); continue; }
			if (mv_ui_event(u, &e, &a) == 1) goto act;
			continue;
		case MV_EV_KEY_DOWN: if (key_cmd(&e, &quit)) continue; break;
		case MV_EV_RESIZE:
			W = e.w; H = e.h;
			full = (uint32_t)e.w == si.w && (uint32_t)e.h == si.h;
			if (lit) { mv_surface_free(lit); lit = 0; }
			rebuild();
			menu_set();
			continue;
		case MV_EV_BUTTON_DOWN:
			mdown = 1;
			if (click(&e)) continue;
			break;
		case MV_EV_BUTTON_UP:
			mdown = 0;
			if (mv_ui_event(u, &e, &a) == 1) goto act;
			if (seek_pending) goto do_seek;
			continue;
		case MV_EV_WHEEL:
			if (e.x >= 10 && e.x < W - 25 && e.y >= list_y() && e.y < list_y() + list_h()) {
				struct view *v = cur();
				if (v) list_scroll(v->top - e.dy * 3);
				continue;
			}
			break;
		}
		if (mv_ui_event(u, &e, &a) != 1) continue;
act:
		if (a.what == MV_UI_PRESS) {
			if (a.id == e_prev) track_step(-1, 0);
			else if (a.id == e_next) track_step(1, 0);
			else if (a.id == e_play) toggle();
			else if (a.id == e_rew) jump(-STEP_MS);
			else if (a.id == e_ff) jump(STEP_MS);
			else if (a.id == e_find) do_search();
			else if (a.id == e_back) go_back();
			else if (a.id == e_retry) retry();
		} else if (a.what == MV_UI_ENTER && a.id == e_field) {
			do_search();
		} else if (a.what == MV_UI_CHANGE) {
			if (a.id == e_tabs) set_tab(a.value);
			else if (a.id == e_period) set_period(a.value);
			else if (a.id == e_scroll) list_scroll(a.value);
			else if (a.id == e_vol) volume(a.value);
			else if (a.id == e_pos) { seek_pending = 1; seek_to = a.value; seek_at = mv_time_us(); }
		}
		continue;
do_seek:
		seek_pending = 0;
		seek((uint32_t)((uint64_t)seek_to * dur_ms() / 1000));
	}
	if (net_tid) {                          /* its end first */
		net_quit = 1;
		cover_stop = 1;
		net_kick();
		for (int k = 0; k < 200; k++) {
			struct mv_task_info ti = { .size = sizeof ti };
			if (mv_task_info(net_tid, &ti) || ti.state == MV_TASK_DONE) break;
			mv_sleep_us(5000);
		}
	}
	play_close();
	mv_ui_free(u);
	mv_win_close(w);
	mv_cat_close(l10n_cat);
	return 0;
}
