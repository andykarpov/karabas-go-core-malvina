/* Н1.0: what software TLS costs on Malvina's 68000 (TG68K 25 MHz = emulator --mhz 52): BearSSL's parts of a TLS
 * client timed by SYS.US, printed to SYS.DEBUG, EOT at the end. No OS: loaded by --load (ld/mvx.ld). */
#include <stdint.h>
#include <stddef.h>
#include "bearssl.h"
#include "rsakeys.h"

#ifdef HOST
/* the reference: BearSSL on the PC, MUL15 checks that both operands fit in 16 bits (run.sh) */
#include <stdio.h>
#include <time.h>
static uint32_t host_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000000u + t.tv_nsec / 1000); }
#define US host_us()
static void putc_(char c) { putchar(c); }
#else
#define REG32(a) (*(volatile uint32_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define US REG32(0xE00010)
static void putc_(char c) { REG16(0xE00018) = (uint8_t)c; }
#endif
static void puts_(const char *s) { while (*s) putc_(*s++); }
static void putd(uint32_t v) { char b[12]; int n = 0; do b[n++] = (char)('0' + v % 10); while (v /= 10); while (n) putc_(b[--n]); }

#ifndef HOST
void *memcpy(void *d, const void *s, size_t n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n)
{
	uint8_t *a = d; const uint8_t *b = s;
	if (a < b) while (n--) *a++ = *b++; else { a += n; b += n; while (n--) *--a = *--b; }
	return d;
}
void *memset(void *d, int c, size_t n) { uint8_t *a = d; while (n--) *a++ = (uint8_t)c; return d; }
int memcmp(const void *x, const void *y, size_t n) { const uint8_t *a = x, *b = y; for (; n; n--, a++, b++) if (*a != *b) return *a - *b; return 0; }
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
#endif

/* the output of every operation as a FNV-1a sum: the 68000 builds must print the PC's sums */
static void sum(const char *what, const void *p, size_t n)
{
	const uint8_t *b = p;
	uint32_t h = 2166136261u;
	while (n--) h = (h ^ *b++) * 16777619u;
	puts_("SUM "); puts_(what); puts_(" ");
	for (int i = 28; i >= 0; i -= 4) putc_("0123456789abcdef"[(h >> i) & 15]);
	puts_("\n");
}

static uint32_t t0;
static void start(void) { t0 = US; }
static uint32_t stop(const char *what)
{
	uint32_t us = US - t0;
	puts_("TIME "); puts_(what); puts_(" "); putd(us); puts_(" us\n");
	return us;
}
static void rate(const char *what, uint32_t bytes)
{
	uint32_t us = stop(what);
	puts_("RATE "); puts_(what); puts_(" "); putd(us ? (uint32_t)((uint64_t)bytes * 1000000u / 1024u / us) : 0); puts_(" KB/s\n");
}

static unsigned char buf[8192], out[8192];
static const unsigned char key32[32] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32 };
static unsigned char x[48] = { 0x5d, 0x91, 0x23, 0x44, 0x21, 0x9a, 0x0c, 0x7f, 0x18, 0x3e, 0x66, 0x02, 0xcc, 0x41, 0x99, 0x10,
                               0x77, 0x3a, 0x54, 0x81, 0x0f, 0xe2, 0x6b, 0x33, 0x29, 0x5c, 0x44, 0x18, 0xa0, 0x73, 0x11, 0x2c,
                               0x14, 0x22, 0x5e, 0x61, 0x79, 0x08, 0x31, 0x52, 0x6d, 0x0a, 0x19, 0x48, 0x2b, 0x63, 0x05, 0x3f };

static void ecdh(const char *name, const br_ec_impl *ec, int curve)
{
	unsigned char pub[133], pt[133];
	size_t xlen = curve == BR_EC_secp384r1 ? 48 : 32;
	char n1[40], n2[40];
	size_t k = 0; for (const char *p = name; *p; p++) n1[k] = n2[k] = *p, k++;
	memcpy(n1 + k, " mulgen", 8); memcpy(n2 + k, " mul", 5);
	start();
	size_t pl = ec->mulgen(pub, x, xlen, curve);
	stop(n1);
	sum(n1, pub, pl);
	memcpy(pt, pub, pl);
	start();
	uint32_t ok = ec->mul(pt, pl, x, xlen, curve);
	stop(n2);
	sum(n2, pt, pl);
	if (!ok) puts_("WRONG ecdh\n");
}

static void ecdsa(const char *name, int curve, const br_hash_class *h, size_t hl)
{
	unsigned char hash[48], sig[132];
	size_t xl = curve == BR_EC_secp384r1 ? 48 : 32;
	br_ec_private_key sk = { curve, x, xl };
	unsigned char pubb[133];
	br_ec_public_key pk = { curve, pubb, 0 };
	pk.qlen = br_ec_all_m15.mulgen(pubb, x, xl, curve);
	memset(hash, 0x42, sizeof hash);
	char n1[40], n2[40];
	size_t k = 0; for (const char *p = name; *p; p++) n1[k] = n2[k] = *p, k++;
	memcpy(n1 + k, " sign", 6); memcpy(n2 + k, " verify", 8);
	start();
	size_t sl = br_ecdsa_i15_sign_raw(&br_ec_all_m15, h, hash, &sk, sig);
	stop(n1);
	sum(n1, sig, sl);
	start();
	uint32_t ok = br_ecdsa_i15_vrfy_raw(&br_ec_all_m15, hash, hl, &pk, sig, sl);
	stop(n2);
	if (!ok) puts_("WRONG ecdsa verify\n");
}

static void rsa(const char *name, const unsigned char *n, size_t nlen)
{
	static const unsigned char e[3] = { 1, 0, 1 };
	br_rsa_public_key pk = { (unsigned char *)n, nlen, (unsigned char *)e, 3 };
	memset(buf, 0x37, nlen);
	buf[0] = 0;
	start();
	uint32_t ok = br_rsa_i15_public(buf, nlen, &pk);
	stop(name);
	sum(name, buf, nlen);
	if (!ok) puts_("WRONG rsa\n");
}

static void hashes(void)
{
	br_sha256_context c;
	unsigned char d[64];
	start(); br_sha256_init(&c); br_sha256_update(&c, buf, sizeof buf); br_sha256_out(&c, d); rate("sha256", sizeof buf); sum("sha256", d, 32);
	br_sha384_context c3;
	start(); br_sha384_init(&c3); br_sha384_update(&c3, buf, sizeof buf); br_sha384_out(&c3, d); rate("sha384", sizeof buf); sum("sha384", d, 48);
}

static void ciphers(void)
{
	unsigned char iv[12] = { 0 }, tag[16];
	start(); br_chacha20_ct_run(key32, iv, 1, buf, sizeof buf); rate("chacha20_ct", sizeof buf); sum("chacha20_ct", buf, sizeof buf);
	start(); br_poly1305_ctmul_run(key32, iv, buf, sizeof buf, 0, 0, tag, br_chacha20_ct_run, 1); rate("chacha20+poly1305_ctmul", sizeof buf); sum("chacha20+poly1305_ctmul", buf, sizeof buf); sum("tag_ctmul", tag, 16);
	start(); br_poly1305_ctmul32_run(key32, iv, buf, sizeof buf, 0, 0, tag, br_chacha20_ct_run, 1); rate("chacha20+poly1305_ctmul32", sizeof buf); sum("chacha20+poly1305_ctmul32", buf, sizeof buf); sum("tag_ctmul32", tag, 16);
	start(); br_poly1305_i15_run(key32, iv, buf, sizeof buf, 0, 0, tag, br_chacha20_ct_run, 1); rate("chacha20+poly1305_i15", sizeof buf); sum("chacha20+poly1305_i15", buf, sizeof buf); sum("tag_i15", tag, 16);
	br_aes_small_ctr_keys as;
	br_aes_small_ctr_init(&as, key32, 16);
	start(); br_aes_small_ctr_run(&as, iv, 1, buf, sizeof buf); rate("aes128_small_ctr", sizeof buf); sum("aes128_small_ctr", buf, sizeof buf);
	br_aes_ct_ctr_keys ac;
	br_aes_ct_ctr_init(&ac, key32, 16);
	start(); br_aes_ct_ctr_run(&ac, iv, 1, buf, sizeof buf); rate("aes128_ct_ctr", sizeof buf); sum("aes128_ct_ctr", buf, sizeof buf);
	br_aes_big_ctr_keys ab;
	br_aes_big_ctr_init(&ab, key32, 16);
	start(); br_aes_big_ctr_run(&ab, iv, 1, buf, sizeof buf); rate("aes128_big_ctr", sizeof buf); sum("aes128_big_ctr", buf, sizeof buf);
	unsigned char y[16] = { 0 };
	start(); br_ghash_ctmul(y, key32, buf, sizeof buf); rate("ghash_ctmul", sizeof buf); sum("ghash_ctmul", y, 16);
	start(); br_ghash_ctmul32(y, key32, buf, sizeof buf); rate("ghash_ctmul32", sizeof buf); sum("ghash_ctmul32", y, 16);
	(void)out;
}

int main(void)
{
	puts_("TLSBENCH START\n");
	for (unsigned i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 7 + 3);
#ifdef QUICK
	/* the short set for the TG68K netlist (tg68k_mvx.cpp): one of each kind of work */
	{
		br_sha256_context c;
		unsigned char d[32], iv[12] = { 0 }, tag[16];
		start(); br_sha256_init(&c); br_sha256_update(&c, buf, 2048); br_sha256_out(&c, d); rate("sha256", 2048); sum("sha256", d, 32);
		start(); br_poly1305_ctmul32_run(key32, iv, buf, 2048, 0, 0, tag, br_chacha20_ct_run, 1); rate("chacha20+poly1305_ctmul32", 2048); sum("tag_ctmul32", tag, 16);
		br_aes_big_ctr_keys ab;
		br_aes_big_ctr_init(&ab, key32, 16);
		start(); br_aes_big_ctr_run(&ab, iv, 1, buf, 2048); rate("aes128_big_ctr", 2048); sum("aes128_big_ctr", buf, 2048);
	}
	ecdh("x25519_m15", &br_ec_c25519_m15, BR_EC_curve25519);
	rsa("rsa2048_public", N2048, sizeof N2048);
	puts_("TLSBENCH END\n");
	putc_(4);
	for (;;) ;
#endif
	hashes();
	ciphers();
	ecdh("x25519_m15", &br_ec_c25519_m15, BR_EC_curve25519);
	ecdh("p256_m15", &br_ec_p256_m15, BR_EC_secp256r1);
	ecdh("p384_m15(prime_i15)", &br_ec_prime_i15, BR_EC_secp384r1);
	ecdsa("ecdsa_p256", BR_EC_secp256r1, &br_sha256_vtable, 32);
	ecdsa("ecdsa_p384", BR_EC_secp384r1, &br_sha384_vtable, 48);
	rsa("rsa2048_public", N2048, sizeof N2048);
	rsa("rsa4096_public", N4096, sizeof N4096);
	puts_("TLSBENCH END\n");
#ifdef HOST
	return 0;
#else
	putc_(4);
	for (;;) ;
#endif
}

#ifndef HOST
__asm__(".section .text.start,\"ax\"\n\t.globl _start\n_start:\n\tmove.l #0x3FFFF0,%sp\n\tjsr main\n\t.text\n");
#endif
