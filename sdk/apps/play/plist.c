/* Malvina OS: the player's texts of files (Н2.3): see plist.h. */
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "plist.h"

int pl_is_url(const char *s) { return !strncasecmp(s, "http://", 7) || !strncasecmp(s, "https://", 8); }

void pl_free(struct pl_entry *e, int n)
{
	for (int k = 0; k < n; k++) { free(e[k].where); free(e[k].title); e[k].where = e[k].title = 0; }
}

static char *dup_n(const char *s, size_t n)
{
	char *d = malloc(n + 1);
	if (d) { memcpy(d, s, n); d[n] = 0; }
	return d;
}
static char *trimmed(const char *s, size_t n)    /* without spaces, tabs and a CR around */
{
	while (n && (*s == ' ' || *s == '\t')) { s++; n--; }
	while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) n--;
	return dup_n(s, n);
}
static char *resolve(const char *e, const char *base)   /* an entry against the list's place */
{
	if (pl_is_url(e) || e[0] == '/' || !base) return dup_n(e, strlen(e));
	if (!strncasecmp(e, "file://", 7)) return dup_n(e + 7, strlen(e + 7));
	size_t bl = strlen(base), el = strlen(e);
	char *d = malloc(bl + el + 1);
	if (!d) return 0;
	memcpy(d, base, bl);
	memcpy(d + bl, e, el + 1);
	for (char *p = d + bl; *p; p++) if (*p == '\\') *p = '/';   /* lists written on Windows */
	return d;
}

/* PLS: FileN=, TitleN= (N 1..max, any order) */
static int pls(const char *d, size_t n, const char *base, struct pl_entry *out, int max)
{
	int count = 0;
	for (size_t at = 0; at < n;) {
		size_t e = at;
		while (e < n && d[e] != '\n') e++;
		const char *l = d + at;
		size_t ln = e - at;
		at = e + 1;
		int file = ln > 4 && !strncasecmp(l, "File", 4), title = ln > 5 && !strncasecmp(l, "Title", 5);
		if (!file && !title) continue;
		size_t p = file ? 4 : 5;
		long k = 0;
		while (p < ln && l[p] >= '0' && l[p] <= '9') k = k * 10 + (l[p++] - '0');
		if (p >= ln || l[p] != '=' || k < 1 || k > max) continue;
		char *v = trimmed(l + p + 1, ln - p - 1);
		if (!v) continue;
		struct pl_entry *x = &out[k - 1];
		if (file) { free(x->where); x->where = v[0] ? resolve(v, base) : 0; free(v); }
		else { free(x->title); x->title = v[0] ? v : (free(v), (char *)0); }
		if (k > count) count = (int)k;
	}
	int m = 0;                                     /* the numbers without a file: dropped, the rest moved up */
	for (int k = 0; k < count; k++) {
		if (!out[k].where) { free(out[k].title); out[k].title = 0; continue; }
		if (m != k) { out[m] = out[k]; out[k].where = out[k].title = 0; }
		m++;
	}
	return m;
}

int pl_parse(const char *d, size_t n, const char *base, struct pl_entry *out, int max)
{
	memset(out, 0, sizeof *out * (size_t)max);
	if (n >= 3 && (uint8_t)d[0] == 0xEF && (uint8_t)d[1] == 0xBB && (uint8_t)d[2] == 0xBF) { d += 3; n -= 3; }   /* a BOM */
	size_t sp = 0;
	while (sp < n && (d[sp] == ' ' || d[sp] == '\r' || d[sp] == '\n' || d[sp] == '\t')) sp++;
	if (n - sp >= 10 && !strncasecmp(d + sp, "[playlist]", 10)) return pls(d, n, base, out, max);
	int count = 0;
	char *title = 0;
	for (size_t at = 0; at < n && count < max;) {   /* M3U: lines; "#EXTINF:secs,title" names the next */
		size_t e = at;
		while (e < n && d[e] != '\n') e++;
		char *l = trimmed(d + at, e - at);
		at = e + 1;
		if (!l) break;
		if (!strncasecmp(l, "#EXTINF:", 8)) {
			char *c = strchr(l, ',');
			free(title);
			title = c && c[1] ? trimmed(c + 1, strlen(c + 1)) : 0;
		} else if (l[0] && l[0] != '#') {
			out[count].where = resolve(l, base);
			out[count].title = title;
			title = 0;
			if (out[count].where) count++;
			else { free(out[count].title); out[count].title = 0; }
		}
		free(l);
	}
	free(title);
	return count;
}

/* ---------------------------------------------------------------- ID3v2 */
static size_t put_cp(char *b, size_t at, size_t bn, uint32_t c)   /* one code point as UTF-8, if it fits */
{
	char u[4];
	size_t k = c < 0x80 ? (u[0] = (char)c, 1) : c < 0x800 ? (u[0] = (char)(0xC0 | c >> 6), u[1] = (char)(0x80 | (c & 63)), 2)
	         : (u[0] = (char)(0xE0 | c >> 12), u[1] = (char)(0x80 | (c >> 6 & 63)), u[2] = (char)(0x80 | (c & 63)), 3);
	if (at + k >= bn) return at;
	memcpy(b + at, u, k);
	return at + k;
}
static uint32_t cp1251(uint8_t c)                 /* the letters (А..я, Ё, ё); else '?' */
{
	if (c >= 0xC0) return 0x410 + (c - 0xC0);
	return c == 0xA8 ? 0x401 : c == 0xB8 ? 0x451 : '?';
}
/* a text frame's value (enc, then the bytes) as UTF-8 into b from at; the new end */
static size_t id3_text(const uint8_t *p, size_t n, char *b, size_t at, size_t bn)
{
	if (!n) return at;
	uint8_t enc = p[0];
	p++; n--;
	if (enc == 1 || enc == 2) {                    /* UTF-16 (1: a BOM gives the order; 2: big-endian) */
		int be = enc == 2;
		if (enc == 1 && n >= 2) { be = p[0] == 0xFE; if ((p[0] == 0xFE && p[1] == 0xFF) || (p[0] == 0xFF && p[1] == 0xFE)) { p += 2; n -= 2; } }
		for (size_t k = 0; k + 1 < n; k += 2) {
			uint32_t c = be ? (uint32_t)p[k] << 8 | p[k + 1] : (uint32_t)p[k + 1] << 8 | p[k];
			if (!c) break;
			if (c >= 0xD800 && c < 0xE000) c = '?';  /* outside the plane: the fonts have none */
			at = put_cp(b, at, bn, c);
		}
		return at;
	}
	if (enc == 3) {                                /* UTF-8 */
		size_t k = 0;
		while (k < n && p[k]) k++;
		if (at + k >= bn) k = bn - 1 - at;
		while (k && (p[k] & 0xC0) == 0x80) k--;  /* not in the middle of a character */
		memcpy(b + at, p, k);
		return at + k;
	}
	int ru = 0, other = 0;                         /* "ISO-8859-1": often Windows-1251 in Russian files */
	for (size_t k = 0; k < n && p[k]; k++) {
		if (p[k] >= 0xC0 || p[k] == 0xA8 || p[k] == 0xB8) ru++;
		else if (p[k] >= 0x80) other++;
	}
	for (size_t k = 0; k < n && p[k]; k++)
		at = put_cp(b, at, bn, p[k] < 0x80 ? p[k] : ru > other && ru >= 2 ? cp1251(p[k]) : p[k]);
	return at;
}
uint32_t pl_id3(const uint8_t *h, size_t n, char *b, size_t bn)
{
	if (bn) b[0] = 0;
	if (n < 10 || memcmp(h, "ID3", 3) || h[3] < 2 || h[3] > 4 || (h[6] | h[7] | h[8] | h[9]) & 0x80) return 0;
	uint32_t size = 10 + ((uint32_t)h[6] << 21 | (uint32_t)h[7] << 14 | (uint32_t)h[8] << 7 | h[9]) + (h[5] & 0x10 ? 10 : 0);
	int v = h[3];
	size_t at = 10, end = size < n ? size : n;
	if (v >= 3 && (h[5] & 0x40) && at + 4 <= end) {   /* an extended header: skipped */
		uint32_t x = v == 4 ? ((uint32_t)h[at] << 21 | (uint32_t)h[at + 1] << 14 | (uint32_t)h[at + 2] << 7 | h[at + 3])
		                    : ((uint32_t)h[at] << 24 | (uint32_t)h[at + 1] << 16 | (uint32_t)h[at + 2] << 8 | h[at + 3]) + 4;
		at += x;
	}
	const uint8_t *tit = 0, *art = 0;
	size_t tn = 0, an = 0, idl = v == 2 ? 3 : 4, hl = v == 2 ? 6 : 10;
	while (at + hl <= end && h[at]) {
		const uint8_t *f = h + at;
		uint32_t fs = v == 2 ? (uint32_t)f[3] << 16 | (uint32_t)f[4] << 8 | f[5]
		            : v == 4 ? ((uint32_t)f[4] << 21 | (uint32_t)f[5] << 14 | (uint32_t)f[6] << 7 | f[7])
		            : ((uint32_t)f[4] << 24 | (uint32_t)f[5] << 16 | (uint32_t)f[6] << 8 | f[7]);
		if (fs > end - at - hl) break;
		if (!memcmp(f, v == 2 ? "TT2" : "TIT2", idl)) { tit = f + hl; tn = fs; }
		else if (!memcmp(f, v == 2 ? "TP1" : "TPE1", idl)) { art = f + hl; an = fs; }
		at += hl + fs;
	}
	size_t o = 0;
	if (bn) {
		if (art) o = id3_text(art, an, b, o, bn);
		if (art && tit && o) { b[o] = 0; o = put_cp(b, o, bn, ' '); o = put_cp(b, o, bn, 0x2014); o = put_cp(b, o, bn, ' '); }
		if (tit) o = id3_text(tit, tn, b, o, bn);
		b[o] = 0;
	}
	return size;
}

/* ---------------------------------------------------------------- modules */
static void name_of(const uint8_t *p, size_t n, char *b, size_t bn)
{
	size_t k = 0;
	for (size_t i = 0; i < n && p[i] && k + 1 < bn; i++) b[k++] = p[i] >= 0x20 && p[i] < 0x7F ? (char)p[i] : ' ';
	while (k && b[k - 1] == ' ') k--;
	b[k] = 0;
	size_t s = 0;
	while (b[s] == ' ') s++;
	if (s) memmove(b, b + s, k - s + 1);
}
int pl_module(const uint8_t *h, size_t n, char *b, size_t bn)
{
	if (bn) b[0] = 0;
	if (n >= 37 && !memcmp(h, "Extended Module: ", 17)) { name_of(h + 17, 20, b, bn); return 16; }
	if (n >= 48 && !memcmp(h + 44, "SCRM", 4)) { name_of(h, 28, b, bn); return 18; }
	if (n >= 30 && !memcmp(h, "IMPM", 4)) { name_of(h + 4, 26, b, bn); return PL_IT; }
	if (n >= 1084) {                               /* MOD: its mark at 1080 ("M.K.", "8CHN", ...) */
		const uint8_t *m = h + 1080;
		int ok = !memcmp(m, "M.K.", 4) || !memcmp(m, "M!K!", 4) || !memcmp(m, "FLT4", 4) || !memcmp(m, "FLT8", 4)
		      || (m[0] >= '1' && m[0] <= '9' && !memcmp(m + 1, "CHN", 3)) || (m[2] == 'C' && (m[3] == 'H' || m[3] == 'N'));
		if (ok) { name_of(h, 20, b, bn); return 17; }
	}
	return 0;
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
uint32_t pl_ogg_ms(const uint8_t *head, size_t hn, const uint8_t *tail, size_t tn)
{
	uint32_t rate = 0, skip = 0;
	if (hn < 4 || memcmp(head, "OggS", 4)) return 0;
	for (size_t i = 0; i + 19 <= hn && !rate; i++) {
		if (!memcmp(head + i, "\x01vorbis", 7)) rate = le32(head + i + 12);
		else if (!memcmp(head + i, "OpusHead", 8)) { rate = 48000; skip = (uint32_t)head[i + 10] | (uint32_t)head[i + 11] << 8; }
	}
	if (!rate) return 0;
	for (size_t i = tn >= 14 ? tn - 14 : 0; tn >= 14; i--) {   /* the last page with a granule (not -1) */
		if (!memcmp(tail + i, "OggS", 4)) {
			uint64_t g = (uint64_t)le32(tail + i + 6) | (uint64_t)le32(tail + i + 10) << 32;
			if (g != ~(uint64_t)0) return g > skip ? (uint32_t)((g - skip) * 1000 / rate) : 0;
		}
		if (!i) break;
	}
	return 0;
}
