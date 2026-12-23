/* О53 o53rip: apps/bbs/rip.c on the PC: the parser, the flood against a slow plain one, rubbish; the scenes *.rip by their sums
 * (each was looked at beside RIPterm 1.54's own screen, ripterm.py). riphost <dir of the scenes> [-u: print the sums] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rip.h"

static struct rip R;
static uint32_t mem[RIP_W * RIP_H_ / 4 + 64];
static uint8_t *pic = (uint8_t *)(mem + 32);
static uint32_t mem2[RIP_W * RIP_H_ / 4 + 64];
static uint8_t *clip = (uint8_t *)(mem2 + 32);
static char plain[4000], other[4000];
static int bad;
static void add(char *to, const char *b, size_t n) { size_t k = strlen(to); if (k + n < 3999) { memcpy(to + k, b, n); to[k + n] = 0; } }
static void text(void *c, const uint8_t *b, uint32_t n) { (void)c; add(plain, (const char *)b, n); }
static void cmd(void *c, const char *s, int n) { (void)c; add(other, s, (size_t)n); add(other, ";", 1); }
static void fresh(void) { rip_init(&R, pic); R.text = text; R.other = cmd; R.clip = clip; plain[0] = other[0] = 0; }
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
	fresh(); in("!|1Zab|1D\\|x|#\r\n"); ok("what is not done here is given on, | behind a backslash inside", other, "1Zab;1D\\|x;#;");
	fresh(); R.off = 1; in("!|X0101\r\n"); ok("switched off: all is text", plain, "!|X0101\r\n");
	fresh(); in("!|v0A0A1010|c05|X0000|X5050|E\r\n"); num("E clears the viewport", at(10, 10), 0);
	fresh(); in("!|v0A0A1010|c05|X0000|X5050\r\n"); num("the viewport moves the origin", at(10, 10), 5); num("... and cuts", (long)sum(), (fresh(), pic[10 * RIP_W + 10] = 5, (long)sum()));
	fresh(); in("!|v00000000|X0101\r\n"); num("no viewport: nothing drawn", at(1, 1), 0);
	fresh(); rip_seen(&R); in("!|X0101|X0303\r\n"); num("what has changed: from", R.dx0, 1); num("... to", R.dy1, 3);
	fresh(); in("!|Y01000400|m0000|TAB\r\n"); num("the place behind a text", R.x, 19 + 20); num("a text's width", rip_width(&R, "AB", 2), 39);
	fresh(); num("light grey", (long)rip_rgb(R.pal[7]), 0xAAAAAA); num("brown", (long)rip_rgb(R.pal[6]), 0xAA5500); num("yellow", (long)rip_rgb(R.pal[14]), 0xFFFF55);
}

static const char *command(int i) { static char b[100]; if (i < 0) return "none"; snprintf(b, sizeof b, "%.*s", R.f[i].n, R.pool + R.f[i].at); return b; }
static void fields(void)
{
	uint32_t a, b;
	fresh(); in("!|1M000A0A1E1E1000000one^M|1M000K0K282810000002\\|3|1M000U0U0V0V0000000x\r\n");
	num("three fields", R.nf, 3); num("a corner belongs to it", rip_hit(&R, 10, 10), 0); num("... the last too", rip_hit(&R, 50, 15), 0); num("... no dot more", rip_hit(&R, 81, 80), -1);
	num("the last one is on top", rip_hit(&R, 31, 31), 2); ok("a command, | in it", command(rip_hit(&R, 60, 60)), "2|3"); num("a field without a key", rip_key(&R, 0), -1);
	a = sum(); rip_press(&R, 0, 1); num("pressed: its dots turned round", at(10, 10), 15); num("... no dot beside it", at(9, 10), 0); b = sum(); rip_press(&R, 0, 1); num("... twice is once", (long)sum(), (long)b);
	rip_press(&R, 0, 0); num("let go: as before", (long)sum(), (long)a); rip_press(&R, 2, 1); num("clk 0: nothing is turned round", (long)sum(), (long)a);
	in("!|1K\r\n"); num("K forgets them", rip_hit(&R, 10, 10), -1);
	fresh(); in("!|1B00000201DU030F080F080700000E07000000|1U2010402K1T00<>Ab<>go^M|1U5010702K2A20<>c<>dflt<>q\r\n");
	num("a button: the bevel belongs to it", rip_hit(&R, 72 - 3, 40), 0); ok("... its command", command(0), "go^M"); num("its key, small", rip_key(&R, 'a'), 0); num("... capital", rip_key(&R, 'A'), 0); num("another key", rip_key(&R, 'z'), -1);
	num("Enter: the default one", rip_key(&R, 13), 1); ok("... <> in a command", command(1), "dflt<>q");
	fresh(); in("!|1B00000001DU030F080F080700000E07000000|1U2020402K0000<>Hi<>y\r\n"); a = sum(); rip_press(&R, 0, 1); int white = 0; for (int y = 0; y < 71; y++) for (int x = 0; x < RIP_W; x++) white += at(x, y) == 15;
	num("a text above a pressed button turns round with it", white, 0); rip_press(&R, 0, 0); num("... and back", (long)sum(), (long)a);
	fresh(); for (int i = 0; i < 200; i++) in("!|1M000A0A1E1E1000000c\r\n"); num("128 fields and no more", R.nf, 128);
	static char big[2300]; fresh(); memset(big, 'x', 2100); memcpy(big, "!|1M000A0A1E1E1000000", 21); strcpy(big + 2100, "\n"); for (int i = 0; i < 20; i++) in(big); num("their commands: not beyond their place", R.npool <= RIP_POOL && R.nf < 20 && R.nf > 5, 1);
	fresh(); in("!|v0A0A1010|1M0000000505000000x\r\n"); num("a field in a viewport: on the screen", rip_hit(&R, 10, 10), 0); num("... not in the corner", rip_hit(&R, 5, 5), -1);
	fresh(); in("!|c04|X0101|1C0000HR9P0|1P00000100|*|1P00000000\r\n"); num("a reset empties the clipboard", R.cw + at(1, 1), 0);
	fresh(); in("!|c04|X0101|1C00000202|1CHR00HS0A0|1C050504040|1P0A0A00\r\n"); num("wrong corners: the clipboard stays as it was", at(11, 11), 4);
	fresh(); R.clip = 0; in("!|1C000002020|1P0A0A00\r\n"); num("no memory for a clipboard: nothing", (long)R.cw, 0);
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
	static const char cs[] = "wv*eEgH>cQaWmT@YXLRBCOoAVIiZPplF=Ss#1", c1[] = "MKTtECPWIBUUUBDGRF";
	static uint8_t b[6000];
	int high = 0;
	memset(mem, 0x5A, sizeof mem);
	memset(mem2, 0x5A, sizeof mem2);
	fresh();
	for (int k = 0; k < 4000; k++) {
		int n = 0;
		seed = (uint32_t)k;
		b[n++] = '!';
		for (int c = rnd(6) + 1; c; c--) {
			b[n++] = '|';
			b[n++] = (uint8_t)cs[rnd((int)sizeof cs - 1)];
			if (rnd(3) == 0) { b[n - 1] = '1'; b[n++] = (uint8_t)c1[rnd((int)sizeof c1 - 1)]; }
			for (int d = rnd(k % 50 ? 24 : 2400); d && n < 5900; d--) b[n++] = (uint8_t)(rnd(12) ? "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[rnd(rnd(2) ? 36 : 4)] : rnd(256));
		}
		b[n++] = '\n';
		rip_feed(&R, b, (uint32_t)n);
		if (R.dx1 >= RIP_W || R.dy1 >= RIP_H_ || (R.dx1 >= 0 && (R.dx0 < 0 || R.dy0 < 0))) high++;
		for (int i = rnd(3); i && R.nf; i--) { int p = rnd(R.nf); rip_press(&R, p, rnd(2)); high += rip_hit(&R, R.f[p].x0, R.f[p].y0) < 0 && R.f[p].x0 <= R.f[p].x1 && R.f[p].y0 <= R.f[p].y1; }
		rip_key(&R, rnd(256));
		if (k % 100 == 0) { in("\r\n!|*\r\n"); rip_seen(&R); }
		plain[0] = other[0] = 0;
	}
	for (int i = 0; i < RIP_W * RIP_H_; i++) high += pic[i] > 15;
	for (int i = 0; i < 32; i++) high += mem[i] != 0x5A5A5A5A || mem[32 + RIP_W * RIP_H_ / 4 + i] != 0x5A5A5A5A || mem2[i] != 0x5A5A5A5A || mem2[32 + RIP_W * RIP_H_ / 4 + i] != 0x5A5A5A5A;
	num("4000 lines of rubbish: dots of no colour, writes beside the picture", high, 0);
}
int main(int argc, char **argv)
{
	static const struct { const char *f; uint32_t sum; } S[] = { { "figs.rip", 0x98380f99 }, { "lines.rip", 0x70664aa8 }, { "fonts.rip", 0x99500953 },
		{ "buttons.rip", 0xc1b30c89 }, { "labels.rip", 0x633eebb6 }, { "labels2.rip", 0x98cf1087 }, { "clip.rip", 0x75c133d7 }, { "region.rip", 0x7fea3c89 } };
	if (argc < 2) return 2;
	parser();
	fields();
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
