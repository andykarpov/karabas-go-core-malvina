/* О0 abitest, the vbcc half: compiled by vbcc (-gas -elf), called from gcc code (abitest.c) and
 * calling it. No header: vbcc has no target headers here, and no helper calls (/, %, double). */
struct two { long a, b; };
struct big { long a, b, c; };
struct cl { char c; long l; short s; };

extern char *tbl[4];
void *v_retp(void *p) { return (char *)p + 1; }
char *v_pick(int i) { return tbl[i]; }               /* the pointer is not in a0 at the end */
long v_add3(long a, long b, long c) { return a + b * 2 + c * 3; }
short v_sh(short a, char b) { return a - b; }
struct two v_mk(long a) { struct two t; t.a = a; t.b = a + 1; return t; }
struct big v_mkb(long a) { struct big t; t.a = a; t.b = a + 1; t.c = a + 2; return t; }
long long v_add64(long long a, long long b) { return a + b; }
long v_layout(void) { return sizeof(struct cl) * 100 + (long)&((struct cl *)0)->l * 10 + (long)&((struct cl *)0)->s; }
unsigned char v_uc(unsigned char a, signed char b) { return (unsigned char)(a + b); }

/* vbcc calls gcc */
char *g_getp(void);
long g_vsum(int n, ...);
long g_mix(char a, short b, long c, long long d);
extern long (*g_fn)(long);
long v_calls(void)
{
	long r = *g_getp();                          /* 'A' */
	r = r * 1000 + g_vsum(3, 10L, 20L, 30L);      /* 65060 */
	r = r * 10 + g_mix(1, 2, 3, 4);               /* 650601 */
	return r + g_fn(5);                            /* + 50 */
}

/* many live values: vbcc has to keep what it uses of d2-d7 / a2-a6 */
long v_heavy(long *p)
{
	long a = p[0], b = p[1], c = p[2], d = p[3], e = p[4], f = p[5], g = p[6], h = p[7];
	long *q = p + 1, *r = p + 2, *s = p + 3, *t = p + 4, *u = p + 5;
	long k;
	for (k = 0; k < 3; k++) { a += b ^ h; b += c ^ g; c += d ^ f; d += e ^ a; e += f; f += g; g += h; h += a;
		*q += *r; *r += *s; *s += *t; *t += *u; }
	return a + b + c + d + e + f + g + h + *q + *r + *s + *t + *u;
}
