/* О53 o53rip: apps/bbs/rip.c on the PC: the parser, the flood against a slow plain one, rubbish; the scenes *.rip by their sums
 * (each was looked at beside RIPterm 1.54's own screen, ripterm.py). riphost <dir of the scenes> [-u: print the sums] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rip.h"

static struct rip R;
static uint32_t mem[RIP_W * RIP_H_ / 4 + 64];
static uint8_t *pic = (uint8_t *)(mem + 32);
static char plain[4000], other[4000];
static int bad;
static void add(char *to, const char *b, size_t n) { size_t k = strlen(to); if (k + n < 3999) { memcpy(to + k, b, n); to[k + n] = 0; } }
static void text(void *c, const uint8_t *b, uint32_t n) { (void)c; add(plain, (const char *)b, n); }
static void cmd(void *c, const char *s, int n) { (void)c; add(other, s, (size_t)n); add(other, ";", 1); }
static void fresh(void) { rip_init(&R, pic); R.text = text; R.other = cmd; plain[0] = other[0] = 0; }
static void ok(const char *what, const char *g, const char *want)
{
	int good = !strcmp(g, want);
	printf("%-70s %s\n", what, good ? "ok" : "WRONG");
	if (!good) { printf("  got  %s\n  want %s\n", g, want); bad++; }
}
static void num(const char *what, long g, long want) { char a[24], b[24]; sprintf(a, "%ld", g); sprintf(b, "%ld", want); ok(what, a, b); }
static void in(const char *s) { rip_feed(&R, (const uint8_t *)s, (uint32_t)strlen(s)); }
static uint32_t sum(void) { uint32_t h = 2166136261u; for (int i = 0; i < RIP_W * RIP_H_; i++) h = (h ^ pic[i]) * 16777619u; return h; }
static int at(int x, int y) { return pic[y * RIP_W + x]; }

static uint32_t seed = 1;
static int rnd(int n) { seed = seed * 1103515245u + 12345; return (int)((seed >> 16 & 0x7FFF) % (uint32_t)n); }

static void parser(void)
{
	fresh(); in("one\r\n!|c04|X0101\r\ntwo\r\n");
	ok("a line of commands is not in the text, its end neither", plain, "one\r\ntwo\r\n");
	num("the dot of X in the colour of c", at(1, 1), 4);
	fresh(); in("a !|X0101\r\n"); ok("!| inside a line is text", plain, "a !|X0101\r\n");
	fresh(); in("!hello\r\n"); ok("! without | is text", plain, "!hello\r\n");
	fresh(); in("a\001|X0101\r\nb"); ok("Ctrl-A and | begin anywhere", plain, "ab"); num("... and draw", at(1, 1), 15);
	fresh(); in("!|X01\\\r\n01|c0\\\n2|X0202\r\nz"); num("a backslash at the end: the line goes on (CR LF)", at(1, 1), 15); num("... (LF)", at(2, 2), 2); ok("... no text of it", plain, "z");
	fresh(); for (const char *s = "!|c04|X0101\r\nq"; *s; s++) rip_feed(&R, (const uint8_t *)s, 1); ok("byte by byte: the text", plain, "q"); num("... the dot", at(1, 1), 4);
	fresh(); in("!|1Kab|1U\\|x|#\r\n"); ok("what is not drawn here is given on, | behind a backslash inside", other, "1Kab;1U\\|x;#;");
	fresh(); R.off = 1; in("!|X0101\r\n"); ok("switched off: all is text", plain, "!|X0101\r\n");
	fresh(); in("!|v0A0A1010|c05|X0000|X5050|E\r\n"); num("E clears the viewport", at(10, 10), 0);
	fresh(); in("!|v0A0A1010|c05|X0000|X5050\r\n"); num("the viewport moves the origin", at(10, 10), 5); num("... and cuts", (long)sum(), (fresh(), pic[10 * RIP_W + 10] = 5, (long)sum()));
	fresh(); in("!|v00000000|X0101\r\n"); num("no viewport: nothing drawn", at(1, 1), 0);
	fresh(); rip_seen(&R); in("!|X0101|X0303\r\n"); num("what has changed: from", R.dx0, 1); num("... to", R.dy1, 3);
	fresh(); in("!|Y01000400|m0000|TAB\r\n"); num("the place behind a text", R.x, 19 + 20); num("a text's width", rip_width(&R, "AB", 2), 39);
	fresh(); num("light grey", (long)rip_rgb(R.pal[7]), 0xAAAAAA); num("brown", (long)rip_rgb(R.pal[6]), 0xAA5500); num("yellow", (long)rip_rgb(R.pal[14]), 0xFFFF55);
}

static uint8_t ref[RIP_W * RIP_H_];
static int q[RIP_W * RIP_H_];
static void slow(int x, int y, int border)      /* on the whole screen */
{
	static uint8_t m[RIP_W * RIP_H_];
	int h = 0, t = 0;
	memcpy(ref, pic, sizeof ref);
	memset(m, 0, sizeof m);
	if (x < R.vx0 || x > R.vx1 || y < R.vy0 || y > R.vy1 || at(x, y) == border) return;
	m[q[t++] = y * RIP_W + x] = 1;
	while (h < t) {
		int i = q[h++], X = i % RIP_W, Y = i / RIP_W;
		ref[i] = R.fpat[Y & 7] >> (7 - (X & 7)) & 1 ? R.fcol : 0;
#define GO(c, k) if ((c) && !m[k] && pic[k] != border) { m[k] = 1; q[t++] = k; }
		GO(X > R.vx0, i - 1) GO(X < R.vx1, i + 1) GO(Y > R.vy0, i - RIP_W) GO(Y < R.vy1, i + RIP_W)
	}
}
static void b36(char *s, int v) { static const char d[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"; s[0] = d[v / 36 % 36]; s[1] = d[v % 36]; s[2] = 0; }
static void floods(void)
{
	int wrong = 0;
	for (int k = 0; k < 200; k++) {
		char s[60] = "!|v", c[40];
		fresh();
		seed = (uint32_t)k * 77 + 5;
		if (k % 3 == 0) { int d = 1 + rnd(4); for (int i = 0; i < RIP_W * RIP_H_; i++) pic[i] = (uint8_t)(rnd(5) < d - 1 ? 15 : rnd(15)); }
		else for (int n = rnd(100); n; n--) { strcpy(c, "!|c0F|L"); for (int j = 0; j < 4; j++) b36(c + strlen(c), rnd(j & 1 ? 350 : 640)); strcat(c, "\n"); in(c); }
		if (k % 20 == 19) for (int i = 0; i < RIP_W * RIP_H_; i++) pic[i] = i % RIP_W % 3 == 1 && i / RIP_W % 3 == 1 ? 15 : 1;     /* the stack runs over */
		int x0 = k & 1 ? rnd(300) : 0, y0 = k & 1 ? rnd(150) : 0, x1 = k & 1 ? x0 + 1 + rnd(300) : 639, y1 = k & 1 ? y0 + 1 + rnd(150) : 349;
		b36(s + 3, x0); b36(s + 5, y0); b36(s + 7, x1); b36(s + 9, y1);
		strcat(s, k & 2 ? "|S0904\n" : "|S0102\n");
		in(s);
		int x = rnd(x1 - x0 + 1), y = rnd(y1 - y0 + 1);
		slow(x0 + x, y0 + y, 15);
		strcpy(s, "!|F"); b36(s + 3, x); b36(s + 5, y); strcat(s, "0F\n");
		in(s);
		wrong += memcmp(ref, pic, sizeof ref) != 0;
	}
	num("200 floods against the slow one: wrong", wrong, 0);
}
static void rubbish(void)
{
	static const char cs[] = "wv*eEgH>cQaWmT@YXLRBCOoAVIiZPplF=Ss#1";
	static uint8_t b[6000];
	int high = 0;
	memset(mem, 0x5A, sizeof mem);
	fresh();
	for (int k = 0; k < 4000; k++) {
		int n = 0;
		seed = (uint32_t)k;
		b[n++] = '!';
		for (int c = rnd(6) + 1; c; c--) {
			b[n++] = '|';
			b[n++] = (uint8_t)cs[rnd((int)sizeof cs - 1)];
			for (int d = rnd(k % 50 ? 24 : 2400); d && n < 5900; d--) b[n++] = (uint8_t)(rnd(12) ? "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[rnd(rnd(2) ? 36 : 4)] : rnd(256));
		}
		b[n++] = '\n';
		rip_feed(&R, b, (uint32_t)n);
		if (R.dx1 >= RIP_W || R.dy1 >= RIP_H_ || (R.dx1 >= 0 && (R.dx0 < 0 || R.dy0 < 0))) high++;
		if (k % 100 == 0) { in("\r\n!|*\r\n"); rip_seen(&R); }
		plain[0] = other[0] = 0;
	}
	for (int i = 0; i < RIP_W * RIP_H_; i++) high += pic[i] > 15;
	for (int i = 0; i < 32; i++) high += mem[i] != 0x5A5A5A5A || mem[32 + RIP_W * RIP_H_ / 4 + i] != 0x5A5A5A5A;
	num("4000 lines of rubbish: dots of no colour, writes beside the picture", high, 0);
}
int main(int argc, char **argv)
{
	static const struct { const char *f; uint32_t sum; } S[] = { { "figs.rip", 0x98380f99 }, { "lines.rip", 0x70664aa8 }, { "fonts.rip", 0x99500953 } };
	if (argc < 2) return 2;
	parser();
	floods();
	rubbish();
	for (unsigned i = 0; i < sizeof S / sizeof S[0]; i++) {
		char p[400], g[20], w[20];
		static char b[20000];
		snprintf(p, sizeof p, "%s/%s", argv[1], S[i].f);
		FILE *f = fopen(p, "rb");
		size_t n = f ? fread(b, 1, sizeof b, f) : 0;
		if (f) fclose(f);
		fresh();
		rip_feed(&R, (uint8_t *)b, (uint32_t)n);
		sprintf(g, "%08x", sum());
		sprintf(w, "%08x", S[i].sum);
		if (argc > 2) printf("{ \"%s\", 0x%s },\n", S[i].f, g); else ok(S[i].f, g, w);
	}
	printf(bad ? "riphost: %d WRONG\n" : "riphost: ok\n", bad);
	return bad != 0;
}
