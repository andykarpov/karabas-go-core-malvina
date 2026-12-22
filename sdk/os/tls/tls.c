/* Malvina OS tls (Н1.3, user 2026-12-12): a TLS 1.2 client of BearSSL over a connected TCP socket of lib net.
 *
 * A library of the OS pack (tls.lib, id 15), no writable data: everything of a connection is in its handle, allocated
 * from the calling process's heap (libc malloc), so a killed program leaves nothing. The engine runs in the caller's
 * task; the socket is read and written with dos (mv_read / mv_write / mv_poll).
 *  - Roots: /disk/System/Certs/roots.ta (tools/mkta.py: subject + key of each, nothing to decode here) and every *.pem
 *    in that folder (decoded at each handshake); loaded for the handshake only (renegotiation is refused).
 *  - Time: mv_clock; earlier than the roots file was built = the clock is not set: mv_net_time (the module's SNTP).
 *  - Keys: the engine's HMAC-DRBG is seeded with mv_entropy (every interrupt's time), the time and
 *    /disk/System/random.seed, which is written anew at once (a boot never starts from the same state).
 *  - The handshake waits (a non-blocking socket too); a break (MV_SIG_BREAK) ends it with MV_EINTR, the signal kept
 *    for the program. Reads of a non-blocking socket give MV_EAGAIN; writes are sent before they return. */
#include <stdlib.h>
#include <string.h>
#include "bearssl.h"
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "tls.h"

#define ROOTS "/disk/System/Certs/roots.ta"
#define CERTS "/disk/System/Certs"
#define SEED "/disk/System/random.seed"

struct xw {                             /* the X.509 engine the SSL engine sees: minimal, or (NOVERIFY) any key */
	const br_x509_class *vtable;
	struct mv_tls *t;
	int chain;                      /* a chain came (not a resumed session) */
	int first, ok;                  /* the first certificate (the server's): decoded, hashed (OS-API 98); NOVERIFY: its key */
	br_x509_decoder_context dc;
	br_sha256_context hc;
};

struct mv_tls {
	br_ssl_client_context sc;
	br_x509_minimal_context xc;
	struct xw xw;
	unsigned char *iobuf;
	int32_t fd;
	uint32_t flags, reason;
	int32_t sockerr;
	unsigned char peer[32];         /* OS-API 98: the server's certificate's SHA-256 (zeros: none came, a resumed session) */
	int64_t peer_until;             /* its notAfter (0: unknown) */
	int hs;                         /* in the handshake: waits, breaks */
	int64_t time;
	uint32_t time_from_net, hs_ms, resumed;
	br_x509_trust_anchor *ta;       /* roots (the handshake only) */
	size_t nta;
	unsigned char *tafile;          /* roots.ta */
	unsigned char *pem;             /* the subjects and keys of *.pem roots, one block */
	size_t pem_n, pem_cap;
};

/* ---------------------------------------------------------------- files */
static unsigned char *slurp(const char *path, size_t *len, size_t max)
{
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) return 0;
	struct mv_stat st = { sizeof st };
	unsigned char *b = 0;
	if (mv_fstat(fd, &st) == 0 && st.bytes <= max && (b = malloc(st.bytes ? (size_t)st.bytes : 1))) {
		size_t n = 0;
		while (n < st.bytes) {
			int32_t r = mv_read(fd, b + n, (uint32_t)(st.bytes - n));
			if (r <= 0) break;
			n += (size_t)r;
		}
		if (n != st.bytes) { free(b); b = 0; }
		else *len = n;
	}
	mv_close(fd);
	return b;
}

/* ---------------------------------------------------------------- roots */
static unsigned be16(const unsigned char *p) { return (unsigned)p[0] << 8 | p[1]; }

/* roots.ta: the anchors point into the file; built: the file's time. 0 or MV_TLS_ROOTS */
static int load_ta(struct mv_tls *t, int64_t *built)
{
	size_t len;
	unsigned char *b = t->tafile = slurp(ROOTS, &len, 1u << 20);
	if (!b || len < 16 || memcmp(b, "MVTA", 4) || be16(b + 4) != 1) return MV_TLS_ROOTS;
	size_t n = be16(b + 6);
	*built = (int64_t)((uint64_t)be16(b + 8) << 48 | (uint64_t)be16(b + 10) << 32 | (uint64_t)be16(b + 12) << 16 | be16(b + 14));
	t->ta = calloc(n ? n : 1, sizeof *t->ta);
	if (!t->ta) return MV_TLS_ROOTS;
	size_t i = 16;
	for (size_t k = 0; k < n; k++) {
		br_x509_trust_anchor *a = &t->ta[k];
		if (i + 4 > len) return MV_TLS_ROOTS;
		size_t dl = be16(b + i);
		if (i + 2 + dl + 2 > len) return MV_TLS_ROOTS;
		a->dn.data = b + i + 2; a->dn.len = dl;
		i += 2 + dl;
		a->flags = b[i] & 1 ? BR_X509_TA_CA : 0;
		unsigned type = b[i + 1];
		i += 2;
		if (type == 1) {
			if (i + 2 > len) return MV_TLS_ROOTS;
			size_t nl = be16(b + i);
			if (i + 2 + nl + 2 > len) return MV_TLS_ROOTS;
			size_t el = be16(b + i + 2 + nl);
			if (i + 4 + nl + el > len) return MV_TLS_ROOTS;
			a->pkey.key_type = BR_KEYTYPE_RSA;
			a->pkey.key.rsa.n = b + i + 2; a->pkey.key.rsa.nlen = nl;
			a->pkey.key.rsa.e = b + i + 4 + nl; a->pkey.key.rsa.elen = el;
			i += 4 + nl + el;
		} else if (type == 2) {
			if (i + 3 > len) return MV_TLS_ROOTS;
			size_t ql = be16(b + i + 1);
			if (i + 3 + ql > len) return MV_TLS_ROOTS;
			a->pkey.key_type = BR_KEYTYPE_EC;
			a->pkey.key.ec.curve = b[i];
			a->pkey.key.ec.q = b + i + 3; a->pkey.key.ec.qlen = ql;
			i += 3 + ql;
		} else return MV_TLS_ROOTS;
	}
	if (i != len) return MV_TLS_ROOTS;
	t->nta = n;
	return 0;
}

/* *.pem in the folder: each CERTIFICATE becomes a root (a CA if it says so) */
static void pem_put(void *ctx, const void *p, size_t n)
{
	struct mv_tls *t = ctx;
	if (t->pem_n + n > t->pem_cap) {
		size_t c = t->pem_cap ? t->pem_cap * 2 : 4096;
		while (c < t->pem_n + n) c *= 2;
		unsigned char *q = realloc(t->pem, c);
		if (!q) { t->pem_cap = (size_t)-1; return; }
		t->pem = q; t->pem_cap = c;
	}
	if (t->pem_cap == (size_t)-1) return;
	memcpy(t->pem + t->pem_n, p, n);
	t->pem_n += n;
}

struct pemcert { unsigned char *der; size_t n, cap; int bad; };
static void der_put(void *ctx, const void *p, size_t n)
{
	struct pemcert *c = ctx;
	if (c->bad) return;
	if (c->n + n > c->cap) {
		size_t cap = c->cap ? c->cap * 2 : 2048;
		while (cap < c->n + n) cap *= 2;
		unsigned char *q = realloc(c->der, cap);
		if (!q) { c->bad = 1; return; }
		c->der = q; c->cap = cap;
	}
	memcpy(c->der + c->n, p, n);
	c->n += n;
}
static void dn_put(void *ctx, const void *p, size_t n) { pem_put(ctx, p, n); }

/* one decoded certificate -> a record in t->pem: u32 dn_len, dn, u32 flags, br_x509_pkey as bytes */
static void add_cert(struct mv_tls *t, const unsigned char *der, size_t n)
{
	br_x509_decoder_context *dc = malloc(sizeof *dc);
	if (!dc) return;
	size_t at = t->pem_n;
	uint32_t z = 0;
	pem_put(t, &z, 4);
	br_x509_decoder_init(dc, dn_put, t);
	br_x509_decoder_push(dc, der, n);
	const br_x509_pkey *k = br_x509_decoder_get_pkey(dc);
	if (!k || br_x509_decoder_last_error(dc) || t->pem_cap == (size_t)-1) { t->pem_n = at; free(dc); return; }
	uint32_t dl = (uint32_t)(t->pem_n - at - 4);
	memcpy(t->pem + at, &dl, 4);
	uint32_t fl = br_x509_decoder_isCA(dc) ? BR_X509_TA_CA : 0;
	pem_put(t, &fl, 4);
	pem_put(t, &k->key_type, 1);
	if (k->key_type == BR_KEYTYPE_RSA) {
		uint32_t a = (uint32_t)k->key.rsa.nlen, b = (uint32_t)k->key.rsa.elen;
		pem_put(t, &a, 4); pem_put(t, k->key.rsa.n, a);
		pem_put(t, &b, 4); pem_put(t, k->key.rsa.e, b);
	} else {
		uint32_t c = (uint32_t)k->key.ec.curve, a = (uint32_t)k->key.ec.qlen;
		pem_put(t, &c, 4); pem_put(t, &a, 4); pem_put(t, k->key.ec.q, a);
	}
	if (t->pem_cap == (size_t)-1) t->pem_n = at;
	free(dc);
}

static void load_pem_file(struct mv_tls *t, const char *path)
{
	size_t len;
	unsigned char *b = slurp(path, &len, 1u << 18);
	if (!b) return;
	br_pem_decoder_context *pc = malloc(sizeof *pc);
	struct pemcert c = { 0, 0, 0, 0 };
	int in = 0, cert = 0;
	if (pc) {
		br_pem_decoder_init(pc);
		size_t i = 0;
		while (i < len) {
			size_t k = br_pem_decoder_push(pc, b + i, len - i);
			i += k;
			switch (br_pem_decoder_event(pc)) {
			case BR_PEM_BEGIN_OBJ:
				cert = !strcmp(br_pem_decoder_name(pc), "CERTIFICATE");
				c.n = 0; c.bad = 0; in = 1;
				br_pem_decoder_setdest(pc, cert ? der_put : 0, &c);
				break;
			case BR_PEM_END_OBJ:
				if (in && cert && !c.bad) add_cert(t, c.der, c.n);
				in = 0;
				break;
			case BR_PEM_ERROR: i = len; break;
			default: break;
			}
		}
		free(pc);
	}
	free(c.der);
	free(b);
}

/* the anchors of *.pem appended to t->ta */
static void load_pems(struct mv_tls *t)
{
	int32_t d = mv_opendir(CERTS);
	if (d < 0) return;
	struct mv_dirent e;
	char path[sizeof CERTS + 260];
	for (;;) {
		e.size = sizeof e;
		if (mv_readdir(d, &e) < 0) break;
		size_t l = strlen(e.name);
		if (l < 5 || strcmp(e.name + l - 4, ".pem") || (e.mode & MV_S_IFMT) == MV_S_IFDIR) continue;
		memcpy(path, CERTS "/", sizeof CERTS);
		memcpy(path + sizeof CERTS, e.name, l + 1);
		load_pem_file(t, path);
	}
	mv_close(d);
	size_t n = 0;                   /* the records -> anchors */
	for (size_t i = 0; i + 4 <= t->pem_n; n++) {
		uint32_t dl; memcpy(&dl, t->pem + i, 4);
		i += 4 + dl + 4 + 1;
		unsigned char kt = t->pem[i - 1];
		uint32_t a; memcpy(&a, t->pem + i + (kt == BR_KEYTYPE_RSA ? 0 : 4), 4);
		if (kt == BR_KEYTYPE_RSA) { uint32_t b; memcpy(&b, t->pem + i + 4 + a, 4); i += 8 + a + b; }
		else i += 8 + a;
	}
	if (!n) return;
	br_x509_trust_anchor *ta = realloc(t->ta, (t->nta + n) * sizeof *ta);
	if (!ta) return;
	t->ta = ta;
	for (size_t i = 0; i + 4 <= t->pem_n; ) {
		br_x509_trust_anchor *a = &t->ta[t->nta++];
		uint32_t dl; memcpy(&dl, t->pem + i, 4);
		a->dn.data = t->pem + i + 4; a->dn.len = dl;
		i += 4 + dl;
		uint32_t fl; memcpy(&fl, t->pem + i, 4);
		a->flags = fl;
		unsigned char kt = t->pem[i + 4];
		i += 5;
		a->pkey.key_type = kt;
		if (kt == BR_KEYTYPE_RSA) {
			uint32_t nl, el;
			memcpy(&nl, t->pem + i, 4); a->pkey.key.rsa.n = t->pem + i + 4; a->pkey.key.rsa.nlen = nl;
			memcpy(&el, t->pem + i + 4 + nl, 4); a->pkey.key.rsa.e = t->pem + i + 8 + nl; a->pkey.key.rsa.elen = el;
			i += 8 + nl + el;
		} else {
			uint32_t c, ql;
			memcpy(&c, t->pem + i, 4); memcpy(&ql, t->pem + i + 4, 4);
			a->pkey.key.ec.curve = (int)c; a->pkey.key.ec.q = t->pem + i + 8; a->pkey.key.ec.qlen = ql;
			i += 8 + ql;
		}
	}
}

static void roots_free(struct mv_tls *t)
{
	free(t->ta); t->ta = 0; t->nta = 0;
	free(t->tafile); t->tafile = 0;
	free(t->pem); t->pem = 0; t->pem_n = t->pem_cap = 0;
}

/* ---------------------------------------------------------------- the X.509 wrapper */
static void xw_start_chain(const br_x509_class **ctx, const char *name)
{
	struct xw *w = (struct xw *)ctx;
	w->chain = 1;
	w->first = 1;
	w->ok = 0;
	if (!(w->t->flags & MV_TLS_NOVERIFY)) w->t->xc.vtable->start_chain(&w->t->xc.vtable, name);
}
static void xw_start_cert(const br_x509_class **ctx, uint32_t length)
{
	struct xw *w = (struct xw *)ctx;
	if (w->first) { br_x509_decoder_init(&w->dc, 0, 0); br_sha256_init(&w->hc); }
	if (!(w->t->flags & MV_TLS_NOVERIFY)) w->t->xc.vtable->start_cert(&w->t->xc.vtable, length);
}
static void xw_append(const br_x509_class **ctx, const unsigned char *buf, size_t len)
{
	struct xw *w = (struct xw *)ctx;
	if (w->first) { br_x509_decoder_push(&w->dc, buf, len); br_sha256_update(&w->hc, buf, len); }
	if (!(w->t->flags & MV_TLS_NOVERIFY)) w->t->xc.vtable->append(&w->t->xc.vtable, buf, len);
}
static void xw_end_cert(const br_x509_class **ctx)
{
	struct xw *w = (struct xw *)ctx;
	if (w->first) {
		w->ok = br_x509_decoder_get_pkey(&w->dc) && !br_x509_decoder_last_error(&w->dc);
		br_sha256_out(&w->hc, w->t->peer);
		if (w->ok) w->t->peer_until = ((int64_t)w->dc.notafter_days - 719528) * 86400 + w->dc.notafter_seconds;  /* days from 0000-01-01 */
		w->first = 0;
	}
	if (!(w->t->flags & MV_TLS_NOVERIFY)) w->t->xc.vtable->end_cert(&w->t->xc.vtable);
}
static unsigned xw_end_chain(const br_x509_class **ctx)
{
	struct xw *w = (struct xw *)ctx;
	if (w->t->flags & MV_TLS_NOVERIFY) return w->ok ? 0 : BR_ERR_X509_INVALID_VALUE;
	return w->t->xc.vtable->end_chain(&w->t->xc.vtable);
}
static const br_x509_pkey *xw_get_pkey(const br_x509_class *const *ctx, unsigned *usages)
{
	struct xw *w = (struct xw *)ctx;
	if (w->t->flags & MV_TLS_NOVERIFY) {
		if (usages) *usages = BR_KEYTYPE_KEYX | BR_KEYTYPE_SIGN;
		return w->ok ? br_x509_decoder_get_pkey(&w->dc) : 0;
	}
	return w->t->xc.vtable->get_pkey(&w->t->xc.vtable, usages);
}
static const br_x509_class xw_class = {
	sizeof(struct xw), xw_start_chain, xw_start_cert, xw_append, xw_end_cert, xw_end_chain, xw_get_pkey
};

/* ---------------------------------------------------------------- entropy */
static void seed(struct mv_tls *t)
{
	unsigned char b[32 + 32 + 8 + 4], h[32];
	memset(b, 0, sizeof b);
	mv_entropy(b, 32);
	size_t len;
	unsigned char *f = slurp(SEED, &len, 4096);
	if (f) { memcpy(b + 32, f, len < 32 ? len : 32); free(f); }
	uint64_t us = mv_time_us();
	memcpy(b + 64, &us, 8);
	uint32_t c = mv_entropy(h, 32);
	memcpy(b + 72, &c, 4);
	for (int i = 0; i < 32; i++) b[i] ^= h[i];
	br_ssl_engine_inject_entropy(&t->sc.eng, b, sizeof b);
	br_sha256_context s;                    /* the next seed: none of this one readable from it */
	br_sha256_init(&s);
	br_sha256_update(&s, "malvina seed", 12);
	br_sha256_update(&s, b, sizeof b);
	br_sha256_out(&s, h);
	int32_t fd = mv_open(SEED, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, h, 32); mv_close(fd); }
	memset(b, 0, sizeof b);
}

/* ---------------------------------------------------------------- the engine and the socket */
static uint32_t reason_of(int err)
{
	if (err == BR_ERR_X509_NOT_TRUSTED) return MV_TLS_UNTRUSTED;
	if (err == BR_ERR_X509_BAD_SERVER_NAME) return MV_TLS_NAME;
	if (err == BR_ERR_X509_EXPIRED) return MV_TLS_EXPIRED;
	if (err == BR_ERR_X509_TIME_UNKNOWN) return MV_TLS_CLOCK;
	if (err >= BR_ERR_X509_OK && err < 64) return MV_TLS_UNTRUSTED;   /* a bad chain (not a CA, a bad signature ...) */
	if (err >= BR_ERR_RECV_FATAL_ALERT && err < BR_ERR_SEND_FATAL_ALERT) return MV_TLS_ALERT;
	return MV_TLS_PROTO;
}

static int32_t fail(struct mv_tls *t, uint32_t reason)
{
	if (!t->reason) t->reason = reason;
	return MV_EPROTO;
}

/* wait until the socket can do ev; MV_EINTR on a break */
static int32_t wait_fd(struct mv_tls *t, uint16_t ev)
{
	struct mv_pollfd p = { t->fd, ev, 0 };
	int32_t r = mv_poll(&p, 1, MV_FOREVER);
	return r < 0 ? r : 0;
}

static int32_t broken(struct mv_tls *t)  /* the handshake: a break between the engine's steps */
{
	if (!t->hs || !mv_signal_check(MV_SIG_BREAK)) return 0;
	mv_signal(mv_task_self(), MV_SIG_BREAK);   /* kept for the program */
	return MV_EINTR;
}

/* run the engine until its state has a bit of want: 0; 1 = closed cleanly (close_notify); MV_E* */
static int32_t pump(struct mv_tls *t, unsigned want, int nonblock_ok)
{
	br_ssl_engine_context *e = &t->sc.eng;
	if (t->reason) return MV_EPROTO;
	for (;;) {
		unsigned st = br_ssl_engine_current_state(e);
		if (st & BR_SSL_CLOSED) {
			int err = br_ssl_engine_last_error(e);
			if (err == BR_ERR_OK) return 1;
			return fail(t, reason_of(err));
		}
		if (st & BR_SSL_SENDREC) {
			size_t n;
			unsigned char *b = br_ssl_engine_sendrec_buf(e, &n);
			int32_t w = mv_write(t->fd, b, (uint32_t)n);
			if (w == MV_EAGAIN) { int32_t r = wait_fd(t, MV_POLL_OUT); if (r < 0) return r; continue; }
			if (w <= 0) {               /* the server may have closed right after its close_notify: our answer to it */
				br_ssl_engine_sendrec_ack(e, n);   /* is dropped, and the end is still a clean one */
				if (br_ssl_engine_current_state(e) & BR_SSL_CLOSED && br_ssl_engine_last_error(e) == BR_ERR_OK) continue;
				t->sockerr = w ? w : MV_EIO;
				return fail(t, MV_TLS_IO);
			}
			br_ssl_engine_sendrec_ack(e, (size_t)w);
			continue;
		}
		if (st & want) return 0;
		if (st & BR_SSL_RECVREC) {
			size_t n;
			unsigned char *b = br_ssl_engine_recvrec_buf(e, &n);
			int32_t r = mv_read(t->fd, b, (uint32_t)n);
			if (r == MV_EAGAIN) {
				if (nonblock_ok && !t->hs) return MV_EAGAIN;
				r = wait_fd(t, MV_POLL_IN);
				if (r < 0) return r;
				continue;
			}
			if (r == MV_EINTR) return r;
			if (r == 0) return fail(t, MV_TLS_TRUNCATED);
			if (r < 0) { t->sockerr = r; return fail(t, MV_TLS_IO); }
			br_ssl_engine_recvrec_ack(e, (size_t)r);
			if ((r = broken(t)) < 0) return r;
			continue;
		}
		return fail(t, MV_TLS_PROTO);   /* nothing to do and not what was wanted */
	}
}

/* send what the engine holds */
static int32_t drain(struct mv_tls *t)
{
	br_ssl_engine_context *e = &t->sc.eng;
	while (br_ssl_engine_current_state(e) & BR_SSL_SENDREC) {
		size_t n;
		unsigned char *b = br_ssl_engine_sendrec_buf(e, &n);
		int32_t w = mv_write(t->fd, b, (uint32_t)n);
		if (w == MV_EAGAIN) { int32_t r = wait_fd(t, MV_POLL_OUT); if (r < 0) return r; continue; }
		if (w <= 0) { t->sockerr = w ? w : MV_EIO; return fail(t, MV_TLS_IO); }
		br_ssl_engine_sendrec_ack(e, (size_t)w);
	}
	return 0;
}

/* ---------------------------------------------------------------- the calls */
static const uint16_t suites[] = {
	BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256, BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
	BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
	BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384, BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
};

_Static_assert(sizeof(br_ssl_session_parameters) < sizeof(((struct mv_tls_session *)0)->data), "session");   /* + the mark */
#define SESS_NOVERIFY 0x4Eu             /* OS-API 98: data's last byte: kept with MV_TLS_KEEP (unchecked): resumed only with NOVERIFY */

mv_err_t mv_tls_open(mv_tls_t **tp, int32_t fd, const char *host, uint32_t flags, struct mv_tls_session *sess)
{
	if (!tp) return MV_EFAULT;
	*tp = 0;
	if (!host || !host[0] || strlen(host) > 63 || (flags & ~(uint32_t)(MV_TLS_MONO | MV_TLS_NOVERIFY | MV_TLS_KEEP))) return MV_EINVAL;
	if ((flags & MV_TLS_KEEP) && !(flags & MV_TLS_NOVERIFY)) return MV_EINVAL;
	struct mv_tls *t = calloc(1, sizeof *t);
	if (!t) return MV_ENOMEM;
	size_t iolen = flags & MV_TLS_MONO ? BR_SSL_BUFSIZE_MONO : BR_SSL_BUFSIZE_BIDI;
	t->iobuf = malloc(iolen);
	if (!t->iobuf) { free(t); return MV_ENOMEM; }
	t->fd = fd;
	t->flags = flags;
	*tp = t;
	uint64_t t0 = mv_time_us();
	br_ssl_engine_context *e = &t->sc.eng;

	br_ssl_client_zero(&t->sc);
	br_ssl_engine_set_versions(e, BR_TLS12, BR_TLS12);
	br_ssl_engine_set_suites(e, suites, sizeof suites / sizeof suites[0]);
	br_ssl_engine_set_default_rsavrfy(e);
	br_ssl_engine_set_default_ecdsa(e);
	br_ssl_engine_set_hash(e, br_sha256_ID, &br_sha256_vtable);
	br_ssl_engine_set_hash(e, br_sha384_ID, &br_sha384_vtable);
	br_ssl_engine_set_hash(e, br_sha512_ID, &br_sha512_vtable);
	br_ssl_engine_set_prf_sha256(e, &br_tls12_sha256_prf);
	br_ssl_engine_set_prf_sha384(e, &br_tls12_sha384_prf);
	br_ssl_engine_set_default_chapol(e);
	br_ssl_engine_set_default_aes_gcm(e);
	br_ssl_engine_add_flags(e, BR_OPT_NO_RENEGOTIATION);
	br_ssl_engine_set_buffer(e, t->iobuf, iolen, !(flags & MV_TLS_MONO));

	if (!(flags & MV_TLS_NOVERIFY)) {
		int64_t built = 0;
		if (load_ta(t, &built)) { roots_free(t); return fail(t, MV_TLS_ROOTS); }
		load_pems(t);
		int64_t now = mv_clock();
		if (now < built) {
			int64_t nt;
			if (mv_net_time(&nt) < 0 || nt < built) { roots_free(t); return fail(t, MV_TLS_CLOCK); }
			now = nt;
			t->time_from_net = 1;
		}
		t->time = now;
		br_x509_minimal_init(&t->xc, &br_sha256_vtable, t->ta, t->nta);
		br_x509_minimal_set_rsa(&t->xc, br_ssl_engine_get_rsavrfy(e));
		br_x509_minimal_set_ecdsa(&t->xc, br_ssl_engine_get_ec(e), br_ssl_engine_get_ecdsa(e));
		br_x509_minimal_set_hash(&t->xc, br_sha256_ID, &br_sha256_vtable);
		br_x509_minimal_set_hash(&t->xc, br_sha384_ID, &br_sha384_vtable);
		br_x509_minimal_set_hash(&t->xc, br_sha512_ID, &br_sha512_vtable);
		br_x509_minimal_set_time(&t->xc, (uint32_t)(now / 86400 + 719528), (uint32_t)(now % 86400));
	} else t->time = mv_clock();
	t->xw.vtable = &xw_class;
	t->xw.t = t;
	br_ssl_engine_set_x509(e, &t->xw.vtable);
	seed(t);

	int resume = 0;
	if (sess && sess->size == sizeof *sess && !strcmp(sess->host, host)
	    && (flags & MV_TLS_NOVERIFY || sess->data[sizeof sess->data - 1] != SESS_NOVERIFY)) {   /* an unchecked one never resumed checked */
		br_ssl_session_parameters p;
		memcpy(&p, sess->data, sizeof p);
		br_ssl_engine_set_session_parameters(e, &p);
		resume = 1;
	}
	if (!br_ssl_client_reset(&t->sc, host, resume)) { roots_free(t); return fail(t, reason_of(br_ssl_engine_last_error(e))); }
	t->hs = 1;
	int32_t r = pump(t, BR_SSL_SENDAPP | BR_SSL_RECVAPP, 0);
	t->hs = 0;
	t->hs_ms = (uint32_t)((mv_time_us() - t0) / 1000);
	roots_free(t);
	if (r == 1) return fail(t, MV_TLS_PROTO);   /* closed in the handshake */
	if (r < 0) return r;
	t->resumed = !t->xw.chain;
	if (sess && (flags & MV_TLS_NOVERIFY) && !(flags & MV_TLS_KEEP)) {   /* not kept: resumed later, it would skip the check */
		memset(sess, 0, sizeof *sess);
		sess->size = sizeof *sess;
	} else if (sess) {
		br_ssl_session_parameters p;
		br_ssl_engine_get_session_parameters(e, &p);
		memset(sess, 0, sizeof *sess);
		sess->size = sizeof *sess;
		memcpy(sess->host, host, strlen(host) + 1);
		memcpy(sess->data, &p, sizeof p);
		if (flags & MV_TLS_NOVERIFY) sess->data[sizeof sess->data - 1] = SESS_NOVERIFY;
	}
	return 0;
}

int32_t mv_tls_read(mv_tls_t *t, void *buf, uint32_t n)
{
	if (!t) return MV_EBADF;
	if (!n) return 0;
	int32_t r = pump(t, BR_SSL_RECVAPP, 1);
	if (r == 1) return 0;
	if (r < 0) return r;
	size_t k;
	unsigned char *b = br_ssl_engine_recvapp_buf(&t->sc.eng, &k);
	if (k > n) k = n;
	memcpy(buf, b, k);
	br_ssl_engine_recvapp_ack(&t->sc.eng, k);
	return (int32_t)k;
}

int32_t mv_tls_write(mv_tls_t *t, const void *buf, uint32_t n)
{
	if (!t) return MV_EBADF;
	const unsigned char *p = buf;
	uint32_t done = 0;
	while (done < n) {
		int32_t r = pump(t, BR_SSL_SENDAPP, 0);
		if (r == 1) return done ? (int32_t)done : MV_EPIPE;
		if (r < 0) return done ? (int32_t)done : r;
		size_t k;
		unsigned char *b = br_ssl_engine_sendapp_buf(&t->sc.eng, &k);
		if (k > n - done) k = n - done;
		memcpy(b, p + done, k);
		br_ssl_engine_sendapp_ack(&t->sc.eng, k);
		done += (uint32_t)k;
	}
	br_ssl_engine_flush(&t->sc.eng, 0);
	int32_t r = drain(t);
	return r < 0 && !done ? r : (int32_t)done;
}

int32_t mv_tls_pending(mv_tls_t *t)
{
	if (!t) return MV_EBADF;
	if (!(br_ssl_engine_current_state(&t->sc.eng) & BR_SSL_RECVAPP)) return 0;
	size_t k;
	br_ssl_engine_recvapp_buf(&t->sc.eng, &k);
	return (int32_t)k;
}

mv_err_t mv_tls_close(mv_tls_t *t)
{
	if (!t) return MV_EBADF;
	if (!t->reason && !(br_ssl_engine_current_state(&t->sc.eng) & BR_SSL_CLOSED)) {
		br_ssl_engine_close(&t->sc.eng);
		drain(t);                       /* close_notify; the server's answer is not waited for */
	}
	roots_free(t);
	memset(t->iobuf, 0, t->flags & MV_TLS_MONO ? BR_SSL_BUFSIZE_MONO : BR_SSL_BUFSIZE_BIDI);
	free(t->iobuf);
	memset(t, 0, sizeof *t);
	free(t);
	return 0;
}

mv_err_t mv_tls_info(mv_tls_t *t, struct mv_tls_info *i)
{
	if (!t) return MV_EBADF;
	if (!i || i->size < 8) return MV_EINVAL;
	struct mv_tls_info c;
	memset(&c, 0, sizeof c);
	c.reason = t->reason;
	c.bearssl = br_ssl_engine_last_error(&t->sc.eng);
	c.sockerr = t->sockerr;
	c.version = br_ssl_engine_get_version(&t->sc.eng);
	c.suite = t->sc.eng.session.cipher_suite;
	c.flags = t->flags;
	c.resumed = t->resumed;
	c.handshake_ms = t->hs_ms;
	c.time = t->time;
	c.time_from_net = t->time_from_net;
	memcpy(c.peer, t->peer, sizeof c.peer);
	c.peer_until = t->peer_until;
	uint32_t n = i->size < sizeof c ? i->size : sizeof c;
	c.size = n;
	memcpy(i, &c, n);
	return 0;
}
