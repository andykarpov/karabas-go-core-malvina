/* Malvina Code's little model (О19): integer inference. See llm.h; the formats in sdk/llm/export.py. */
#include <stdlib.h>
#include <string.h>
#include "llm.h"
#ifdef __mc68000__
#pragma GCC optimize ("O2")             /* the programs are -Os; this is the hot code */
#endif

#ifdef LLM_CHECK                         /* the host test: every accumulator against int64 */
#include <stdio.h>
static void llm_overflow(const char *what, long long v) { fprintf(stderr, "llm: overflow in %s: %lld\n", what, v); abort(); }
#define CK(what, v) do { long long _v = (v); if (_v > 2147483647LL || _v < -2147483648LL) llm_overflow(what, _v); } while (0)
#else
#define CK(what, v) do { } while (0)
#endif

static int be16(const uint8_t *p) { return (int16_t)(p[0] << 8 | p[1]); }
static unsigned ube16(const uint8_t *p) { return (unsigned)(p[0] << 8 | p[1]); }

/* a << s for s >= 0, else a >> -s (arithmetic) */
static int32_t shl(int32_t a, int s)
{
	if (s >= 0) { CK("shl", (long long)a * (1LL << (s > 40 ? 40 : s))); return s > 31 ? 0 : (int32_t)((uint32_t)a << s); }
	return s >= 31 ? (a < 0 ? -1 : 0) : a >> -s;
}

/* int32 -> int16 with |v| < 2^bits; returns the shift applied (value = v16 * 2^shift) */
static int block(const int32_t *a, int16_t *v, int n, int bits)
{
	int32_t mx = 0;
	for (int i = 0; i < n; i++) { int32_t t = a[i] < 0 ? -a[i] : a[i]; if (t > mx) mx = t; }
	int s = 0;
	int32_t lim = (int32_t)1 << bits;
	while (mx >= lim) { mx >>= 1; s++; }
	if (mx) while (mx < lim / 2) { mx <<= 1; s--; }
	for (int i = 0; i < n; i++) v[i] = (int16_t)shl(a[i], -s);
	return s;
}

/* out[i] = W[i] . v with result exponent T: v has exponent ev, row i of W 2^sh[i] */
static void matvec(const struct llm_mat *W, const int16_t *v, int ev, int32_t *out, int T)
{
	const int8_t *w = W->w;
	for (int i = 0; i < W->rows; i++) {
		int32_t acc = 0;
#ifdef LLM_CHECK
		long long chk = 0;
#endif
		const int16_t *x = v;
#if defined(__mc68000__) && !defined(LLM_CHECK)
		/* (An)+ all the way: ~12.5 TG68K clocks a step (src/sim/cpu bench t7); gcc makes d16(An), ~16 */
		short cnt = (short)(W->n / 4 - 1);
		int32_t t;
		__asm__ volatile (
			"1:\n"
			"\tmove.b (%1)+,%4\n\text.w %4\n\tmuls.w (%2)+,%4\n\tadd.l %4,%0\n"
			"\tmove.b (%1)+,%4\n\text.w %4\n\tmuls.w (%2)+,%4\n\tadd.l %4,%0\n"
			"\tmove.b (%1)+,%4\n\text.w %4\n\tmuls.w (%2)+,%4\n\tadd.l %4,%0\n"
			"\tmove.b (%1)+,%4\n\text.w %4\n\tmuls.w (%2)+,%4\n\tadd.l %4,%0\n"
			"\tdbra %3,1b"
			: "+d"(acc), "+a"(w), "+a"(x), "+d"(cnt), "=&d"(t) : : "cc", "memory");
#else
		for (const int8_t *e = w + W->n; w < e; w += 4, x += 4) {      /* n % 4 == 0 (llm_init) */
			acc += (int16_t)w[0] * x[0];
			acc += (int16_t)w[1] * x[1];
			acc += (int16_t)w[2] * x[2];
			acc += (int16_t)w[3] * x[3];
#ifdef LLM_CHECK
			for (int j = 0; j < 4; j++) { chk += (long long)w[j] * x[j]; CK("matvec", chk); }
#endif
		}
#endif
		out[i] = shl(acc, W->sh[i] + ev - T);
	}
}

static unsigned isqrt32(uint32_t x)
{
	uint32_t r = 0, b = (uint32_t)1 << 30;
	while (b > x) b >>= 2;
	while (b) {
		if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1;
		b >>= 2;
	}
	return (unsigned)r;
}

/* RMSNorm of x (Q16) times g (Q10) -> v16 (12 bits), returns its exponent */
static int rmsnorm(llm_t *m, const int32_t *x, const int16_t *g, int16_t *v)
{
	int n = m->dim;
	(void)block(x, v, n, 11);                       /* the scale does not matter: x / rms */
	uint32_t ss = 0;
	for (int i = 0; i < n; i++) ss += (uint32_t)((int32_t)v[i] * v[i]);
	unsigned r = isqrt32(ss / (uint32_t)n);
	if (!r) r = 1;
	int32_t inv = (int32_t)(((uint32_t)1 << 20) / r);   /* 2^20 / rms */
	for (int i = 0; i < n; i++) {
		int16_t y = (int16_t)((v[i] * inv) >> 10);  /* Q10: |x / rms| <= sqrt(dim) */
		CK("norm", (long long)y * g[i]);
		m->a32[i] = (int32_t)y * g[i];              /* Q20 */
	}
	return block(m->a32, v, n, 12) - 20;
}

/* rotate pairs (2i, 2i+1) of one head by the position's angles (Q14) */
static void rope(const llm_t *m, int16_t *h, int hd, int pos)
{
	const int16_t *c = m->rcos + pos * (hd / 2), *s = m->rsin + pos * (hd / 2);
	for (int i = 0; i < hd / 2; i++) {
		int32_t a = h[2 * i], b = h[2 * i + 1];
		int32_t ra = (a * c[i] - b * s[i]) >> 14, rb = (a * s[i] + b * c[i]) >> 14;
		if (ra > 32767) ra = 32767; else if (ra < -32768) ra = -32768;
		if (rb > 32767) rb = 32767; else if (rb < -32768) rb = -32768;
		h[2 * i] = (int16_t)ra; h[2 * i + 1] = (int16_t)rb;
	}
}

static int16_t sat16(int32_t a) { return (int16_t)(a > 32767 ? 32767 : a < -32768 ? -32768 : a); }

void llm_step(llm_t *m, int token)
{
	int D = m->dim, H = m->heads, hd = D / H, pos = m->pos, F = m->hidden;
	if (pos >= m->ctx) pos = m->ctx - 1;            /* the caller stops before */
	const int8_t *e = m->emb.w + (long)token * D;
	for (int i = 0; i < D; i++) m->x[i] = shl(e[i], m->emb.sh[token] + 16);
	for (int l = 0; l < m->layers; l++) {
		struct llm_layer *L = &m->L[l];
		int ev = rmsnorm(m, m->x, L->g1, m->v16);
		long lbase = (long)l * m->ctx * D;
		int16_t *kl = m->kc + lbase, *vl = m->vc + lbase;      /* this layer's cache, D int16 a position */
		int16_t *kc = kl + (long)pos * D, *vc = vl + (long)pos * D;
		matvec(&L->wk, m->v16, ev, m->a32, L->ek);      /* straight into the cache's scale */
		for (int i = 0; i < D; i++) kc[i] = sat16(m->a32[i]);
		matvec(&L->wv, m->v16, ev, m->a32, L->ev);
		for (int i = 0; i < D; i++) vc[i] = sat16(m->a32[i]);
		matvec(&L->wq, m->v16, ev, m->b32, -12);        /* Q12, 1/sqrt(hd) folded in */
		for (int h = 0; h < H; h++) rope(m, kc + h * hd, hd, pos);
		for (int h = 0; h < H; h++) {
			int16_t *q = m->q16;
			int eq = block(m->b32 + h * hd, q, hd, 12) - 12;
			rope(m, q, hd, pos);
			for (int i = 0; i < hd; i++) q[i] = (int16_t)(q[i] >> 2);   /* 10 bits for the dot */
			eq += 2;
			int32_t mx = -0x7FFFFFFF;
			const int16_t *k = kl + h * hd;
			for (int t = 0; t <= pos; t++, k += D) {
				int32_t d = 0;
				for (int i = 0; i < hd; i++) { d += q[i] * k[i]; CK("score", (long long)d); }
				d = shl(d, eq + L->ek + 8);           /* Q8 */
				m->att[t] = d;
				if (d > mx) mx = d;
			}
			uint32_t sum = 0;
			for (int t = 0; t <= pos; t++) {
				int32_t k = (mx - m->att[t]) >> 4;      /* steps of 1/16 */
				m->att[t] = k < 256 ? m->texp[k] : 0;    /* Q15 */
				sum += (uint32_t)m->att[t];
			}
			int32_t inv = (int32_t)(((uint32_t)1 << 30) / sum);
			for (int i = 0; i < hd; i++) m->a32[i] = 0;
			const int16_t *v = vl + h * hd - D;
			for (int t = 0; t <= pos; t++) {
				v += D;
				int32_t p32 = (m->att[t] * inv) >> 15;  /* Q15, sums to ~1 */
				int16_t p = (int16_t)(p32 > 32767 ? 32767 : p32);
				if (!p) continue;
				for (int i = 0; i < hd; i++) {
					CK("att", (long long)m->a32[i] + (long long)p * v[i]);
					m->a32[i] += (int32_t)p * v[i];
				}
			}
			for (int i = 0; i < hd; i++) m->b32[D + h * hd + i] = m->a32[i];   /* exp ev - 15 */
		}
		int eo = block(m->b32 + D, m->v16, D, 12) + L->ev - 15;
		matvec(&L->wo, m->v16, eo, m->a32, -16);
		for (int i = 0; i < D; i++) { CK("res", (long long)m->x[i] + m->a32[i]); m->x[i] += m->a32[i]; }
		ev = rmsnorm(m, m->x, L->g2, m->v16);
		matvec(&L->w1, m->v16, ev, m->b32, -12);        /* a, Q12 */
		matvec(&L->w3, m->v16, ev, m->a32, -12);        /* b, Q12 */
		int eb = block(m->a32, m->b16, F, 12) - 12;
		for (int i = 0; i < F; i++) {
			int32_t a = m->b32[i];
			int16_t s;
			if (a >= 16 << 12) s = (int16_t)(a >= 32767 << 2 ? 32767 : a >> 2);
			else if (a < -(16 << 12)) s = 0;
			else s = m->tsilu[(a >> 6) + 1024];         /* Q10 */
			CK("silu", (long long)s * m->b16[i]);
			m->a32[i] = (int32_t)s * m->b16[i];         /* exp eb - 10 */
		}
		int eh = block(m->a32, m->b16, F, 12) + eb - 10;
		matvec(&L->w2, m->b16, eh, m->a32, -16);
		for (int i = 0; i < D; i++) { CK("res", (long long)m->x[i] + m->a32[i]); m->x[i] += m->a32[i]; }
	}
	int ef = rmsnorm(m, m->x, m->gf, m->v16);
	matvec(&m->emb, m->v16, ef, m->logit, -8);
	if (m->pos < m->ctx) m->pos++;
}

void llm_reset(llm_t *m) { m->pos = 0; }

int llm_pick(const llm_t *m, int temp_q8, int topk, uint32_t *rng)
{
	int best[32], n = 0;
	if (topk > 32) topk = 32;
	if (temp_q8 <= 0) topk = 1;
	for (int i = 1; i < m->vocab; i++) {            /* top-k, the first of equals wins */
		int32_t l = m->logit[i];
		int j = n;
		while (j > 0 && m->logit[best[j - 1]] < l) j--;
		if (j >= topk) continue;
		if (n < topk) n++;
		for (int k = n - 1; k > j; k--) best[k] = best[k - 1];
		best[j] = i;
	}
	if (topk == 1) return best[0];
	int32_t w[32];
	uint32_t sum = 0;
	for (int k = 0; k < n; k++) {
		int32_t d = m->logit[best[0]] - m->logit[best[k]];
		d = d > (1 << 20) ? 256 : d * 16 / temp_q8;                          /* (Q8 / T) in 1/16 */
		w[k] = d < 256 ? m->texp[d] : 0;
		sum += (uint32_t)w[k];
	}
	uint32_t x = *rng ? *rng : 0x6D616C76u;     /* xorshift32 */
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	*rng = x;
	uint32_t u = (x >> 8) % sum;
	for (int k = 0; k < n; k++) { if (u < (uint32_t)w[k]) return best[k]; u -= (uint32_t)w[k]; }
	return best[0];
}

const char *llm_piece(const llm_t *m, int id, int *len)
{
	if (id <= 0 || id >= m->vocab) { *len = 0; return ""; }
	*len = m->plen[id];
	return (const char *)m->piece[id];
}

/* the chunks of bpe.py: an optional space + letters, or an optional space + one character */
static int letter_at(const unsigned char *s, int *n)
{
	if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')) { *n = 1; return 1; }
	if ((*s == 0xD0 || *s == 0xD1) && (s[1] & 0xC0) == 0x80) {   /* U+0400..047F; 045F is the last letter */
		unsigned c = ((unsigned)(*s & 0x1F) << 6) | (s[1] & 0x3F);
		*n = 2;
		return c <= 0x45F;
	}
	*n = 0;
	return 0;
}
static int u8len(const unsigned char *s)
{
	if (*s < 0x80) return 1;
	if ((*s & 0xE0) == 0xC0 && s[1]) return 2;
	if ((*s & 0xF0) == 0xE0 && s[1] && s[2]) return 3;
	if ((*s & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) return 4;
	return 1;
}

static int find_piece(const llm_t *m, const unsigned char *s, int n)
{
	for (int i = 9; i < m->nbase + 9; i++)
		if (m->plen[i] == n && !memcmp(m->piece[i], s, (size_t)n)) return i;
	return -1;
}

int llm_encode(const llm_t *m, const char *str, uint16_t *ids, int max)
{
	const unsigned char *s = (const unsigned char *)str;
	int q = find_piece(m, (const unsigned char *)"?", 1), out = 0;
	while (*s && out < max) {
		const unsigned char *c0 = s;
		int ln;
		if (*s >= 1 && *s <= 8) { ids[out++] = *s++; continue; }
		if (*s == ' ' && s[1] && !(s[1] >= 1 && s[1] <= 8) && s[1] != ' ' && s[1] != '\n') s++;
		const unsigned char *e = s;
		if (letter_at(e, &ln)) { e += ln; while (*e && letter_at(e, &ln)) e += ln; }
		else e += u8len(e);
		/* the chunk c0..e: its characters, then the merges by rank */
		int start = out;
		for (const unsigned char *p = c0; p < e && out < max; ) {
			int l = u8len(p), id = find_piece(m, p, l);
			ids[out++] = (uint16_t)(id < 0 ? q : id);
			p += l;
		}
		for (;;) {
			int bk = -1, brank = 0x7FFFFFFF;
			for (int k = start; k + 1 < out; k++) {
				uint32_t key = (uint32_t)ids[k] << 16 | ids[k + 1];
				int lo = 0, hi = m->nmerge - 1;
				while (lo <= hi) {                      /* the merges are sorted by (a, b) */
					int mid = (lo + hi) >> 1;
					const uint8_t *g = m->merge + 6 * mid;
					uint32_t gk = (uint32_t)ube16(g) << 16 | ube16(g + 2);
					if (gk == key) { if ((int)ube16(g + 4) < brank) { brank = (int)ube16(g + 4); bk = k; } break; }
					if (gk < key) lo = mid + 1; else hi = mid - 1;
				}
			}
			if (bk < 0) break;
			ids[bk] = (uint16_t)brank;
			for (int k = bk + 1; k + 1 < out; k++) ids[k] = ids[k + 1];
			out--;
		}
		s = e;
	}
	return out;
}

/* the int16 tables and gains, big-endian in the file -> native copies (freed by llm_free) */
static const int16_t *i16(llm_t *m, const uint8_t **pp, long n)
{
	if (!*pp || m->end - *pp < 2 * n) { m->bad = 2; *pp = 0; return 0; }
	int16_t *t = malloc(2 * (size_t)n);
	if (!t || m->nown >= (int)(sizeof m->own / sizeof m->own[0])) { free(t); m->bad = 1; *pp += 2 * n; return 0; }
	for (long i = 0; i < n; i++) t[i] = (int16_t)be16(*pp + 2 * i);
	*pp += 2 * n;
	m->own[m->nown++] = t;
	return t;
}

static const uint8_t *mat(struct llm_mat *M, const uint8_t *p, int rows, int n, const uint8_t *end)
{
	if (!p || end - p < (long)rows * n + rows + (rows & 1)) return 0;     /* a file cut short */
	M->rows = rows; M->n = n;
	M->w = (const int8_t *)p; p += (long)rows * n;
	M->sh = (const int8_t *)p; p += rows + (rows & 1);
	return p;
}

int llm_init(llm_t *m, const uint8_t *d, long size)
{
	memset(m, 0, sizeof *m);
	if (size < 32 || memcmp(d, "MVL1", 4)) return -1;
	const uint8_t *p = d + 4;
	m->dim = be16(p); m->layers = be16(p + 2); m->heads = be16(p + 4); m->hidden = be16(p + 6);
	m->ctx = be16(p + 8); m->vocab = be16(p + 10); m->nbase = be16(p + 12); m->nmerge = be16(p + 14);
	p += 16;
	m->end = d + size;
	if (m->dim <= 0 || m->heads <= 0 || m->layers <= 0 || m->hidden <= 0 || m->ctx <= 0 || m->vocab <= 9 || m->nbase <= 0
	    || m->nbase + 9 > m->vocab || m->nmerge < 0 || m->dim > 1024 || m->hidden > 4096 || m->ctx > 1024) return -2;
	if (m->layers > LLM_MAXL || m->dim % m->heads || (m->dim / m->heads) & 1 || m->dim % 4 || m->hidden % 4) return -2;
	if (m->end - p < 2L * m->layers) return -4;
	for (int l = 0; l < m->layers; l++) { m->L[l].ek = (int8_t)p[0]; m->L[l].ev = (int8_t)p[1]; p += 2; }
	m->piece = malloc(sizeof(*m->piece) * (size_t)m->vocab);
	m->plen = malloc((size_t)m->vocab);
	if (!m->piece || !m->plen) return -3;
	for (int i = 0; i < m->vocab; i++) {
		if (m->end - p < 1 || m->end - p < 1 + *p) return -4;
		m->plen[i] = *p; m->piece[i] = p + 1; p += 1 + *p;
	}
	if ((p - d) & 1) p++;
	if (m->end - p < 6L * m->nmerge) return -4;
	m->merge = p; p += 6L * m->nmerge;
	int hd = m->dim / m->heads;
	m->rcos = i16(m, &p, (long)m->ctx * (hd / 2));
	m->rsin = i16(m, &p, (long)m->ctx * (hd / 2));
	m->texp = i16(m, &p, 256);
	m->tsilu = i16(m, &p, 2048);
	p = mat(&m->emb, p, m->vocab, m->dim, m->end);
	for (int l = 0; l < m->layers; l++) {
		struct llm_layer *L = &m->L[l];
		L->g1 = i16(m, &p, m->dim);
		p = mat(&L->wq, p, m->dim, m->dim, m->end); p = mat(&L->wk, p, m->dim, m->dim, m->end);
		p = mat(&L->wv, p, m->dim, m->dim, m->end); p = mat(&L->wo, p, m->dim, m->dim, m->end);
		L->g2 = i16(m, &p, m->dim);
		p = mat(&L->w1, p, m->hidden, m->dim, m->end); p = mat(&L->w3, p, m->hidden, m->dim, m->end);
		p = mat(&L->w2, p, m->dim, m->hidden, m->end);
	}
	m->gf = i16(m, &p, m->dim);
	if (m->bad) return m->bad == 2 ? -4 : -3;
	if (p - d != size) return -4;
	m->data = d;
	long kv = (long)m->layers * m->ctx * m->dim;
	int big = m->hidden > 2 * m->dim ? m->hidden : 2 * m->dim;
	m->kc = malloc(2 * kv); m->vc = malloc(2 * kv);
	m->x = malloc(4L * m->dim); m->a32 = malloc(4L * big); m->b32 = malloc(4L * big);
	m->logit = malloc(4L * m->vocab); m->att = malloc(4L * m->ctx);
	m->v16 = malloc(2L * big); m->b16 = malloc(2L * big); m->q16 = malloc(2L * hd);
	if (!m->kc || !m->vc || !m->x || !m->a32 || !m->b32 || !m->logit || !m->att || !m->v16 || !m->b16 || !m->q16) return -3;
	return 0;
}

void llm_free(llm_t *m)
{
	free(m->piece); free(m->plen); free(m->kc); free(m->vc); free(m->x); free(m->a32); free(m->b32);
	free(m->logit); free(m->att); free(m->v16); free(m->b16); free(m->q16);
	for (int i = 0; i < m->nown; i++) free(m->own[i]);
	memset(m, 0, sizeof *m);
}
