/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О52: zmodem.h */
#include <stdio.h>
#include <string.h>
#include "zmodem.h"

enum { ZPAD = '*', ZDLE = 0x18, ZBIN = 'A', ZHEX = 'B', ZBIN32 = 'C' };
enum { ZRQINIT, ZRINIT, ZSINIT, ZACK, ZFILE, ZSKIP, ZNAK, ZABORT, ZFIN, ZRPOS, ZDATA, ZEOF, ZFERR, ZCRC, ZCHALLENGE, ZCOMPL, ZCAN, ZFREECNT, ZCOMMAND };
enum { ZCRCE = 'h', ZCRCG, ZCRCQ, ZCRCW, ZRUB0, ZRUB1 };        /* a subpacket's end: the frame's, more comes, + ZACK, + ZACK and wait */
enum { CANFDX = 1, CANOVIO = 2, CANFC32 = 0x20, ESCCTL = 0x40 };
#define ZCBIN 1
#define F0(v) ((uint32_t)(v) << 24)     /* the flags are the position's bytes from the other end */

/* reading: looking for a header; "*"; "*" ZDLE; the header; CR LF after a hex one; a subpacket, its check; then only: anything
 * thrown away; "OO"; what follows an end thrown away */
enum { L_HUNT, L_PAD, L_DLE, L_HEX, L_BIN, L_TAIL, L_DATA, L_FCS, L_DRAIN, L_OO, L_REST };
/* sending: asked; the file offered; its bytes; waiting for ZACK; the end told; over; the file's CRC wanted */
enum { S_ASK, S_OFFER, S_HEAD, S_BYTES, S_ACK, S_EOF, S_FIN, S_CRC };

#define WAIT 10000                      /* ms: the last header again */
#define TRIES 5
#define ERRS 15                         /* in a row, nothing good between them */

static uint16_t T16[256];
static uint32_t T32[256];
static uint8_t odd[256];                /* not simply a byte of data */
static void tables(void)
{
	if (T32[1]) return;
	for (uint32_t i = 0; i < 256; i++) {
		uint32_t a = i << 8, b = i;
		for (int k = 0; k < 8; k++) {
			a = a & 0x8000 ? a << 1 ^ 0x1021 : a << 1;
			b = b & 1 ? b >> 1 ^ 0xEDB88320u : b >> 1;
		}
		T16[i] = (uint16_t)a;
		T32[i] = b;
	}
	odd[ZDLE] = odd[0x11] = odd[0x91] = odd[0x13] = odd[0x93] = 1;
}
static uint32_t crc16(uint32_t c, const uint8_t *b, uint32_t n) { while (n--) c = (c << 8 & 0xFFFF) ^ T16[(c >> 8 & 0xFF) ^ *b++]; return c; }
static uint32_t crc32(uint32_t c, const uint8_t *b, uint32_t n) { while (n--) c = c >> 8 ^ T32[(c ^ *b++) & 0xFF]; return c; }
static int fcs_ok(const uint8_t *b, uint32_t n, int endc, const uint8_t *f, int wide)
{
	uint8_t e = (uint8_t)endc;
	uint32_t c = wide ? crc32(0xFFFFFFFFu, b, n) : crc16(0, b, n);
	if (endc) c = wide ? crc32(c, &e, 1) : crc16(c, &e, 1);
	if (!wide) return f[0] == (c >> 8 & 0xFF) && f[1] == (c & 0xFF);
	c = ~c;
	return f[0] == (c & 0xFF) && f[1] == (c >> 8 & 0xFF) && f[2] == (c >> 16 & 0xFF) && f[3] == c >> 24;
}

/* ---------------------------------------------------------------- out */
static void raw(struct zm *z, const void *b, uint32_t n) { if (n) z->io.send(z->io.ctx, b, n); }
static void hex(struct zm *z, int type, uint32_t v)     /* a hex header; v: P0 the lowest byte */
{
	static const char D[] = "0123456789abcdef";
	uint8_t h[7] = { (uint8_t)type, (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24), 0, 0 }, t[24] = { ZPAD, ZPAD, ZDLE, ZHEX };
	uint32_t c = crc16(0, h, 5);
	int n = 4;
	h[5] = (uint8_t)(c >> 8);
	h[6] = (uint8_t)c;
	for (int i = 0; i < 7; i++) { t[n++] = (uint8_t)D[h[i] >> 4]; t[n++] = (uint8_t)D[h[i] & 15]; }
	t[n++] = '\r';
	t[n++] = '\n';
	if (type != ZACK && type != ZFIN) t[n++] = 0x11;
	z->last = (uint8_t)type;
	z->lastv = v;
	z->t = z->now;
	raw(z, t, (uint32_t)n);
}
static void put(struct zm *z, uint8_t c)                /* escaped; CR always: telnet has its own ideas of it */
{
	uint8_t k = c & 0x7F;
	if (c == ZDLE || k == 0x10 || k == 0x11 || k == 0x13 || k == 0x0D || ((z->caps & ESCCTL) && (k & 0x60) == 0)) { z->out[z->nout++] = ZDLE; c ^= 0x40; }
	z->out[z->nout++] = c;
}
static void put_fcs(struct zm *z, uint32_t c)
{
	if (z->caps & CANFC32) { c = ~c; for (int i = 0; i < 4; i++, c >>= 8) put(z, (uint8_t)c); }
	else { put(z, (uint8_t)(c >> 8)); put(z, (uint8_t)c); }
}
static uint32_t fcs(const struct zm *z, uint32_t c, const uint8_t *b, uint32_t n) { return z->caps & CANFC32 ? crc32(c, b, n) : crc16(c, b, n); }
static uint32_t fcs0(const struct zm *z) { return z->caps & CANFC32 ? 0xFFFFFFFFu : 0; }
static void bin(struct zm *z, int type, uint32_t v)     /* a binary header, into z->out */
{
	uint8_t h[5] = { (uint8_t)type, (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
	z->out[z->nout++] = ZPAD;
	z->out[z->nout++] = ZDLE;
	z->out[z->nout++] = z->caps & CANFC32 ? ZBIN32 : ZBIN;
	for (int i = 0; i < 5; i++) put(z, h[i]);
	put_fcs(z, fcs(z, fcs0(z), h, 5));
}
static void sub(struct zm *z, const uint8_t *b, uint32_t n, int endc)   /* a subpacket, into z->out */
{
	uint8_t e = (uint8_t)endc;
	for (uint32_t i = 0; i < n; i++) put(z, b[i]);
	z->out[z->nout++] = ZDLE;
	z->out[z->nout++] = e;
	put_fcs(z, fcs(z, fcs(z, fcs0(z), b, n), &e, 1));
}
static void flush(struct zm *z) { raw(z, z->out, z->nout); z->nout = 0; z->t = z->now; }

/* ---------------------------------------------------------------- the end */
static int shut(struct zm *z, int whole)
{
	if (!z->file) return 0;
	z->file = 0;
	return z->io.close(z->io.ctx, whole);
}
static void stop(struct zm *z, int why, int lex)        /* decided; the bytes are taken for a while yet */
{
	shut(z, 0);
	if (z->why == ZM_RUN) z->why = why;
	z->lex = lex;
	z->t = z->t0 = z->now;
}
static void give_up(struct zm *z, int why)              /* told to the other side, what is under way thrown away */
{
	static const char can[] = "\30\30\30\30\30\30\30\30\b\b\b\b\b\b\b\b\b\b";
	raw(z, can, sizeof can - 1);
	stop(z, why, L_DRAIN);
}
void zm_cancel(struct zm *z) { if (z->on && z->why == ZM_RUN) give_up(z, ZM_CANCEL); }
void zm_gone(struct zm *z)
{
	if (!z->on) return;
	stop(z, ZM_PEER, L_REST);
	z->on = 0;
}

/* ---------------------------------------------------------------- receiving */
static void ready(struct zm *z) { hex(z, ZRINIT, F0(CANFDX | CANOVIO | CANFC32)); }
static void again(struct zm *z)                         /* the file from the place it is good to */
{
	uint8_t b[33];
	int n = 0;
	for (int i = 0; i < 32 && z->attn[i]; i++) if (z->attn[i] < 0xDD || z->attn[i] > 0xDE) b[n++] = z->attn[i];    /* a break, a pause: not here */
	raw(z, b, (uint32_t)n);
	hex(z, ZRPOS, z->pos);
	z->resync = 1;
}
static void wrong(struct zm *z)                         /* something came damaged */
{
	z->lex = L_HUNT;
	if (++z->errs > ERRS) { give_up(z, ZM_ERRORS); return; }
	if (z->file) again(z); else hex(z, ZNAK, 0);
}
static void take_file(struct zm *z)                     /* ZFILE's subpacket: name 0 size date mode ... 0 */
{
	const char *s = (const char *)z->buf, *q;
	z->buf[z->n] = 0;
	uint32_t v = 0;
	q = s + strlen(s);
	if (q < s + z->n) for (q++; *q >= '0' && *q <= '9' && v < 400000000u; q++) v = v * 10 + (uint32_t)(*q - '0');
	if (z->file) {                                  /* once more: the answer was late */
		if (!strncmp(z->name, s, sizeof z->name - 1) && z->size == v) { hex(z, ZRPOS, z->pos); return; }
		shut(z, 0);
	}
	snprintf(z->name, sizeof z->name, "%.*s", (int)sizeof z->name - 1, s);
	z->size = v;
	z->pos = 0;
	int r = z->io.open(z->io.ctx, z->name, v);
	if (r < 0) { give_up(z, ZM_DISK); return; }
	if (r) { hex(z, ZSKIP, 0); return; }
	z->file = 1;
	hex(z, ZRPOS, 0);
}
static void take_data(struct zm *z)                     /* a whole subpacket of z->ret's frame, its check good */
{
	z->tries = 0;
	z->lex = L_HUNT;
	if (z->ret == ZSINIT) {
		memcpy(z->attn, z->buf, z->n < 32 ? (size_t)z->n : 32);
		z->attn[z->n < 32 ? z->n : 32] = 0;
		hex(z, ZACK, 1);
		return;
	}
	if (z->ret == ZFILE) { take_file(z); return; }
	if (z->n && z->io.write(z->io.ctx, z->buf, (uint32_t)z->n)) { give_up(z, ZM_DISK); return; }
	z->pos += (uint32_t)z->n;
	if (z->n) z->errs = 0;
	if (z->endc == ZCRCQ || z->endc == ZCRCW) hex(z, ZACK, z->pos);
	if (z->endc == ZCRCQ || z->endc == ZCRCG) { z->lex = L_DATA; z->n = z->esc = 0; }
}
static void data(struct zm *z, int type)                /* a subpacket comes now */
{
	z->ret = type;
	z->n = z->esc = 0;
	if (z->lex == L_TAIL) z->need = 1; else z->lex = L_DATA;
}
static void rx_head(struct zm *z, int type, uint32_t v)
{
	z->need = 0;
	switch (type) {
	case ZRQINIT: shut(z, 0); ready(z); break;
	case ZSINIT: case ZFILE: data(z, type); break;
	case ZDATA:
		if (!z->file) { ready(z); break; }
		if (v != z->pos) { if (++z->errs > ERRS) give_up(z, ZM_ERRORS); else again(z); break; }
		z->resync = 0;
		data(z, type);
		break;
	case ZEOF:
		if (!z->file) { ready(z); break; }
		if (v != z->pos) break;                 /* a new ZDATA is coming */
		if (shut(z, 1)) { hex(z, ZFERR, 0); give_up(z, ZM_DISK); break; }
		z->files++;
		z->errs = 0;
		ready(z);
		break;
	case ZFIN: {
		int broken = z->file;
		hex(z, ZFIN, 0);
		stop(z, broken ? ZM_PEER : ZM_OK, L_OO);
		z->n = 0;
		break;
	}
	case ZNAK: hex(z, z->last, z->lastv); break;
	case ZFREECNT: hex(z, ZACK, 0); break;
	case ZABORT: case ZFERR: hex(z, ZFIN, 0); stop(z, ZM_PEER, L_OO); z->n = 0; break;
	case ZCOMMAND: give_up(z, ZM_ERRORS); break;    /* never */
	}
}

/* ---------------------------------------------------------------- sending */
static void offer(struct zm *z)
{
	char b[ZM_NAME * 2 + 64];
	int n = snprintf(b, sizeof b, "%s", z->name) + 1;
	n += snprintf(b + n, sizeof b - (size_t)n, "%lu %lo 0 0 1 %lu", (unsigned long)z->size, (unsigned long)z->mtime, (unsigned long)z->size) + 1;
	bin(z, ZFILE, F0(ZCBIN));
	sub(z, (const uint8_t *)b, (uint32_t)n, ZCRCW);
	flush(z);
	z->st = S_OFFER;
}
static void tx_from(struct zm *z, uint32_t at)
{
	z->pos = z->acked = at > z->size ? z->size : at;
	z->st = S_HEAD;
}
static void tx_head(struct zm *z, int type, uint32_t v)
{
	switch (type) {
	case ZRINIT:
		if (z->st == S_ASK) {
			z->caps = v >> 24;
			z->blen = v & 0xFFFF;
			if (!z->blen && !(z->caps & CANOVIO)) z->blen = 1024;
			offer(z);
		} else if (z->st == S_EOF) { z->files = 1; hex(z, ZFIN, 0); z->st = S_FIN; }
		break;
	case ZCHALLENGE: hex(z, ZACK, v); break;
	case ZRPOS:
		if (z->st == S_ASK || z->st == S_FIN) break;
		if (z->st != S_OFFER && ++z->errs > ERRS * 4) { give_up(z, ZM_ERRORS); break; }
		tx_from(z, v);
		break;
	case ZACK: if (z->st == S_ACK && v == z->pos) { z->acked = v; z->st = S_HEAD; } break;
	case ZSKIP: if (z->st != S_ASK && z->st != S_FIN) { z->why = ZM_SKIPPED; hex(z, ZFIN, 0); z->st = S_FIN; } break;
	case ZCRC: if (z->st == S_OFFER) { z->crcv = 0xFFFFFFFFu; z->crcat = 0; z->crcend = v && v < z->size ? v : z->size; z->st = S_CRC; } break;
	case ZNAK: if (z->st == S_OFFER) offer(z); else if (z->st != S_BYTES) hex(z, z->last, z->lastv); break;
	case ZFIN:
		if (z->st == S_FIN) { raw(z, "OO", 2); stop(z, ZM_OK, L_REST); }
		else stop(z, ZM_PEER, L_REST);
		break;
	case ZABORT: case ZFERR: hex(z, ZFIN, 0); stop(z, ZM_PEER, L_REST); break;
	}
}
int zm_pump(struct zm *z)
{
	uint8_t *b = z->buf + 1024;             /* the header read is not there */
	if (!z->on || z->why != ZM_RUN || z->kind != ZM_SEND) return 0;
	if (z->st == S_CRC) {
		uint32_t left = z->crcend - z->crcat;
		int32_t k = left ? z->io.read(z->io.ctx, z->crcat, b, left < 1024 ? left : 1024) : 0;
		if (k < 0) { give_up(z, ZM_DISK); return 1; }
		z->crcv = crc32(z->crcv, b, (uint32_t)k);
		z->crcat += (uint32_t)k;
		z->t = z->now;
		if (k == 0 || z->crcat == z->crcend) { hex(z, ZCRC, ~z->crcv); z->st = S_OFFER; }
		return 1;
	}
	if (z->st != S_HEAD && z->st != S_BYTES) return 0;
	if (z->pos == z->size) {                /* also: nothing in the file */
		z->st = S_EOF;
		hex(z, ZEOF, z->pos);
		return 1;
	}
	uint32_t n = z->size - z->pos;
	if (n > 1024) n = 1024;
	if (z->blen && n > z->blen - (z->pos - z->acked)) n = z->blen - (z->pos - z->acked);
	int32_t k = z->io.read(z->io.ctx, z->pos, b, n);
	if (k != (int32_t)n) { give_up(z, ZM_DISK); return 1; }
	if (z->st == S_HEAD) bin(z, ZDATA, z->pos);
	z->pos += n;
	int full = z->blen && z->pos - z->acked >= z->blen;
	sub(z, b, n, z->pos == z->size ? ZCRCE : full ? ZCRCW : ZCRCG);
	z->st = z->pos < z->size && full ? S_ACK : S_BYTES;
	flush(z);
	return 1;
}

/* ---------------------------------------------------------------- in */
static void head(struct zm *z)                          /* a whole header is in z->hdr */
{
	int type = z->hdr[0];
	uint32_t v = z->hdr[1] | (uint32_t)z->hdr[2] << 8 | (uint32_t)z->hdr[3] << 16 | (uint32_t)z->hdr[4] << 24;
	z->lex = z->endc == ZHEX ? L_TAIL : L_HUNT;     /* CR LF come after it */
	z->need = 0;
	if (!fcs_ok(z->hdr, 5, 0, z->hdr + 5, z->wide)) {
		if (!z->seen) { z->why = ZM_NOT; z->on = 0; }
		else if (z->kind == ZM_RECV && !z->resync) wrong(z);
		return;
	}
	z->seen = 1;
	z->tries = 0;
	if (z->kind == ZM_PEEK) { z->why = type == ZRINIT ? ZM_OK : ZM_NOT; z->caps = v >> 24; z->lex = L_REST; z->t0 = z->now; }
	else if (z->kind == ZM_RECV) rx_head(z, type, v);
	else tx_head(z, type, v);
}
static int decode(struct zm *z, uint8_t c)              /* a byte of a binary part: 0..255; 0x100 + a subpacket's end; -1 nothing yet; -2 wrong */
{
	if (odd[c] && c != ZDLE) return -1;             /* XON, XOFF */
	if (!z->esc) {
		if (c == ZDLE) { z->esc = 1; return -1; }
		return c;
	}
	if (c == ZDLE) return -1;                       /* CAN CAN CAN: counted in zm_feed */
	int one = z->cans < 2;
	z->esc = z->cans = 0;
	if (!one) return -2;
	if (c >= ZCRCE && c <= ZCRCW) return 0x100 + c;
	if (c == ZRUB0) return 0x7F;
	if (c == ZRUB1) return 0xFF;
	return (c & 0x60) == 0x40 ? c ^ 0x40 : -2;
}
uint32_t zm_feed(struct zm *z, const uint8_t *s, uint32_t n)
{
	uint32_t i = 0;
	z->t = n ? z->now : z->t;
	while (i < n && z->on) {
		uint8_t c = s[i];
		int v;
		if (z->lex == L_DATA && !z->esc) {      /* quick: most of the bytes */
			uint32_t m = n - i, a = 0;
			uint8_t *d = z->buf + z->n;
			if (m > (uint32_t)(ZM_MAX - z->n)) m = (uint32_t)(ZM_MAX - z->n);
			while (a < m && !odd[s[a + i]]) { d[a] = s[a + i]; a++; }
			if (a) { z->n += (int)a; i += a; z->cans = 0; continue; }
		}
		if (z->lex != L_DRAIN && z->lex != L_REST) {
			if (c == ZDLE) { if (++z->cans >= 5) { stop(z, ZM_PEER, L_REST); i++; continue; } }
			else if (!z->esc) z->cans = 0;
		}
		switch (z->lex) {
		case L_HUNT: if (c == ZPAD) z->lex = L_PAD; break;
		case L_PAD: if (c != ZPAD) z->lex = c == ZDLE ? L_DLE : L_HUNT; break;
		case L_DLE:
			z->n = z->esc = 0;
			z->cans = 0;
			z->endc = c;
			z->wide = c == ZBIN32;
			z->lex = c == ZHEX ? L_HEX : c == ZBIN || c == ZBIN32 ? L_BIN : c == ZPAD ? L_PAD : L_HUNT;
			break;
		case L_HEX:
			c &= 0x7F;
			v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
			if (v < 0) {
				z->lex = L_HUNT;
				if (!z->seen) { z->why = ZM_NOT; z->on = 0; return i; }
				break;
			}
			z->hdr[z->n >> 1] = (uint8_t)(z->n & 1 ? z->hdr[z->n >> 1] | v : v << 4);
			if (++z->n == 14) head(z);
			break;
		case L_BIN:
			v = decode(z, c);
			if (v == -1) break;
			if (v < 0 || v > 255) { z->lex = L_HUNT; break; }
			z->hdr[z->n++] = (uint8_t)v;
			if (z->n == (z->wide ? 9 : 7)) head(z);
			break;
		case L_TAIL:                            /* CR LF; then a subpacket or another header */
			if ((c & 0x7F) == '\r') break;
			z->lex = z->need ? L_DATA : L_HUNT;
			z->need = 0;
			if ((c & 0x7F) != '\n') continue;       /* it was not there: this one belongs to what follows */
			break;
		case L_DATA:
			v = decode(z, c);
			if (v == -1) break;
			if (v >= 0x100) { z->endc = v & 0xFF; z->lex = L_FCS; z->need = 0; }
			else if (v < 0 || z->n >= ZM_MAX) wrong(z);
			else z->buf[z->n++] = (uint8_t)v;
			break;
		case L_FCS:
			v = decode(z, c);
			if (v == -1) break;
			if (v < 0 || v > 255) { wrong(z); break; }
			z->fcs[z->need++] = (uint8_t)v;
			if (z->need < (z->wide ? 4 : 2)) break;
			z->need = 0;
			if (fcs_ok(z->buf, (uint32_t)z->n, z->endc, z->fcs, z->wide)) take_data(z); else wrong(z);
			break;
		case L_DRAIN: break;
		case L_OO:                              /* the CR LF of ZFIN (rz, sz: LF with its top bit set); "OO" */
			if (z->n == 0 && ((c & 0x7F) == '\r' || (c & 0x7F) == '\n' || c == 0x11)) break;
			if (c != 'O') { z->on = 0; return i; }
			if (++z->n == 2) z->on = 0;
			break;
		case L_REST:
			if (c != ZDLE && c != '\b' && (c & 0x7F) != '\r' && (c & 0x7F) != '\n' && c != 0x11) { z->on = 0; return i; }
			if (c == 0x11 || ((c & 0x7F) == '\n' && z->kind == ZM_SEND)) z->on = 0;  /* a header's end */
			break;
		}
		i++;
	}
	return i;
}
void zm_tick(struct zm *z, uint32_t now)
{
	z->now = now;
	uint32_t idle = now - z->t;
	if (!z->on) return;
	switch (z->lex) {
	case L_DRAIN: if (idle > 700 || now - z->t0 > 15000) z->on = 0; return;
	case L_OO: if (now - z->t0 > 1500) z->on = 0; return;
	case L_REST: if (now - z->t0 > 300) z->on = 0; return;
	}
	if (!z->seen && z->kind != ZM_SEND) { if (idle > 2000) { z->why = ZM_NOT; z->on = 0; } return; }
	if (z->kind == ZM_SEND) {
		if (z->st == S_HEAD || z->st == S_BYTES || z->st == S_CRC) { if (idle > 6 * WAIT) give_up(z, ZM_SILENT); return; }
		if (idle < (z->st == S_ASK || z->st == S_FIN ? WAIT / 2 : WAIT)) return;
		if (z->st == S_FIN && z->tries) { stop(z, ZM_OK, L_REST); return; }     /* the file is there */
		if (++z->tries > TRIES) {
			give_up(z, ZM_SILENT);
		} else if (z->st == S_OFFER) offer(z);
		else if (z->st == S_ACK) { tx_from(z, z->acked); z->t = now; }
		else hex(z, z->last, z->lastv);
		return;
	}
	if (idle < WAIT) return;
	if (++z->tries > TRIES) give_up(z, ZM_SILENT);
	else if (z->file) { z->lex = L_HUNT; again(z); }
	else { z->lex = L_HUNT; hex(z, z->last, z->lastv); }
}

/* ---------------------------------------------------------------- the start */
void zm_start(struct zm *z, const struct zm_io *io, int kind, uint32_t now)
{
	memset(z, 0, sizeof *z);
	tables();
	z->io = *io;
	z->kind = kind;
	z->on = 1;
	z->now = z->t = now;
}
void zm_send(struct zm *z, const struct zm_io *io, const char *name, uint32_t size, uint32_t mtime, uint32_t now)
{
	zm_start(z, io, ZM_SEND, now);
	snprintf(z->name, sizeof z->name, "%s", name);
	for (char *q = z->name; *q; q++) if (*q == ' ') *q = '_';       /* "No spaces are included" */
	z->size = size;
	z->mtime = mtime;
	z->st = S_ASK;
	hex(z, ZRQINIT, 0);
}
void zm_name(char *out, uint32_t size, const char *in)
{
	const char *s = in;
	uint32_t n = 0, max = size - 1;
	for (const char *q = in; *q; q++) if (*q == '/' || *q == '\\' || *q == ':') s = q + 1;
	while (*s == ' ' || *s == '.') s++;
	const char *dot = strrchr(s, '.');
	uint32_t len = (uint32_t)strlen(s), ext = dot ? (uint32_t)strlen(dot) : 0;
	if (ext > 12 || ext >= max) ext = 0;
	uint32_t base = len - ext;
	if (base > max - ext) base = max - ext;         /* cut, the end after the dot kept */
	for (uint32_t i = 0; i < base + ext; i++) {
		uint8_t c = (uint8_t)(i < base ? s[i] : s[len - ext + (i - base)]);
		out[n++] = (char)(c < 0x20 || c > 0x7E || strchr("\"*<>?|", c) ? '_' : c);
	}
	while (n && (out[n - 1] == ' ' || out[n - 1] == '.')) n--;
	out[n] = 0;
	if (!n) snprintf(out, size, "file");
}
