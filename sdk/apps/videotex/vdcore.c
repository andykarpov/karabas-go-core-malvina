/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* «Видеотекс» (О46): vdcore.h. The codes: the Prestel terminal specification, the attributes as the SAA5050 shows them. */
#include <string.h>
#include "vdcore.h"
#include "vdfont.h"

static void clear(struct vd *v)
{
	memset(v->cell, ' ', sizeof v->cell);
	v->dirty = (1u << VD_H) - 1;
	v->x = v->y = 0;
	v->clears++;
}
void vd_init(struct vd *v)
{
	memset(v, 0, sizeof *v);
	memset(v->look, 0xFF, sizeof v->look);
	clear(v);
}
static void down(struct vd *v) { if (++v->y == VD_H) v->y = 0; }        /* no scrolling: from the foot to the top */
static void put(struct vd *v, uint8_t c)
{
	if (v->cell[v->y][v->x] != c) { v->cell[v->y][v->x] = c; v->dirty |= 1u << v->y; }
	if (++v->x == VD_W) { v->x = 0; down(v); }
}
void vd_feed(struct vd *v, const uint8_t *b, uint32_t n)
{
	while (n--) {
		uint8_t c = *b++;
		if (v->iac) {                           /* telnet: IAC WILL .. DONT and its option, or IAC and a command */
			v->iac = v->iac == 1 && c >= 0xFB && c <= 0xFE ? 2 : 0;
			continue;
		}
		if (c == 0xFF) { v->iac = 1; continue; }
		if (c >= 0x80 && c < 0xA0) { put(v, c & 0x1F); continue; }      /* an attribute in 8 bits */
		c &= 0x7F;
		if (v->esc && c >= 0x20) {
			v->esc = 0;
			if (c >= 0x40 && c < 0x60) put(v, c & 0x1F);
			continue;                       /* another ESC sequence: nothing */
		}
		v->esc = 0;
		if (c >= 0x20) { put(v, c); continue; }
		switch (c) {
		case 0x08: if (--v->x < 0) { v->x = VD_W - 1; if (--v->y < 0) v->y = VD_H - 1; } break;
		case 0x09: if (++v->x == VD_W) { v->x = 0; down(v); } break;
		case 0x0A: down(v); break;
		case 0x0B: if (--v->y < 0) v->y = VD_H - 1; break;
		case 0x0C: clear(v); break;
		case 0x0D: v->x = 0; break;
		case 0x11: v->cursor = 1; break;
		case 0x14: v->cursor = 0; break;
		case 0x1B: v->esc = 1; break;
		case 0x1E: v->x = v->y = 0; break;
		}                                       /* 0x05, "who are you": no answer, the terminal has no number */
	}
}

static int row(const uint8_t *c, uint32_t *o)   /* a row's look; 1: with double-height characters */
{
	uint32_t fg = 7, bg = 0, mosaic = 0, sep = 0, flash = 0, hide = 0, dbl = 0, held = ' ', held_sep = 0;
	int hold = 0, any = 0;
	for (int x = 0; x < VD_W; x++) {
		uint32_t k = c[x], ch = ' ', m = 0, s = 0;
		if (k < 0x20) {
			switch (k) {                    /* from this place on */
			case 0x09: flash = 0; break;
			case 0x0C: if (dbl) held = ' '; dbl = 0; break;
			case 0x18: hide = VD_CONCEAL; break;
			case 0x19: sep = 0; break;
			case 0x1A: sep = VD_SEP; break;
			case 0x1C: bg = 0; break;
			case 0x1D: bg = fg; break;
			case 0x1E: hold = 1; break;
			}
			if (hold && mosaic) { ch = held; m = VD_MOSAIC; s = held_sep; }
		} else if (mosaic && (k & 0x20)) {
			held = ch = k;
			m = VD_MOSAIC;
			held_sep = s = sep;
		} else ch = k;
		if (ch == ' ') m = s = 0;
		o[x] = ch | fg << 8 | bg << 11 | m | s | flash | hide | dbl;
		if (k >= 0x20) continue;
		if ((k & 0x0F) && (k & 0x0F) < 8) {     /* from the next place on */
			fg = k & 7;
			hide = 0;
			mosaic = k & 0x10;
			if (!mosaic) held = ' ';
		} else if (k == 0x08) flash = VD_FLASH;
		else if (k == 0x0D) { if (!dbl) held = ' '; dbl = VD_TOP; any = 1; }
		else if (k == 0x1F) hold = 0;
	}
	return any;
}
void vd_show(struct vd *v, void (*place)(void *, int, int, uint32_t), void *ctx)
{
	uint32_t o[VD_W];
	int above = 0;                          /* the row above was worked out again */
	for (int y = 0; y < VD_H; y++) {
		int low = y && !v->low[y - 1] && v->dbl[y - 1];
		if (!(v->dirty >> y & 1) && low == v->low[y] && !(low && above)) { above = 0; continue; }
		above = 1;
		v->low[y] = (uint8_t)low;
		int any = row(v->cell[low ? y - 1 : y], o);
		v->dbl[y] = (uint8_t)(!low && any);
		for (int x = 0; x < VD_W; x++) {
			uint32_t l = o[x];
			if (low) l = l & VD_TOP ? (l & ~VD_TOP) | VD_BOTTOM : ' ' | (l & 0x3F00);     /* the own characters of this row are not seen */
			if (l == v->look[y][x]) continue;
			v->look[y][x] = l;
			place(ctx, x, y, l);
		}
	}
	v->dirty = 0;
}

static void smooth(const uint8_t *g, uint8_t a[20][12])         /* 5 x 9 dots in the cell 6 x 10, the diagonals rounded as in the SAA5050 */
{
	uint8_t d[12][8] = { { 0 } };
	for (int r = 0; r < 9; r++)
		for (int c = 0; c < 5; c++) d[r + 1][c + 1] = g[r] >> (4 - c) & 1;
	for (int y = 0; y < 20; y++)
		for (int x = 0; x < 12; x++) {
			int r = y / 2 + 1, c = x / 2 + 1, dy = y & 1 ? 1 : -1, dx = x & 1 ? 1 : -1;
			a[y][x] = d[r][c] || (d[r + dy][c] && d[r][c + dx] && !d[r + dy][c + dx]);
		}
}
void vd_glyph(uint32_t look, int w, uint8_t *a)
{
	uint8_t d[20][12];
	uint32_t c = VD_CH(look);
	if (look & VD_MOSAIC) {
		static const uint8_t Y[4] = { 0, 6, 14, 20 };
		uint32_t bits = (c & 0x1F) | (c & 0x40) >> 1;
		int gap = look & VD_SEP ? 2 : 0;
		memset(d, 0, sizeof d);
		for (int k = 0; k < 6; k++)
			if (bits >> k & 1)
				for (int y = Y[k / 2]; y < Y[k / 2 + 1] - gap; y++)
					for (int x = k % 2 * 6 + gap; x < k % 2 * 6 + 6; x++) d[y][x] = 1;
	} else smooth(VDFONT[(c - 0x20) & 0x7F], d);
	for (int y = 0; y < 20; y++) {
		const uint8_t *s = d[look & VD_TOP ? y / 2 : look & VD_BOTTOM ? 10 + y / 2 : y];
		for (int x = 0; x < w; x++) {
			if (w == 12) { a[y * w + x] = s[x] ? 15 : 0; continue; }
			int l = x * 3 / 4, part = 4 - x * 3 % 4;        /* 16 dots over 12: each covers 3/4 of one or of two */
			int v = part >= 3 ? 3 * s[l] : part * s[l] + (3 - part) * s[l + 1];
			a[y * w + x] = (uint8_t)(v * 5);
		}
	}
}
int vd_text(const struct vd *v, char *b, int size)
{
	int n = 0, end = 0;
	for (int y = 0; y < VD_H; y++) {
		char ln[VD_W * 3];
		int k = 0, last = 0;
		for (int x = 0; x < VD_W; x++) {
			uint32_t l = v->look[y][x], c = VD_CH(l);
			if ((l & (VD_MOSAIC | VD_BOTTOM | VD_CONCEAL)) || c == 0x7F) c = ' ';
			const char *u = c >= 0x20 ? VDUTF[c - 0x20] : " ";
			while (*u) ln[k++] = *u++;
			if (c > ' ') last = k;
		}
		if (n + last + 2 > size) break;
		memcpy(b + n, ln, (size_t)last);
		n += last;
		if (last) end = n;
		if (n) b[n++] = '\n';
	}
	if (end < size) b[end] = 0;
	return end;
}
