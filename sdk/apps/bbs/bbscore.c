/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О49: bbscore.h. The screen is ANSI.SYS's, as BBSes expect: bold is bright, the 80th character goes on to the next line at once,
 * ESC[2J and ^L clear and go home, a cleared place takes the ground's colour. Strings for other terminals (APC, DCS, OSC, ANSI
 * music) and sequences with intermediate bytes (fonts, ESC[!) are skipped. */
#include <string.h>
#include "bbscore.h"
#include "bbfont.h"

enum { S_GROUND, S_ESC, S_CSI, S_STR, S_STR_ESC, S_MUSIC };
enum { IAC = 255, DONT = 254, DO = 253, WONT = 252, WILL = 251, SB = 250, SE = 240 };
#define STR_MAX 4096                    /* a string without its end: the text again after so many */

static uint32_t *line(const struct bb *b, int r) { return b->ring + (uint32_t)((b->top + r + BB_LINES) % BB_LINES) * BB_W; }
const uint32_t *bb_line(const struct bb *b, int r, int back) { return line(b, r - (back > b->hist ? b->hist : back)); }

static uint32_t look(const struct bb *b, uint32_t glyph, uint32_t byte)
{
	uint32_t f = b->fg, g = b->bg, bl = 0;
	if (b->bold && f < 8) f += 8;
	if (b->inv) { uint32_t t = f; f = g; g = t & 7; }
	if (b->blink) { if (b->ice) g |= 8; else bl = BB_BLINK; }
	if (b->hide) f = g;
	return glyph | byte << 10 | f << 18 | g << 22 | bl;
}
static void blank(struct bb *b, uint32_t *c, int n)
{
	uint32_t v = 7u << 18 | (uint32_t)(b->inv ? 0 : b->bg) << 22;
	while (n-- > 0) *c++ = v;
}
static void pen(struct bb *b) { b->fg = 7; b->bg = b->bold = b->blink = b->inv = b->hide = 0; }
static void clear(struct bb *b) { for (int r = 0; r < BB_H; r++) blank(b, line(b, r), BB_W); b->x = b->y = 0; }
#include "retro.h"
static void reset(struct bb *b)
{
	if (BB_RETRO(b->cp)) { rt_reset(b); return; }
	b->w = BB_W;
	b->h = BB_H;
	pen(b);
	b->ice = 0;
	b->cursor = b->wrap = 1;
	b->st = 0;
	b->sb = BB_H - 1;
	b->sx = b->sy = 0;
	clear(b);
}
void bb_init(struct bb *b, uint32_t *ring, int cp)
{
	memset(b, 0, sizeof *b);
	b->ring = ring;
	b->cp = cp;
	b->raw = BB_RETRO(cp) ? 2 : 0;
	reset(b);
}

static void up(struct bb *b, int a, int z, int n)       /* the rows a .. z up by n; the whole screen's go into the history */
{
	if (n > z - a + 1) n = z - a + 1;
	if (a == 0 && z == BB_H - 1) {
		while (n-- > 0) {
			b->top = (b->top + 1) % BB_LINES;
			if (b->hist < BB_HIST) b->hist++;
			b->total++;
			blank(b, line(b, z), BB_W);
		}
		return;
	}
	for (int r = a; r <= z - n; r++) memcpy(line(b, r), line(b, r + n), BB_W * sizeof(uint32_t));
	for (int r = z - n + 1; r <= z; r++) blank(b, line(b, r), BB_W);
}
static void down(struct bb *b, int a, int z, int n)
{
	if (n > z - a + 1) n = z - a + 1;
	for (int r = z; r >= a + n; r--) memcpy(line(b, r), line(b, r - n), BB_W * sizeof(uint32_t));
	for (int r = a; r < a + n; r++) blank(b, line(b, r), BB_W);
}
static void lf(struct bb *b)
{
	if (b->y == b->sb) up(b, b->st, b->sb, 1);
	else if (b->y < BB_H - 1) b->y++;
}
static void put(struct bb *b, uint32_t glyph, uint32_t byte)
{
	line(b, b->y)[b->x] = look(b, glyph, byte);
	if (++b->x < BB_W) return;
	if (b->wrap) { b->x = 0; lf(b); }
	else b->x = BB_W - 1;
}
static void go(struct bb *b, int x, int y)
{
	b->x = x < 0 ? 0 : x >= BB_W ? BB_W - 1 : x;
	b->y = y < 0 ? 0 : y >= BB_H ? BB_H - 1 : y;
}
static int find(uint32_t c)             /* a character's glyph, or -1 */
{
	int lo = 0, hi = BB_GLYPHS - 1;
	while (lo <= hi) {
		int m = (lo + hi) / 2;
		if (BB_CODE[m] == c) return m;
		if (BB_CODE[m] < c) lo = m + 1; else hi = m - 1;
	}
	return -1;
}
int bb_glyph(uint32_t c) { return find(c == 0xA0 ? ' ' : c); }
int bb_byte(int cp, uint8_t c) { return BB_CP[cp][c]; }
static void uni(struct bb *b, uint32_t c)
{
	int g = find(c == 0xA0 ? ' ' : c);
	put(b, (uint32_t)(g < 0 ? find(0xFFFD) : g), 0);
}

static int nearest(int r, int g, int bl)        /* of the PC's 16; found once for 4 bits a channel */
{
	static uint8_t known[4096];             /* the colour + 1 */
	r = r < 0 ? 0 : r > 255 ? 255 : r;
	g = g < 0 ? 0 : g > 255 ? 255 : g;
	bl = bl < 0 ? 0 : bl > 255 ? 255 : bl;
	uint8_t *k = &known[r >> 4 << 8 | g >> 4 << 4 | bl >> 4];
	if (*k) return *k - 1;
	r = (r >> 4) * 17; g = (g >> 4) * 17; bl = (bl >> 4) * 17;
	int32_t best = 1L << 30;
	for (int i = 0; i < 16; i++) {
		int hi = i & 8 ? 85 : 0;
		int32_t dr = r - ((i & 1 ? 170 : 0) + hi), dg = g - ((i & 2 ? 170 : 0) + hi), db = bl - ((i & 4 ? 170 : 0) + hi);
		if (i == 3) dg = g - 85;                /* brown */
		int32_t d = dr * dr + dg * dg + db * db;
		if (d < best) { best = d; *k = (uint8_t)(i + 1); }
	}
	return *k - 1;
}
/* the numbers here are ANSI's (1 red, 4 blue): the palette of the program is in that order */
static int c256(int n)
{
	static const uint8_t lv[6] = { 0, 95, 135, 175, 215, 255 };
	if (n < 16) return n < 0 ? 0 : n;
	if (n > 255) n = 255;
	if (n > 231) return nearest(8 + (n - 232) * 10, 8 + (n - 232) * 10, 8 + (n - 232) * 10);
	n -= 16;
	return nearest(lv[n / 36], lv[n / 6 % 6], lv[n % 6]);
}
static int p(const struct bb *b, int i, int def) { return i < b->np && b->par[i] > 0 ? b->par[i] : def; }
static void sgr(struct bb *b)
{
	int n = b->np ? b->np : 1;
	for (int i = 0; i < n; i++) {
		int a = p(b, i, 0);
		if (a == 0) pen(b);
		else if (a == 1) b->bold = 1;
		else if (a == 5 || a == 6) b->blink = 1;
		else if (a == 7) b->inv = 1;
		else if (a == 8) b->hide = 1;
		else if (a == 2 || a == 22) b->bold = 0;
		else if (a == 25) b->blink = 0;
		else if (a == 27) b->inv = 0;
		else if (a == 28) b->hide = 0;
		else if (a >= 30 && a <= 37) b->fg = (uint8_t)(a - 30);
		else if (a == 39) b->fg = 7;
		else if (a >= 40 && a <= 47) b->bg = (uint8_t)(a - 40);
		else if (a == 49) b->bg = 0;
		else if (a >= 90 && a <= 97) b->fg = (uint8_t)(a - 82);
		else if (a >= 100 && a <= 107) b->bg = (uint8_t)(a - 92);
		else if (a == 38 || a == 48) {
			int c;
			if (p(b, i + 1, 0) == 5 && i + 2 < n) { c = c256(p(b, i + 2, 0)); i += 2; }
			else if (p(b, i + 1, 0) == 2 && i + 4 < n) { c = nearest(p(b, i + 2, 0), p(b, i + 3, 0), p(b, i + 4, 0)); i += 4; }
			else return;
			if (a == 38) b->fg = (uint8_t)c; else b->bg = (uint8_t)c;
		}
	}
}

static void answer(struct bb *b, const char *s) { if (b->send) b->send(b->ctx, (const uint8_t *)s, (uint32_t)strlen(s)); }
static void place(struct bb *b, int y, int x)   /* ESC[y;xR, both below 100 */
{
	char t[12] = "\033[", *q = t + 2;
	if (y > 9) *q++ = (char)('0' + y / 10);
	*q++ = (char)('0' + y % 10);
	*q++ = ';';
	if (x > 9) *q++ = (char)('0' + x / 10);
	*q++ = (char)('0' + x % 10);
	*q++ = 'R';
	*q = 0;
	answer(b, t);
}
static void csi(struct bb *b, uint8_t f)
{
	uint32_t *l = line(b, b->y);
	int n = p(b, 0, 1), k = p(b, 0, 0), in = b->y >= b->st && b->y <= b->sb;
	b->state = S_GROUND;
	if (b->inter) return;
	if (b->priv) {
		if (b->priv == '?' && (f == 'h' || f == 'l')) for (int i = 0; i < b->np; i++) {
			if (b->par[i] == 7) b->wrap = f == 'h';
			if (b->par[i] == 25) b->cursor = f == 'h';
			if (b->par[i] == 33) b->ice = f == 'h';
		}
		return;
	}
	switch (f) {
	case 'A': go(b, b->x, in && b->y - n < b->st ? b->st : b->y - n); break;
	case 'B': go(b, b->x, in && b->y + n > b->sb ? b->sb : b->y + n); break;
	case 'C': go(b, b->x + n, b->y); break;
	case 'D': go(b, b->x - n, b->y); break;
	case 'E': go(b, 0, b->y + n); break;
	case 'F': go(b, 0, b->y - n); break;
	case 'G': go(b, n - 1, b->y); break;
	case 'd': go(b, b->x, n - 1); break;
	case 'H': case 'f': go(b, p(b, 1, 1) - 1, n - 1); break;
	case 'J':
		if (k == 2) clear(b);
		else if (k == 1) { for (int r = 0; r < b->y; r++) blank(b, line(b, r), BB_W); blank(b, l, b->x + 1); }
		else if (k == 0) { blank(b, l + b->x, BB_W - b->x); for (int r = b->y + 1; r < BB_H; r++) blank(b, line(b, r), BB_W); }
		break;
	case 'K':
		if (k == 0) blank(b, l + b->x, BB_W - b->x);
		else if (k == 1) blank(b, l, b->x + 1);
		else if (k == 2) blank(b, l, BB_W);
		break;
	case 'L': if (in) down(b, b->y, b->sb, n); break;
	case 'M':                               /* the top row too: these lines are deleted, not scrolled away */
		if (!in) break;
		if (n > b->sb - b->y + 1) n = b->sb - b->y + 1;
		for (int r = b->y; r <= b->sb - n; r++) memcpy(line(b, r), line(b, r + n), BB_W * sizeof(uint32_t));
		for (int r = b->sb - n + 1; r <= b->sb; r++) blank(b, line(b, r), BB_W);
		break;
	case '@':
		if (n > BB_W - b->x) n = BB_W - b->x;
		memmove(l + b->x + n, l + b->x, (size_t)(BB_W - b->x - n) * sizeof *l);
		blank(b, l + b->x, n);
		break;
	case 'P':
		if (n > BB_W - b->x) n = BB_W - b->x;
		memmove(l + b->x, l + b->x + n, (size_t)(BB_W - b->x - n) * sizeof *l);
		blank(b, l + BB_W - n, n);
		break;
	case 'X': blank(b, l + b->x, n > BB_W - b->x ? BB_W - b->x : n); break;
	case 'S': up(b, b->st, b->sb, n); break;
	case 'T': down(b, b->st, b->sb, n); break;
	case 'Z': go(b, b->x - 1 < 0 ? 0 : (b->x - 1) / 8 * 8, b->y); break;
	case 'r': {
		int z = p(b, 1, BB_H);
		if (z > BB_H) z = BB_H;
		if (n < z) { b->st = n - 1; b->sb = z - 1; go(b, 0, 0); }
		break;
	}
	case 's': b->sx = b->x; b->sy = b->y; break;
	case 'u': go(b, b->sx, b->sy); break;
	case 'm': sgr(b); break;
	case 't':                               /* PabloDraw's 24 bits: 0 the ground, 1 the letters; r; g; b */
		if (b->np != 4 || k > 1) break;
		if (k) { b->fg = (uint8_t)nearest(p(b, 1, 0), p(b, 2, 0), p(b, 3, 0)); b->bold = 0; }
		else b->bg = (uint8_t)nearest(p(b, 1, 0), p(b, 2, 0), p(b, 3, 0));
		break;
	case 'n':
		if (k == 5) answer(b, "\033[0n");
		else if (k == 6) place(b, b->y + 1, b->x + 1);
		else if (k == 255) place(b, BB_H, BB_W);        /* the screen's size, as SyncTERM */
		break;
	case 'c': answer(b, "\033[?1;0c"); break;
	case '|': case 'N': b->state = S_MUSIC; b->len = 0; break;
	}
}

static void ctl(struct bb *b, uint8_t c)
{
	switch (c) {
	case 8: if (b->x > 0) b->x--; break;
	case 9: go(b, b->x / 8 * 8 + 8, b->y); break;
	case 10: lf(b); break;
	case 12: clear(b); break;
	case 13: b->x = 0; break;
	case 27: b->state = S_ESC; break;
	}
}
static int is_ctl(uint8_t c) { return c == 0 || (c >= 7 && c <= 10) || c == 12 || c == 13 || c == 27; }
static void byte(struct bb *b, uint8_t c)
{
	if (BB_RETRO(b->cp)) { rt_byte(b, c); return; }
	switch (b->state) {
	case S_ESC:
		b->state = S_GROUND;
		switch (c) {
		case '[': b->state = S_CSI; b->np = 0; b->priv = b->inter = 0; memset(b->par, 0, sizeof b->par); return;
		case ']': case 'P': case '_': case '^': case 'X': b->state = S_STR; b->len = 0; return;
		case '7': b->sx = b->x; b->sy = b->y; return;
		case '8': go(b, b->sx, b->sy); return;
		case 'D': lf(b); return;
		case 'E': b->x = 0; lf(b); return;
		case 'M': if (b->y == b->st) down(b, b->st, b->sb, 1); else if (b->y > 0) b->y--; return;
		case 'c': reset(b); return;
		}
		if (is_ctl(c)) ctl(b, c);
		return;
	case S_CSI:
		if (c >= '0' && c <= '9') {
			if (!b->np) b->np = 1;
			if (b->par[b->np - 1] < 10000) b->par[b->np - 1] = b->par[b->np - 1] * 10 + c - '0';
		} else if (c == ';' || c == ':') {
			if (!b->np) b->np = 1;
			if (b->np < 16) b->np++;
		} else if (c >= '<' && c <= '?') b->priv = c;
		else if (c >= 0x20 && c <= 0x2F) b->inter = c;
		else if (c >= 0x40 && c <= 0x7E) csi(b, c);
		else if (c == 27 || b->inter) { b->state = S_GROUND; if (is_ctl(c)) ctl(b, c); }       /* ESC[! has no end of its own */
		else if (c < 0x20) ctl(b, c);
		else b->state = S_GROUND;
		return;
	case S_STR: case S_STR_ESC:
		if (c == 7 || (b->state == S_STR_ESC && c == '\\') || ++b->len > STR_MAX) b->state = S_GROUND;
		else b->state = c == 27 ? S_STR_ESC : S_STR;
		return;
	case S_MUSIC:
		if (c == 14 || ++b->len > 512) b->state = S_GROUND;
		else if (c == 27) b->state = S_ESC;
		return;
	}
	if (b->cp == BB_UTF8) {
		if (b->need) {
			if ((c & 0xC0) == 0x80) {
				b->u = b->u << 6 | (c & 0x3F);
				if (!--b->need) uni(b, b->u);
				return;
			}
			b->need = 0;
			uni(b, 0xFFFD);
		}
		if (c >= 0x80) {
			if (c >= 0xC2 && c <= 0xDF) { b->u = c & 0x1F; b->need = 1; }
			else if (c >= 0xE0 && c <= 0xEF) { b->u = c & 0x0F; b->need = 2; }
			else if (c >= 0xF0 && c <= 0xF4) { b->u = c & 7; b->need = 3; }
			else uni(b, 0xFFFD);
			return;
		}
	}
	if (is_ctl(c)) ctl(b, c);
	else if (b->cp == BB_UTF8) { if (c >= 0x20 && c < 0x7F) put(b, (uint32_t)c - 0x20, 0); }
	else put(b, BB_CP[b->cp][c], c);
}

/* ---------------------------------------------------------------- telnet */
static void opt(struct bb *b, int verb, int o)
{
	uint8_t t[3] = { IAC, (uint8_t)verb, (uint8_t)o };
	if (b->send) b->send(b->ctx, t, 3);
}
static int known(int o) { return o == 0 ? 0 : o == 1 ? 1 : o == 3 ? 2 : -1; }   /* BINARY, ECHO, SUPPRESS-GO-AHEAD */
static void option(struct bb *b, int verb, int o)       /* answered when it changes something, so no loops */
{
	int k = known(o);
	if (verb == WILL || verb == WONT) {
		if (k < 0) { if (verb == WILL) opt(b, DONT, o); return; }
		int mine = k == 0 && (b->asked & 1);
		if (mine) b->asked &= 2;
		if (b->him[k] == (verb == WILL)) return;
		b->him[k] = verb == WILL;
		if (mine) return;                       /* the answer to our question */
		opt(b, verb == WILL ? DO : DONT, o);
		return;
	}
	if (o == 24 || o == 31) k = 3;                  /* TERMINAL-TYPE, NAWS: 1, 2 of us[3] */
	else if (k == 1) k = -1;                        /* we do not echo */
	if (k < 0) { if (verb == DO) opt(b, WONT, o); return; }
	uint8_t bit = o == 31 ? 2 : 1;
	int was = (b->us[k] & bit) != 0, mine = k == 0 && (b->asked & 2);
	if (mine) b->asked &= 1;
	if (was != (verb == DO)) {
		b->us[k] ^= bit;
		if (!mine) opt(b, verb == DO ? WILL : WONT, o);
	}
	if (o == 31 && verb == DO && b->send) b->send(b->ctx, (const uint8_t[]){ IAC, SB, 31, 0, (uint8_t)b->w, 0, (uint8_t)b->h, IAC, SE }, 9);
}
void bb_binary(struct bb *b)
{
	if (b->raw) return;
	b->asked = 0;
	if (!b->him[0]) { b->asked |= 1; opt(b, DO, 0); }
	if (!(b->us[0] & 1)) { b->asked |= 2; opt(b, WILL, 0); }
}
void bb_send(const struct bb *b, const uint8_t *s, uint32_t n)
{
	uint8_t t[256];
	uint32_t k = 0;
	if (b->raw) { b->send(b->ctx, s, n); return; }
	while (n--) {
		t[k++] = *s;
		if (*s == IAC) t[k++] = IAC;
		else if (*s == 13 && !(b->us[0] & 1)) t[k++] = 0;
		s++;
		if (k > sizeof t - 2 || !n) { b->send(b->ctx, t, k); k = 0; }
	}
}
void bb_put(struct bb *b, const uint8_t *s, uint32_t n) { while (n--) byte(b, *s++); }
static void out(struct bb *b, uint8_t c) { if (b->pic) b->pic(b->ctx, &c, 1); else byte(b, c); }
static void text(struct bb *b, uint8_t c)               /* the screen's, but for ZMODEM's start */
{
	static const uint8_t held[] = { 24, 'B', '0' };
	if (b->take) {
		if (b->take(b->ctx, &c, 1)) return;
		b->take = 0;
	}
	if (BB_RETRO(b->cp)) { byte(b, c); return; }
	if (b->found) {
		if (b->zn == 3 && (c == '0' || c == '1')) {
			b->zn = 0;
			for (; b->pic && b->stars; b->stars--) b->pic(b->ctx, (const uint8_t *)"\b \b", 3);
			for (; b->stars && b->x; b->stars--) blank(b, line(b, b->y) + --b->x, 1);
			b->stars = 0;
			b->found(b->ctx, c == '1');
			return;
		}
		if (b->zn ? b->zn < 3 && c == held[b->zn] : b->stars && c == held[0]) { b->zn++; return; }
		for (int i = 0; i < b->zn; i++) out(b, held[i]);
		if (b->zn) b->stars = 0;
		b->zn = 0;
		b->stars = c != '*' ? 0 : b->stars < 2 ? b->stars + 1 : 2;
	}
	out(b, c);
}
static uint32_t raw(struct bb *b, const uint8_t *s, uint32_t n)         /* no telnet; the bytes taken */
{
	uint32_t k = 0;
	if (b->raw == 2) {                      /* a service with telnet begins with it, and 255 251 .. as its first picture is unlikely */
		b->raw = *s == IAC ? 3 : 1;
		return b->raw == 3;
	}
	if (b->raw == 3) {
		if (*s >= SB && *s <= DONT) { b->raw = 0; b->iac = 1; return 0; }
		b->raw = 1;
		byte(b, IAC);
	}
	if (b->take) {
		k = b->take(b->ctx, s, n);
		if (k < n) b->take = 0;
		return k;
	}
	while (k < n) byte(b, s[k++]);
	return k;
}
void bb_feed(struct bb *b, const uint8_t *s, uint32_t n)
{
	while (n && b->raw) { uint32_t k = raw(b, s, n); s += k; n -= k; }
	while (n) {
		if (b->take && !b->iac) {               /* many at once */
			uint32_t k = 0;
			int eight = b->him[0], cr = b->cr;
			b->cr = 0;
			if (cr && !*s) { s++; n--; continue; }
			while (k < n && s[k] != IAC && (eight || s[k] != 13)) k++;
			if (k < n && s[k] == 13) { k++; b->cr = 1; }
			if (k) {
				uint32_t m = b->take(b->ctx, s, k);
				if (m < k) { b->take = 0; b->cr = 0; }
				s += m;
				n -= m;
				continue;
			}
		}
		uint8_t c = *s++;
		n--;
		switch (b->iac) {
		case 0: if (c == IAC) b->iac = 1; else text(b, c); break;
		case 1:
			b->iac = 0;
			if (c == IAC) text(b, c);
			else if (c >= WILL && c <= DONT) { b->verb = c; b->iac = 2; }
			else if (c == SB) { b->sbn = 0; b->iac = 3; }
			break;
		case 2: b->iac = 0; option(b, b->verb, c); break;
		case 3: if (c == IAC) b->iac = 4; else if (b->sbn < 2) b->sbb[b->sbn++] = c; break;
		case 4:
			b->iac = c == SE ? 0 : 3;
			if (c == SE && b->sbn == 2 && b->sbb[0] == 24 && b->sbb[1] == 1 && b->send)
				b->send(b->ctx, (const uint8_t[]){ IAC, SB, 24, 0, 'A', 'N', 'S', 'I', IAC, SE }, 10);
			break;
		}
	}
}

/* ---------------------------------------------------------------- the code pages */
void bb_cp(struct bb *b, int cp)
{
	if (cp != b->cp && (BB_RETRO(cp) || BB_RETRO(b->cp))) {        /* another machine: from the beginning */
		b->cp = cp;
		if (!BB_RETRO(cp)) b->raw = 0;
		else if (!b->raw) b->raw = !(b->him[0] | b->him[1] | b->him[2] | b->us[0] | b->us[2] | b->us[3]);     /* telnet spoken: still */
		b->top = b->hist = b->state = 0;
		reset(b);
		return;
	}
	b->cp = cp;
	b->need = 0;
	if (cp == BB_UTF8) return;
	for (uint32_t i = 0; i < BB_LINES * BB_W; i++) {
		uint32_t c = b->ring[i];
		if (BB_BYTE(c)) b->ring[i] = (c & ~0x3FFu) | BB_CP[cp][BB_BYTE(c)];
	}
}
static int utf(char *o, uint32_t c)
{
	if (c < 0x80) { o[0] = (char)c; return 1; }
	if (c < 0x800) { o[0] = (char)(0xC0 | c >> 6); o[1] = (char)(0x80 | (c & 0x3F)); return 2; }
	o[0] = (char)(0xE0 | c >> 12); o[1] = (char)(0x80 | (c >> 6 & 0x3F)); o[2] = (char)(0x80 | (c & 0x3F));
	return 3;
}
int bb_utf8(int cp, const char *s, char *out, int n)
{
	int k = 0;
	for (; *s && k < n - 4; s++) {
		uint8_t c = (uint8_t)*s;
		if (c < 0x20 || (BB_RETRO(cp) && c > 0x7E)) continue;
		if (cp == BB_UTF8 || c < 0x7F) out[k++] = (char)c; else k += utf(out + k, BB_CODE[BB_CP[cp][c]]);
	}
	out[k] = 0;
	return k;
}
int bb_text(const struct bb *b, int back, char *out, int n)
{
	const int old = BB_RETRO(b->cp);
	int k = 0;
	for (int r = 0; r < b->h; r++) {
		const uint32_t *l = bb_line(b, r, back);
		int w = b->w;
		while (w && (old ? rt_uni(l[w - 1]) == ' ' : !BB_GLYPH(l[w - 1]))) w--;
		for (int x = 0; x < w && k < n - 5; x++) k += utf(out + k, old ? rt_uni(l[x]) : BB_CODE[BB_GLYPH(l[x])]);
		if (k < n - 1) out[k++] = '\n';
	}
	while (k > 1 && out[k - 1] == '\n' && out[k - 2] == '\n') k--;
	out[k] = 0;
	return k;
}
int bb_key(const struct bb *b, uint32_t c, uint8_t out[8])
{
	if (BB_RETRO(b->cp)) return rt_key(b, c, out);
	if (c < 0x20 || c == 0x7F) return 0;
	if (c < 0x7F) { out[0] = (uint8_t)c; return 1; }
	if (b->cp == BB_UTF8) return c > 0xFFFF ? 0 : utf((char *)out, c);
	int g = find(c);
	for (int k = 0x80; g >= 0 && k < 0x100; k++) if (BB_CP[b->cp][k] == g) {
		out[0] = (uint8_t)k;
		if (k == IAC) out[1] = IAC;
		return k == IAC ? 2 : 1;
	}
	return 0;
}
int bb_utf(const char **s, const char *end, uint32_t *c)
{
	const uint8_t *q = (const uint8_t *)*s, *e = (const uint8_t *)end;
	if (q >= e) return 0;
	int n = *q < 0x80 ? 0 : *q < 0xE0 ? 1 : *q < 0xF0 ? 2 : 3;
	*c = n ? *q & (0x3F >> n) : *q;
	for (q++; n && q < e && (*q & 0xC0) == 0x80; n--) *c = *c << 6 | (*q++ & 0x3F);
	*s = (const char *)q;
	return 1;
}
