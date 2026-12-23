/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О46: the PLATO terminal's protocol: platocore.h. */
#include <string.h>
#include "platocore.h"

enum { M_BLOCK, M_POINT, M_LINE, M_ALPHA, M_COORD, M_ADDR, M_SSF, M_EXT, M_ECHO, M_CHAR, M_MEM, M_NONE, M_FORE, M_BACK, M_PAINT };
enum { T_BYTE, T_WORD, T_COORD, T_COLOUR, T_PAINT };
#define CHARS_AT 0x3000                 /* the loaded characters' address */

/* a key's code -> its byte (the flow control is always on in the PLATO mode); 0x80: after ESC */
static const uint8_t KEYS[128] = {
	0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x26, 0x60, 0x09, 0x5e, 0x2b, 0x2d,
	0x17, 0x04, 0x07, 0x08, 0x7b, 0x0b, 0x0d, 0x1a, 0x02, 0x12, 0x01, 0x03, 0x7d, 0x0c, 0x83, 0x85,
	0x3c, 0x3e, 0x5b, 0x5d, 0x24, 0x25, 0x5f, 0x27, 0x2a, 0x28, 0x40, 0x7c, 0x1c, 0x5c, 0x23, 0x7e,
	0x97, 0x84, 0x14, 0x19, 0x7f, 0x0a, 0x1e, 0x18, 0x0e, 0x1d, 0x05, 0x16, 0x9d, 0x0f, 0x87, 0x88,
	0x20, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f,
	0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x3d, 0x3b, 0x2f, 0x2e, 0x2c,
	0x1f, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f,
	0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x29, 0x3a, 0x3f, 0x21, 0x22 };

/* ---------------------------------------------------------------- out */
static void send_key(struct plato *p, uint32_t k)       /* a 10-bit key: a key of the keyset, or escaped */
{
	uint8_t b[3];
	uint32_t n = 0;
	if (k >> 7) {
		b[n++] = 0x1b;
		b[n++] = (uint8_t)(0x40 | (k & 0x3f));
		b[n++] = (uint8_t)(0x60 | (k >> 6 & 0x0f));
	} else {
		uint8_t c = KEYS[k];
		if (c & 0x80) b[n++] = 0x1b;
		b[n++] = c & 0x7f;
	}
	p->op->send(p->ctx, b, n);
}
static void echo(struct plato *p, uint32_t k) { send_key(p, 0x80 | k); }

void plato_key(struct plato *p, int pk)
{
	if (p->tty) {
		uint8_t c = pk == PK_NEXT ? 13 : pk == PK_ERASE ? 8 : 0;
		if (c) p->op->send(p->ctx, &c, 1);
		return;
	}
	send_key(p, (uint32_t)pk & 0x7f);
}
void plato_char(struct plato *p, int c)
{
	static const char one[] = "<>[]$%_'*(";                                 /* 0x20 .. 0x29 */
	static const char acc[] = "@#&\\~`^{}|";                               /* ACCESS + */
	static const uint8_t acck[] = { 5, 0x24, PK_PLUS, 0x5d, 0x4e, 0x51, 0x58, 0x22, 0x23, 0x69 };
	if (c < 32 || c > 126) return;
	if (p->tty) { uint8_t b = (uint8_t)c; p->op->send(p->ctx, &b, 1); return; }
	const char *s;
	int k = -1;
	if (c >= 'a' && c <= 'z') k = c - 'a' + 0x41;
	else if (c >= 'A' && c <= 'Z') k = c - 'A' + 0x61;
	else if (c >= '0' && c <= '9') k = c - '0';
	else if ((s = strchr(one, c))) k = 0x20 + (int)(s - one);
	else if ((s = strchr(acc, c))) { send_key(p, PK_ACCESS); k = acck[s - acc]; }
	else switch (c) {
	case ' ': k = 0x40; break;
	case '+': k = PK_PLUS; break;
	case '-': k = PK_MINUS; break;
	case '=': k = 0x5b; break;
	case ';': k = 0x5c; break;
	case '/': k = 0x5d; break;
	case '.': k = 0x5e; break;
	case ',': k = 0x5f; break;
	case ')': k = 0x7b; break;
	case ':': k = 0x7c; break;
	case '?': k = 0x7d; break;
	case '!': k = 0x7e; break;
	case '"': k = 0x7f; break;
	}
	if (k >= 0) send_key(p, (uint32_t)k);
}
void plato_touch(struct plato *p, int x, int y)
{
	if (p->tty || !p->touch || x < 0 || y < 0 || x > 511 || y > 511) return;
	uint8_t b[6] = { 0x1b, 0x1f, (uint8_t)(0x40 + (x & 31)), (uint8_t)(0x40 + (x >> 5)), (uint8_t)(0x40 + (y & 31)), (uint8_t)(0x40 + (y >> 5)) };
	p->op->send(p->ctx, b, 6);                      /* the fine place, then the key of its square of 32 */
	send_key(p, 0x100 | (uint32_t)(x >> 1 & 0xf0) | (uint32_t)(y >> 5 & 15));
}

/* ---------------------------------------------------------------- the place */
static void wipe(struct plato *p) { p->cleared = 1; p->op->clear(p->ctx); }
static void flush(struct plato *p)
{
	if (p->nbuf) p->op->text(p->ctx, p->bx, p->by, p->buf, p->nbuf);
	p->nbuf = 0;
}
static int wrap(int v) { return v < 0 ? v + 512 : v >= 512 ? v - 512 : v; }
static void go(struct plato *p, int dx, int dy)
{
	if (p->bold) { dx *= 2; dy *= 2; }
	if (p->reverse) dx = -dx;
	p->x = wrap(p->x + (p->rotate ? dy : dx));
	p->y = wrap(p->y + (p->rotate ? dx : dy));
}
static void command(struct plato *p, int m, int t) { p->cmode = (uint8_t)m; p->ctype = (uint8_t)t; p->phase = 0; }
static void set_mode(struct plato *p, int m, int t)
{
	p->pmode = (uint8_t)m;
	p->ptype = (uint8_t)t;
	p->sub = 0;
	command(p, m, t);
}
static void to_tty(struct plato *p)
{
	p->nbuf = 0;
	p->esc = 0;
	p->tty = 1;
	p->touch = 0;
	p->bold = p->rotate = p->reverse = 0;
	p->mem = 0;
	p->mode = PL_REWRITE;
	p->tx = 0;
	p->ty = 496;
	wipe(p);
	p->op->mode(p->ctx);
}
static void to_plato(struct plato *p)
{
	p->nbuf = 0;
	p->esc = 0;
	p->tty = 0;
	wipe(p);
	set_mode(p, M_ALPHA, T_BYTE);
	p->lowx = p->hix = p->lowy = p->hiy = 0;
	p->x = p->y = p->margin = 0;
	p->addr = 0;
	p->nload = 0;
	p->bold = p->rotate = p->reverse = 0;
	p->mem = 0;
	p->mode = PL_REWRITE;
	p->op->mode(p->ctx);
}
void plato_init(struct plato *p, const struct plato_ops *op, void *ctx)
{
	memset(p, 0, sizeof *p);
	p->op = op;
	p->ctx = ctx;
	to_tty(p);
}

/* ---------------------------------------------------------------- in */
static void tty_char(struct plato *p, uint8_t c)
{
	if (c >= 0x20 && c < 0x7f) {
		p->op->text(p->ctx, p->tx, p->ty, &c, 1);
		p->tx += 8;
	} else if (c == 8 && p->tx >= 8) p->tx -= 8;
	else if (c == 10) p->ty -= 16;
	else if (c == 12) { wipe(p); p->tx = 0; p->ty = 496; }
	else if (c == 13) p->tx = 0;
	if (p->tx > 504) { p->tx = 0; p->ty -= 16; }
	if (p->ty < 0) { wipe(p); p->ty = 496; }
}
static void alpha(struct plato *p, uint8_t c)
{
	if (!p->nbuf) { p->bx = p->x; p->by = p->y; }
	p->buf[p->nbuf++] = c;
	int was = p->x;
	go(p, 8, 0);
	if (p->bold || p->rotate || p->reverse || p->x < was || p->nbuf == (int)sizeof p->buf) flush(p);
}
static void do_echo(struct plato *p)
{
	uint32_t w = p->word & 0x7f;
	switch (w) {
	case 0x52: echo(p, 0x53); break;           /* the flow control: on */
	case 0x60: echo(p, 0x01); break;                        /* the features: the fine touch */
	case 0x70: echo(p, 12); break;                          /* the type: an ASCII terminal */
	case 0x71: echo(p, 1); break;                           /* its subtype */
	case 0x72: echo(p, 0); break;                           /* no load file */
	case 0x73: echo(p, 0x40); break;                        /* the configuration: a touch panel */
	case 0x7a: send_key(p, 0x3ff); break;
	case 0x7b: p->op->beep(p->ctx); break;
	case 0x7d: echo(p, 0x7f); break;                        /* its memory: none */
	default: echo(p, w);
	}
}
static void do_char(struct plato *p)                    /* a column of a loaded character, bit 0 its foot */
{
	p->load[p->nload] = (uint16_t)p->word;
	if (p->nload < 7) { p->nload++; return; }
	uint8_t rows[16];
	memset(rows, 0, sizeof rows);
	for (int c = 0; c < 8; c++)
		for (int r = 0; r < 16; r++) if (p->load[c] >> r & 1) rows[15 - r] |= (uint8_t)(0x80 >> c);
	p->op->glyph(p->ctx, (int)((p->addr - CHARS_AT) >> 4 & 0x7f), rows);
	p->nload = 0;
	p->addr += 16;
}
static void act(struct plato *p)
{
	int nx = (p->hix << 5 | p->lowx) & 511, ny = (p->hiy << 5 | p->lowy) & 511;
	switch (p->cmode) {
	case M_BLOCK:
		if (!p->sub) { p->x = nx; p->y = ny; p->sub = 1; break; }
		p->op->block(p->ctx, p->x, p->y, nx, ny);
		p->sub = 0;
		p->y = wrap(p->y - 15);                 /* the place after it: 15 below its first corner */
		break;
	case M_POINT: p->x = nx; p->y = ny; p->op->dot(p->ctx, nx, ny); break;
	case M_LINE:
		if (p->sub) p->op->line(p->ctx, p->x, p->y, nx, ny);
		p->sub = 1;
		p->x = nx;
		p->y = ny;
		break;
	case M_COORD: p->x = nx; p->y = ny; break;
	case M_ADDR: p->addr = p->word; p->nload = 0; break;
	case M_SSF:
		if ((p->word >> 10 & 0xff) == 1) { p->touch = p->word >> 5 & 1; p->op->mode(p->ctx); }
		else if ((p->word >> 9 & 1) && !(p->word >> 8 & 1)) send_key(p, 0x200);         /* an external device asked: 0 */
		break;
	case M_ECHO: do_echo(p); break;
	case M_CHAR: do_char(p); break;
	case M_MEM: p->addr += 2; break;
	case M_FORE: p->op->colour(p->ctx, 0, p->rgb); break;
	case M_BACK: p->op->colour(p->ctx, 1, p->rgb); break;
	case M_PAINT: p->op->paint(p->ctx, p->x, p->y); break;
	default: break;                         /* external output, modes 5 to 7: programs for a real terminal */
	}
	p->cmode = p->pmode;
	p->ctype = p->ptype;
	p->phase = 0;
}
static void data(struct plato *p, uint8_t c)
{
	switch (p->ctype) {
	case T_BYTE: alpha(p, c); break;
	case T_WORD:                            /* 18 bits by 6, the low ones first */
		if (!p->phase) p->word = 0;
		p->word |= (uint32_t)(c & 0x3f) << (6 * p->phase);
		if (++p->phase == 3) { p->word &= 0xffff; act(p); }     /* the two top bits: parity, not used */
		break;
	case T_COORD:                           /* only what changed is sent; the low x ends it */
		switch (c >> 5 & 3) {
		case 1: if (p->phase) p->hix = c & 31; else p->hiy = c & 31; p->phase = 1; break;
		case 2: p->lowx = c & 31; act(p); break;
		case 3: p->lowy = c & 31; p->phase = 1; break;
		}
		break;
	case T_COLOUR:                          /* 24 bits by 6: blue, green, red */
		if (!p->phase) p->rgb = 0;
		p->rgb |= (uint32_t)(c & 0x3f) << (6 * p->phase);
		if (++p->phase == 4) act(p);
		break;
	case T_PAINT: if (++p->phase == 2) act(p); break;
	}
}
static void escape(struct plato *p, uint8_t c)
{
	switch (c) {
	case 0x03: to_tty(p); break;
	case 0x0c: wipe(p); break;
	case 0x11: p->mode = PL_INVERSE; break;
	case 0x12: p->mode = PL_WRITE; break;
	case 0x13: p->mode = PL_ERASE; break;
	case 0x14: p->mode = PL_REWRITE; break;
	case 0x32: command(p, M_COORD, T_COORD); break;
	case 0x40: go(p, 0, 5); break;                  /* superscript, subscript */
	case 0x41: go(p, 0, -5); break;
	case 0x42: case 0x43: case 0x44: case 0x45: p->mem = c - 0x42; break;
	case 0x4a: p->rotate = 0; break;
	case 0x4b: p->rotate = 1; break;
	case 0x4c: p->reverse = 0; break;
	case 0x4d: p->reverse = 1; break;
	case 0x4e: p->bold = 0; break;
	case 0x4f: p->bold = 1; break;
	case 0x50: set_mode(p, M_CHAR, T_WORD); break;
	case 0x51: command(p, M_SSF, T_WORD); break;
	case 0x52: command(p, M_EXT, T_WORD); break;
	case 0x53: set_mode(p, M_MEM, T_WORD); break;
	case 0x54: case 0x55: case 0x56: set_mode(p, M_NONE, T_WORD); break;
	case 0x57: command(p, M_ADDR, T_WORD); break;
	case 0x59: command(p, M_ECHO, T_WORD); break;
	case 0x5a: p->margin = p->rotate ? p->y : p->x; break;
	case 0x61: command(p, M_FORE, T_COLOUR); break;
	case 0x62: command(p, M_BACK, T_COLOUR); break;
	case 0x63: command(p, M_PAINT, T_PAINT); break;
	}
}
static void control(struct plato *p, uint8_t c)
{
	switch (c) {
	case 0x08: go(p, -8, 0); break;
	case 0x09: go(p, 8, 0); break;
	case 0x0a: go(p, 0, -16); break;
	case 0x0b: go(p, 0, 16); break;
	case 0x0c: p->x = p->y = 0; go(p, 0, -16); break;
	case 0x0d: if (p->rotate) p->y = p->margin; else p->x = p->margin; go(p, 0, -16); break;
	case 0x19: set_mode(p, M_BLOCK, T_COORD); break;
	case 0x1c: set_mode(p, M_POINT, T_COORD); break;
	case 0x1d: set_mode(p, M_LINE, T_COORD); break;
	case 0x1f: set_mode(p, M_ALPHA, T_BYTE); break;
	}
}
uint32_t plato_feed(struct plato *p, const uint8_t *b, uint32_t n)
{
	uint32_t i = 0;
	p->cleared = 0;
	while (i < n && !p->cleared) {
		uint8_t raw = b[i++], c = raw & 0x7f;
		if (raw == 0xff && p->last == 0xff) { p->last = 0; continue; }          /* FF comes doubled */
		p->last = raw;
		int esc = p->esc;
		p->esc = c == 0x1b;
		if (p->tty) { if (!esc) tty_char(p, c); else if (c == 0x02) to_plato(p); }
		else if (esc) escape(p, c);
		else if (c < 0x20) { flush(p); control(p, c); }
		else data(p, c);
	}
	flush(p);
	return i;
}
