/* Malvina OS: /disk/Programs/View.mvx, «Просмотр» (О7.3, OS-API 65; the sketches o7-media.png D, o7-view.png).
 * A picture (PNG, BMP, JPEG: mv_image_load_ex) in its window: by the window (not over 100 %), 25 / 33 / 50 / 67 / 100 %;
 * at 100 % a picture over the window scrolls (bars, the mouse drags it, ↑ ↓ and Shift+← →). ← → the neighbours in its
 * folder (by name, as Files), Home / End the first / last. The line under it: "name — W × H, size · i of n" and the
 * zoom; while loading "Loading… N %": the load runs in a task of its own, band by band (16 rows), and what came is
 * shown; ← → and closing stop it. The surface is the process's (correction 66): the loader ends, the window frees it.
 * Over 2047 the picture is loaded reduced (the line: its own size). The zoom: by the CPU from the loaded surface (the
 * centre rule and the rounded averages of the loader, OS-API 65), ~40000 pixels at a time between the events.
 * О67: the ZX Spectrum's pictures (zxpic.c, by the extension and the size): small ones doubled, 200 %; the window grows to them.
 * argv[1] / MV_EV_OPEN / a dropped path: the picture. The texts: English, the catalog "view" (ru: apps/view/ru.cat). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <strings.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "about.h"
#include "zxpic.h"

static mv_catalog_t *l10n_cat;

#define W0 560                          /* the window's content (o7-media D): the picture 560 x 350, the line 26 */
#define H0 376
#define LINE_H 26
#define BAR 14                          /* a scroll bar */
#define C_DARK 0xFF1E2024u              /* around the picture */
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)              /* ui's page: the line under it */
#define C_SEP TH(0xFFD2D6DCu, TD_SEP)
#define C_DIM TH(0xFF606874u, TD_DIM)
#define C_TRACK TH(0xFFECEEF2u, TD_SIDE)
#define C_TH_T TH(0xFFC8CED8u, 0xFF62728Cu)              /* a thumb: ui's raised scroll bar */
#define C_TH_B TH(0xFFB0B8C4u, 0xFF4C5A72u)
#define NAMES_MAX 1000

static mv_win_t *w;
static mv_font_t *r12;
static int32_t ww = W0, wh = H0;        /* the content now */

/* ---------------------------------------------------------------- the folder */
#define LOWER(c) ((c) >= 'A' && (c) <= 'Z' ? (c) + 32 : (c))
static uint32_t cp_next(const char **s)  /* Files' name_cmp (apps/files/files.c): Latin, Cyrillic, ё after е */
{
	const uint8_t *p = (const uint8_t *)*s;
	uint32_t c = *p++;
	if (c >= 0xC0 && (*p & 0xC0) == 0x80) {
		if (c < 0xE0) c = (c & 0x1F) << 6 | (*p++ & 0x3F);
		else if (c < 0xF0 && (p[1] & 0xC0) == 0x80) { c = (c & 0x0F) << 12 | (p[0] & 0x3F) << 6 | (p[1] & 0x3F); p += 2; }
	}
	*s = (const char *)p;
	c = LOWER(c);
	if (c >= 0x410 && c <= 0x42F) c += 0x20;
	else if (c >= 0x400 && c <= 0x40F) c += 0x50;
	if (c == 0x451) c = 0x435 * 2 + 1;
	else if (c >= 0x436 && c < 0x450) c = c * 2 + 2;
	else if (c >= 0x430 && c <= 0x435) c = c * 2;
	return c;
}
static int name_cmp(const char *a, const char *b)
{
	while (*a && *b) {
		uint32_t x = (uint8_t)*a, y = (uint8_t)*b;
		if (x < 0x80 && y < 0x80) {
			x = LOWER(x); y = LOWER(y);
			if (x != y) return x < y ? -1 : 1;
			a++; b++;
			continue;
		}
		x = cp_next(&a); y = cp_next(&b);
		if (x != y) return x < y ? -1 : 1;
	}
	return *a ? 1 : *b ? -1 : 0;
}
static int by_name(const void *a, const void *b) { return name_cmp(*(char *const *)a, *(char *const *)b); }

static char dir[256];
static char *names[NAMES_MAX];
static uint32_t sizes[NAMES_MAX];
static int32_t nn, cur = -1;

static int is_pic(const char *n, uint32_t size)
{
	if (zx_known(n, size)) return 1;
	const char *e = strrchr(n, '.');
	return e && (!strcasecmp(e, ".png") || !strcasecmp(e, ".bmp") || !strcasecmp(e, ".jpg") || !strcasecmp(e, ".jpeg"));
}
static void list_free(void)
{
	for (int32_t k = 0; k < nn; k++) free(names[k]);
	nn = 0; cur = -1;
}
/* the folder of path read: its pictures (not the hidden ones) by name; cur = path's (added if hidden) */
static void list_read(const char *path)
{
	list_free();
	const char *sl = strrchr(path, '/');
	const char *base = sl ? sl + 1 : path;
	size_t dl = sl ? (size_t)(sl - path) : 0;
	if (dl >= sizeof dir) dl = sizeof dir - 1;
	memcpy(dir, path, dl);
	dir[dl] = 0;
	int32_t d = mv_opendir(dl ? dir : "/");
	struct mv_dirent de = { .size = sizeof de };
	int found = 0;
	while (d >= 0 && nn < NAMES_MAX && mv_readdir(d, &de) == 0) {
		if ((de.mode & MV_S_IFMT) == MV_S_IFDIR || !is_pic(de.name, (uint32_t)de.bytes)) continue;
		int self = !strcmp(de.name, base);
		if (de.name[0] == '.' && !self) continue;
		if (!(names[nn] = strdup(de.name))) break;
		sizes[nn] = (uint32_t)de.bytes;
		found |= self;
		nn++;
	}
	if (d >= 0) mv_close(d);
	if (!found && nn < NAMES_MAX && (names[nn] = strdup(base))) {   /* not listed (no folder?): itself alone */
		struct mv_stat st = { .size = sizeof st };
		sizes[nn] = mv_stat(path, &st) == 0 ? (uint32_t)st.bytes : 0;
		nn++;
	}
	/* sorted with their sizes: by an index */
	static int32_t ord[NAMES_MAX];
	static char *tn[NAMES_MAX];
	static uint32_t ts[NAMES_MAX];
	for (int32_t k = 0; k < nn; k++) tn[k] = names[k];
	qsort(tn, (size_t)nn, sizeof tn[0], by_name);
	for (int32_t k = 0; k < nn; k++) for (int32_t j = 0; j < nn; j++) if (tn[k] == names[j]) { ord[k] = j; break; }
	for (int32_t k = 0; k < nn; k++) ts[k] = sizes[ord[k]];
	for (int32_t k = 0; k < nn; k++) { names[k] = tn[k]; sizes[k] = ts[k]; }
	for (int32_t k = 0; k < nn; k++) if (!strcmp(names[k], base)) cur = k;
}
static void path_of(int32_t k, char *b, uint32_t n) { snprintf(b, n, "%s/%s", dir, names[k]); }

/* ---------------------------------------------------------------- the loading task */
static struct {
	char path[300];
	uint32_t bytes;                 /* the file's size */
	volatile int mul;               /* a Spectrum's picture: 1, 2 = doubled (set before its first band); 0: another */
	volatile int cancel, done;
	mv_surface_t *volatile s;       /* the surface being filled (the band callback's), rows < y1 done */
	volatile uint32_t top, rows;    /* rows done from row 0 on (a BMP comes bottom up: 0 till its end); rows done */
	volatile uint32_t lo, hi;       /* the rows done: lo .. hi - 1 (the bands come in a row, down or a BMP's up) */
	mv_surface_t *result;
	int32_t err;
	mv_tid_t tid;
} L;
static int32_t on_band(void *arg, mv_surface_t *s, uint32_t y0, uint32_t y1)
{
	(void)arg;
	L.s = s;
	if (y0 <= L.top && y1 > L.top) L.top = y1;
	if (L.lo >= L.hi) { L.lo = y0; L.hi = y1; }
	else { if (y0 < L.lo) L.lo = y0; if (y1 > L.hi) L.hi = y1; }
	L.rows += y1 - y0;
	return L.cancel;
}
static mv_surface_t *zx_load(void)      /* a Spectrum's picture: its surface; else 0 and L.err */
{
	uint32_t n = L.bytes < ZX_FILE_MAX ? L.bytes : ZX_FILE_MAX, got = 0;
	uint8_t *d = mv_alloc(n, 0);
	struct zx_pic *p = mv_alloc(sizeof *p, 0);
	uint16_t *b = 0;
	mv_surface_t *s = 0;
	int32_t fd = -1, r = 0;
	L.err = MV_ENOMEM;
	if (!d || !p) goto out;
	if ((fd = mv_open(L.path, MV_O_RDONLY, 0)) < 0) { L.err = fd; goto out; }
	while (got < n && !L.cancel && (r = mv_read(fd, d + got, n - got > 16384 ? 16384 : n - got)) > 0) got += (uint32_t)r;
	if (r < 0) { L.err = r; goto out; }
	if (!zx_open(p, L.path, d, got, L.bytes)) { L.err = MV_EINVAL; goto out; }
	uint32_t m = p->twice ? 2 : 1, w1 = p->w * m;
	if (!(b = mv_alloc(w1 * 4, 0)) || !(s = mv_surface_new(w1, p->h * m, MV_FMT_RGB565, 0))) goto out;
	L.mul = (int)m;
	L.err = 0;
	for (uint32_t y = 0, y0 = 0; y < p->h; y++) {
		uint16_t *q = b + w1;           /* doubled: from the second row's place into the first */
		if (m == 1) zx_row(p, y, b);
		else {
			zx_row(p, y, q);
			for (uint32_t x = 0; x < p->w; x++) b[x * 2] = b[x * 2 + 1] = q[x];
			memcpy(q, b, w1 * 2);
		}
		mv_put(s, 0, (int32_t)(y * m), b, w1, m, w1 * 2, MV_FMT_RGB565);
		if ((y & 15) != 15 && y + 1 < p->h) continue;
		if (on_band(0, s, y0, (y + 1) * m)) { L.s = 0; mv_surface_free(s); s = 0; L.err = MV_EINTR; break; }
		y0 = (y + 1) * m;
	}
out:
	if (fd >= 0) mv_close(fd);
	mv_free(b); mv_free(p); mv_free(d);
	return s;
}
static int32_t loader(void *arg)        /* its surface is the process's (correction 66): it outlives the loader */
{
	(void)arg;
	if (zx_known(L.path, L.bytes)) { L.result = zx_load(); L.done = 1; return 0; }
	struct mv_image_load how = { sizeof how, L.path, MV_FMT_RGB565, 0, 0, on_band, 0 };
	*__mv_errno() = 0;
	mv_surface_t *r = mv_image_load_ex(&how);
	L.err = r ? 0 : -*__mv_errno();        /* errno: minus MV_E* */
	L.result = r;
	L.done = 1;
	return 0;
}
static void load_stop(void)             /* a load running: stopped (its surface freed by it), or done: the surface freed */
{
	if (!L.tid) return;
	L.cancel = 1;
	mv_task_wait(L.tid, 0, MV_FOREVER);
	if (L.result) mv_surface_free(L.result);
	L.tid = 0; L.result = 0; L.s = 0;
}

/* ---------------------------------------------------------------- the picture and its zoom */
static mv_surface_t *img;               /* loaded (or L.s while loading) */
static uint32_t iw, ih;                 /* its size */
static struct mv_image_info info;       /* the file's own size, kind */
static int32_t err;                     /* the load's error (MV_E*), 0 */
static int loading;
static int fit = 1;                     /* by the window */
static uint32_t pct = 100;              /* not fit: 25 33 50 67 100, a doubled one 200 */
static uint32_t mul = 1;                /* 2: the picture loaded is doubled, its 200 % */
static const uint32_t steps[] = { 25, 33, 50, 67, 100, 200 };

static mv_surface_t *disp;              /* the zoomed picture (NULL: the picture itself, 100 %) */
static uint32_t dw, dh;                 /* shown size */
static int32_t sx, sy;                  /* scrolled: the shown picture's point at the area's top left */
static int32_t ax, ay, aw, ah;          /* the area of the picture (the bars out of it) */
static int hbar, vbar;

/* the reduction (OS-API 65's rule): source row y into result row (2y+1)·dh / (2·ih), x likewise; averages rounded */
static uint16_t *xmap, *xcnt, *rowb, *outb;
static uint8_t *xsh;                    /* log2 of xcnt[x], 255: not a power of 2 */
static uint32_t *acc;
static int32_t red_oy, red_rows;
static uint32_t red_y;                  /* source rows taken */

static void red_free(void)
{
	free(xmap); free(xcnt); free(rowb); free(outb); free(acc); free(xsh);
	xmap = xcnt = rowb = outb = 0; acc = 0; xsh = 0;
	if (disp) mv_surface_free(disp);
	disp = 0;
}
static void zoom_size(void)             /* dw, dh from the zoom and the area */
{
	int32_t mw = ww, mh = wh - LINE_H;
	if (!iw || !ih) { dw = dh = 0; return; }
	if (fit) {
		if (iw <= (uint32_t)mw && ih <= (uint32_t)mh) { dw = iw; dh = ih; }
		else if ((uint64_t)iw * (uint32_t)mh >= (uint64_t)ih * (uint32_t)mw) { dw = (uint32_t)mw; dh = (uint32_t)(((uint64_t)ih * (uint32_t)mw + iw / 2) / iw); }
		else { dh = (uint32_t)mh; dw = (uint32_t)(((uint64_t)iw * (uint32_t)mh + ih / 2) / ih); }
	} else {
		dw = (iw * pct + 50 * mul) / (100 * mul);
		dh = (ih * pct + 50 * mul) / (100 * mul);
	}
	if (!dw) dw = 1;
	if (!dh) dh = 1;
}
static uint32_t shown_pct(void) { return iw ? (dw * 100 * mul + iw / 2) / iw : 100; }
static uint8_t lg2(uint32_t c)          /* c a power of 2: its log2; else 255 */
{
	if (!c || (c & (c - 1))) return 255;
	uint8_t k = 0;
	while (c > 1) { c >>= 1; k++; }
	return k;
}
static void red_start(void)             /* the zoom changed or a new picture: the result from row 0 */
{
	red_free();
	red_y = 0; red_oy = -1; red_rows = 0;
	zoom_size();
	if (!dw || (dw == iw && dh == ih)) return;   /* 100 %: the picture itself */
	disp = mv_surface_new(dw, dh, MV_FMT_RGB565, MV_SURF_CLEAR);
	xmap = malloc(iw * 2); xcnt = calloc(dw, 2); rowb = malloc(iw * 2); outb = malloc(dw * 2); acc = calloc(dw * 3, 4); xsh = malloc(dw);
	if (!disp || !xmap || !xcnt || !rowb || !outb || !acc || !xsh) { red_free(); dw = dh = 0; err = MV_ENOMEM; return; }
	mv_fill(disp, 0, C_DARK);
	for (uint32_t x = 0; x < iw; x++) {
		uint32_t o = (2 * x + 1) * dw / (2 * iw);      /* the centre rule */
		xmap[x] = (uint16_t)(o * 12);           /* its sums' bytes in acc */
		xcnt[o]++;
	}
	for (uint32_t x = 0; x < dw; x++) xsh[x] = lg2(xcnt[x]);
}
static inline uint32_t mul16u(uint32_t a, uint32_t b)  /* a * b, both < 65536 */
{
#ifdef __mc68000__
	__asm__("mulu.w %1,%0" : "+d"(a) : "d"(b));     /* gcc calls __mulsi3 */
	return a;
#else
	return (a & 0xFFFF) * (b & 0xFFFF);
#endif
}
static inline uint32_t div16(uint32_t n, uint32_t d)    /* n / d, the quotient < 65536, d < 65536 */
{
#ifdef __mc68000__
	__asm__("divu.w %1,%0" : "+d"(n) : "d"(d));     /* gcc calls __udivsi3 */
	return n & 0xFFFF;
#else
	return n / d;
#endif
}
static void red_flush(void)
{
	if (red_oy < 0) return;
	uint32_t *a = acc;                      /* the fields unshifted (v & 0xF800, v & 0x07E0, v & 0x1F) */
	uint16_t rows = (uint16_t)red_rows;
	uint8_t rsh = lg2(rows);
	for (uint32_t x = 0; x < dw; x++, a += 3) {
		uint32_t c = mul16u(xcnt[x], rows), h = c / 2;   /* up to 18 x 18 (fit's least 120 rows) */
		if (!c) { outb[x] = 0; continue; }
		if ((xsh[x] | rsh) != 255) {    /* a power of 2 (by the window, 67, 50, 25 %): shifts, the same rounding */
			uint8_t k = (uint8_t)(xsh[x] + rsh);
			outb[x] = (uint16_t)((((a[0] >> 11) + h) >> k) << 11 | (((a[1] >> 5) + h) >> k) << 5 | ((a[2] + h) >> k));
		} else
			outb[x] = (uint16_t)(div16((a[0] >> 11) + h, c) << 11 | div16((a[1] >> 5) + h, c) << 5 | div16(a[2] + h, c));
	}
	mv_put(disp, 0, red_oy, outb, dw, 1, dw * 2, MV_FMT_RGB565);
	memset(acc, 0, dw * 12);
	red_oy = -1; red_rows = 0;
}
static void red_rows_to(uint32_t y1)    /* source rows red_y .. y1 - 1 into the result */
{
	if (!disp || !img) { red_y = y1; return; }
	for (; red_y < y1; red_y++) {
		int32_t oy = (int32_t)((2 * red_y + 1) * dh / (2 * ih));
		if (oy != red_oy) { red_flush(); red_oy = oy; }
		mv_rect_t r = { 0, (int16_t)red_y, (int16_t)iw, 1 };
		mv_get(img, &r, rowb, iw * 2);
		const uint16_t *p = rowb, *e = rowb + iw, *xm = xmap;
		uint8_t *ab = (uint8_t *)acc;
		while (p < e) {
			uint32_t v = *p++, *q = (uint32_t *)(ab + *xm++);
			q[0] += v & 0xF800; q[1] += v & 0x07E0; q[2] += v & 0x1F;
		}
		red_rows++;
	}
	if (red_y >= ih) red_flush();
}

/* ---------------------------------------------------------------- drawing */
static void layout(void)                /* the area and the bars from the shown size */
{
	ax = 0; ay = 0; aw = ww; ah = wh - LINE_H;
	hbar = vbar = 0;
	for (int k = 0; k < 2; k++) {
		if (!hbar && (int32_t)dw > aw) { hbar = 1; ah -= BAR; }
		if (!vbar && (int32_t)dh > ah) { vbar = 1; aw -= BAR; }
	}
	int32_t mx = (int32_t)dw - aw, my = (int32_t)dh - ah;
	if (sx > mx) sx = mx;
	if (sy > my) sy = my;
	if (sx < 0) sx = 0;
	if (sy < 0) sy = 0;
}
static void thumb(int32_t len, int32_t total, int32_t vis, int32_t off, int32_t *pos, int32_t *size)
{
	int32_t in = len - 4;
	*size = (int32_t)((int64_t)in * vis / total);
	if (*size < 16) *size = 16;
	if (*size > in) *size = in;
	*pos = total > vis ? (int32_t)((int64_t)(in - *size) * off / (total - vis)) : 0;
}
static void ready_rows(uint32_t *a, uint32_t *b)    /* the shown picture's rows that are ready: a .. b - 1 */
{
	*a = 0; *b = dh;
	if (disp) *b = red_y >= ih ? dh : red_oy > 0 ? (uint32_t)red_oy : 0;
	else if (loading) { *a = L.lo; *b = L.hi; if (*b > dh) *b = dh; if (*a > *b) *a = *b; }
}
static uint32_t vis0, vis1;             /* the shown picture's rows on the window as they are (a load, a zoom going on) */
static int32_t pic_x, pic_y;            /* where the shown picture's (sx, sy) is in the window */
static int32_t drawn[6];                /* dw dh aw ah sx sy of the latest whole drawing */
static mv_rect_t rows_put(mv_surface_t *s, mv_surface_t *src, uint32_t a, uint32_t b)  /* rows a .. b - 1: on the window */
{
	int32_t y0 = (int32_t)a, y1 = (int32_t)b, top = (int32_t)dh <= ah ? 0 : sy, bot = top + ((int32_t)dh <= ah ? (int32_t)dh : ah);
	if (y0 < top) y0 = top;
	if (y1 > bot) y1 = bot;
	int32_t cw = (int32_t)dw <= aw ? (int32_t)dw : aw;
	if (y0 >= y1 || !cw) return (mv_rect_t){ 0, 0, 0, 0 };
	mv_rect_t from = { (int16_t)((int32_t)dw <= aw ? 0 : sx), (int16_t)y0, (int16_t)cw, (int16_t)(y1 - y0) };
	mv_copy(s, pic_x, pic_y + y0 - top, src, &from);
	return (mv_rect_t){ (int16_t)pic_x, (int16_t)(pic_y + y0 - top), (int16_t)cw, (int16_t)(y1 - y0) };
}
static void draw_picture(void)          /* the area: the picture, the dark round it (not under it: no flash), the bars */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	layout();
	mv_surface_t *src = disp ? disp : img;
	if (src && dw && dh) {
		int32_t x = (int32_t)dw <= aw ? (aw - (int32_t)dw) / 2 : 0, y = (int32_t)dh <= ah ? (ah - (int32_t)dh) / 2 : 0;
		int32_t cw = (int32_t)dw <= aw ? (int32_t)dw : aw, ch = (int32_t)dh <= ah ? (int32_t)dh : ah;
		if (y) mv_fill(s, &(mv_rect_t){ 0, 0, (int16_t)aw, (int16_t)y }, C_DARK);
		if (y + ch < ah) mv_fill(s, &(mv_rect_t){ 0, (int16_t)(y + ch), (int16_t)aw, (int16_t)(ah - y - ch) }, C_DARK);
		if (x) mv_fill(s, &(mv_rect_t){ 0, (int16_t)y, (int16_t)x, (int16_t)ch }, C_DARK);
		if (x + cw < aw) mv_fill(s, &(mv_rect_t){ (int16_t)(x + cw), (int16_t)y, (int16_t)(aw - x - cw), (int16_t)ch }, C_DARK);
		pic_x = x; pic_y = y;
		mv_rect_t from = { (int16_t)((int32_t)dw <= aw ? 0 : sx), (int16_t)((int32_t)dh <= ah ? 0 : sy), (int16_t)cw, (int16_t)ch };
		mv_copy(s, x, y, src, &from);
		ready_rows(&vis0, &vis1);
		drawn[0] = (int32_t)dw; drawn[1] = (int32_t)dh; drawn[2] = aw; drawn[3] = ah; drawn[4] = sx; drawn[5] = sy;
	} else {
		mv_fill(s, &(mv_rect_t){ 0, 0, (int16_t)aw, (int16_t)ah }, C_DARK);
		vis0 = vis1 = 0;
		drawn[0] = -1;
	}
	if (vbar) {
		int32_t p, z;
		mv_fill(s, &(mv_rect_t){ (int16_t)aw, 0, BAR, (int16_t)ah }, C_TRACK);
		mv_fill(s, &(mv_rect_t){ (int16_t)aw, 0, 1, (int16_t)ah }, C_SEP);
		thumb(ah, (int32_t)dh, ah, sy, &p, &z);
		mv_gradient(s, &(mv_rect_t){ (int16_t)(aw + 3), (int16_t)(2 + p), 9, (int16_t)z }, C_TH_T, C_TH_B);
	}
	if (hbar) {
		int32_t p, z;
		mv_fill(s, &(mv_rect_t){ 0, (int16_t)ah, (int16_t)aw, BAR }, C_TRACK);
		mv_fill(s, &(mv_rect_t){ 0, (int16_t)ah, (int16_t)aw, 1 }, C_SEP);
		thumb(aw, (int32_t)dw, aw, sx, &p, &z);
		mv_gradient(s, &(mv_rect_t){ (int16_t)(2 + p), (int16_t)(ah + 3), (int16_t)z, 9 }, C_TH_T, C_TH_B);
	}
	if (hbar && vbar) mv_fill(s, &(mv_rect_t){ (int16_t)aw, (int16_t)ah, BAR, BAR }, C_TRACK);
}
static void size_text(char *b, uint32_t n, uint32_t v)   /* Files' size_text: "N КБ", "X,Y МБ", "N МБ" */
{
	if (v < 1024) snprintf(b, n, "%lu%s", (unsigned long)v, T(20, "\xC2\xA0" "B"));
	else if (v < 1024 * 1024) snprintf(b, n, "%lu%s", (unsigned long)((v + 1023) >> 10), T(21, "\xC2\xA0" "KB"));
	else {
		uint32_t t = ((v >> 10) * 10 + 512) >> 10;
		if (t >= 100) snprintf(b, n, "%lu%s", (unsigned long)((t + 5) / 10), T(22, "\xC2\xA0" "MB"));
		else snprintf(b, n, "%lu%s%lu%s", (unsigned long)(t / 10), T(23, "."), (unsigned long)(t % 10), T(22, "\xC2\xA0" "MB"));
	}
}
static mv_surface_t *line_s;            /* the line built off the screen, then one copy (as ui: the window's surface is */
static int32_t line_w;                  /* on a hardware layer, the text showed half drawn while loading) */
static void draw_line(void)
{
	mv_surface_t *win = mv_win_surface(w), *s;
	if (!win) return;
	if (line_s && line_w != ww) { mv_surface_free(line_s); line_s = 0; }
	if (!line_s && ww > 0) { line_s = mv_surface_new((uint32_t)ww, LINE_H, MV_FMT_RGB565, 0); line_w = ww; }
	s = line_s ? line_s : win;              /* no memory for it: straight, as before */
	int32_t y = line_s ? 0 : wh - LINE_H;
	mv_fill(s, &(mv_rect_t){ 0, (int16_t)y, (int16_t)ww, LINE_H }, C_PAGE);
	mv_fill(s, &(mv_rect_t){ 0, (int16_t)y, (int16_t)ww, 1 }, C_SEP);
	char l[400] = "", r[80] = "", sz[24];
	if (cur >= 0) {
		size_text(sz, sizeof sz, sizes[cur]);
		if (info.w && (!err || err == MV_ENOSYS || err == MV_ENOMEM))
			snprintf(l, sizeof l, T(10, "%s — %lu × %lu, %s · %ld of %ld"), names[cur], (unsigned long)info.w, (unsigned long)info.h, sz, (long)cur + 1, (long)nn);
		else snprintf(l, sizeof l, T(11, "%s — %s · %ld of %ld"), names[cur], sz, (long)cur + 1, (long)nn);
	} else snprintf(l, sizeof l, "%s", T(12, "Open a picture in Files"));
	if (loading) snprintf(r, sizeof r, T(13, "Loading… %lu %%"), (unsigned long)(ih ? (uint64_t)L.rows * 100 / ih : 0));
	else if (err) {
		static const char *const kn[] = { "", "BMP", "PNG", "JPEG" };
		if (err == MV_ENOSYS) snprintf(r, sizeof r, T(14, "This %s cannot be shown"), kn[info.kind < 4 ? info.kind : 0]);
		else if (err == MV_ENOMEM) snprintf(r, sizeof r, "%s", T(15, "Not enough memory"));
		else if (err == MV_EINVAL) snprintf(r, sizeof r, "%s", T(16, "Not a picture"));
		else snprintf(r, sizeof r, "%s", T(17, "The file cannot be read"));
	} else if (img) {
		if (fit) snprintf(r, sizeof r, T(18, "Zoom: fit (%lu %%)"), (unsigned long)shown_pct());
		else snprintf(r, sizeof r, T(19, "Zoom: %lu %%"), (unsigned long)pct);
	}
	int32_t rw = r[0] ? mv_text_width(r12, r, -1) : 0;
	int32_t lmax = ww - 20 - (rw ? rw + 16 : 0);
	int32_t lb = mv_text_fit(r12, l, -1, lmax > 0 ? lmax : 0);
	mv_text(s, r12, 10, y + 17, l, lb, C_DIM);
	if (rw) mv_text(s, r12, ww - 10 - rw, y + 17, r, -1, C_DIM);
	if (line_s) mv_copy(win, 0, wh - LINE_H, line_s, &(mv_rect_t){ 0, 0, (int16_t)ww, LINE_H });
}
static void redraw(void)
{
	draw_picture();
	draw_line();
	mv_win_update(w, 0);
}
static void redraw_new(void)            /* a load or a zoom going on: only the rows that came since, and the line */
{
	mv_surface_t *s = mv_win_surface(w), *src = disp ? disp : img;
	layout();
	int32_t now[6] = { (int32_t)dw, (int32_t)dh, aw, ah, sx, sy };
	if (!s || !src || !dw || !dh || memcmp(now, drawn, sizeof now)) { redraw(); return; }
	uint32_t a, b;
	ready_rows(&a, &b);
	mv_rect_t r1 = { 0, 0, 0, 0 }, r2 = { 0, 0, 0, 0 };
	if (vis0 >= vis1) r1 = rows_put(s, src, a, b);
	else {
		if (a < vis0) r1 = rows_put(s, src, a, vis0);
		if (b > vis1) r2 = rows_put(s, src, vis1, b);
	}
	if (a < b) { if (vis0 >= vis1 || a < vis0) vis0 = a; if (vis0 >= vis1 || b > vis1) vis1 = b; }
	draw_line();
	if (r1.w) mv_win_update(w, &r1);
	if (r2.w) mv_win_update(w, &r2);
	mv_win_update(w, &(mv_rect_t){ 0, (int16_t)(wh - LINE_H), (int16_t)ww, LINE_H });
}

/* ---------------------------------------------------------------- opening */
static void title(void)
{
	char t[300];
	if (cur >= 0) snprintf(t, sizeof t, "%s — %s", T(0, "View"), names[cur]);
	else snprintf(t, sizeof t, "%s", T(0, "View"));
	mv_win_title(w, t);
}
static void drop_picture(void)
{
	if (L.tid) { load_stop(); img = 0; }  /* a load's surface (img is L.s): freed by it (stopped) or by load_stop */
	red_free();
	if (img) mv_surface_free(img);
	img = 0; iw = ih = 0; dw = dh = 0; loading = 0; err = 0; mul = 1;
	memset(&info, 0, sizeof info);
}
static void show(int32_t k)             /* the folder's picture k: loading starts */
{
	cur = k >= 0 && k < nn ? k : -1;
	title();                                /* at once: a load being stopped takes up to a band */
	drop_picture();
	if (cur < 0) { redraw(); return; }
	fit = 1;
	sx = sy = 0;
	path_of(k, L.path, sizeof L.path);
	info.size = sizeof info;
	L.bytes = sizes[k];
	if (!zx_known(L.path, L.bytes)) mv_image_info(L.path, &info);
	L.mul = 0;
	L.cancel = 0; L.done = 0; L.s = 0; L.top = 0; L.rows = 0; L.lo = L.hi = 0; L.result = 0; L.err = 0;
	struct mv_spawn sp = { sizeof sp, loader, 0, 32768, MV_PRI_NORMAL - 1, { 0 }, "view load" };
	L.tid = mv_task_spawn(&sp);
	if (L.tid < 0) { L.tid = 0; err = MV_ENOMEM; redraw(); return; }
	loading = 1;
	redraw();
}
static void open_path(const char *p)    /* a path from the shell may be relative: from the current folder (О7.5, the board) */
{
	char abs[300];
	if (p && p[0] && p[0] != '/' && getcwd(abs, sizeof abs)) {
		size_t n = strlen(abs);
		snprintf(abs + n, sizeof abs - n, "%s%s", n && abs[n - 1] == '/' ? "" : "/", p);
		p = abs;
	}
	if (!p || p[0] != '/') { redraw(); return; }   /* nothing to open: the window drawn all the same */
	list_read(p);
	show(cur);
}
static void step(int32_t d) { if (nn > 0 && cur >= 0) { int32_t k = cur + d; if (k >= 0 && k < nn && k != cur) show(k); } }

static uint32_t red_target(void) { return loading ? (L.top < ih ? L.top : ih) : ih; }   /* the rows ready from row 0 */
static int red_pending(void) { return disp && img && red_y < red_target(); }
static uint64_t red_shown, polled;
static void red_step(void)              /* a part of the zoom (~40000 pixels of the picture, ~0.1 s): the window answers */
{
	uint32_t t = red_target(), n = 40000 / iw + 1;
	red_rows_to(red_y + n < t ? red_y + n : t);
	uint64_t now = mv_time_us();
	if (red_y >= t || now - red_shown >= 100000) { red_shown = now; redraw_new(); }
}
static void img_size(mv_surface_t *s)   /* the picture came: its size; a Spectrum's: the window grown to it, kept on the screen */
{
	struct mv_surface_info si = { .size = sizeof si };
	mv_surface_info(s, &si);
	img = s; iw = si.w; ih = si.h;
	if (L.mul) {
		mul = (uint32_t)L.mul;
		info.w = iw / mul; info.h = ih / mul;
		int32_t nw = (int32_t)iw > ww ? (int32_t)iw : ww, nh = (int32_t)ih + LINE_H > wh ? (int32_t)ih + LINE_H : wh;
		struct mv_screen_info sc = { .size = sizeof sc };
		mv_rect_t o;
		mv_screen_info(&sc);
		if ((nw != ww || nh != wh) && mv_win_rect(w, 0, &o) == 0 && o.w + nw - ww <= sc.work.w && o.h + nh - wh <= sc.work.h && mv_win_resize(w, nw, nh) == 0) {
			int32_t x = o.x, y = o.y, r = sc.work.x + sc.work.w - (o.w + nw - ww), b = sc.work.y + sc.work.h - (o.h + nh - wh);
			if (x > r) x = r;
			if (y > b) y = b;
			if (x != o.x || y != o.y) mv_win_move(w, x, y);
			ww = nw; wh = nh;       /* MV_EV_RESIZE draws it */
		}
	}
	red_start();
}
static void poll_load(void)             /* the bands that came (zoomed by red_step), shown each 0.1 s; the end */
{
	if (!loading) return;
	uint64_t now = mv_time_us();
	if (!L.done && now - polled < 100000) return;
	polled = now;
	if (!img && L.s) {                      /* the first band: the surface's size */
		img_size(L.s);
	}
	if (L.done) {
		mv_task_wait(L.tid, 0, MV_FOREVER);
		L.tid = 0;
		loading = 0;
		if (!L.result) {                /* an error (its surface freed) */
			img = 0; iw = ih = 0;
			red_free(); dw = dh = 0;
			err = L.err ? L.err : MV_EIO;
			redraw();
			return;
		}
		if (!img) {                     /* no band seen */
			img_size(L.result);
		}
		L.result = 0;                   /* img now: the window frees it */
		redraw_new();
		return;
	}
	redraw_new();
}
static void zoom(int f, uint32_t p)
{
	if (!img && !loading) return;
	uint32_t cx = dw ? (uint32_t)(sx + aw / 2) * 1000 / dw : 500, cy = dh ? (uint32_t)(sy + ah / 2) * 1000 / dh : 500;
	fit = f; pct = p;
	red_start();                            /* the rows: by red_step */
	layout();
	sx = (int32_t)(cx * dw / 1000) - aw / 2;    /* the same middle */
	sy = (int32_t)(cy * dh / 1000) - ah / 2;
	redraw();
}
static void bigger(void)
{
	uint32_t now = fit ? shown_pct() : pct;
	for (unsigned k = 0; k < sizeof steps / sizeof steps[0]; k++) if (steps[k] > now && steps[k] <= 100 * mul) { zoom(0, steps[k]); return; }
}
static void smaller(void)
{
	uint32_t now = fit ? shown_pct() : pct;
	for (int k = (int)(sizeof steps / sizeof steps[0]) - 1; k >= 0; k--) if (steps[k] < now) { zoom(0, steps[k]); return; }
}
static void scroll(int32_t dx, int32_t dy)
{
	int32_t ox = sx, oy = sy;
	sx += dx; sy += dy;
	layout();
	if (sx != ox || sy != oy) { draw_picture(); mv_win_update(w, &(mv_rect_t){ 0, 0, (int16_t)ww, (int16_t)(wh - LINE_H) }); }
}

/* ---------------------------------------------------------------- about */
static void about(void)
{
	const char *const what[] = { T(32, "PNG, BMP, JPEG pictures"), T(34, "and those of the ZX Spectrum"), 0 };
	mv_about_show(&(struct mv_about){ .title = T(31, "About"), .name = T(0, "View"), .version = T(33, "Version %s"), .what = what });
	redraw();
}

/* ---------------------------------------------------------------- the menu, the loop */
enum { M_PREV = 1001, M_NEXT, M_CLOSE, M_FIT, M_100, M_BIG, M_SMALL, M_ABOUT };
static struct mv_menu_item menu[] = {   /* the texts at the start (the catalog's) */
	{ 0, 1, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_PREV, 0, 1, 0, 0x50, 0, 0, 0 },          /* Left */
	{ 0, M_NEXT, 0, 1, 0, 0x4F, 0, 0, 0 },          /* Right */
	{ 0, 90, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_CLOSE, 0, 1, 0, 0x1A, MV_MOD_CTRL, 0, 0 },
	{ 0, 2, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_FIT, 0, 1, 0, 0x27, 0, 0, 0 },           /* 0 */
	{ 0, M_100, 0, 1, 0, 0x1E, 0, 0, 0 },           /* 1 */
	{ 0, 91, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_BIG, 0, 1, 0, 0x57, 0, 0, 0 },           /* keypad + (the row's =/+ by the program) */
	{ 0, M_SMALL, 0, 1, 0, 0x56, 0, 0, 0 },         /* keypad − (the row's −) */
	{ 0, 3, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_ABOUT, 0, 1, 0, 0, 0, 0, 0 },
};
#define NMENU (sizeof menu / sizeof menu[0])
static void menu_marks(void)
{
	mv_win_menu_state(w, M_FIT, fit ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_100, !fit && pct == 100 ? MV_MENU_CHECKED : 0);
}

static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r12, 0, 12, 0);
}
int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("view");
	menu[0].text = T(1, "File");
	menu[1].text = T(2, "Previous");
	menu[2].text = T(3, "Next");
	menu[4].text = T(4, "Close");
	menu[5].text = T(5, "View");
	menu[6].text = T(6, "Fit");
	menu[7].text = "100 %";
	menu[9].text = T(7, "Larger");
	menu[10].text = T(8, "Smaller");
	menu[11].text = T(30, "Help");
	menu[12].text = T(31, "About");
	struct mv_win_new n = { sizeof n, T(0, "View"), MV_WIN_CENTER, MV_WIN_CENTER, W0, H0, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 240, 160 };
	th_take();
	fonts();
	if (!(w = mv_win_open(&n))) return 1;
	mv_win_menu(w, menu, NMENU);
	mv_win_opens(w, 1);
	if (argc > 1) open_path(argv[1]);
	else redraw();
	menu_marks();
	struct mv_event e = { .size = sizeof e };
	int drag = 0, bar_drag = 0;
	int32_t px = 0, py = 0;
	for (;;) {
		int got = mv_event(&e, red_pending() ? 0 : loading ? 100000 : MV_FOREVER) == 1;
		if (th_new()) { fonts(); redraw(); }
		if (loading) poll_load();
		if (!got && red_pending()) red_step();
		if (!got || e.win != w) continue;
		int z0 = fit, p0 = (int)pct;
		switch (e.type) {
		case MV_EV_CLOSE: goto out;
		case MV_EV_RESIZE:
			ww = e.w; wh = e.h;
			if (fit) red_start();
			redraw();
			break;
		case MV_EV_OPEN: case MV_EV_DROP: open_path(e.text); break;
		case MV_EV_MENU:
			switch (e.key) {
			case M_PREV: step(-1); break;
			case M_NEXT: step(1); break;
			case M_CLOSE: goto out;
			case M_FIT: zoom(1, pct); break;
			case M_100: zoom(0, 100); break;
			case M_BIG: bigger(); break;
			case M_SMALL: smaller(); break;
			case M_ABOUT: about(); break;
			}
			break;
		case MV_EV_KEY_DOWN: {
			int sh = (e.mods & MV_MOD_SHIFT) != 0, plain = !(e.mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI));
			if (!plain) break;
			switch (e.key) {
			case 0x29: goto out;                            /* Esc */
			case 0x4A: if (!sh) show(0); break;             /* Home */
			case 0x4D: if (!sh) show(nn - 1); break;        /* End */
			case 0x2E: bigger(); break;                     /* = and + */
			case 0x2D: smaller(); break;                    /* - */
			case 0x52: scroll(0, -40); break;               /* Up */
			case 0x51: scroll(0, 40); break;                /* Down */
			case 0x4B: scroll(0, -(ah - 40)); break;        /* PgUp */
			case 0x4E: scroll(0, ah - 40); break;           /* PgDn */
			case 0x50: if (sh) scroll(-40, 0); break;       /* Shift+Left (Left: the menu's) */
			case 0x4F: if (sh) scroll(40, 0); break;
			}
			break;
		}
		case MV_EV_WHEEL: if (e.dy > 0) bigger(); else if (e.dy < 0) smaller(); break;
		case MV_EV_BUTTON_DOWN:
			if (e.button != 1) break;
			px = e.x; py = e.y;
			if (vbar && e.x >= aw && e.y < ah) bar_drag = 2;
			else if (hbar && e.y >= ah && e.y < wh - LINE_H && e.x < aw) bar_drag = 1;
			else if (e.x < aw && e.y < ah && (hbar || vbar)) { drag = 1; mv_win_cursor(w, MV_CURSOR_MOVE); }
			break;
		case MV_EV_MOUSE_MOVE:
			if (drag) { scroll(px - e.x, py - e.y); px = e.x; py = e.y; }
			else if (bar_drag == 2 && ah > 4) { scroll(0, (int32_t)((int64_t)(e.y - py) * (int32_t)dh / (ah - 4))); py = e.y; }
			else if (bar_drag == 1 && aw > 4) { scroll((int32_t)((int64_t)(e.x - px) * (int32_t)dw / (aw - 4)), 0); px = e.x; }
			break;
		case MV_EV_BUTTON_UP:
			if (drag) mv_win_cursor(w, MV_CURSOR_ARROW);
			drag = bar_drag = 0;
			break;
		}
		if (fit != z0 || (int)pct != p0 || e.type == MV_EV_MENU) menu_marks();
	}
out:
	drop_picture();
	list_free();
	mv_win_close(w);
	mv_cat_close(l10n_cat);
	return 0;
}
