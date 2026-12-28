/* О70.4 (sshcore.h). The cipher: OpenSSH's PROTOCOL.chacha20poly1305; the strict key exchange: its PROTOCOL 1.10 (against CVE-2023-48795). */
#include <stdio.h>
#include <string.h>
#include "bearssl.h"
#include "sshcore.h"

enum { DISCONNECT = 1, IGNORE, UNIMPLEMENTED, DEBUG, SERVICE_REQUEST, SERVICE_ACCEPT, EXT_INFO, KEXINIT = 20, NEWKEYS, ECDH_INIT = 30, ECDH_REPLY,
	AUTH_REQUEST = 50, AUTH_FAILURE, AUTH_SUCCESS, AUTH_BANNER, AUTH_60 = 60, AUTH_61, GLOBAL_REQUEST = 80, REQUEST_SUCCESS, REQUEST_FAILURE,
	CH_OPEN = 90, CH_CONFIRM, CH_FAILURE, CH_WINDOW, CH_DATA, CH_EXTENDED, CH_EOF, CH_CLOSE, CH_REQUEST, CH_SUCCESS, CH_FAIL };
#define VC "SSH-2.0-Malvina_1.0"
#define LWIN 65536u                     /* what the server may send before we say more */
#define LMAX 8192u                      /* in one packet */
#define KEX1 "curve25519-sha256"
#define KEX2 "curve25519-sha256@libssh.org"
#define RSA "rsa-sha2-256"
#define EC "ecdsa-sha2-nistp256"
#define CHACHA "chacha20-poly1305@openssh.com"

static uint32_t g32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void s32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static int fail(struct ssh *s, int r, const char *why) { if (!s->err[0]) snprintf(s->err, sizeof s->err, "%s", why); return r; }

/* ---------------------------------------------------------------- Poly1305: 13-bit limbs, 16 x 16 multiplies (the 68000's) */
void ssh_poly1305(uint8_t tag[16], const uint8_t key[32], const uint8_t *m, size_t n)
{
	uint16_t r[10], h[10] = { 0 }, g[10], t[8];
	for (int i = 0; i < 8; i++) t[i] = (uint16_t)(key[2 * i] | key[2 * i + 1] << 8);
	r[0] = t[0] & 0x1fff;
	r[1] = (uint16_t)(t[0] >> 13 | t[1] << 3) & 0x1fff;
	r[2] = (uint16_t)(t[1] >> 10 | t[2] << 6) & 0x1f03;
	r[3] = (uint16_t)(t[2] >> 7 | t[3] << 9) & 0x1fff;
	r[4] = (uint16_t)(t[3] >> 4 | t[4] << 12) & 0x00ff;
	r[5] = (t[4] >> 1) & 0x1ffe;
	r[6] = (uint16_t)(t[4] >> 14 | t[5] << 2) & 0x1fff;
	r[7] = (uint16_t)(t[5] >> 11 | t[6] << 5) & 0x1f81;
	r[8] = (uint16_t)(t[6] >> 8 | t[7] << 8) & 0x1fff;
	r[9] = (t[7] >> 5) & 0x007f;
	while (n) {
		uint8_t b[17] = { 0 };
		size_t k = n < 16 ? n : 16;
		memcpy(b, m, k);
		b[k] = 1;
		m += k;
		n -= k;
		for (int i = 0; i < 8; i++) t[i] = (uint16_t)(b[2 * i] | b[2 * i + 1] << 8);
		h[0] += t[0] & 0x1fff;
		h[1] += (uint16_t)(t[0] >> 13 | t[1] << 3) & 0x1fff;
		h[2] += (uint16_t)(t[1] >> 10 | t[2] << 6) & 0x1fff;
		h[3] += (uint16_t)(t[2] >> 7 | t[3] << 9) & 0x1fff;
		h[4] += (uint16_t)(t[3] >> 4 | t[4] << 12) & 0x1fff;
		h[5] += (t[4] >> 1) & 0x1fff;
		h[6] += (uint16_t)(t[4] >> 14 | t[5] << 2) & 0x1fff;
		h[7] += (uint16_t)(t[5] >> 11 | t[6] << 5) & 0x1fff;
		h[8] += (uint16_t)(t[6] >> 8 | t[7] << 8) & 0x1fff;
		h[9] += (uint16_t)(t[7] >> 5 | b[16] << 11);
		uint32_t c = 0;
		uint16_t d[10];
		for (int i = 0; i < 10; i++) {
			uint32_t x = c;
			c = 0;
			for (int j = 0; j < 10; j++) {
				x += (uint32_t)h[j] * (uint16_t)(j <= i ? r[i - j] : 5 * r[i + 10 - j]);
				if (j == 4) { c = x >> 13; x &= 0x1fff; }
			}
			c += x >> 13;
			d[i] = (uint16_t)(x & 0x1fff);
		}
		c = c * 5 + d[0];
		d[0] = (uint16_t)(c & 0x1fff);
		d[1] = (uint16_t)(d[1] + (c >> 13));
		memcpy(h, d, sizeof h);
	}
	uint32_t c = h[1] >> 13;
	h[1] &= 0x1fff;
	for (int i = 2; i < 10; i++) { c += h[i]; h[i] = (uint16_t)(c & 0x1fff); c >>= 13; }
	c = h[0] + c * 5;
	h[0] = (uint16_t)(c & 0x1fff);
	c = h[1] + (c >> 13);
	h[1] = (uint16_t)(c & 0x1fff);
	h[2] = (uint16_t)(h[2] + (c >> 13));
	c = 5;                                          /* h + 5 - 2^130: taken when not below 0 */
	for (int i = 0; i < 10; i++) { c += h[i]; g[i] = (uint16_t)(c & 0x1fff); c >>= 13; }
	uint16_t take = (uint16_t)(0 - (uint16_t)c);     /* c: the 2^130 went over */
	for (int i = 0; i < 10; i++) h[i] = (uint16_t)((h[i] & ~take) | (g[i] & take));
	t[0] = (uint16_t)(h[0] | h[1] << 13);
	t[1] = (uint16_t)(h[1] >> 3 | h[2] << 10);
	t[2] = (uint16_t)(h[2] >> 6 | h[3] << 7);
	t[3] = (uint16_t)(h[3] >> 9 | h[4] << 4);
	t[4] = (uint16_t)(h[4] >> 12 | h[5] << 1 | h[6] << 14);
	t[5] = (uint16_t)(h[6] >> 2 | h[7] << 11);
	t[6] = (uint16_t)(h[7] >> 5 | h[8] << 8);
	t[7] = (uint16_t)(h[8] >> 8 | h[9] << 5);
	c = 0;
	for (int i = 0; i < 8; i++) {
		c += (uint32_t)t[i] + (uint16_t)(key[16 + 2 * i] | key[17 + 2 * i] << 8);
		tag[2 * i] = (uint8_t)c;
		tag[2 * i + 1] = (uint8_t)(c >> 8);
		c >>= 16;
	}
}
static void chacha(const uint8_t *key, uint32_t seq, uint32_t cc, uint8_t *p, size_t n)
{
	uint8_t iv[12] = { 0 };
	s32(iv + 8, seq);
	br_chacha20_ct_run(key, iv, cc, p, n);
}
static void tag_of(uint8_t tag[16], const uint8_t *key, uint32_t seq, const uint8_t *p, size_t n)
{
	uint8_t pk[32] = { 0 };
	chacha(key, seq, 0, pk, 32);
	ssh_poly1305(tag, pk, p, n);
}

/* ---------------------------------------------------------------- packets out: built in tx after its 5 bytes */
static void begin(struct ssh *s, int type) { s->tx[5] = (uint8_t)type; s->tn = 1; }
static void p8(struct ssh *s, int v) { if (s->tn < 1700) s->tx[5 + s->tn++] = (uint8_t)v; }
static void p32(struct ssh *s, uint32_t v) { if (s->tn < 1700) { s32(s->tx + 5 + s->tn, v); s->tn += 4; } }
static void pstr(struct ssh *s, const void *p, size_t n)
{
	if (s->tn + 4 + n > 1700) n = s->tn + 4 < 1700 ? 1700 - 4 - s->tn : 0;
	p32(s, (uint32_t)n);
	memcpy(s->tx + 5 + s->tn, p, n);
	s->tn += n;
}
static void pz(struct ssh *s, const char *z) { pstr(s, z, strlen(z)); }
static int flush(struct ssh *s, size_t bs)      /* bs: the size it is rounded to (a password's length does not show) */
{
	size_t head = s->enc_tx ? 1 : 5, pad = bs - (head + s->tn) % bs, n;
	if (pad < 4) pad += bs;
	n = 1 + s->tn + pad;
	s32(s->tx, (uint32_t)n);
	s->tx[4] = (uint8_t)pad;
	s->rnd(s->ctx, s->tx + 5 + s->tn, pad);
	if (s->enc_tx) {
		chacha(s->ktx + 32, s->sseq, 0, s->tx, 4);
		chacha(s->ktx, s->sseq, 1, s->tx + 4, n);
		tag_of(s->tx + 4 + n, s->ktx, s->sseq, s->tx, 4 + n);
		n += 16;
	}
	s->sseq++;
	return s->send(s->ctx, s->tx, 4 + n) ? fail(s, SSH_LOST, "the connection is lost") : 0;
}

/* ---------------------------------------------------------------- packets in */
static int pull(struct ssh *s)                  /* one recv() behind what is there */
{
	if (s->used) { memmove(s->rx, s->rx + s->used, s->rn - s->used); s->rn -= s->used; s->used = 0; }
	if (s->rn == sizeof s->rx) return fail(s, SSH_PROTO, "a packet too long");
	long k = s->recv(s->ctx, s->rx + s->rn, sizeof s->rx - s->rn);
	if (k <= 0) return fail(s, SSH_LOST, k ? "the connection is lost" : "the server closed the connection");
	s->rn += (size_t)k;
	return 0;
}
static int packet(struct ssh *s, int wait)      /* its type; p, pn: what is after it; 0: not whole yet (not wait) */
{
	for (;;) {
		uint8_t *b = s->rx + s->used;
		size_t have = s->rn - s->used;
		if (!s->want && have >= 4) {
			uint8_t l[4];
			memcpy(l, b, 4);
			if (s->enc_rx) chacha(s->krx + 32, s->rseq, 0, l, 4);
			uint32_t n = g32(l);
			if (n < 6 || n > SSH_PKT - 4 || (n + (s->enc_rx ? 0 : 4)) % 8) return fail(s, SSH_PROTO, "a packet with a wrong length");
			s->want = 4 + n + (s->enc_rx ? 16 : 0);
		}
		if (!s->want || have < s->want) {
			if (!wait) return 0;
			int r = pull(s);
			if (r) return r;
			continue;
		}
		size_t n = s->want - 4;
		if (s->enc_rx) {
			uint8_t t[16], d = 0;
			n -= 16;
			tag_of(t, s->krx, s->rseq, b, 4 + n);
			for (int i = 0; i < 16; i++) d |= t[i] ^ b[4 + n + (size_t)i];
			if (d) return fail(s, SSH_PROTO, "a packet changed on its way");
			chacha(s->krx, s->rseq, 1, b + 4, n);
		}
		s->rseq++;
		s->used += s->want;
		s->want = 0;
		if ((size_t)b[4] + 2 > n) return fail(s, SSH_PROTO, "a packet with a wrong padding");
		s->p = b + 6;
		s->pn = n - 2 - b[4];
		return b[5];
	}
}
struct rd { const uint8_t *p, *end; int bad; };
static uint32_t r32(struct rd *r) { if (r->end - r->p < 4) { r->bad = 1; r->p = r->end; return 0; } r->p += 4; return g32(r->p - 4); }
static int r8(struct rd *r) { if (r->p == r->end) { r->bad = 1; return 0; } return *r->p++; }
static const uint8_t *rstr(struct rd *r, size_t *n)
{
	uint32_t k = r32(r);
	if (k > (size_t)(r->end - r->p)) { r->bad = 1; k = 0; }
	const uint8_t *p = r->p;
	r->p += k;
	*n = k;
	return p;
}
static struct rd body(const struct ssh *s) { return (struct rd){ s->p, s->p + s->pn, 0 }; }
static void clean(char *o, size_t cap, const uint8_t *p, size_t n)      /* a server's words on the screen: no control characters */
{
	size_t k = 0;
	for (; n && k + 1 < cap; p++, n--) if ((*p >= 32 && *p != 127) || *p == '\n' || *p == '\t') o[k++] = (char)*p;
	o[k] = 0;
}
static int is(const uint8_t *p, size_t n, const char *z) { return strlen(z) == n && !memcmp(p, z, n); }
static int listed(const uint8_t *l, size_t n, const char *z)    /* z is one of "a,b,c" */
{
	while (n) {
		const uint8_t *c = memchr(l, ',', n);
		size_t k = c ? (size_t)(c - l) : n;
		if (is(l, k, z)) return 1;
		l += k + (c != 0);
		n -= k + (c != 0);
	}
	return 0;
}
static int first(const uint8_t *l, size_t n, const char *z) { size_t k = strlen(z); return n >= k && !memcmp(l, z, k) && (n == k || l[k] == ','); }
static int kex(struct ssh *s, int have);
static int next(struct ssh *s, int wait)        /* packet(), what is about the connection itself done here */
{
	for (;;) {
		int t = packet(s, wait);
		if (t <= 0) return t;
		struct rd r = body(s);
		size_t n;
		if (t == DISCONNECT) {
			char w[100];
			r32(&r);
			const uint8_t *p = rstr(&r, &n);
			clean(w, sizeof w, p, n);
			snprintf(s->err, sizeof s->err, "the server: %s", w[0] ? w : "goodbye");
			return SSH_BYE;
		}
		if (s->in_kex) {
			if (s->strict && !s->have_sid && (t == IGNORE || t == DEBUG || t == UNIMPLEMENTED)) return fail(s, SSH_PROTO, "a packet between the keys' ones");
			if (t != IGNORE && t != DEBUG && t != UNIMPLEMENTED) return t;
			continue;
		}
		if (t == IGNORE || t == DEBUG || t == UNIMPLEMENTED || t == EXT_INFO) continue;
		if (t == KEXINIT) { if ((t = kex(s, 1)) != 0) return t; continue; }
		if (t == GLOBAL_REQUEST) {
			rstr(&r, &n);
			if (r8(&r)) { begin(s, REQUEST_FAILURE); if ((t = flush(s, 8)) != 0) return t; }
			continue;
		}
		return t;
	}
}

/* ---------------------------------------------------------------- the keys */
static void h32(br_sha256_context *h, size_t n) { uint8_t b[4]; s32(b, (uint32_t)n); br_sha256_update(h, b, 4); }
static void hstr(br_sha256_context *h, const void *p, size_t n) { h32(h, n); br_sha256_update(h, p, n); }
static void hmp(br_sha256_context *h, const uint8_t *p, size_t n)       /* a number: no zeros before it, one when its top bit is set */
{
	while (n && !*p) { p++; n--; }
	h32(h, n + (n && *p & 0x80));
	if (n && *p & 0x80) br_sha256_update(h, "", 1);
	br_sha256_update(h, p, n);
}
static void derive(uint8_t o[64], const uint8_t k[32], const uint8_t H[32], char x, const uint8_t sid[32])
{
	br_sha256_context h;
	br_sha256_init(&h);
	hmp(&h, k, 32);
	br_sha256_update(&h, H, 32);
	br_sha256_update(&h, &x, 1);
	br_sha256_update(&h, sid, 32);
	br_sha256_out(&h, o);
	br_sha256_init(&h);
	hmp(&h, k, 32);
	br_sha256_update(&h, H, 32);
	br_sha256_update(&h, o, 32);
	br_sha256_out(&h, o + 32);
}
static const uint8_t *num(struct rd *r, size_t *n) { const uint8_t *p = rstr(r, n); while (*n && !*p) { p++; (*n)--; } return p; }
/* the RSA of BearSSL (rsa_i15_pub.c) for the exponent 65537, all keys' one: 17 products, not 48. The key and the signature are no secrets */
void br_i15_decode(uint16_t *x, const void *src, size_t len);
uint32_t br_i15_decode_mod(uint16_t *x, const void *src, size_t len, const uint16_t *m);
uint16_t br_i15_ninv15(uint16_t x);
void br_i15_to_monty(uint16_t *x, const uint16_t *m);
void br_i15_montymul(uint16_t *d, const uint16_t *x, const uint16_t *y, const uint16_t *m, uint16_t m0i);
void br_i15_encode(void *dst, size_t len, const uint16_t *x);
uint32_t br_rsa_pkcs1_sig_unpad(const unsigned char *sig, size_t sig_len, const unsigned char *hash_oid, size_t hash_len, unsigned char *hash_out);
static int rsa_ok(uint8_t *x, size_t n, const uint8_t *m8, const uint8_t *e, size_t en, uint8_t got[32])
{
	enum { W = 2 + (4096 + 14) / 15 };
	static uint16_t m[W], a[W], y[W], t[W];
	if (en != 3 || e[0] != 1 || e[1] || e[2] != 1 || !(m8[n - 1] & 1)) {
		br_rsa_public_key pk = { (unsigned char *)m8, n, (unsigned char *)e, en };
		return br_rsa_i15_pkcs1_vrfy(x, n, BR_HASH_OID_SHA256, 32, &pk, got) != 0;
	}
	br_i15_decode(m, m8, n);
	uint16_t m0i = br_i15_ninv15(m[1]);
	if (!br_i15_decode_mod(a, x, n, m)) return 0;
	memcpy(y, a, sizeof y);
	br_i15_to_monty(y, m);
	for (int i = 0; i < 16; i++) {
		br_i15_montymul(t, y, y, m, m0i);
		memcpy(y, t, sizeof y);
	}
	br_i15_montymul(t, y, a, m, m0i);               /* a is not in Montgomery's form: so the product is not either */
	br_i15_encode(x, n, t);
	return br_rsa_pkcs1_sig_unpad(x, n, BR_HASH_OID_SHA256, 32, got) != 0;
}
static int signed_by(const char *alg, const uint8_t *ks, size_t kn, const uint8_t *sg, size_t sn, const uint8_t H[32])
{
	struct rd k = { ks, ks + kn, 0 }, g = { sg, sg + sn, 0 };
	uint8_t h[32];
	size_t n, en, nn, gn;
	br_sha256_context c;
	br_sha256_init(&c);
	br_sha256_update(&c, H, 32);
	br_sha256_out(&c, h);
	const uint8_t *p = rstr(&g, &n);
	if (g.bad || !is(p, n, alg)) return 0;
	const uint8_t *sig = rstr(&g, &gn);
	p = rstr(&k, &n);
	if (g.bad || k.bad) return 0;
	if (!strcmp(alg, RSA)) {
		static uint8_t full[512];               /* 4096 bits: BearSSL's most */
		uint8_t got[32];
		if (!is(p, n, "ssh-rsa")) return 0;
		const uint8_t *e = num(&k, &en), *m = num(&k, &nn);
		if (k.bad || nn < 256 || nn > sizeof full || gn > nn || !en) return 0;
		memset(full, 0, nn - gn);
		memcpy(full + (nn - gn), sig, gn);
		return rsa_ok(full, nn, m, e, en, got) && !memcmp(got, h, 32);
	}
	uint8_t rs[64] = { 0 };
	struct rd v = { sig, sig + gn, 0 };
	if (!is(p, n, EC)) return 0;
	p = rstr(&k, &n);
	if (!is(p, n, "nistp256")) return 0;
	const uint8_t *q = rstr(&k, &n), *a = num(&v, &en), *b = num(&v, &nn);
	if (k.bad || v.bad || n != 65 || en > 32 || nn > 32) return 0;
	memcpy(rs + 32 - en, a, en);
	memcpy(rs + 64 - nn, b, nn);
	br_ec_public_key pk = { BR_EC_secp256r1, (unsigned char *)q, n };
	return br_ecdsa_i15_vrfy_raw(&br_ec_p256_m15, h, 32, &pk, rs, 64) != 0;
}
static int kex(struct ssh *s, int have)         /* have: the server's KEXINIT is in p already (it wants new keys) */
{
	br_sha256_context h;
	uint8_t x[32], q[32], k[32], H[32], cookie[16], z = 0;
	size_t n, kn, qn, sn;
	int t, ec = s->known && !strcmp(s->known, EC), skip = 0;
	const char *alg;
	s->in_kex = 1;
	br_sha256_init(&h);
	hstr(&h, VC, strlen(VC));
	hstr(&h, s->vs, strlen(s->vs));
	begin(s, KEXINIT);
	s->rnd(s->ctx, cookie, 16);
	for (int i = 0; i < 16; i++) p8(s, cookie[i]);
	pz(s, s->have_sid ? KEX1 "," KEX2 : KEX1 "," KEX2 ",kex-strict-c-v00@openssh.com");
	pz(s, ec ? EC "," RSA : RSA "," EC);
	pz(s, CHACHA); pz(s, CHACHA);
	pz(s, "hmac-sha2-256"); pz(s, "hmac-sha2-256");        /* not used: the cipher has its own */
	pz(s, "none"); pz(s, "none");
	pz(s, ""); pz(s, "");
	p8(s, 0); p32(s, 0);
	hstr(&h, s->tx + 5, s->tn);
	if ((t = flush(s, 8)) != 0) return t;
	if (!have && (t = next(s, 1)) != KEXINIT) return t < 0 ? t : fail(s, SSH_PROTO, "no key exchange");
	h32(&h, s->pn + 1);
	br_sha256_update(&h, "\024", 1);
	br_sha256_update(&h, s->p, s->pn);
	struct rd r = body(s);
	for (int i = 0; i < 16; i++) r8(&r);
	const uint8_t *l = rstr(&r, &n);
	if (!listed(l, n, KEX1) && !listed(l, n, KEX2)) return fail(s, SSH_NOCOMMON, "the server has no curve25519-sha256 key exchange");
	int guess = first(l, n, KEX1);
	if (!s->have_sid && listed(l, n, "kex-strict-s-v00@openssh.com")) {
		s->strict = 1;
		if (s->rseq != 1) return fail(s, SSH_PROTO, "a packet before the keys' ones");
	}
	l = rstr(&r, &n);
	int hr = listed(l, n, RSA), he = listed(l, n, EC);
	if (!hr && !he) return fail(s, SSH_NOCOMMON, "the server's key is of no kind known here (it needs an RSA or an ECDSA P-256 key)");
	alg = (ec ? he : !hr) ? EC : RSA;
	guess = guess && first(l, n, alg);
	for (int i = 0; i < 2; i++) { l = rstr(&r, &n); if (!listed(l, n, CHACHA)) return fail(s, SSH_NOCOMMON, "the server has no " CHACHA " cipher"); }
	for (int i = 0; i < 2; i++) rstr(&r, &n);
	for (int i = 0; i < 2; i++) { l = rstr(&r, &n); if (!listed(l, n, "none")) return fail(s, SSH_NOCOMMON, "the server wants compression"); }
	for (int i = 0; i < 2; i++) rstr(&r, &n);
	if (r8(&r) && !guess) skip = 1;                 /* its guess of the first packet was wrong */
	if (r.bad) return fail(s, SSH_PROTO, "a broken key exchange");

	s->rnd(s->ctx, x, 32);
	if (br_ec_c25519_m15.mulgen(q, x, 32, BR_EC_curve25519) != 32) return fail(s, SSH_PROTO, "no key made");
	begin(s, ECDH_INIT);
	pstr(s, q, 32);
	if ((t = flush(s, 8)) != 0) return t;
	if (skip && (t = next(s, 1)) < 0) return t;
	if ((t = next(s, 1)) != ECDH_REPLY) return t < 0 ? t : fail(s, SSH_PROTO, "no answer to the key exchange");
	r = body(s);
	const uint8_t *ks = rstr(&r, &kn), *qs = rstr(&r, &qn), *sg = rstr(&r, &sn);
	if (r.bad || qn != 32) return fail(s, SSH_PROTO, "a broken key exchange");
	memcpy(k, qs, 32);
	br_ec_c25519_m15.mul(k, 32, x, 32, BR_EC_curve25519);
	for (int i = 0; i < 32; i++) z |= k[i];
	if (!z) return fail(s, SSH_PROTO, "a broken key exchange");
	hstr(&h, ks, kn);
	hstr(&h, q, 32);
	hstr(&h, qs, 32);
	hmp(&h, k, 32);
	br_sha256_out(&h, H);
	if (!signed_by(alg, ks, kn, sg, sn, H)) return fail(s, SSH_KEY, "the server did not prove its key: this may be another server");
	br_sha256_init(&h);
	br_sha256_update(&h, ks, kn);
	br_sha256_out(&h, q);
	if (!s->have_sid) {
		if (s->hostkey(s->ctx, alg, q)) return fail(s, SSH_KEY, "the server's key is not accepted");
		memcpy(s->hk, q, 32);
		memcpy(s->sid, H, 32);
	} else if (memcmp(s->hk, q, 32)) return fail(s, SSH_KEY, "the server's key changed in the middle");
	begin(s, NEWKEYS);
	if ((t = flush(s, 8)) != 0) return t;
	derive(s->ktx, k, H, 'C', s->sid);
	s->enc_tx = 1;
	if (s->strict) s->sseq = 0;
	if ((t = next(s, 1)) != NEWKEYS) return t < 0 ? t : fail(s, SSH_PROTO, "no new keys");
	derive(s->krx, k, H, 'D', s->sid);
	s->enc_rx = 1;
	if (s->strict) s->rseq = 0;
	s->have_sid = 1;
	s->in_kex = 0;
	memset(x, 0, sizeof x);
	memset(k, 0, sizeof k);
	return 0;
}
int ssh_start(struct ssh *s)
{
	int r;
	s->rn = s->used = s->want = 0;
	s->code = -1;
	if (s->send(s->ctx, VC "\r\n", strlen(VC) + 2)) return fail(s, SSH_LOST, "the connection is lost");
	for (int lines = 0; lines < 50; lines++) {      /* words may come before its version */
		uint8_t *e;
		while (!(e = memchr(s->rx + s->used, '\n', s->rn - s->used))) {
			if (s->rn - s->used > 1000) return fail(s, SSH_PROTO, "this is not an SSH server");
			if ((r = pull(s)) != 0) return r;
		}
		char *l = (char *)s->rx + s->used;
		size_t n = (size_t)((char *)e - l);
		s->used += n + 1;
		if (n && l[n - 1] == '\r') n--;
		if (n < 8 || memcmp(l, "SSH-", 4)) continue;
		if (n >= sizeof s->vs || (memcmp(l, "SSH-2.0-", 8) && (n < 9 || memcmp(l, "SSH-1.99-", 9)))) return fail(s, SSH_PROTO, "the server speaks another version of SSH");
		memcpy(s->vs, l, n);
		s->vs[n] = 0;
		clean(s->server, sizeof s->server, (uint8_t *)l + (l[4] == '1' ? 9 : 8), n - (l[4] == '1' ? 9 : 8));
		return kex(s, 0);
	}
	return fail(s, SSH_PROTO, "this is not an SSH server");
}

/* ---------------------------------------------------------------- the name and the password */
static int auth_next(struct ssh *s)             /* the banner shown on the way */
{
	for (;;) {
		int t = next(s, 1);
		if (t != AUTH_BANNER) return t;
		struct rd r = body(s);
		size_t n;
		char w[600];
		const uint8_t *p = rstr(&r, &n);
		clean(w, sizeof w, p, n);
		s->say(s->ctx, w, strlen(w));
	}
}
static void auth_as(struct ssh *s, const char *user, const char *way) { begin(s, AUTH_REQUEST); pz(s, user); pz(s, "ssh-connection"); pz(s, way); }
static int by_questions(struct ssh *s, const char *user)        /* keyboard-interactive (RFC 4256) */
{
	int t;
	auth_as(s, user, "keyboard-interactive");
	pz(s, ""); pz(s, "");
	if ((t = flush(s, 64)) != 0) return t;
	while ((t = auth_next(s)) == AUTH_60) {
		struct rd r = body(s);
		char w[200], a[8][128];
		size_t n;
		for (int i = 0; i < 3; i++) {           /* the name, the instruction, the language */
			const uint8_t *p = rstr(&r, &n);
			clean(w, sizeof w - 1, p, n);
			if (i < 2 && w[0]) { strcat(w, "\n"); s->say(s->ctx, w, strlen(w)); }
		}
		uint32_t q = r32(&r);
		if (r.bad || q > 8) return fail(s, SSH_PROTO, "too many questions");
		for (uint32_t i = 0; i < q; i++) {
			const uint8_t *p = rstr(&r, &n);
			clean(w, sizeof w, p, n);
			int echo = r8(&r);
			if (r.bad) return fail(s, SSH_PROTO, "a broken question");
			if (s->ask(s->ctx, w, a[i], sizeof a[i], echo) < 0) return fail(s, SSH_DENIED, "no password given");
		}
		begin(s, AUTH_61);
		p32(s, q);
		for (uint32_t i = 0; i < q; i++) pz(s, a[i]);
		t = flush(s, 64);
		memset(a, 0, sizeof a);
		if (t) return t;
	}
	return t;
}
int ssh_login(struct ssh *s, const char *user)
{
	int t, tries = 0;
	begin(s, SERVICE_REQUEST);
	pz(s, "ssh-userauth");
	if ((t = flush(s, 8)) != 0) return t;
	if ((t = next(s, 1)) != SERVICE_ACCEPT) return t < 0 ? t : fail(s, SSH_PROTO, "the server lets nobody in");
	auth_as(s, user, "none");
	if ((t = flush(s, 8)) != 0) return t;
	for (t = auth_next(s); ; ) {
		if (t < 0) return t;
		if (t == AUTH_SUCCESS) return 0;
		if (t != AUTH_FAILURE) return fail(s, SSH_PROTO, t == AUTH_60 ? "the server wants a new password: change it from another machine" : "an answer not understood");
		struct rd r = body(s);
		size_t n;
		const uint8_t *l = rstr(&r, &n);
		int pw = listed(l, n, "password"), kbd = listed(l, n, "keyboard-interactive");
		if (!pw && !kbd) return fail(s, SSH_DENIED, "the server takes no passwords, only keys");
		if (tries && !r8(&r)) {
			if (tries == 3) return fail(s, SSH_DENIED, "permission denied");
			s->say(s->ctx, "Permission denied, please try again.\n", 37);
		}
		tries++;
		if (pw) {
			char b[128];
			if (s->ask(s->ctx, "", b, sizeof b, 0) < 0) return fail(s, SSH_DENIED, "no password given");
			auth_as(s, user, "password");
			p8(s, 0);
			pz(s, b);
			memset(b, 0, sizeof b);
			t = flush(s, 64);
			memset(s->tx, 0, sizeof s->tx);
			if (t) return t;
			t = auth_next(s);
		} else t = by_questions(s, user);
	}
}

/* ---------------------------------------------------------------- the session */
static int handle(struct ssh *s, int t)         /* a packet of the channel */
{
	struct rd r = body(s);
	size_t n;
	int k;
	r32(&r);                                        /* our number of the channel: there is one */
	switch (t) {
	case CH_WINDOW: s->rwin += r32(&r); break;
	case CH_DATA: case CH_EXTENDED: {
		uint32_t kind = t == CH_EXTENDED ? r32(&r) : 0;
		const uint8_t *p = rstr(&r, &n);
		if (n > s->lwin) return fail(s, SSH_PROTO, "more than was asked for");
		s->lwin -= (uint32_t)n;
		if (!r.bad && n) s->data(s->ctx, kind == 1, p, n);
		if (s->lwin <= LWIN / 2 && !s->sent_close) {
			begin(s, CH_WINDOW);
			p32(s, s->peer);
			p32(s, LWIN - s->lwin);
			s->lwin = LWIN;
			if ((k = flush(s, 8)) != 0) return k;
		}
		break;
	}
	case CH_EOF: s->eof = 1; break;
	case CH_CLOSE:
		s->eof = s->done = 1;
		if (!s->sent_close) { s->sent_close = 1; begin(s, CH_CLOSE); p32(s, s->peer); return flush(s, 8); }
		break;
	case CH_REQUEST: {
		const uint8_t *p = rstr(&r, &n);
		int reply = r8(&r);
		if (is(p, n, "exit-status")) s->code = (int)(r32(&r) & 255);
		else if (is(p, n, "exit-signal")) {
			p = rstr(&r, &n);
			clean(s->err, 20, p, n);
			snprintf(s->err + strlen(s->err), 40, ": the command was stopped");
		}
		if (reply) { begin(s, CH_FAIL); p32(s, s->peer); return flush(s, 8); }
		break;
	}
	case CH_SUCCESS: s->reply = 1; break;
	case CH_FAIL: s->reply = 2; break;
	case CH_OPEN:                                   /* the server opens nothing here */
		r = body(s);
		rstr(&r, &n);
		k = (int)r32(&r);
		begin(s, CH_FAILURE); p32(s, (uint32_t)k); p32(s, 1); pz(s, ""); pz(s, "");
		return flush(s, 8);
	default:
		begin(s, UNIMPLEMENTED);
		p32(s, s->rseq - 1);
		return flush(s, 8);
	}
	return r.bad ? fail(s, SSH_PROTO, "a broken packet") : 0;
}
static int request(struct ssh *s, const char *what, int reply) { begin(s, CH_REQUEST); p32(s, s->peer); pz(s, what); p8(s, reply); return 0; }
static int wait_reply(struct ssh *s)            /* 1 granted, 0 refused */
{
	int t = flush(s, 8);
	s->reply = 0;
	while (!t && !s->reply && !s->done) {
		if ((t = next(s, 1)) < 0) return t;
		t = handle(s, t);
	}
	return t ? t : s->reply == 1;
}
static int whole(struct ssh *s)                  /* the packets that are here: 0, 1 the session is over */
{
	int t = 0;
	while (!s->done && !t && (t = next(s, 0)) != 0) { if (t < 0) break; t = handle(s, t); }
	return s->done && t >= 0 ? 1 : t;
}
int ssh_session(struct ssh *s, const char *cmd, const char *term, int cols, int rows, int erase)
{
	int t;
	size_t n;
	begin(s, CH_OPEN);
	pz(s, "session");
	p32(s, 0); p32(s, LWIN); p32(s, LMAX);
	s->lwin = LWIN;
	if ((t = flush(s, 8)) != 0) return t;
	if ((t = next(s, 1)) != CH_CONFIRM) return t < 0 ? t : fail(s, SSH_PROTO, "the server opens no session");
	struct rd r = body(s);
	r32(&r);
	s->peer = r32(&r);
	s->rwin = r32(&r);
	s->rmax = r32(&r);
	if (r.bad) return fail(s, SSH_PROTO, "a broken packet");
	s->open = 1;
	if (term) {
		uint8_t modes[6] = { 3, 0, 0, 0, (uint8_t)erase, 0 };   /* VERASE: what Backspace sends */
		request(s, "pty-req", 1);
		pz(s, term);
		p32(s, (uint32_t)cols); p32(s, (uint32_t)rows); p32(s, 0); p32(s, 0);
		pstr(s, modes, sizeof modes);
		if ((t = wait_reply(s)) < 0) return t;
		if (!t) s->say(s->ctx, "The server gives no terminal.\n", 30);
	}
	n = cmd ? strlen(cmd) : 0;
	if (n > 1400) return fail(s, SSH_PROTO, "the command is too long");
	request(s, cmd ? "exec" : "shell", 1);
	if (cmd) pstr(s, cmd, n);
	if ((t = wait_reply(s)) < 0) return t;
	if (!t) return fail(s, SSH_PROTO, cmd ? "the server did not start the command" : "the server did not start the shell");
	return whole(s);                                /* its first words may have come together with its yes */
}
int ssh_pump(struct ssh *s)
{
	int t = pull(s);
	return t ? t : whole(s);
}
long ssh_write(struct ssh *s, const void *p, size_t n)
{
	if (s->sent_eof || s->done) return (long)n;
	if (n > s->rwin) n = s->rwin;
	if (n > s->rmax) n = s->rmax;
	if (n > 1024) n = 1024;
	if (!n) return 0;
	begin(s, CH_DATA);
	p32(s, s->peer);
	pstr(s, p, n);
	s->rwin -= (uint32_t)n;
	int r = flush(s, 8);
	return r ? r : (long)n;
}
int ssh_eof(struct ssh *s)
{
	if (s->sent_eof || s->done) return 0;
	s->sent_eof = 1;
	begin(s, CH_EOF);
	p32(s, s->peer);
	return flush(s, 8);
}
int ssh_size(struct ssh *s, int cols, int rows)
{
	if (s->done) return 0;
	request(s, "window-change", 0);
	p32(s, (uint32_t)cols); p32(s, (uint32_t)rows); p32(s, 0); p32(s, 0);
	return flush(s, 8);
}
void ssh_bye(struct ssh *s)
{
	begin(s, DISCONNECT);
	p32(s, 11);
	pz(s, "closed by the user"); pz(s, "");
	flush(s, 8);
}
void ssh_b64(char *o, const uint8_t *p, size_t n)
{
	static const char a[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	uint32_t v = 0;
	int b = 0;
	for (; n; n--) { v = v << 8 | *p++; b += 8; while (b >= 6) { b -= 6; *o++ = a[v >> b & 63]; } }
	if (b) *o++ = a[v << (6 - b) & 63];
	*o = 0;
}
