/* Malvina OS gfx: inflate for PNG (О7.3, OS-API 65; the user, 2026-12-08: our own - uzlib on the 68000 costs ~85
 * instructions a byte of output). Canonical Huffman codes: a table of the first 9 bits gives the symbol and its length;
 * a longer code is found by the limits per length (the codes of one length are consecutive). The output goes into a
 * window of 64 KB: 32 KB of history, then up to 32 KB more; when it is read and full, the last 32 KB move to the start
 * (one copy of 32 KB per 32 KB of output). Matches copy within the window, no wrap. */
#include <string.h>
#include "os/types.h"
#include "inflate.h"

static const uint16_t len_base[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99,
	115, 131, 163, 195, 227, 258 };
static const uint8_t len_extra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const uint16_t dist_base[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025,
	1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const uint8_t dist_extra[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12,
	12, 13, 13 };
static const uint8_t cl_order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

static unsigned rev(unsigned v, int n)          /* the low n bits reversed */
{
	unsigned r = 0;
	while (n--) { r = r << 1 | (v & 1); v >>= 1; }
	return r;
}

static int build(struct inf_huff *h, const uint8_t *len, int n)
{
	int count[17], next[16], i, code = 0, k = 0;
	memset(count, 0, sizeof count);
	memset(h->fast, 0, sizeof h->fast);
	for (i = 0; i < n; i++) count[len[i]]++;
	count[0] = 0;
	for (i = 1; i < 16; i++) {
		next[i] = code;
		h->firstcode[i] = (uint16_t)code;
		h->firstsym[i] = (uint16_t)k;
		code += count[i];
		if (count[i] && code - 1 >= 1 << i) return -1;   /* over-subscribed */
		h->maxcode[i] = code << (16 - i);
		code <<= 1;
		k += count[i];
	}
	h->maxcode[16] = 0x10000;
	for (i = 0; i < n; i++) {
		int s = len[i];
		if (!s) continue;
		int c = next[s] - h->firstcode[s] + h->firstsym[s];
		h->value[c] = (uint16_t)i;
		if (s <= INF_FAST) {
			uint16_t f = (uint16_t)(s << 9 | i);
			for (unsigned j = rev((unsigned)next[s], s); j < (1u << INF_FAST); j += 1u << s) h->fast[j] = f;
		}
		next[s]++;
	}
	return 0;
}

static int refill_buf(struct inf *z)            /* the input buffer empty: more; 0 or -1 (the end / an error) */
{
	int32_t r = z->in(z->arg, z->ibuf, sizeof z->ibuf);
	if (r <= 0) { if (!z->err) z->err = r < 0 ? MV_EIO : MV_EINVAL; return -1; }
	z->ip = z->ibuf; z->ie = z->ibuf + r;
	return 0;
}

static int need(struct inf *z, int n)           /* at least n (<= 25) bits in the buffer */
{
	while (z->nb < n) {
		if (z->ip == z->ie && refill_buf(z)) return -1;
		z->bits |= (uint32_t)*z->ip++ << z->nb;
		z->nb += 8;
	}
	return 0;
}

static int getbits(struct inf *z, int n)
{
	if (need(z, n)) return -1;
	int v = (int)(z->bits & ((1u << n) - 1));
	z->bits >>= n; z->nb -= n;
	return v;
}

static int slow(struct inf_huff *h, uint32_t bits, int *len)    /* a code longer than 9 bits */
{
	unsigned k = rev(bits & 0xFFFF, 16);
	int s = INF_FAST + 1;
	while (s < 16 && (int32_t)k >= h->maxcode[s]) s++;
	if (s >= 16) return -1;
	int c = (int)(k >> (16 - s)) - h->firstcode[s] + h->firstsym[s];
	if (c < 0 || c >= 288) return -1;
	*len = s;
	return h->value[c];
}

static int decode(struct inf *z, struct inf_huff *h)  /* one symbol (the slow path of the block loop, and headers) */
{
	need(z, 16);                    /* at the end of the input fewer may be there: the code may still fit */
	uint16_t f = h->fast[z->bits & ((1u << INF_FAST) - 1)];
	int s, v;
	if (f) { s = f >> 9; v = f & 511; }
	else if ((v = slow(h, z->bits, &s)) < 0) return -1;
	if (s > z->nb) return -1;
	z->bits >>= s; z->nb -= s;
	return v;
}

static int header(struct inf *z)                /* a block's header: 0, or -1 */
{
	int b = getbits(z, 3);
	if (b < 0) return -1;
	z->last = b & 1;
	b >>= 1;
	if (b == 0) {                   /* stored: to a byte, LEN, NLEN */
		z->bits >>= z->nb & 7; z->nb -= z->nb & 7;
		int lo = getbits(z, 16), hi = getbits(z, 16);
		if (lo < 0 || hi < 0 || (lo ^ 0xFFFF) != hi) return -1;
		z->left = (uint32_t)lo;
		z->state = 1;
		return 0;
	}
	uint8_t len[288 + 32];
	if (b == 1) {                   /* fixed codes */
		int i = 0;
		for (; i < 144; i++) len[i] = 8;
		for (; i < 256; i++) len[i] = 9;
		for (; i < 280; i++) len[i] = 7;
		for (; i < 288; i++) len[i] = 8;
		for (i = 0; i < 30; i++) len[288 + i] = 5;
		if (build(&z->lit, len, 288) || build(&z->dist, len + 288, 30)) return -1;
		z->state = 2;
		return 0;
	}
	if (b != 2) return -1;
	int hlit = getbits(z, 5), hdist = getbits(z, 5), hclen = getbits(z, 4);
	if (hlit < 0 || hdist < 0 || hclen < 0) return -1;
	hlit += 257; hdist += 1; hclen += 4;
	if (hlit > 286 || hdist > 30) return -1;
	uint8_t cl[19];
	memset(cl, 0, sizeof cl);
	for (int i = 0; i < hclen; i++) { int v = getbits(z, 3); if (v < 0) return -1; cl[cl_order[i]] = (uint8_t)v; }
	if (build(&z->lit, cl, 19)) return -1;
	int n = 0;
	while (n < hlit + hdist) {
		int c = decode(z, &z->lit);
		if (c < 0) return -1;
		if (c < 16) { len[n++] = (uint8_t)c; continue; }
		int r, v = 0;
		if (c == 16) { if (!n) return -1; v = len[n - 1]; r = getbits(z, 2); if (r < 0) return -1; r += 3; }
		else if (c == 17) { r = getbits(z, 3); if (r < 0) return -1; r += 3; }
		else { r = getbits(z, 7); if (r < 0) return -1; r += 11; }
		if (n + r > hlit + hdist) return -1;
		while (r--) len[n++] = (uint8_t)v;
	}
	if (!len[256]) return -1;       /* no end of block */
	uint8_t dl[32];
	memcpy(dl, len + hlit, (size_t)hdist);
	if (build(&z->lit, len, hlit) || build(&z->dist, dl, hdist)) return -1;
	z->state = 2;
	return 0;
}

/* decode into the window up to `stop` (or the end of the stream) */
static int run(struct inf *z, uint32_t stop)
{
	uint8_t *w = z->win;
	uint32_t p = z->wpos;
	while (p < stop) {
		if (z->state == 3) break;
		if (z->state == 0) {
			if (header(z)) goto bad;
			continue;
		}
		if (z->state == 1) {
			while (z->left && p < stop) {
				if (z->nb >= 8) {       /* bytes still in the bit buffer (after the header: none past a byte) */
					w[p++] = (uint8_t)z->bits; z->bits >>= 8; z->nb -= 8; z->left--;
					continue;
				}
				if (z->ip == z->ie && refill_buf(z)) goto bad;
				uint32_t k = (uint32_t)(z->ie - z->ip);
				if (k > z->left) k = z->left;
				if (k > stop - p) k = stop - p;
				memcpy(w + p, z->ip, k);
				z->ip += k; p += k; z->left -= k;
			}
			if (!z->left) z->state = z->last ? 3 : 0;
			continue;
		}
		/* Huffman: the hot loop */
		struct inf_huff *lit = &z->lit, *dst = &z->dist;
		uint32_t bits = z->bits;
		int nb = z->nb;
		const uint8_t *ip = z->ip, *ie = z->ie;
		for (;;) {
			if (p >= stop) break;
			if (nb < 16) {
				if (ie - ip >= 2) { bits |= (uint32_t)ip[0] << nb | (uint32_t)ip[1] << (nb + 8); ip += 2; nb += 16; }
				else {
					z->bits = bits; z->nb = nb; z->ip = ip;
					need(z, 16);    /* the end may come short: the code may still fit */
					bits = z->bits; nb = z->nb; ip = z->ip; ie = z->ie;
				}
			}
			uint16_t f = lit->fast[bits & 511];
			int s, c;
			if (f) { s = f >> 9; c = f & 511; }
			else if ((c = slow(lit, bits, &s)) < 0) goto bad_l;
			if (s > nb) goto bad_l;
			bits >>= s; nb -= s;
			if (c < 256) { w[p++] = (uint8_t)c; continue; }
			if (c == 256) { z->state = z->last ? 3 : 0; break; }
			c -= 257;
			if (c >= 29) goto bad_l;
			if (nb < 16) {
				z->bits = bits; z->nb = nb; z->ip = ip;
				need(z, 16);
				bits = z->bits; nb = z->nb; ip = z->ip; ie = z->ie;
			}
			uint32_t len = len_base[c];
			if (len_extra[c]) { int e = len_extra[c]; if (e > nb) goto bad_l; len += bits & ((1u << e) - 1); bits >>= e; nb -= e; }
			if (nb < 16) {
				z->bits = bits; z->nb = nb; z->ip = ip;
				need(z, 16);
				bits = z->bits; nb = z->nb; ip = z->ip; ie = z->ie;
			}
			f = dst->fast[bits & 511];
			if (f) { s = f >> 9; c = f & 511; }
			else if ((c = slow(dst, bits, &s)) < 0) goto bad_l;
			if (s > nb || c >= 30) goto bad_l;
			bits >>= s; nb -= s;
			uint32_t d = dist_base[c];
			if (dist_extra[c]) {
				int e = dist_extra[c];
				if (nb < e) {
					z->bits = bits; z->nb = nb; z->ip = ip;
					need(z, e);
					bits = z->bits; nb = z->nb; ip = z->ip; ie = z->ie;
					if (nb < e) goto bad_l;
				}
				d += bits & ((1u << e) - 1); bits >>= e; nb -= e;
			}
			if (d > p) goto bad_l;  /* before the stream's start */
			uint8_t *o = w + p, *q = o - d;
			p += len;
			if (d >= 4 && len >= 8) { memcpy(o, q, d >= len ? len : d); if (d < len) { uint32_t k = d; while (k < len) { o[k] = q[k]; k++; } } }
			else while (len--) *o++ = *q++;
		}
		z->bits = bits; z->nb = nb; z->ip = ip; z->ie = ie;
		continue;
bad_l:
		z->bits = bits; z->nb = nb; z->ip = ip; z->ie = ie;
		goto bad;
	}
	z->wpos = p;
	return 0;
bad:
	if (!z->err) z->err = MV_EINVAL;
	return -1;
}

int32_t inf_start(struct inf *z)
{
	z->ip = z->ie = z->ibuf;
	z->bits = 0; z->nb = 0;
	z->wpos = z->rpos = 0;
	z->state = 0; z->last = 0; z->err = 0;
	int cmf = getbits(z, 8), flg = getbits(z, 8);
	if (cmf < 0 || flg < 0) return z->err ? z->err : MV_EINVAL;
	if ((cmf & 15) != 8 || (cmf >> 4) > 7 || ((cmf << 8) | flg) % 31 || (flg & 0x20)) return MV_EINVAL;
	return 0;
}

int32_t inf_read(struct inf *z, uint8_t *dst, uint32_t n)
{
	while (n) {
		if (z->rpos == z->wpos) {
			if (z->state == 3) return MV_EINVAL;    /* the stream ended short */
			if (z->wpos >= 65536u) {        /* all read: the last 32 KB to the start */
				memcpy(z->win, z->win + z->wpos - 32768u, 32768u);
				z->wpos = z->rpos = 32768u;
			}
			if (run(z, 65536u)) return z->err;
			if (z->rpos == z->wpos && z->state == 3) return MV_EINVAL;
		}
		uint32_t k = z->wpos - z->rpos;
		if (k > n) k = n;
		memcpy(dst, z->win + z->rpos, k);
		z->rpos += k; dst += k; n -= k;
	}
	return 0;
}
