/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О63: PETSCII (Commodore 64, 128) and ATASCII (Atari 8-bit), a part of bbscore.c: the same screen, history and places, other codes.
 * What the codes do: SyncTERM's "CTerm" document; the Atari's ESC as its OS does it (the next one is shown, whatever it is).
 * A place's glyph is one of rt_font's 384, its colours are the Commodore's 0 .. 15 (an Atari has two: 1 on 0). */
#include "retrofont.h"
#define RT_LOW 128
#define RT_ATA 256
static const uint8_t RT_COL[32] = {     /* 80 .. 9F and, below 32, the same table: the colour + 1 */
	[0x05] = 2, [0x1C] = 3, [0x1E] = 6, [0x1F] = 7,
};
static const uint8_t RT_COL8[32] = {
	[0x01] = 9, [0x10] = 1, [0x15] = 10, [0x16] = 11, [0x17] = 12, [0x18] = 13, [0x19] = 14, [0x1A] = 15, [0x1B] = 16, [0x1C] = 5, [0x1E] = 8, [0x1F] = 4,
};
static int rt_atari(const struct bb *b) { return b->cp >= BB_ATA40; }
static uint32_t rt_space(const struct bb *b) { return (rt_atari(b) ? RT_ATA + 32u : 32u + b->low) | 15u << 18; }
static void rt_wipe(const struct bb *b, uint32_t *l, int n) { const uint32_t v = rt_space(b); while (n-- > 0) *l++ = v; }
static void rt_clear(struct bb *b) { for (int r = 0; r < b->h; r++) rt_wipe(b, line(b, r), BB_W); b->x = b->y = 0; }
static void rt_down(struct bb *b)       /* a line down; at the end the screen goes up, into the history */
{
	if (b->y < b->h - 1) { b->y++; return; }
	b->top = (b->top + 1) % BB_LINES;
	if (b->hist < BB_HIST) b->hist++;
	b->total++;
	rt_wipe(b, line(b, b->h - 1), BB_W);
}
static void rt_nl(struct bb *b) { b->x = 0; rt_down(b); }
static void rt_tabs(struct bb *b) { memset(b->tabs, 0x01, sizeof b->tabs); }    /* each 8 */
static void rt_reset(struct bb *b)
{
	b->w = b->cp == BB_PET40 || b->cp == BB_ATA40 ? 40 : 80;
	b->h = b->cp == BB_ATA40 ? 24 : 25;
	b->fg = 15;
	b->inv = b->low = b->esc = 0;
	b->cursor = 1;
	rt_tabs(b);
	rt_clear(b);
}
static void rt_put(struct bb *b, uint32_t g, int inv)
{
	const uint32_t f = rt_atari(b) ? 15 : b->fg;
	line(b, b->y)[b->x] = g | (inv ? f << 22 : f << 18);
	if (++b->x == b->w) rt_nl(b);
}
static void rt_in(struct bb *b)         /* a blank here, the rest to the right */
{
	uint32_t *l = line(b, b->y) + b->x;
	memmove(l + 1, l, (size_t)(b->w - b->x - 1) * sizeof *l);
	rt_wipe(b, l, 1);
}
static void rt_out(struct bb *b)        /* the place here goes, the rest to the left */
{
	uint32_t *l = line(b, b->y) + b->x;
	memmove(l, l + 1, (size_t)(b->w - b->x - 1) * sizeof *l);
	rt_wipe(b, l + b->w - b->x - 1, 1);
}
static void rt_left(struct bb *b)
{
	if (b->x) b->x--;
	else if (b->y) { b->y--; b->x = b->w - 1; }
}
static void rt_set(struct bb *b, int low)       /* the other set: what is on the screen changes too */
{
	if (b->low == low) return;
	b->low = (uint8_t)low;
	for (int r = 0; r < b->h; r++) { uint32_t *l = line(b, r); for (int x = 0; x < BB_W; x++) l[x] ^= RT_LOW; }
}
static uint32_t rt_code(uint8_t c)      /* PETSCII -> the screen's code */
{
	return c == 0xFF ? 0x5E : c < 0x40 ? c : c < 0x60 ? c - 0x40u : c < 0x80 ? c - 0x20u : c < 0xC0 ? c - 0x40u : c - 0x80u;
}
static void rt_pet(struct bb *b, uint8_t c)
{
	if ((c & 0x7F) >= 32) { rt_put(b, rt_code(c) + b->low, b->inv); return; }
	const uint8_t k = c & 0x80 ? RT_COL8[c & 31] : RT_COL[c];
	if (k) { b->fg = (uint8_t)(k - 1); return; }
	switch (c) {
	case 13: b->inv = 0; rt_nl(b); break;
	case 141: rt_nl(b); break;
	case 14: rt_set(b, RT_LOW); break;
	case 142: rt_set(b, 0); break;
	case 17: rt_down(b); break;
	case 145: if (b->y) b->y--; break;
	case 18: b->inv = 1; break;
	case 146: b->inv = 0; break;
	case 19: b->x = b->y = 0; break;
	case 147: rt_clear(b); break;
	case 20: if (b->x || b->y) { rt_left(b); rt_out(b); } break;
	case 148: rt_in(b); break;
	case 29: if (++b->x == b->w) rt_nl(b); break;
	case 157: rt_left(b); break;
	}
}
static void rt_lines(struct bb *b, int in)      /* the Atari's: a line put in here, or this one taken out */
{
	if (in) for (int r = b->h - 1; r > b->y; r--) memcpy(line(b, r), line(b, r - 1), BB_W * sizeof(uint32_t));
	else for (int r = b->y; r < b->h - 1; r++) memcpy(line(b, r), line(b, r + 1), BB_W * sizeof(uint32_t));
	rt_wipe(b, line(b, in ? b->y : b->h - 1), BB_W);
	b->x = 0;
}
static void rt_ata(struct bb *b, uint8_t c)
{
	const int esc = b->esc;
	b->esc = 0;
	if (c == 155) { rt_nl(b); return; }
	if (!esc) switch (c) {
	case 27: b->esc = 1; return;
	case 28: b->y = b->y ? b->y - 1 : b->h - 1; return;     /* round, no scrolling */
	case 29: b->y = b->y < b->h - 1 ? b->y + 1 : 0; return;
	case 30: b->x = b->x ? b->x - 1 : b->w - 1; return;
	case 31: b->x = b->x < b->w - 1 ? b->x + 1 : 0; return;
	case 125: rt_clear(b); return;
	case 126: if (b->x) { b->x--; rt_wipe(b, line(b, b->y) + b->x, 1); } return;
	case 127:
		while (++b->x < b->w && !(b->tabs[b->x >> 3] >> (b->x & 7) & 1)) {}
		if (b->x == b->w) rt_nl(b);
		return;
	case 156: rt_lines(b, 0); return;
	case 157: rt_lines(b, 1); return;
	case 158: b->tabs[b->x >> 3] &= (uint8_t)~(1 << (b->x & 7)); return;
	case 159: b->tabs[b->x >> 3] |= (uint8_t)(1 << (b->x & 7)); return;
	case 253: return;
	case 254: rt_out(b); return;
	case 255: rt_in(b); return;
	}
	rt_put(b, RT_ATA + (c & 0x7Fu), c >> 7);
}
static void rt_byte(struct bb *b, uint8_t c) { if (rt_atari(b)) rt_ata(b, c); else rt_pet(b, c); }
static uint32_t rt_uni(uint32_t c)      /* a place as text */
{
	const uint32_t u = RT_CODE[BB_GLYPH(c)];
	return u == ' ' && BB_BG(c) ? 0x2588 : u;
}
static int rt_key(const struct bb *b, uint32_t c, uint8_t *out)
{
	if (c < 0x20 || c > 0x7E) {
		if (rt_atari(b)) return 0;
		*out = c == 0xA3 ? 0x5C : c == 0x3C0 ? 0xFF : 0;
		return *out != 0;
	}
	if (rt_atari(b)) { *out = (uint8_t)c; return c != 0x60 && c != 0x7B && c < 0x7D; }
	if (c >= 'a' && c <= 'z') c -= 0x20;
	else if (c >= 'A' && c <= 'Z') c += 0x80;
	else if (c == '_') c = 0xA4;
	else if (c == '|') c = 0xDD;
	else if (c == 0x5C || c == 0x60 || c > 0x7A) return 0;
	*out = (uint8_t)c;
	return 1;
}
