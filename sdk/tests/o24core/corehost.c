/* О24 o24core: the core of Catalog.mvx (apps/catalog/ccore.c) on the PC: corehost <folder of run.sh>: c.txt is
 * mkcatalog.py's, n.txt = signed texts of cases.py ("<want> <file>" a line). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ccore.h"
#include "key.h"

static int bad, checks;
static void check(const char *what, long got, long want)
{
	checks++;
	if (got != want) { printf("%s: %ld, not %ld\n", what, got, want); bad++; }
}
static char *load(const char *dir, const char *name, uint32_t *n)
{
	char p[600];
	snprintf(p, sizeof p, "%s/%s", dir, name);
	FILE *f = fopen(p, "rb");
	if (!f) { perror(p); exit(2); }
	char *b = malloc(200000);
	*n = (uint32_t)fread(b, 1, 199999, f);
	fclose(f);
	char *r = malloc(*n + 1);               /* exact: ASan sees a read past its end */
	memcpy(r, b, *n);
	r[*n] = 0;
	free(b);
	return r;
}
static uint8_t body[4096];
static uint32_t nbody;
static int sink(void *ctx, const uint8_t *b, uint32_t n)
{
	if (ctx) return -7;
	memcpy(body + nbody, b, n);
	nbody += n;
	return 0;
}
static int http(const char *t, uint32_t max, uint32_t piece, int closed)        /* the answer in pieces; at the end closed */
{
	struct chttp h;
	uint32_t n = (uint32_t)strlen(t);
	int r = 0;
	nbody = 0;
	h_start(&h, max, sink, 0);
	for (uint32_t at = 0; at < n && !r; at += piece) r = h_feed(&h, (const uint8_t *)t + at, n - at < piece ? n - at : piece);
	return r || !closed ? r : h_end(&h);
}

int main(int argc, char **argv)
{
	static struct cat c;
	uint32_t n;
	if (argc != 2) return 2;
	char *t = load(argv[1], "c.txt", &n), *w = malloc(n + 1);
	memcpy(w, t, n + 1);
	check("the catalogue", cat_open(w, n, CAT_KEY, 0x000C, &c), CE_OK);
	check("serial", (long)c.serial, 77);
	check("packages, files, icons", c.n * 10000 + c.nfiles * 100 + (long)(c.icons_bytes / CAT_ICON), 30403);
	const struct cat_pkg *g = &c.p[0], *p = &c.p[1], *q = &c.p[2];
	check("ids in order", !strcmp(g->id, "game") && !strcmp(p->id, "paint") && !strcmp(q->id, "zz-9"), 1);
	check("game", g->ver == 11 && g->os == 0x0007 && g->kind == CK_GAME && g->nfiles == 2 && g->bytes == 8, 1);
	check("its texts", !strcmp(g->show, "1.1") && !strcmp(g->name[0], "Malvina's Workshop") && !strcmp(g->name[1], "Мастерская Мальвины") && !strcmp(g->about[1], "Игра ёжика") && !g->news[0] && !g->news[1], 1);
	check("no Russian: the English", !strcmp(q->name[1], "Zed") && !strcmp(q->about[1], "The last") && !strcmp(q->news[1], "Faster"), 1);
	check("Ukrainian", !strcmp(g->name[2], "Майстерня Мальвіни") && !strcmp(p->news[2], "Нове"), 1);
	check("  none: the English", !strcmp(g->about[2], "Chains") && !strcmp(q->name[2], "Zed") && !strcmp(q->news[2], "Faster"), 1);
	check("  found by it, capitals folded", cat_find(g, "МАЙСТЕРНЯ МАЛЬВІНИ"), 1);
	check("a file", !strcmp(c.file[g->file0 + 1].place, "System/Games/w.dat") && c.file[g->file0 + 1].bytes == 5, 1);
	char o[2000], o2[2000], u[300];
	cat_do_text(&c, g, o, sizeof o);
	check(".do", strcmp(o, "ver 11\nshow 1.1\nos 0.7\nfile Programs/W.mvx\nfile System/Games/w.dat\n"), 0);
	cat_do_text(&c, g, o, 20);
	check(".do in a small place", strlen(o), 19);
	cat_url("http://h/c", c.file[g->file0].sum, u, sizeof u);
	check("a file's address", strcmp(u, "http://h/c/files/ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), 0);

	/* О34: the last version for this system ("old"): 0.10 (the latest), 0.9, 0.7, none (0.6) */
	uint32_t on;
	char *ot = load(argv[1], "o.txt", &on), *ow = malloc(on + 1);
	static const long want[][5] = { { 0x000A, 14, 11, 2, 0 }, { 0x0009, 13, 10, 2, 0x000A }, { 0x0008, 11, 8, 2, 0x000A }, { 0x0007, 11, 8, 2, 0x000A }, { 0x0006, 14, 11, 2, 0 } };
	for (int k = 0; k < 5; k++) {
		char what[80];
		memcpy(ow, ot, on + 1);
		snprintf(what, sizeof what, "old: on %ld.%ld", want[k][0] >> 8, want[k][0] & 255);
		check(what, cat_open(ow, on, CAT_KEY, (int32_t)want[k][0], &c), CE_OK);
		const struct cat_pkg *o = &c.p[0];
		check("  the version, its bytes, files", o->ver * 10000L + (long)o->bytes * 100 + o->nfiles, want[k][1] * 10000 + want[k][2] * 100 + want[k][3]);
		check("  the latest told", o->new_show ? o->new_os * 100L + (long)strlen(o->new_show) + !strcmp(o->new_show, "1.14") * 10 : 0, want[k][4] ? want[k][4] * 100 + 14 : 0);
		check("  its news: of the latest", o->news[0] && !strcmp(o->news[0], "Better") && o->news[2] == o->news[0], !want[k][4]);
		check("  the files of it", c.file[o->file0].bytes == (uint32_t)(want[k][2] - 5) && !strcmp(c.file[o->file0 + 1].place, "System/Games/w.dat") && c.nfiles == 4, 1);
		check("  the others after it", c.n == 3 && c.p[1].file0 == o->file0 + o->nfiles && !strcmp(c.p[1].id, "paint"), 1);
		snprintf(what, sizeof what, "ver %ld\nshow 1.%ld\nos %ld.%ld\nfile Programs/W.mvx\nfile System/Games/w.dat\n", want[k][1], want[k][1], (long)(o->os >> 8), (long)(o->os & 255));
		cat_do_text(&c, o, o2, sizeof o2);
		check("  .do of it", strcmp(o2, what), 0);
		check("  its state", cat_state(o, 0, 0, (int32_t)want[k][0]), want[k][0] == 6 ? CS_OLD_OS : CS_NEW);
	}
	free(ot);
	free(ow);

	/* О34: the histories: the lines "changes", chg_open */
	{
		static struct chg h;
		uint32_t hn, pn, xn;
		char *ht = load(argv[1], "h.txt", &hn), *hp = load(argv[1], "hp.txt", &pn);
		check("changes: the catalogue", cat_open(ht, hn, CAT_KEY, 0x000C, &c), CE_OK);
		check("  the system's, paint's", c.chg_bytes > 60 && c.p[1].chg_bytes == pn && !strcmp(c.p[1].id, "paint") && !c.p[0].chg_bytes && c.chg[0] && c.p[1].chg[0], 1);
		check("  paint: news from it", !strcmp(c.p[1].news[0], "Fill stays inside Save as remembers") && !strcmp(c.p[1].news[2], c.p[1].news[0]), 1);
		check("chg_open", chg_open(hp, pn, &h), CE_OK);
		check("  versions, changes", h.nv * 100 + h.ni, 203);
		check("  1.4", !strcmp(h.v[0].show, "1.4") && !strcmp(h.v[0].date, "2026-12-21") && h.v[0].item0 == 0 && h.v[0].n == 2, 1);
		check("  1.3", !strcmp(h.v[1].show, "1.3") && !strcmp(h.v[1].date, "2026-12-20") && h.v[1].item0 == 2 && h.v[1].n == 1, 1);
		check("  its languages", !strcmp(h.item[0][0], "Fill stays inside") && !strcmp(h.item[0][1], "Заливка не выходит") && !strcmp(h.item[0][2], "Заливка не виходить"), 1);
		check("  none: the English", !strcmp(h.item[1][1], "«Сохранить как» помнит") && !strcmp(h.item[1][2], "Save as remembers") && !strcmp(h.item[2][1], "First") && !strcmp(h.item[2][2], "First"), 1);
		free(ht);
		free(hp);
		FILE *l = fopen(strcat(strcpy(o, argv[1]), "/hc.txt"), "r");
		char nm[40];
		int want, k = 0;
		while (l && fscanf(l, "%d %39s", &want, nm) == 2) {
			char *x = load(argv[1], nm, &xn), what[60];
			snprintf(what, sizeof what, "history %d", k++);
			check(what, chg_open(x, xn, &h), want);
			free(x);
		}
		if (l) fclose(l);
		check("histories read", k, 21);
	}

	/* any byte changed, any length: not signed (or not read) */
	int taken = 0;
	for (uint32_t k = 0; k < n; k++) {
		memcpy(w, t, n + 1);
		w[k] ^= 1 << (k % 7);
		taken += cat_open(w, n, CAT_KEY, 0x000C, &c) == CE_OK;
	}
	check("a changed byte taken", taken, 0);
	for (int b = 1; b < 16; b++) {          /* the signature's last character: its 4 spare bits */
		static const char d[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		memcpy(w, t, n + 1);
		w[345] = d[(strchr(d, w[345]) - d) | b];
		taken += cat_open(w, n, CAT_KEY, 0x000C, &c) == CE_OK;
	}
	check("the signature written another way", taken, 0);
	for (uint32_t k = 0; k < n; k += 1 + k / 16) {
		char *s = malloc(k + 1);
		memcpy(s, t, k);
		s[k] = 0;
		taken += cat_open(s, k, CAT_KEY, 0x000C, &c) != CE_SIG;
		free(s);
	}
	check("a cut one taken", taken, 0);
	uint8_t other[256];
	memcpy(other, CAT_KEY, 256);
	other[100] ^= 4;
	memcpy(w, t, n + 1);
	check("another key", cat_open(w, n, other, 0x000C, &c), CE_SIG);
	free(w);
	free(t);

	uint32_t ln;
	char *list = load(argv[1], "n.txt", &ln);
	int cases = 0;
	for (char *s = strtok(list, "\n"); s; s = strtok(0, "\n"), cases++) {
		char name[100];
		int want;
		sscanf(s, "%d %99s", &want, name);
		char *x = load(argv[1], name, &n);
		check(name, cat_open(x, n, CAT_KEY, 0x000C, &c), want);
		free(x);
	}
	free(list);

	static struct sysd d;                   /* О31: a system's description */
	list = load(argv[1], "s.txt", &ln);
	for (char *s = strtok(list, "\n"); s; s = strtok(0, "\n"), cases++) {
		char name[100];
		int want;
		sscanf(s, "%d %99s", &want, name);
		char *x = load(argv[1], name, &n);
		check(name, sysd_open(x, n, CAT_KEY, 26122108, &d), want);
		free(x);
	}
	free(list);
	static const struct { uint32_t img, bytes; const char *want; } B[] = { { 26122108, 11, "1001" }, { 26122002, 14, "1011" }, { 26121900, 14, "1011" } };
	for (unsigned k = 0; k < sizeof B / sizeof B[0]; k++) {
		char *x = load(argv[1], "s0", &n);
		check("a system", sysd_open(x, n, CAT_KEY, B[k].img, &d), CE_OK);
		check("its texts", d.ver == 26122500 && !strcmp(d.show, "0.11") && d.nnews == 2 && !strcmp(d.news[1][0], "Two") && !strcmp(d.news[1][1], "Два") && !strcmp(d.news[1][2], "Two") && d.n == 4 && !strcmp(d.file[3].place, "Programs/T.mvx"), 1);
		for (int i = 0; i < 4; i++) check("its files for that image", d.want[i], B[k].want[i] - '0');
		check("their bytes", d.bytes, B[k].bytes);
		uint32_t m;
		char *y = load(argv[1], "s1", &m);
		check("a system's news in Ukrainian", sysd_open(y, m, CAT_KEY, B[k].img, &d) == CE_OK && !strcmp(d.news[0][2], "Раз-у") && !strcmp(d.news[1][2], "Два-у"), 1);
		free(y);
		x[400] ^= 1;
		check("changed", sysd_open(x, n, CAT_KEY, B[k].img, &d), CE_SIG);
		free(x);
	}

	static const struct { int ver, img, sd, os, want; } S[] = {
		{ 5, 0, 0, 7, CS_NEW }, { 5, 0, 0, 6, CS_OLD_OS }, { 5, 5, 0, 7, CS_HAVE }, { 5, 4, 0, 7, CS_UPDATE }, { 5, 4, 5, 7, CS_HAVE },
		{ 5, 6, 0, 7, CS_HAVE }, { 5, 3, 4, 7, CS_UPDATE }, { 5, 4, 3, 7, CS_UPDATE }, { 5, 4, 0, 6, CS_HAVE }, { 5, 5, 4, 7, CS_HAVE } };
	for (unsigned k = 0; k < sizeof S / sizeof S[0]; k++) {
		struct cat_pkg a = { .ver = S[k].ver, .os = 7 };
		snprintf(u, sizeof u, "state %u", k);
		check(u, cat_state(&a, S[k].img, S[k].sd, S[k].os), S[k].want);
	}
	struct cat_pkg a = { .id = "ships", .name = { "Battleship", "Морской бой" }, .about = { "A game of Two", "Игра Ёлки" } };
	check("found", cat_find(&a, "") && cat_find(&a, "BATTLE") && cat_find(&a, "МОРСК") && cat_find(&a, "бой") && cat_find(&a, "елки") && cat_find(&a, "two") && cat_find(&a, "ships"), 1);
	check("not found", cat_find(&a, "боя") || cat_find(&a, "x") || cat_find(&a, "Battleshipz"), 0);

	static const struct { const char *in, *out; int r; } AD[] = {          /* О32 */
		{ "http://h/a", "http://h/a", CA_OK }, { "  192.168.1.5:8080/m/  ", "http://192.168.1.5:8080/m", CA_OK }, { "HTTP://H.uk//", "http://H.uk", CA_OK },
		{ "h/a/catalog.txt", "http://h/a", CA_OK }, { "h/catalog.txt", "http://h", CA_OK }, { "h:65535", "http://h:65535", CA_OK },
		{ "https://h/a", 0, CA_HTTPS }, { "HTTPS://h", 0, CA_HTTPS }, { "", 0, CA_BAD }, { "http://", 0, CA_BAD }, { "/a", 0, CA_BAD }, { "ftp://h", 0, CA_BAD },
		{ "h:", 0, CA_BAD }, { "h:0/a", 0, CA_BAD }, { "h:65536", 0, CA_BAD }, { "h:123456", 0, CA_BAD }, { "h/a b", 0, CA_BAD }, { "h/a?b", 0, CA_BAD }, { "h/п", 0, CA_BAD },
		{ "h/23456789", "http://h/23456789", CA_OK }, { "h/234567890", 0, CA_BAD } };
	for (unsigned k = 0; k < sizeof AD / sizeof AD[0]; k++) {
		char *x = malloc(k < 19 ? 26 : 18);              /* the last two: just as long as fits, one more */
		check(AD[k].in, cat_addr(AD[k].in, x, k < 19 ? 26 : 18), AD[k].r);
		if (AD[k].out) check(AD[k].out, strcmp(x, AD[k].out), 0);
		free(x);
	}
	char hs[8];
	cat_host("http://ab.uk:80/c", hs, sizeof hs);
	check("a host", strcmp(hs, "ab.uk"), 0);
	cat_host("http://abcdefghij/c", hs, sizeof hs);
	check("a long host cut", strcmp(hs, "abcdefg"), 0);

	check("names in order", cat_cmp("Ёлка", "ежик") > 0 && cat_cmp("paint", "PAINT") == 0 && cat_cmp("Игра", "Игры") < 0 && cat_cmp("ab", "a") > 0 && cat_cmp("a", "ab") < 0 && cat_cmp("Шахматы", "Чат") > 0, 1);
	static const struct { const char *t; uint32_t max; int closed, want; const char *body; } H[] = {
		{ "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello", 100, 0, 1, "hello" },
		{ "HTTP/1.1 200 OK\r\ncontent-length:5\r\nX: y\r\n\r\nhelloMORE", 100, 0, 1, "hello" },
		{ "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhell", 100, 1, -1, "hell" },
		{ "HTTP/1.1 200 OK\r\n\r\nhello", 100, 1, 1, "hello" }, { "HTTP/1.1 200 OK\r\n\r\nhello", 4, 1, -1, 0 },
		{ "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello", 4, 0, -1, "" }, { "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n", 4, 1, -1, "" },
		{ "HTTP/1.1 404 Not Found\r\nContent-Length: 5\r\n\r\nhello", 100, 1, -1, "" }, { "HTTP/1.1 301 Moved\r\n\r\n", 100, 1, -1, "" },
		{ "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello", 100, 1, -1, "" }, { "HTTP/1.1 200 OK\r\nContent-Le", 100, 1, -1, "" },
		{ "SSH-2.0-x\r\n\r\n", 100, 1, -1, "" }, { "HTTP/1.1 200 OK\r\nContent-Length: 5x\r\n\r\nhello", 100, 1, -1, "" }, { "", 100, 1, -1, "" } };
	for (unsigned k = 0; k < sizeof H / sizeof H[0]; k++)
		for (uint32_t piece = 1; piece < 90; piece += piece < 8 ? 1 : 40) {
			snprintf(u, sizeof u, "http %u by %u", k, (unsigned)piece);
			check(u, http(H[k].t, H[k].max, piece, H[k].closed), H[k].want);
			if (H[k].body) check(u, nbody == strlen(H[k].body) && !memcmp(body, H[k].body, nbody), 1);
		}
	struct chttp h;
	char longl[700];
	memset(longl, 'a', sizeof longl);
	h_start(&h, 10, sink, 0);
	nbody = 0;
	check("a long header", h_feed(&h, (const uint8_t *)"HTTP/1.1 200 OK\r\nX: ", 20) | h_feed(&h, (const uint8_t *)longl, sizeof longl) | h_feed(&h, (const uint8_t *)"\r\n\r\nab", 6) | (nbody != 2), 0);
	h_start(&h, 10, sink, &h);
	check("the sink's no", h_feed(&h, (const uint8_t *)"HTTP/1.1 200 OK\r\n\r\nab", 21), -7);
	printf("O24CORE END %d WRONG, %d checks, %d signed texts\n", bad, checks, cases);
	return bad != 0;
}
