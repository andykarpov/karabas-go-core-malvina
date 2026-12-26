/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О63: xfer.h */
#include <string.h>
#include "xfer.h"

enum { SOH = 1, STX = 2, EOT = 4, ACK = 6, NAK = 21, CAN = 24 };
enum {
	X_START, X_HEAD, X_BLOCK, X_FLUSH,      /* received: no block yet, between them, in one, a broken one: until it is quiet */
	X_WAIT, X_SENT, X_EOT,                  /* sent: for the first C or NAK, for a block's answer, for the end's */
	P_WORD, P_BLOCK, P_QUIET,               /* Punter: a word waited for, a block's bytes, a pause */
};
#define TRIES 10
#define PATIENCE 60000                          /* the other side is started by hand */

static void out(struct xf *x, const void *b, uint32_t n) { x->io.send(x->io.ctx, b, n); }
static void out1(struct xf *x, uint8_t c) { out(x, &c, 1); }
static void end(struct xf *x, int why)
{
	if (!x->on) return;
	x->on = 0;
	x->why = why;
	if (x->kind == ZM_RECV && x->opened && x->io.close(x->io.ctx, why == ZM_OK) && why == ZM_OK) x->why = ZM_DISK;
}
static void give_up(struct xf *x, int why)
{
	if (x->proto == XF_XMODEM) out(x, "\30\30\30\10\10\10", 6);
	end(x, why);
}
static void go(struct xf *x, int st) { x->st = st; x->t = x->now; x->n = 0; }
static int keep(struct xf *x, const uint8_t *b, uint32_t n)
{
	if (n && x->io.write(x->io.ctx, b, n)) { give_up(x, ZM_DISK); return 0; }
	x->pos += n;
	return 1;
}
static int32_t load(struct xf *x, uint8_t *b, uint32_t n)       /* the file sent: n bytes from pos */
{
	uint32_t k = 0;
	while (k < n) {
		int32_t r = x->io.read(x->io.ctx, x->pos + k, b + k, n - k);
		if (r < 0) return -1;
		if (!r) break;
		k += (uint32_t)r;
	}
	return (int32_t)k;
}

/* ---------------------------------------------------------------- XMODEM */
static uint16_t crc16(const uint8_t *b, uint32_t n)
{
	uint16_t c = 0;
	while (n--) {
		c ^= (uint16_t)(*b++ << 8);
		for (int i = 0; i < 8; i++) c = (uint16_t)(c & 0x8000 ? c << 1 ^ 0x1021 : c << 1);
	}
	return c;
}
static uint8_t sum8(const uint8_t *b, uint32_t n) { uint8_t c = 0; while (n--) c = (uint8_t)(c + *b++); return c; }
static void x_ask(struct xf *x) { out1(x, x->st == X_START && x->crc ? 'C' : NAK); }
static void x_again(struct xf *x)       /* a broken block, or silence */
{
	if (++x->tries > TRIES) { give_up(x, ZM_ERRORS); return; }
	go(x, X_FLUSH);
}
static void x_block(struct xf *x)       /* a whole one: number, its complement, the data, the check */
{
	const uint32_t n = (uint32_t)x->need - (x->crc ? 4 : 3);
	const uint8_t *d = x->buf + 2;
	int good = x->buf[0] == (uint8_t)~x->buf[1] && (x->crc ? crc16(d, n) == (d[n] << 8 | d[n + 1]) : sum8(d, n) == d[n]);
	if (!good) { x_again(x); return; }
	if (x->buf[0] == (uint8_t)(x->blk - 1) && x->pos) {}            /* our answer was lost: once more */
	else if (x->buf[0] != x->blk) { give_up(x, ZM_ERRORS); return; }
	else {
		if (!keep(x, d, n)) return;
		x->blk++;
	}
	x->tries = 0;
	out1(x, ACK);
	go(x, X_HEAD);
}
static void x_next(struct xf *x)        /* the block at pos, or the end */
{
	uint8_t h[3] = { SOH, x->blk, (uint8_t)~x->blk }, *d = x->buf;
	int32_t k = load(x, d, 128);
	if (k < 0) { give_up(x, ZM_DISK); return; }
	if (!k) { out1(x, EOT); go(x, X_EOT); return; }
	memset(d + k, 0x1A, (size_t)(128 - k));
	const uint16_t c = crc16(d, 128);
	if (x->crc) { d[128] = (uint8_t)(c >> 8); d[129] = (uint8_t)c; } else d[128] = sum8(d, 128);
	out(x, h, 3);
	out(x, d, x->crc ? 130 : 129);
	go(x, X_SENT);
}
static void x_byte(struct xf *x, uint8_t c)
{
	if (x->st != X_BLOCK) {
		if (c == CAN) { if (++x->cans == 2) end(x, ZM_PEER); return; }
		x->cans = 0;
	}
	switch (x->st) {
	case X_START: case X_HEAD:
		if (c == SOH || c == STX) { if (x->st == X_START) x->tries = 0; go(x, X_BLOCK); x->need = (c == SOH ? 128 : 1024) + (x->crc ? 4 : 3); }
		else if (c == EOT && x->pos) { out1(x, ACK); end(x, ZM_OK); }
		break;
	case X_BLOCK:
		x->buf[x->n++] = c;
		x->t = x->now;
		if (x->n == x->need) x_block(x);
		break;
	case X_FLUSH: x->t = x->now; break;
	case X_WAIT:
		if (c != 'C' && c != NAK) break;
		x->crc = c == 'C';
		x_next(x);
		break;
	case X_SENT:
		if (c == ACK) {
			x->tries = 0;
			x->blk++;
			x->pos = x->size - x->pos < 128 ? x->size : x->pos + 128;
			x_next(x);
		} else if (c == NAK) { if (++x->tries > TRIES) give_up(x, ZM_ERRORS); else x_next(x); }
		break;
	case X_EOT:
		if (c == ACK) end(x, ZM_OK);
		else if (c == NAK) { if (++x->tries > TRIES) give_up(x, ZM_ERRORS); else out1(x, EOT); }
		break;
	}
}
static void x_tick(struct xf *x)
{
	const uint32_t d = x->now - x->t;
	switch (x->st) {
	case X_START:
		if (d < 3000) break;
		if (x->now - x->t0 > PATIENCE) { give_up(x, ZM_SILENT); break; }
		if (++x->tries == 4) x->crc = 0;                /* an old one: the sum */
		x->t = x->now;
		x_ask(x);
		break;
	case X_HEAD: if (d > 10000) { if (++x->tries > 5) give_up(x, ZM_SILENT); else { x->t = x->now; x_ask(x); } } break;
	case X_BLOCK: if (d > 3000) x_again(x); break;
	case X_FLUSH: if (d > 500) { out1(x, NAK); go(x, X_HEAD); } break;
	case X_WAIT: if (d > PATIENCE) give_up(x, ZM_SILENT); break;
	case X_SENT: case X_EOT:
		if (d <= 10000) break;
		if (++x->tries > 5) give_up(x, ZM_SILENT);
		else if (x->st == X_EOT) { out1(x, EOT); x->t = x->now; }
		else x_next(x);
		break;
	}
}

/* ---------------------------------------------------------------- Punter C1
 * Two phases alike: the file's type, then its bytes. Words of three letters go to and fro; seq is the word waited for:
 * received: GOO -> ACK, S/B -> a block, GOO (or BAD) -> ACK .., after the last: S/B -> SYN, SYN -> S/B, a pause;
 * sent: GOO -> GOO, ACK -> S/B, a block -> GOO (or BAD) .., after the last: ACK -> S/B, SYN -> SYN, S/B. */
enum { R_BEGIN, R_BLOCK, R_BAD, R_DONE, R_SYN, R_OFF, S_BEGIN, S_ACK, S_ANSWER, S_LAST, S_SYN, S_OFF };
static const struct { char say[4], want[4]; } PW[] = {
	[R_BEGIN] = { "GOO", "ACK" }, [R_BLOCK] = { "GOO", "ACK" }, [R_BAD] = { "BAD", "ACK" }, [R_DONE] = { "GOO", "ACK" }, [R_SYN] = { "S/B", "SYN" }, [R_OFF] = { "SYN", "S/B" },
	[S_BEGIN] = { "GOO", "GOO" }, [S_ACK] = { "ACK", "S/B" }, [S_ANSWER] = { "", "GOO" }, [S_LAST] = { "ACK", "S/B" }, [S_SYN] = { "SYN", "SYN" }, [S_OFF] = { "S/B", "SYN" },
};
static void p_sums(const uint8_t *b, int n, uint8_t out4[4])
{
	uint16_t a = 0, c = 0;
	for (int i = 4; i < n; i++) {
		a = (uint16_t)(a + b[i]);
		c ^= b[i];
		c = (uint16_t)(c << 1 | c >> 15);
	}
	out4[0] = (uint8_t)a; out4[1] = (uint8_t)(a >> 8); out4[2] = (uint8_t)c; out4[3] = (uint8_t)(c >> 8);
}
static void p_word(struct xf *x, int seq)
{
	x->seq = seq;
	x->tries = 0;
	memset(x->w, 0, 3);
	if (*PW[seq].say) out(x, PW[seq].say, 3);
	go(x, P_WORD);
	x->t0 = x->now;
}
static void p_wait(struct xf *x) { out(x, "S/B", 3); go(x, P_BLOCK); }
static void p_got(struct xf *x)         /* a block, all of it */
{
	uint8_t s[4];
	p_sums(x->buf, x->need, s);
	if (memcmp(s, x->buf, 4)) { if (++x->cans > TRIES) end(x, ZM_ERRORS); else p_word(x, R_BAD); return; }
	x->cans = 0;
	x->last = x->buf[6] == 0xFF;
	if (!x->phase) { x->type = x->buf[7]; x->last = 1; }
	else {
		if (!x->last && x->buf[4] < 7) { end(x, ZM_ERRORS); return; }
		x->next = x->buf[4];
		if (!keep(x, x->buf + 7, (uint32_t)x->need - 7)) return;
	}
	if (!x->last) x->need = x->next;
	p_word(x, x->last ? R_DONE : R_BLOCK);
}
static void p_make(struct xf *x)        /* the block of the file at pos: need bytes with its head; what follows it: next */
{
	uint8_t *b = x->buf;
	if (!x->phase) {
		memset(b, 0, 8);
		b[5] = b[6] = 0xFF;
		b[7] = x->type;
		x->need = 8;
		x->last = 1;
	} else {
		const uint32_t have = (uint32_t)x->need - 7, left = x->size - x->pos - have;
		if (load(x, b + 7, have) != (int32_t)have) { end(x, ZM_DISK); return; }
		x->next = 7 + (int)(left < 248 ? left : 248);
		x->last = x->at && !left;               /* the first one has no bytes, only the size of the next */
		b[4] = (uint8_t)x->next;
		b[5] = x->last ? 0xFF : (uint8_t)x->at;
		b[6] = x->last ? 0xFF : (uint8_t)(x->at >> 8);
	}
	p_sums(b, x->need, b);
}
static void p_put(struct xf *x) { out(x, x->buf, (uint32_t)x->need); p_word(x, S_ANSWER); }
static void p_heard(struct xf *x)       /* the word waited for */
{
	switch (x->seq) {
	case R_BEGIN: case R_BLOCK: case R_BAD: p_wait(x); break;
	case R_DONE: p_word(x, R_SYN); break;
	case R_SYN: p_word(x, R_OFF); break;
	case R_OFF:
		if (x->phase) { end(x, ZM_OK); break; }
		x->phase = 1;
		x->need = 7;
		go(x, P_QUIET);                         /* the sender says S/B three times, a second apart, and hears nothing then */
		break;
	case S_BEGIN: x->need = 7; x->at = 0; p_make(x); if (x->on) p_word(x, S_ACK); break;
	case S_ACK: p_put(x); break;
	case S_ANSWER:
		if (x->last) { if (x->phase) x->pos = x->size; p_word(x, S_LAST); break; }
		x->pos += (uint32_t)x->need - 7;
		x->need = x->next;
		x->at++;
		p_make(x);
		if (x->on) p_word(x, S_ACK);
		break;
	case S_LAST: p_word(x, S_SYN); break;
	case S_SYN: p_word(x, S_OFF); break;
	case S_OFF: out(x, "S/B", 3); break;            /* it did not hear ours */
	}
}
static void p_byte(struct xf *x, uint8_t c)
{
	if (x->st == P_BLOCK) {
		x->buf[x->n++] = c;
		x->t = x->now;
		if (x->n == 3 && !memcmp(x->buf, "ACK", 3)) x->n = 0;  /* a late one before the block */
		if (x->n == x->need) p_got(x);
		return;
	}
	if (x->st != P_WORD) { x->t = x->now; return; }
	x->w[0] = x->w[1];
	x->w[1] = x->w[2];
	x->w[2] = c;
	if (!memcmp(x->w, PW[x->seq].want, 3)) {
		memset(x->w, 0, 3);
		p_heard(x);
	} else if (x->seq == S_ANSWER && !memcmp(x->w, "BAD", 3)) {
		if (++x->cans > TRIES) end(x, ZM_ERRORS); else p_word(x, S_ACK);
	} else if (x->seq == S_OFF && !x->phase && !memcmp(x->w, "GOO", 3)) {   /* it has begun the second one */
		x->phase = 1;
		x->need = 7;
		x->at = 0;
		p_make(x);
		if (x->on) p_word(x, S_ACK);
	}
}
static void p_tick(struct xf *x)
{
	const uint32_t d = x->now - x->t, all = x->now - x->t0;
	if (x->st == P_QUIET) {
		if (d > 1500 || all > 6000) p_word(x, R_BEGIN);
	} else if (x->st == P_BLOCK) {
		if (d <= 2000) return;
		if (++x->cans > TRIES) end(x, ZM_SILENT); else p_word(x, R_BAD);
	} else if (x->seq == S_OFF && x->phase && all > 3000) end(x, ZM_OK);
	else if (x->seq == R_OFF && x->phase && all > 5000) end(x, ZM_OK);              /* the file is whole all the same */
	else if (all > ((x->seq == R_BEGIN || x->seq == S_BEGIN) && !x->phase ? PATIENCE : 20000)) end(x, ZM_SILENT);
	else if (d > 1000 && *PW[x->seq].say) { out(x, PW[x->seq].say, 3); x->t = x->now; }
}

/* ---------------------------------------------------------------- both */
static void begin(struct xf *x, const struct zm_io *io, int proto, int kind, uint32_t now)
{
	memset(x, 0, sizeof *x);
	x->io = *io;
	x->proto = proto;
	x->kind = kind;
	x->on = x->crc = x->blk = 1;
	x->now = x->t = x->t0 = now;
}
void xf_recv(struct xf *x, const struct zm_io *io, int proto, const char *name, uint32_t now)
{
	begin(x, io, proto, ZM_RECV, now);
	if (io->open(io->ctx, name, 0)) { end(x, ZM_DISK); return; }
	x->opened = 1;
	if (proto == XF_PUNTER) { x->need = 8; p_word(x, R_BEGIN); }
	else { x->st = X_START; x_ask(x); }
}
void xf_send(struct xf *x, const struct zm_io *io, int proto, uint32_t size, int type, uint32_t now)
{
	begin(x, io, proto, ZM_SEND, now);
	x->size = size;
	x->type = (uint8_t)type;
	if (proto == XF_PUNTER) p_word(x, S_BEGIN); else x->st = X_WAIT;
}
uint32_t xf_feed(struct xf *x, const uint8_t *s, uint32_t n)
{
	uint32_t k = 0;
	while (k < n && x->on) {
		if (x->proto == XF_PUNTER && x->st == P_WORD && x->seq == S_OFF && x->phase && s[k] != 'S' && s[k] != 'Y' && s[k] != 'N') {
			end(x, ZM_OK);                  /* the file is over, no word of its end: the BBS's text already */
			break;
		}
		if (x->proto == XF_PUNTER) p_byte(x, s[k++]); else x_byte(x, s[k++]);
	}
	return k;
}
void xf_tick(struct xf *x, uint32_t now)
{
	x->now = now;
	if (!x->on) return;
	if (x->proto == XF_PUNTER) p_tick(x); else x_tick(x);
}
void xf_cancel(struct xf *x) { if (x->on) give_up(x, ZM_CANCEL); }
void xf_gone(struct xf *x)
{
	const int all = x->proto == XF_PUNTER && x->phase && x->st == P_WORD && x->seq >= S_LAST;       /* each block taken: only the goodbyes were left */
	end(x, all ? ZM_OK : ZM_PEER);
}
