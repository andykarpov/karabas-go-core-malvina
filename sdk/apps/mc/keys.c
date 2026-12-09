/* Malvina Commander (О9.3): the terminal's input as keys (keys.h). What term sends (О9.1, as xterm):
 * ESC [ A..D H F (with "1 ; m"), ESC [ n ~ (with "; m"), ESC O P..S, ESC [ Z (Shift+Tab), ESC x (Alt+x), C0
 * (Enter CR, Tab, BS 0x7F, Ctrl+letter), UTF-8. m = 1 + Shift 1 + Alt 2 + Ctrl 4. Not known: K_UNKNOWN. */
#include <string.h>
#include "keys.h"

void kd_init(struct kd *d) { memset(d, 0, sizeof *d); }
int kd_pending(const struct kd *d) { return d->st == 1 || d->st == 2 || d->st == 3; }

static uint32_t mods(int32_t m)
{
	if (m < 2) return 0;
	m--;
	return (m & 1 ? K_SHIFT : 0) | (m & 2 ? K_ALT : 0) | (m & 4 ? K_CTRL : 0);
}
static uint32_t c0(uint8_t c)
{
	if (c == '\r' || c == '\n') return K_ENTER;
	if (c == '\t') return K_TAB;
	if (c == 0x7F) return K_BS;            /* 0x08: Ctrl+H (term sends 0x7F for Backspace) */
	if (c >= 1 && c <= 26) return K_CTRL | (uint32_t)('a' + c - 1);
	return K_UNKNOWN;
}
static uint32_t tilde(int32_t n)
{
	switch (n) {
	case 1: case 7: return K_HOME;
	case 2: return K_INS;
	case 3: return K_DEL;
	case 4: case 8: return K_END;
	case 5: return K_PGUP;
	case 6: return K_PGDN;
	case 11: case 12: case 13: case 14: return K_F1 + (uint32_t)(n - 11);
	case 15: return K_F5;
	case 17: case 18: case 19: case 20: case 21: return K_F6 + (uint32_t)(n - 17);
	case 23: return K_F11;
	case 24: return K_F12;
	}
	return K_UNKNOWN;
}
static uint32_t final(uint8_t f)
{
	switch (f) {
	case 'A': return K_UP;
	case 'B': return K_DOWN;
	case 'C': return K_RIGHT;
	case 'D': return K_LEFT;
	case 'H': return K_HOME;
	case 'F': return K_END;
	case 'P': return K_F1;
	case 'Q': return K_F2;
	case 'R': return K_F3;
	case 'S': return K_F4;
	}
	return K_UNKNOWN;
}

void kd_feed(struct kd *d, uint8_t c, void (*put)(void *, uint32_t), void *ctx)
{
	switch (d->st) {
	case 1:                                 /* after ESC */
		if (c == '[') { d->st = 2; d->np = 0; memset(d->par, 0, sizeof d->par); return; }
		if (c == 'O') { d->st = 3; return; }
		d->st = 0;
		if (c == 033) { put(ctx, K_ESC); d->st = 1; return; }   /* ESC ESC: the first alone */
		if (c >= 0x20 && c < 0x7F) { put(ctx, K_ALT | c); return; }
		{ uint32_t k = c0(c); put(ctx, k == K_UNKNOWN ? K_UNKNOWN : k | K_ALT); }
		return;
	case 2:                                 /* CSI */
		if (c >= '0' && c <= '9') { if (d->np == 0) d->np = 1; if (d->par[d->np - 1] < 10000) d->par[d->np - 1] = d->par[d->np - 1] * 10 + (c - '0'); return; }
		if (c == ';') { if (d->np == 0) d->np = 1; if (d->np < 4) d->np++; return; }
		d->st = 0;
		if (c == 'Z') { put(ctx, K_TAB | K_SHIFT); return; }
		if (c == '~' && d->par[0] == 27 && d->np >= 3 && d->par[2] > 0 && d->par[2] < 0x7F) { put(ctx, (uint32_t)d->par[2] | mods(d->par[1])); return; }   /* Ctrl+1 */
		if (c == '~') { uint32_t k = tilde(d->par[0]); put(ctx, k == K_UNKNOWN ? k : k | mods(d->np > 1 ? d->par[1] : 1)); return; }
		if (c >= 0x40 && c <= 0x7E) { uint32_t k = final(c); put(ctx, k == K_UNKNOWN ? k : k | mods(d->np > 1 ? d->par[1] : 1)); return; }
		put(ctx, K_UNKNOWN);
		return;
	case 3:                                 /* SS3 */
		d->st = 0;
		put(ctx, final(c));
		return;
	case 4:                                 /* UTF-8 */
		if ((c & 0xC0) != 0x80) { d->st = 0; put(ctx, 0xFFFD); kd_feed(d, c, put, ctx); return; }
		d->u = d->u << 6 | (c & 0x3F);
		if (--d->need == 0) { d->st = 0; put(ctx, d->u); }
		return;
	}
	if (c == 033) { d->st = 1; return; }
	if (c < 0x20 || c == 0x7F) { put(ctx, c0(c)); return; }
	if (c < 0x80) { put(ctx, c); return; }
	if (c >= 0xC2 && c <= 0xDF) { d->u = c & 0x1F; d->need = 1; d->st = 4; return; }
	if (c >= 0xE0 && c <= 0xEF) { d->u = c & 0x0F; d->need = 2; d->st = 4; return; }
	if (c >= 0xF0 && c <= 0xF4) { d->u = c & 0x07; d->need = 3; d->st = 4; return; }
	put(ctx, 0xFFFD);
}

void kd_timeout(struct kd *d, void (*put)(void *, uint32_t), void *ctx)
{
	if (d->st == 1) put(ctx, K_ESC);
	else if (d->st == 2 || d->st == 3) put(ctx, K_UNKNOWN);   /* cut short */
	d->st = 0;
}
