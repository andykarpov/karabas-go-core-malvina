/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О67: zxpic.h. Every kind is one of five: SCREENS (one or two of the Spectrum's, attributes of 8 x 8, 4, 2, 1; two are mixed as
 * the eye does it at 50 Hz), HIRES (Timex 512 x 192, one or two), TRI (three screens: red, green, blue), INDEXED (a palette and points),
 * CELLS (CHR$: a character's 8 bytes and its attribute in a row). No flash, no animation: the first state. */
#include <string.h>
#include "zxpic.h"

enum { SCREENS = 1, HIRES, TRI, INDEXED, CELLS };
#define LINEAR   1                      /* the points' rows in order, not as the Spectrum's memory */
#define AT_ZX    2                      /* the attributes' rows as the memory (Timex) */
#define CHECKS   4                      /* no points: a chessboard */
#define TEXTURE  8                      /* no points: px is 8 bytes, a row of a character each */
#define INTERLACE 16                    /* two screens by lines, not mixed */
#define ULA64    32                     /* the attribute chooses out of 64 */
#define SPLIT4   64                     /* attributes of 8 x 4 in two halves */
#define STELLAR  128                    /* no points: halves of 4 x 4 */

enum { T_NONE, T_SCR, T_ATR, T_IMG, T_LCE, T_MLT, T_MC, T_IFL, T_MC4, T_BMC4, T_BSC, T_STL, T_HLR, T_TRI, T_MG, T_SCA, T_SXG, T_NXI, T_SL2, T_SS3, T_SS4, T_SSX, T_GRF, T_CHR, T_HRG };
static const struct { char ext[5]; uint8_t t; uint32_t size; } K[] = {      /* size 0: several, or any */
	{ "scr", T_SCR, 0 }, { "atr", T_ATR, 768 }, { "img", T_IMG, 13824 }, { "lce", T_LCE, 13824 }, { "mlt", T_MLT, 12288 },
	{ "mc", T_MC, 12288 }, { "ifl", T_IFL, 9216 }, { "mc4", T_MC4, 7680 }, { "bmc4", T_BMC4, 11904 }, { "bsc", T_BSC, 11136 },
	{ "stl", T_STL, 3072 }, { "hlr", T_HLR, 1628 }, { "3", T_TRI, 18432 }, { "mg1", T_MG, 19456 }, { "mg2", T_MG, 18688 },
	{ "mg4", T_MG, 15616 }, { "mg8", T_MG, 14080 }, { "sca", T_SCA, 0 }, { "sxg", T_SXG, 0 }, { "nxi", T_NXI, 49664 },
	{ "sl2", T_SL2, 0 }, { "ss3", T_SS3, 24617 }, { "sam3", T_SS3, 24617 }, { "ss4", T_SS4, 24617 }, { "ssx", T_SSX, 0 },
	{ "grf", T_GRF, 0 }, { "ch$", T_CHR, 0 }, { "hrg", T_HRG, 24578 },
};
static const uint32_t SCR[] = { 6912, 6144, 6976, 12288, 12289, 0 }, SSX[] = { 6928, 12304, 24580, 24592, 0 },
	SL2[] = { 49152, 49280, 49408, 49664, 81920, 81936, 81952, 82176, 82432, 0 };
static int among(const uint32_t *s, uint32_t v) { while (*s && *s != v) s++; return *s != 0; }

static int type_of(const char *name, uint32_t size)
{
	const char *e = strrchr(name, '.');
	if (!e) return T_NONE;
	e++;
	for (unsigned k = 0; k < sizeof K / sizeof K[0]; k++) {
		int i = 0;
		for (; K[k].ext[i] && (e[i] == K[k].ext[i] || (e[i] >= 'A' && e[i] <= 'Z' && e[i] + 32 == K[k].ext[i])); i++) ;
		if (K[k].ext[i] || e[i]) continue;
		if (K[k].size ? K[k].size != size : K[k].t == T_SCR ? !among(SCR, size) : K[k].t == T_SSX ? !among(SSX, size) : K[k].t == T_SL2 && !among(SL2, size)) return T_NONE;
		return K[k].t;
	}
	return T_NONE;
}
int zx_known(const char *name, uint32_t size) { return type_of(name, size) != T_NONE; }

static uint16_t rgb(uint32_t r, uint32_t g, uint32_t b) { return (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3); }
static uint32_t le16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }

static void pal_zx(struct zx_pic *p)    /* pal[first << 4 | second]: a channel is 0, normal, bright in each of two screens */
{
	static const uint8_t mix[3][3] = { { 0x00, 0x96, 0xBC }, { 0x96, 0xCD, 0xE8 }, { 0xBC, 0xE8, 0xFF } };
	for (int a = 0; a < 16; a++) for (int b = 0; b < 16; b++) {
		int x = a & 8 ? 2 : 1, y = b & 8 ? 2 : 1;
		#define CH(m) mix[a & (m) ? x : 0][b & (m) ? y : 0]
		p->pal[a << 4 | b] = rgb(CH(2), CH(4), CH(1));
		#undef CH
	}
}
static void pal_next(struct zx_pic *p, const uint8_t *d, int n, int bytes)      /* the Next's RGB333, 2 or 1 bytes; 0: its own order */
{
	static const uint8_t lv[8] = { 0, 36, 73, 109, 146, 182, 219, 255 };
	for (int k = 0; k < n; k++) {
		uint32_t c = bytes ? d[k * bytes] : (uint32_t)k, low = bytes == 2 ? d[k * 2 + 1] & 1 : (c & 3) != 0;
		p->pal[k] = rgb(lv[c >> 5], lv[c >> 2 & 7], lv[(c & 3) << 1 | low]);
	}
}
static void pal_sam(struct zx_pic *p, const uint8_t *d, int n)
{
	for (int k = 0; k < n; k++) {
		uint32_t c = d[k], i = c >> 3 & 1;
		p->pal[k] = rgb(((c >> 5 & 1) * 4 + (c >> 1 & 1) * 2 + i) * 36, ((c >> 6 & 1) * 4 + (c >> 2 & 1) * 2 + i) * 36, ((c >> 4 & 1) * 4 + (c & 1) * 2 + i) * 36);
	}
}

static int indexed(struct zx_pic *p, const uint8_t *px, uint32_t w, uint32_t h, int bpp, uint32_t left)
{
	if (!w || !h || w > 2047 || h > 2047 || (bpp == 4 && (w & 1)) || w * h / 8 * (uint32_t)bpp > left) return 0;
	p->kind = INDEXED;
	p->s[0].px = px;
	p->w = p->sw = (uint16_t)w;
	p->h = p->sh = (uint16_t)h;
	p->bpp = (uint8_t)bpp;
	p->twice = w <= 320 && h <= 256;
	return 1;
}
static int hires(struct zx_pic *p) { p->kind = HIRES; p->w = 512; p->h = 384; p->twice = 0; return 1; }
static int sam4(struct zx_pic *p) { pal_sam(p, p->d + 24576, 16); return indexed(p, p->d, 256, 192, 4, 24576); }
static int sam3(struct zx_pic *p)
{
	pal_sam(p, p->d + 24576, 4);
	uint16_t c = p->pal[1];
	p->pal[1] = p->pal[2];
	p->pal[2] = c;
	indexed(p, p->d, 512, 192, 2, 24576);
	p->h = 384;
	return 1;
}

int zx_open(struct zx_pic *p, const char *name, const uint8_t *d, uint32_t n, uint32_t size)
{
	int t = type_of(name, size);
	memset(p, 0, sizeof *p);
	if (!t || n > size || (n < size && n < ZX_FILE_MAX)) return 0;
	p->d = d;
	p->n = n;
	p->kind = SCREENS;
	p->w = p->sw = 256;
	p->h = p->sh = 192;
	p->ah = 8;
	p->twice = 1;
	p->s[0].px = d;
	p->s[0].at = d + 6144;
	pal_zx(p);
	switch (t) {
	case T_SCR:
		if (size == 12289) return hires(p);
		if (size == 6144) p->s[0].at = 0;
		if (size == 12288) { p->ah = 1; p->flags = AT_ZX; }
		if (size == 6976) {
			p->flags = ULA64;
			for (int k = 0; k < 64; k++) { uint32_t c = d[6912 + k]; p->pal[k] = rgb((c >> 2 & 7) * 32, (c >> 5) * 32, (c & 3) * 64); }
		}
		return 1;
	case T_ATR: p->flags = CHECKS; p->s[0].at = d; return 1;
	case T_LCE: p->flags = INTERLACE; p->w = 512; p->h = 384; p->twice = 0;  /* fall through */
	case T_IMG: p->s[1].px = d + 6912; p->s[1].at = d + 13056; return 1;
	case T_MC: p->flags = LINEAR;                   /* fall through */
	case T_MLT: p->ah = 1; return 1;
	case T_IFL: p->ah = 2; return 1;
	case T_MC4: p->ah = 4; return 1;
	case T_BMC4: p->flags = SPLIT4; p->ah = 4;      /* fall through */
	case T_BSC:
		p->border = d + size - 4224;
		p->w = 384; p->h = 304; p->ox = 64; p->oy = 64;
		p->twice = 0;                           /* 768 x 608: over the screen */
		return 1;
	case T_STL: p->flags = STELLAR; p->ah = 4; p->s[0].at = d; p->s[1].at = d + 2; p->s[1].px = d; return 1;
	case T_HLR: p->flags = TEXTURE; p->s[0].px = p->s[1].px = d + 84; p->s[0].at = d + 92; p->s[1].at = d + 860; return 1;
	case T_TRI: p->kind = TRI; return 1;
	case T_MG: {
		uint32_t al = d[4] <= 2 ? 3072 : d[4] == 4 ? 1536 : 768;
		if (memcmp(d, "MGH\1", 4) || (d[4] != 1 && d[4] != 2 && d[4] != 4 && d[4] != 8) || size != 12544 + al * 2 + (d[4] == 1 ? 768u : 0)) return 0;
		p->ah = d[4];
		p->s[0].px = d + 256; p->s[1].px = d + 6400;
		p->s[0].at = d + 12544; p->s[1].at = d + 12544 + al;
		p->b[0] = d[5] & 15; p->b[1] = d[6] & 15;
		p->w = 320; p->h = 240; p->ox = 32; p->oy = 24;
		return 1;
	}
	case T_SCA: {                                   /* an animation: its first frame */
		if (size < 14 || memcmp(d, "SCA\1", 4) || le16(d + 4) != 256 || le16(d + 6) != 192 || !le16(d + 9) || d[11]) return 0;
		uint32_t at = le16(d + 12) + le16(d + 9);       /* a byte of delay each, then the screens */
		if (at + 6912 > n) return 0;
		p->s[0].px = d + at; p->s[0].at = d + at + 6144;
		return 1;
	}
	case T_SXG: {
		if (size < 16 || memcmp(d, "\177SXG", 4)) return 0;
		uint32_t po = 14 + le16(d + 12), xo = 16 + le16(d + 14);
		if (po < 16 || po > xo || xo > n) return 0;
		memset(p->pal, 0, sizeof p->pal);
		for (uint32_t k = 0; k < (xo - po) / 2 && k < 256; k++) {
			uint32_t v = le16(d + po + k * 2), q[3] = { v >> 10 & 31, v >> 5 & 31, v & 31 };
			for (int i = 0; i < 3; i++) q[i] = v >> 15 ? q[i] << 3 : q[i] > 24 ? 0 : q[i] * 255 / 24;
			p->pal[k] = rgb(q[0], q[1], q[2]);
		}
		return indexed(p, d + xo, le16(d + 8), le16(d + 10), d[7] == 1 ? 4 : 8, n - xo);
	}
	case T_NXI: pal_next(p, d, 256, 2); return indexed(p, d + 512, 256, 192, 8, 49152);
	case T_SL2: {
		int four = size == 81936 || size == 81952;
		if (size < 81920) {
			pal_next(p, d + 49152, 256, size == 49408 ? 1 : size == 49664 ? 2 : 0);
			return indexed(p, size == 49280 ? d + 128 : d, 256, 192, 8, 49152);
		}
		pal_next(p, d + 81920, four ? 16 : 256, size == 82176 || size == 81936 ? 1 : size == 81920 ? 0 : 2);
		p->flags = 1;                           /* by columns */
		return indexed(p, d, four ? 640 : 320, 256, four ? 4 : 8, 81920);
	}
	case T_SSX:
		if (size == 12304) { p->flags = LINEAR; p->ah = 1; }
		return size == 24580 ? sam3(p) : size == 24592 ? sam4(p) : 1;
	case T_SS3: return sam3(p);
	case T_SS4: return sam4(p);
	case T_GRF: {                                   /* the Profi's 512 x 240, 16 colours: a byte of points, its attribute */
		if (size < 128 || d[4] != 4 || d[9] != 19) return 0;
		uint32_t w = le16(d), h = le16(d + 2);
		if (!w || (w & 7) || w > 2047 || !h || h > 1200 || 128 + w * h / 4 > n) return 0;
		for (int k = 0; k < 16; k++) { uint32_t c = d[10 + k]; p->pal[k] = rgb((c >> 2 & 7) * 36, (c >> 5) * 36, (c & 3) * 85); }
		p->kind = INDEXED; p->bpp = 1; p->s[0].px = d + 128; p->twice = 0;
		p->w = p->sw = (uint16_t)w;
		p->sh = (uint16_t)h;
		p->h = (uint16_t)(h * 1024 / 625);      /* its points are high: x 1.6384 */
		return 1;
	}
	case T_CHR:
		if (size < 7 || (d[0] | 32) != 'c' || (d[1] | 32) != 'h' || (d[2] | 32) != 'r' || d[3] != '$' || (d[6] != 9 && d[6] != 18)) return 0;
		if (!d[4] || !d[5] || 7 + (uint32_t)d[4] * d[5] * d[6] > n) return 0;
		p->kind = CELLS; p->bpp = d[6]; p->s[0].px = d + 7;
		p->w = (uint16_t)(d[4] * 8);
		p->h = (uint16_t)(d[5] * 8);
		p->twice = p->w <= 320 && p->h <= 256;
		return 1;
	case T_HRG: p->s[1].px = d + 12289; return hires(p);
	}
	return 0;
}

static uint32_t zx_off(uint32_t y) { return (y & 0xC0) << 5 | (y & 7) << 8 | (y & 0x38) << 2; }
static void put8(uint8_t *o, uint32_t v, uint32_t ink, uint32_t paper)
{
	for (int k = 0; k < 8; k++, v <<= 1) *o++ = (uint8_t)(v & 0x80 ? ink : paper);
}
static void put_at(uint8_t *o, uint32_t v, uint32_t a) { put8(o, v, (a >> 3 & 8) | (a & 7), (a >> 3 & 8) | (a >> 3 & 7)); }     /* by an attribute */
static void screen_row(const struct zx_pic *p, int s, uint32_t y, uint8_t *o)   /* 256 colour numbers */
{
	const uint8_t *px = p->s[s].px, *at = p->s[s].at, *in = 0;
	uint32_t r = y / p->ah, f = p->flags;
	if (!(f & (CHECKS | TEXTURE | STELLAR))) px += f & LINEAR ? y * 32 : zx_off(y);
	if (at) {
		if (f & STELLAR) at += r * 64;
		else if (f & SPLIT4) at += (r & 1 ? 768 : 0) + (r >> 1) * 32;
		else if (p->ah == 1 && p->oy == 24) {   /* MG1: 8 x 1 in the middle 16 columns, 8 x 8 at the sides */
			in = at + y * 16;
			at = p->d + 18688 + (s ? 384 : 0) + (y >> 3) * 16;
		} else at += f & AT_ZX ? zx_off(y) : r * 32;
	}
	for (uint32_t x = 0; x < 32; x++, o += 8) {
		uint32_t v = f & CHECKS ? (y & 1 ? 0xAA : 0x55) : f & TEXTURE ? px[y & 7] : f & STELLAR ? 0x0F : px[x];
		if (!at) { put8(o, v, 15, 8); continue; }
		uint32_t a = in ? (x >= 8 && x < 24 ? in[x - 8] : at[x < 8 ? x : x - 16]) : f & STELLAR ? at[(x >> 1) * 4 + (x & 1)] : at[x];
		if (f & ULA64) put8(o, v, (a >> 6) * 16 + (a & 7), (a >> 6) * 16 + (a >> 3 & 7) + 8);
		else put_at(o, v, a);
	}
}
static void border_row(const struct zx_pic *p, uint32_t y, uint16_t *out)       /* BSC: two colours a byte, 8 points each */
{
	int side = y >= 64 && y < 256;
	const uint8_t *b = p->border + (y < 64 ? y * 24 : side ? 1536 + (y - 64) * 8 : 3072 + (y - 256) * 24);
	for (uint32_t x = 0; x < 384; b++) {
		uint32_t c = *b;
		for (int k = 0; k < 2; k++, c >>= 3) for (int i = 0; i < 8; i++) out[x++] = p->pal[(c & 7) * 17];
		if (side && x == 64) x += 256;
	}
}

void zx_row(struct zx_pic *p, uint32_t y, uint16_t *out)
{
	const uint16_t *pal = p->pal;
	uint8_t *a = p->row[0], *b = p->row[1];
	if (p->kind == SCREENS) {
		uint32_t sy = p->flags & INTERLACE ? y >> 1 : y - p->oy;
		if (p->border) border_row(p, y, out);
		else if (p->ox) for (uint32_t x = 0; x < p->w; x++) out[x] = pal[p->b[0] << 4 | p->b[1]];
		if (sy >= 192) return;
		if (p->flags & INTERLACE) {
			screen_row(p, (int)(y & 1), sy, a);
			for (uint32_t x = 0; x < 256; x++, out += 2) out[0] = out[1] = pal[a[x] * 17];
			return;
		}
		out += p->ox;
		screen_row(p, 0, sy, a);
		if (p->s[1].px) {
			screen_row(p, 1, sy, b);
			for (uint32_t x = 0; x < 256; x++) out[x] = pal[a[x] << 4 | b[x]];
		} else if (p->flags & ULA64) for (uint32_t x = 0; x < 256; x++) out[x] = pal[a[x]];
		else for (uint32_t x = 0; x < 256; x++) out[x] = pal[a[x] * 17];
	} else if (p->kind == HIRES) {
		const uint8_t *q = p->s[0].px, *r = p->s[1].px ? p->s[1].px : q;
		uint32_t o = zx_off(y >> 1), i = 8 + (q[12288] >> 3 & 7), j = 8 + (r[12288] >> 3 & 7);
		for (uint32_t x = 0; x < 64; x++) {
			uint32_t at = o + (x >> 1) + (x & 1 ? 6144 : 0);
			put8(a, q[at], i, 23 - i);
			put8(b, r[at], j, 23 - j);
			for (int k = 0; k < 8; k++) *out++ = pal[a[k] << 4 | b[k]];
		}
	} else if (p->kind == TRI) {
		const uint8_t *c = p->d + zx_off(y);
		for (uint32_t x = 0; x < 32; x++, c++) for (int m = 0x80; m; m >>= 1)
			*out++ = (uint16_t)((c[0] & m ? 0xF800 : 0) | (c[6144] & m ? 0x07E0 : 0) | (c[12288] & m ? 0x001F : 0));
	} else if (p->kind == CELLS) {
		const uint8_t *c = p->s[0].px + (y >> 3) * (p->w / 8u) * p->bpp;
		for (uint32_t x = 0; x < p->w; x += 8, c += p->bpp) {
			put_at(a, c[y & 7], c[8]);
			if (p->bpp == 18) put_at(b, c[9 + (y & 7)], c[17]);
			else memcpy(b, a, 8);
			for (int k = 0; k < 8; k++) *out++ = pal[a[k] << 4 | b[k]];
		}
	} else if (p->bpp == 1) {               /* the Profi: ink's bright bit 6, paper's bit 7 */
		const uint8_t *c = p->s[0].px + ((y + 1) * p->sh - 1) / p->h * (p->sw / 4u);   /* as gd stretches */
		for (uint32_t x = 0; x < p->sw; x += 8, c += 2) {
			put8(a, c[0], (c[1] >> 3 & 8) | (c[1] & 7), (c[1] >> 4 & 8) | (c[1] >> 3 & 7));
			for (int k = 0; k < 8; k++) *out++ = pal[a[k]];
		}
	} else if (p->flags) {                  /* the Next's 320 / 640 x 256: by columns */
		const uint8_t *c = p->s[0].px + y;
		for (uint32_t x = 0; x < p->sw; c += 256) {
			if (p->bpp == 8) { out[x++] = pal[*c]; continue; }
			out[x++] = pal[*c >> 4];
			out[x++] = pal[*c & 15];
		}
	} else {
		if (p->sh != p->h) y >>= 1;     /* SAM's mode 3 */
		const uint8_t *c = p->s[0].px + y * p->sw / 8 * p->bpp;
		if (p->bpp == 8) c = p->s[0].px + y * p->sw;    /* any width */
		for (uint32_t x = 0; x < p->sw; c++) for (int k = 8 - p->bpp; k >= 0; k -= p->bpp) out[x++] = pal[*c >> k & ((1 << p->bpp) - 1)];
	}
}
