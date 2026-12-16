/* Malvina OS: «Снимок экрана» (Б1.7) - its core: what wm's keys ask, the file's name, BMP, the area and its handles,
 * the reduced picture, the settings. No OS calls: tests/b1shot builds it on the PC. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "shotcore.h"

const uint8_t sc_delays[SC_DELAYS] = { 0, 1, 3, 5, 10 };

/* ---------------------------------------------------------------- the request */
static const char *num(const char *p, int32_t *v)
{
	while (*p == ' ') p++;
	int neg = *p == '-';
	if (neg) p++;
	if (*p < '0' || *p > '9') return 0;
	int32_t x = 0;
	while (*p >= '0' && *p <= '9') { if (x > 100000) return 0; x = x * 10 + (*p++ - '0'); }
	*v = neg ? -x : x;
	return p;
}
int sc_parse_arg(const char *s, struct sc_req *q)
{
	memset(q, 0, sizeof *q);
	if (!s) return 0;
	if (!strcmp(s, "screen")) { q->what = SC_SCREEN; return 1; }
	if (!strcmp(s, "area")) { q->what = SC_AREA; return 1; }
	if (!strcmp(s, "window")) { q->what = SC_WINDOW; return 1; }   /* no rectangle: picked by a click */
	if (strncmp(s, "window ", 7)) return 0;
	const char *p = s + 7;
	int32_t v[4];
	for (int i = 0; i < 4; i++) if (!(p = num(p, &v[i]))) return 0;
	while (*p == ' ') p++;
	if (*p || v[2] <= 0 || v[3] <= 0) return 0;
	q->what = SC_WINDOW;
	q->has_rect = 1;
	q->r = (struct sc_rect){ v[0], v[1], v[2], v[3] };
	return 1;
}

/* ---------------------------------------------------------------- the file */
void sc_civil(int64_t s, int32_t t[6])
{
	int64_t d = s / 86400, r = s % 86400;
	if (r < 0) { r += 86400; d--; }
	t[3] = (int32_t)(r / 3600); t[4] = (int32_t)(r / 60 % 60); t[5] = (int32_t)(r % 60);
	d += 719468;                            /* days from 0000-03-01 (H. Hinnant's civil_from_days) */
	int64_t era = (d >= 0 ? d : d - 146096) / 146097;
	int64_t doe = d - era * 146097;
	int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	int64_t mp = (5 * doy + 2) / 153;
	int64_t day = doy - (153 * mp + 2) / 5 + 1, mon = mp < 10 ? mp + 3 : mp - 9;
	t[0] = (int32_t)(yoe + era * 400 + (mon <= 2));
	t[1] = (int32_t)mon;
	t[2] = (int32_t)day;
}
const char *sc_ext(int fmt) { return fmt == SC_BMP ? "bmp" : "png"; }
int sc_name(char *out, uint32_t size, const char *word, const int32_t t[6], int n, int fmt)
{
	char nb[16] = "";
	if (n > 1) snprintf(nb, sizeof nb, " (%d)", n);
	int l = snprintf(out, size, "%s %04ld-%02ld-%02ld %02ld-%02ld-%02ld%s.%s", word, (long)t[0], (long)t[1], (long)t[2],
	                 (long)t[3], (long)t[4], (long)t[5], nb, sc_ext(fmt));
	return l < 0 || (uint32_t)l >= size ? -1 : l;
}
static uint32_t row_bytes(int32_t w) { return ((uint32_t)w * 3 + 3) & ~3u; }
uint32_t sc_bmp_size(int32_t w, int32_t h) { return 54 + row_bytes(w) * (uint32_t)h; }
static void le32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
void sc_bmp_head(uint8_t out[54], int32_t w, int32_t h)
{
	memset(out, 0, 54);
	out[0] = 'B'; out[1] = 'M';
	le32(out + 2, sc_bmp_size(w, h));
	le32(out + 10, 54);                     /* the pixels' offset */
	le32(out + 14, 40);                     /* BITMAPINFOHEADER */
	le32(out + 18, (uint32_t)w);
	le32(out + 22, (uint32_t)h);            /* positive: the bottom row first */
	out[26] = 1;                            /* planes */
	out[28] = 24;                           /* bits */
	le32(out + 34, row_bytes(w) * (uint32_t)h);
	le32(out + 38, 2835);                   /* 72 dpi */
	le32(out + 42, 2835);
}
uint32_t sc_bmp_row(const uint16_t *px, int32_t w, uint8_t *out)
{
	uint8_t *o = out;
	for (int32_t x = 0; x < w; x++) {       /* RGB565 -> 8 bits: the high bits repeated (as the screen, docs/HW.md) */
		uint32_t v = px[x], r = v >> 11, g = v >> 5 & 63, b = v & 31;
		*o++ = (uint8_t)(b << 3 | b >> 2);
		*o++ = (uint8_t)(g << 2 | g >> 4);
		*o++ = (uint8_t)(r << 3 | r >> 2);
	}
	uint32_t n = row_bytes(w);
	while ((uint32_t)(o - out) < n) *o++ = 0;
	return n;
}

/* ---------------------------------------------------------------- the area */
int sc_clip(struct sc_rect *r, int32_t sw, int32_t sh)
{
	int32_t x0 = r->x < 0 ? 0 : r->x, y0 = r->y < 0 ? 0 : r->y;
	int32_t x1 = r->x + r->w > sw ? sw : r->x + r->w, y1 = r->y + r->h > sh ? sh : r->y + r->h;
	if (x1 <= x0 || y1 <= y0) { *r = (struct sc_rect){ 0, 0, 0, 0 }; return 0; }
	*r = (struct sc_rect){ x0, y0, x1 - x0, y1 - y0 };
	return 1;
}
struct sc_rect sc_norm(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t sw, int32_t sh)
{
	if (x1 < x0) { int32_t t = x0; x0 = x1; x1 = t; }
	if (y1 < y0) { int32_t t = y0; y0 = y1; y1 = t; }
	struct sc_rect r = { x0, y0, x1 - x0 + 1, y1 - y0 + 1 };   /* both corners in it */
	sc_clip(&r, sw, sh);
	return r;
}
int sc_hit(const struct sc_rect *r, int32_t x, int32_t y)
{
	if (r->w <= 0 || r->h <= 0) return SC_H_NONE;
	int32_t xs[3] = { r->x, r->x + r->w / 2, r->x + r->w - 1 }, ys[3] = { r->y, r->y + r->h / 2, r->y + r->h - 1 };
	static const uint8_t hs[3][3] = { { SC_H_NW, SC_H_N, SC_H_NE }, { SC_H_W, SC_H_IN, SC_H_E }, { SC_H_SW, SC_H_S, SC_H_SE } };
	for (int j = 0; j < 3; j++)
		for (int i = 0; i < 3; i++)
			if ((i != 1 || j != 1) && x >= xs[i] - 3 && x <= xs[i] + 3 && y >= ys[j] - 3 && y <= ys[j] + 3) return hs[j][i];
	if (x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h) return SC_H_IN;
	return SC_H_NONE;
}
struct sc_rect sc_drag(const struct sc_rect *r, int h, int32_t dx, int32_t dy, int32_t sw, int32_t sh)
{
	int32_t x0 = r->x, y0 = r->y, x1 = r->x + r->w - 1, y1 = r->y + r->h - 1;
	if (h == SC_H_IN) {
		if (x0 + dx < 0) dx = -x0;
		if (x1 + dx > sw - 1) dx = sw - 1 - x1;
		if (y0 + dy < 0) dy = -y0;
		if (y1 + dy > sh - 1) dy = sh - 1 - y1;
		return (struct sc_rect){ r->x + dx, r->y + dy, r->w, r->h };
	}
	if (h == SC_H_NW || h == SC_H_W || h == SC_H_SW) x0 += dx;
	if (h == SC_H_NE || h == SC_H_E || h == SC_H_SE) x1 += dx;
	if (h == SC_H_NW || h == SC_H_N || h == SC_H_NE) y0 += dy;
	if (h == SC_H_SW || h == SC_H_S || h == SC_H_SE) y1 += dy;
	return sc_norm(x0, y0, x1, y1, sw, sh);
}

/* ---------------------------------------------------------------- the reduced picture */
void sc_fit(int32_t w, int32_t h, int32_t mw, int32_t mh, int32_t *ow, int32_t *oh)
{
	if (w <= mw && h <= mh) { *ow = w; *oh = h; return; }
	if ((int64_t)w * mh > (int64_t)h * mw) { *ow = mw; *oh = (int32_t)((int64_t)h * mw / w); }   /* the width limits */
	else { *oh = mh; *ow = (int32_t)((int64_t)w * mh / h); }
	if (*ow < 1) *ow = 1;
	if (*oh < 1) *oh = 1;
}
void sc_shrink_cols(int32_t sw, int32_t dw, uint16_t *x0)
{
	for (int32_t x = 0; x <= dw; x++) x0[x] = (uint16_t)(x * sw / dw);
}
/* (s + n / 2) / n for s <= 63 n, n <= 64: a table per n (two kept: a row's boxes are of two widths), made by counting
 * (the 68000 has no 32-bit multiply or divide: gcc calls the library for each) */
static uint8_t qt0[64 * 63 + 1], qt1[64 * 63 + 1];
static uint32_t qn0, qn1, qnext;
static const uint8_t *qtab(uint32_t n)
{
	if (qn0 == n) return qt0;
	if (qn1 == n) return qt1;
	uint8_t *t = qnext ? qt1 : qt0;
	if (qnext) qn1 = n; else qn0 = n;
	qnext ^= 1;
	uint32_t q = 0, r = n / 2;
	for (uint32_t s = 0; s <= 63 * n; s++) {
		t[s] = (uint8_t)q;
		if (++r == n) { r = 0; q++; }
	}
	return t;
}
void sc_shrink_row(const uint16_t *const *rows, int nrows, const uint16_t *x0, uint16_t *out, int32_t dw)
{
	const uint8_t *t = 0;
	uint32_t tn = 0, w0 = 0, n0 = 0, w1 = 0, n1 = 0;   /* n of the boxes' two widths: multiplied once */
	for (int32_t x = 0; x < dw; x++) {
		uint32_t a = x0[x], b = x0[x + 1];
		if (b <= a) b = a + 1;
		uint32_t r = 0, g = 0, bl = 0, n, w = b - a;
		if (w == w0) n = n0;
		else if (w == w1) n = n1;
		else { n = w * (uint32_t)nrows; w1 = w0; n1 = n0; w0 = w; n0 = n; }
		if (n <= 64) {                  /* red and blue in one sum (blue's < 2048), green in another */
			uint32_t rb = 0;
			for (int k = 0; k < nrows; k++) {
				const uint16_t *p = rows[k] + a, *e = rows[k] + b;
				while (p < e) { uint32_t v = *p++; rb += v & 0xF81F; g += v & 0x07E0; }
			}
			if (n != tn) { t = qtab(n); tn = n; }
			out[x] = (uint16_t)((uint32_t)t[rb >> 11] << 11 | (uint32_t)t[g >> 5] << 5 | t[rb & 0x7FF]);
			continue;
		}
		for (int k = 0; k < nrows; k++)
			for (uint32_t i = a; i < b; i++) {
				uint32_t v = rows[k][i];
				r += v >> 11; g += v >> 5 & 63; bl += v & 31;
			}
		out[x] = (uint16_t)((r + n / 2) / n << 11 | (g + n / 2) / n << 5 | (bl + n / 2) / n);
	}
}

/* ---------------------------------------------------------------- the settings */
void sc_cfg_default(struct sc_cfg *c)
{
	memset(c, 0, sizeof *c);
	c->what = SC_SCREEN;
	strcpy(c->folder, "/disk/Documents/Screenshots");   /* О15.5: names on the disk in English */
}
static int in(int v, int lo, int hi, int d) { return v < lo || v > hi ? d : v; }
void sc_cfg_read(struct sc_cfg *c, const char *text)
{
	const char *p = text;
	while (*p) {
		const char *e = strchr(p, '\n');
		int l = e ? (int)(e - p) : (int)strlen(p);
		char ln[256];
		if (l < (int)sizeof ln) {
			memcpy(ln, p, (size_t)l);
			ln[l] = 0;
			if (l && ln[l - 1] == '\r') ln[--l] = 0;
			char *v = strchr(ln, '=');
			if (v && ln[0] != '#') {
				char *k = ln, *ke = v;
				while (ke > k && ke[-1] == ' ') ke--;
				*ke = 0;
				v++;
				while (*v == ' ') v++;
				int n = atoi(v);
				if (!strcmp(k, "what")) c->what = in(n, SC_SCREEN, SC_AREA, c->what);
				else if (!strcmp(k, "delay")) c->delay = in(n, 0, SC_DELAYS - 1, c->delay);
				else if (!strcmp(k, "pointer")) c->pointer = n != 0;
				else if (!strcmp(k, "format")) c->format = in(n, SC_PNG, SC_BMP, c->format);
				else if (!strcmp(k, "folder") && v[0] == '/' && strlen(v) < sizeof c->folder) strcpy(c->folder, v);
			}
		}
		p = e ? e + 1 : p + l;
	}
}
int sc_cfg_write(const struct sc_cfg *c, char *out, uint32_t size)
{
	int l = snprintf(out, size, "# The screenshot's settings (it writes them at its end)\nwhat = %d\ndelay = %d\npointer = %d\nformat = %d\nfolder = %s\n",
	                 c->what, c->delay, c->pointer, c->format, c->folder);
	return l < 0 || (uint32_t)l >= size ? 0 : l;
}
