/* Н1.0: the size of a TLS client of BearSSL on the 68000 (run.sh: size of the linked program, sizeof of contexts).
 * FULL: br_ssl_client_init_full (every suite, every algorithm); otherwise the profile we would offer:
 * TLS 1.2, ECDHE (x25519, P-256) with RSA or ECDSA, ChaCha20-Poly1305 and AES-128-GCM, X.509 minimal. */
#include <stddef.h>
#include "bearssl.h"

void *memcpy(void *d, const void *s, size_t n) { unsigned char *a = d; const unsigned char *b = s; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n) { unsigned char *a = d; const unsigned char *b = s; if (a < b) while (n--) *a++ = *b++; else { a += n; b += n; while (n--) *--a = *--b; } return d; }
void *memset(void *d, int c, size_t n) { unsigned char *a = d; while (n--) *a++ = (unsigned char)c; return d; }
int memcmp(const void *x, const void *y, size_t n) { const unsigned char *a = x, *b = y; for (; n; n--, a++, b++) if (*a != *b) return *a - *b; return 0; }
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }

br_ssl_client_context sc;
br_x509_minimal_context xc;
unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
const size_t sizes[4] = { sizeof sc, sizeof xc, sizeof iobuf, BR_SSL_BUFSIZE_MONO };
static const br_x509_trust_anchor ta[1];

int main(void)
{
#ifdef FULL
	br_ssl_client_init_full(&sc, &xc, ta, 1);
#else
	static const uint16_t suites[] = {
		BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256, BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
		BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
	};
	br_ssl_client_zero(&sc);
	br_ssl_engine_set_versions(&sc.eng, BR_TLS12, BR_TLS12);
	br_ssl_engine_set_suites(&sc.eng, suites, sizeof suites / sizeof suites[0]);
	br_ssl_client_set_default_rsapub(&sc);
	br_ssl_engine_set_default_rsavrfy(&sc.eng);
	br_ssl_engine_set_default_ecdsa(&sc.eng);
	br_ssl_engine_set_hash(&sc.eng, br_sha256_ID, &br_sha256_vtable);
	br_ssl_engine_set_hash(&sc.eng, br_sha384_ID, &br_sha384_vtable);
	br_ssl_engine_set_prf_sha256(&sc.eng, &br_tls12_sha256_prf);
	br_ssl_engine_set_default_chapol(&sc.eng);
	br_ssl_engine_set_default_aes_gcm(&sc.eng);
	br_x509_minimal_init(&xc, &br_sha256_vtable, ta, 1);
	br_x509_minimal_set_rsa(&xc, br_ssl_engine_get_rsavrfy(&sc.eng));
	br_x509_minimal_set_ecdsa(&xc, br_ssl_engine_get_ec(&sc.eng), br_ssl_engine_get_ecdsa(&sc.eng));
	br_x509_minimal_set_hash(&xc, br_sha256_ID, &br_sha256_vtable);
	br_x509_minimal_set_hash(&xc, br_sha384_ID, &br_sha384_vtable);
	br_ssl_engine_set_x509(&sc.eng, &xc.vtable);
#endif
	br_ssl_engine_set_buffer(&sc.eng, iobuf, sizeof iobuf, 1);
	br_ssl_client_reset(&sc, "example.org", 0);
	unsigned char *p; size_t n;
	p = br_ssl_engine_sendrec_buf(&sc.eng, &n);
	br_ssl_engine_sendrec_ack(&sc.eng, n);
	p = br_ssl_engine_recvrec_buf(&sc.eng, &n);
	br_ssl_engine_recvrec_ack(&sc.eng, n);
	p = br_ssl_engine_sendapp_buf(&sc.eng, &n);
	br_ssl_engine_sendapp_ack(&sc.eng, n);
	br_ssl_engine_flush(&sc.eng, 0);
	p = br_ssl_engine_recvapp_buf(&sc.eng, &n);
	br_ssl_engine_recvapp_ack(&sc.eng, n);
	return (int)(size_t)p + (int)sizes[0];
}
__asm__(".section .text.start,\"ax\"\n\t.globl _start\n_start:\n\tmove.l #0x3FFFF0,%sp\n\tjsr main\n\t.text\n");
