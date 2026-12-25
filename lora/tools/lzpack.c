/* The resources of The Lora in one file: lzpack out.dat out.h name=file ...   (cc -O2 -o build/lzpack tools/lzpack.c)
 * "LRAD", a sum of all after it (the program knows it), how many, then 24 bytes each: the name (16), where, how long unpacked; big-endian.
 * An entry: blocks of 32 KB, each {length 16 bits, data}: the LZ4 block format; length 0: 32 KB (or the rest) as they are. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define BL 32768
static uint8_t *out; static size_t n, cap;
static void put(int c) { if (n == cap) out = realloc(out, cap = cap * 2 + 65536); out[n++] = (uint8_t)c; }
static void put4(size_t at, uint32_t v) { for (int i = 0; i < 4; i++) out[at + i] = (uint8_t)(v >> (24 - i * 8)); }
static int more(int v) { return v < 15 ? 0 : 1 + (v - 15) / 255; }
static uint8_t o[BL * 4]; static int on;
static void len(int v) { for (v -= 15; v >= 255; v -= 255) o[on++] = 255; o[on++] = (uint8_t)v; }
static void seq(const uint8_t *s, int lit, int off, int m)
{
	int a = lit < 15 ? lit : 15, b = m ? (m - 4 < 15 ? m - 4 : 15) : 0; o[on++] = (uint8_t)(a << 4 | b);
	if (a == 15) len(lit);
	memcpy(o + on, s, lit); on += lit;
	if (m) { o[on++] = (uint8_t)off; o[on++] = (uint8_t)(off >> 8); if (b == 15) len(m - 4); }
}
static int head[65536], prev[BL * 2], bl[BL * 2], bo[BL * 2], cost[BL * 2 + 1], pick[BL * 2];
static int pack(const uint8_t *s, int l)     /* the cheapest path, from the end; the best match of a place, by chains */
{
	memset(head, -1, sizeof head); on = 0;
	for (int i = 0; i < l; i++) {
		bl[i] = 0; if (i + 4 > l) continue;
		uint32_t h = ((s[i] | s[i + 1] << 8 | s[i + 2] << 16 | (uint32_t)s[i + 3] << 24) * 2654435761u) >> 16; int k = 0;
		for (int j = head[h]; j >= 0 && k < 200; j = prev[j], k++) {
			int m = 0; if (s[j + bl[i]] != s[i + bl[i]] && bl[i]) continue;
			while (i + m < l && s[j + m] == s[i + m]) m++;
			if (m > bl[i] && m >= 4) { bl[i] = m; bo[i] = i - j; if (m > 600 || i + m == l) break; }
		}
		prev[i] = head[h]; head[h] = i;
	}
	cost[l] = 0;
	for (int i = l - 1; i >= 0; i--) {
		cost[i] = cost[i + 1] + 1; pick[i] = 0;
		for (int m = 4; m <= bl[i]; m = m < 40 || bl[i] - m < 2 ? m + 1 : bl[i]) { int c = cost[i + m] + 3 + (m >= 19 ? 1 + (m - 19) / 255 : 0); if (c <= cost[i]) { cost[i] = c; pick[i] = m; } }
	}
	int lit = 0, i = 0;
	while (i < l) if (pick[i]) { seq(s + i - lit, lit, bo[i], pick[i]); i += pick[i]; lit = 0; } else { lit++; i++; }
	seq(s + l - lit, lit, 0, 0); (void)more; return on;
}
static uint32_t get4(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static int frames(const char *from, const char *to)      /* -f in out: {how many, length of each, data} -> {how many, {where, how long packed} of each, data}: pieces to be unpacked one by one */
{
	FILE *f = fopen(from, "rb"); if (!f) return 1;
	fseek(f, 0, SEEK_END); long l = ftell(f); rewind(f); uint8_t *s = malloc(l + 8); if (fread(s, 1, l, f) != (size_t)l) return 1; fclose(f);
	uint32_t many = get4(s), at = 4 + many * 4; for (uint32_t i = 0; i < 4 + many * 8; i++) put(0);
	put4(0, many);
	for (uint32_t i = 0; i < many; i++) { int q = (int)get4(s + 4 + i * 4), z; if (q >= BL * 2) { fprintf(stderr, "%s: a piece of %d\n", from, q); return 1; } z = pack(s + at, q); at += q; put4(4 + i * 8, n); put4(8 + i * 8, z); for (int j = 0; j < z; j++) put(o[j]); }
	f = fopen(to, "wb"); fwrite(out, 1, n, f); fclose(f); return 0;
}
int main(int c, char **v)
{
	if (c == 4 && !strcmp(v[1], "-f")) return frames(v[2], v[3]);
	int many = c - 3; for (int i = 0; i < 12 + many * 24; i++) put(0);
	memcpy(out, "LRAD", 4); put4(8, many);
	for (int k = 0; k < many; k++) {
		char *e = strchr(v[k + 3], '='); *e = 0; FILE *f = fopen(e + 1, "rb"); if (!f) { perror(e + 1); return 1; }
		fseek(f, 0, SEEK_END); long l = ftell(f); rewind(f); uint8_t *s = malloc(l + 8); if (fread(s, 1, l, f) != (size_t)l) return 1; fclose(f);
		while (n & 511) put(0);
		size_t t = 12 + k * 24, a = n; strncpy((char *)out + t, v[k + 3], 15); put4(t + 16, a); put4(t + 20, l);
		for (long i = 0; i < l; i += BL) { int q = l - i < BL ? l - i : BL, z = pack(s + i, q); if (z >= q) { put(0); put(0); for (int j = 0; j < q; j++) put(s[i + j]); } else { put(z >> 8); put(z); for (int j = 0; j < z; j++) put(o[j]); } }
		printf("  %-10s %8ld -> %8zu\n", v[k + 3], l, n - a); free(s);
	}
	while (n & 511) put(0);
	uint32_t s = 2166136261u; for (size_t i = 8; i < n; i++) s = (s ^ out[i]) * 16777619u;
	put4(4, s); FILE *f = fopen(v[1], "wb"); fwrite(out, 1, n, f); fclose(f);
	char h[100], was[100] = ""; sprintf(h, "/* made by tools/lzpack.c */\n#define DAT_SUM 0x%08Xu\n", s); f = fopen(v[2], "r"); if (f) { size_t r = fread(was, 1, 99, f); was[r] = 0; fclose(f); }
	if (strcmp(h, was)) { f = fopen(v[2], "w"); fputs(h, f); fclose(f); }
	printf("%s %zu bytes, sum %08X\n", v[1], n, s); return 0;
}
