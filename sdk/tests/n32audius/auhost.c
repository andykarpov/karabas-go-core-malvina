/* Н3.2 n32audius: the Audius client's core (apps/audius/aucore.c, aujson.c) on the PC.
 *   auhost <dir>: the cases of <dir>/cases.txt (mkjson.py) parsed whole, in 1-byte pieces, at many two-piece splits
 *   (every one in a small file) and in random pieces: the same records each time; the dumps to stdout (run.sh: =
 *   expect.txt). Then the requests, the hosts, the sources, the cache, the numbers. The last line:
 *   "N32AUDIUS END <n> WRONG". */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aucore.h"

static int bad, checks;
static void check(const char *what, long got, long want)
{
	checks++;
	if (got != want) { bad++; fprintf(stderr, "%-60s %ld %ld  WRONG\n", what, got, want); }
}
static void check_s(const char *what, const char *got, const char *want)
{
	checks++;
	if (strcmp(got, want)) { bad++; fprintf(stderr, "%-60s WRONG\n    got  %s\n    want %s\n", what, got, want); }
}

/* ---------------------------------------------------------------- a dump of what a parse made */
static char *dump;
static size_t dlen, dcap;
static void out(const char *f, ...)
{
	char b[4096];
	va_list ap;
	va_start(ap, f);
	int n = vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	if (dlen + (size_t)n + 1 > dcap) { dcap = (dlen + (size_t)n + 1) * 2; dump = realloc(dump, dcap); }
	memcpy(dump + dlen, b, (size_t)n + 1);
	dlen += (size_t)n;
}
static void outs(const char *s)        /* escaped as mkjson.py's esc() */
{
	for (; *s; s++) {
		if (*s == '\\') out("\\\\");
		else if (*s == '\n') out("\\n");
		else if (*s == '\t') out("\\t");
		else if (*s == 1) out("\\1");
		else out("%c", *s);
	}
}
static void hosts_of(const struct au_hosts *h, const struct au_pic *p)
{
	int first = 1;
	for (int i = 0; i < AU_PIC_HOSTS; i++)
		if (p->host[i] != AU_HOST_NONE) { out(first ? "%s" : ",%s", h->name[p->host[i]]); first = 0; }
}

static struct au_hosts H;
static struct au_list L;
static struct au_stream S;

/* parse buf in the pieces of cut[] (ascending positions, ncut of them), the dump of the records from `from` on */
static int parse(const char *name, const uint8_t *b, size_t n, const size_t *cut, size_t ncut, int stream, size_t from)
{
	struct au_parse *p = malloc(sizeof *p);
	size_t at = 0;
	au_parse_begin(p, &L, &H, stream ? &S : 0);
	for (size_t i = 0; i <= ncut; i++) {
		size_t to = i < ncut ? cut[i] : n;
		au_parse_feed(p, b + at, to - at);
		at = to;
	}
	int rc = au_parse_end(p);
	dlen = 0;
	if (dump) dump[0] = 0;
	out("R %s %d %lu %lu\n", name, rc, (unsigned long)p->added, (unsigned long)p->seen);
	for (size_t i = from; !stream && i < L.n; i++) {
		struct au_track *t = &L.t[i];
		out("T "); outs(t->id); out("|"); outs(t->title); out("|"); outs(t->genre);
		out("|%lu|%lu|%lu|", (unsigned long)t->duration, (unsigned long)t->plays, (unsigned long)t->flags);
		outs(t->art.url); out("|"); hosts_of(&H, &t->art); out("|");
		outs(t->user_id); out("|"); outs(t->artist); out("|"); outs(t->handle);
		out("|%lu|%lu|", (unsigned long)t->followers, (unsigned long)t->user_tracks);
		outs(t->avatar.url); out("|"); hosts_of(&H, &t->avatar); out("\n");
	}
	if (stream) {
		out("S "); outs(S.url); out("|%d|", S.cut);
		for (int i = 0; i < S.mirrors; i++) out(i ? ",%s" : "%s", S.mirror[i]);
		out("\n");
	}
	free(p);
	return rc;
}

static uint8_t *load(const char *path, size_t *n)
{
	FILE *f = fopen(path, "rb");
	if (!f) { perror(path); exit(2); }
	fseek(f, 0, SEEK_END);
	*n = (size_t)ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc(*n + 1);
	if (fread(b, 1, *n, f) != *n) exit(2);
	fclose(f);
	return b;
}

static unsigned long rnd_s = 32;
static size_t rnd(size_t m) { rnd_s = rnd_s * 1103515245ul + 12345ul; return (size_t)(rnd_s >> 8) % m; }

/* the same parse in other pieces: the same dump (the list as it was before it) */
static void again(const char *name, const uint8_t *b, size_t n, const size_t *cut, size_t ncut, int stream,
                  const char *want, size_t from, struct au_list *before)
{
	L.n = before->n;
	if (before->n) memcpy(L.t, before->t, before->n * sizeof *L.t);
	parse(name, b, n, cut, ncut, stream, from);
	checks++;
	if (strcmp(dump, want)) {
		bad++;
		fprintf(stderr, "%s: in %lu pieces (the first at %lu) another result\n", name, (unsigned long)ncut + 1,
		        (unsigned long)(ncut ? cut[0] : n));
	}
}

static void cases(const char *dir)
{
	char path[1024], line[256];
	snprintf(path, sizeof path, "%s/cases.txt", dir);
	FILE *c = fopen(path, "r");
	if (!c) { perror(path); exit(2); }
	while (fgets(line, sizeof line, c)) {
		char name[200], mode[16];
		if (sscanf(line, "%199s %15s", name, mode) != 2) continue;
		size_t n;
		snprintf(path, sizeof path, "%s/%s", dir, name);
		uint8_t *b = load(path, &n);
		int stream = !strcmp(mode, "stream"), more = !strcmp(mode, "more");
		if (!more) au_list_free(&L);
		au_hosts_reset(&H);            /* the hosts as at the start of each case (the indexes in the dump: names) */
		struct au_list before = { 0 };
		before.n = L.n;
		before.t = malloc((L.n + 1) * sizeof *L.t);
		if (L.n) memcpy(before.t, L.t, L.n * sizeof *L.t);
		size_t from = L.n;
		int rc = parse(name, b, n, 0, 0, stream, from);
		char *want = strdup(dump);
		if (!strcmp(mode, "bad")) {
			check(name, rc, -1);
		} else {
			fputs(want, stdout);
			size_t *cut = malloc((n + 1) * sizeof *cut);
			for (size_t i = 0; i + 1 < n; i++) cut[i] = i + 1;          /* 1-byte pieces */
			again(name, b, n, cut, n ? n - 1 : 0, stream, want, from, &before);
			size_t step = n < 8000 ? 1 : n / 400;                        /* two pieces */
			for (size_t at = 1; at < n; at += step) { cut[0] = at; again(name, b, n, cut, 1, stream, want, from, &before); }
			for (int r = 0; r < 10; r++) {                               /* random pieces of 1 .. 700 */
				size_t k = 0, at = 0;
				while ((at += 1 + rnd(700)) < n) cut[k++] = at;
				again(name, b, n, cut, k, stream, want, from, &before);
			}
			free(cut);
		}
		free(want);
		free(before.t);
		free(b);
	}
	fclose(c);
	au_list_free(&L);
}

/* ---------------------------------------------------------------- the rest */
static void requests(void)
{
	char u[AU_URL];
	const char *B = "https://api.test/v1", *A = "malvina";
	check("trending week", au_req_trending(u, sizeof u, B, A, AU_WEEK, -1, 0), 80);
	check_s("  its URL", u, "https://api.test/v1/tracks/trending?time=week&limit=20&offset=0&app_name=malvina");
	au_req_trending(u, sizeof u, B, A, AU_ALLTIME, au_genre_index("Drum & Bass"), 40);
	check_s("trending of a genre (& and space encoded), page 3", u,
	        "https://api.test/v1/tracks/trending?time=allTime&genre=Drum%20%26%20Bass&limit=20&offset=40&app_name=malvina");
	au_req_trending(u, sizeof u, B, A, AU_MONTH, au_genre_index("R&B/Soul"), 20);
	check_s("trending R&B/Soul (/ encoded)", u,
	        "https://api.test/v1/tracks/trending?time=month&genre=R%26B%2FSoul&limit=20&offset=20&app_name=malvina");
	check("a period of 3: -1", au_req_trending(u, sizeof u, B, A, 3, -1, 0), -1);
	check("  nothing in it", u[0], 0);
	check("a genre of 51: -1", au_req_trending(u, sizeof u, B, A, AU_WEEK, au_ngenres, 0), -1);
	check("51 genres", au_ngenres, 51);
	check("Audiobooks the last", au_genre_index("Audiobooks"), 50);
	check("an unknown genre", au_genre_index("Polka"), -1);
	au_req_search(u, sizeof u, B, A, "Северный ветер~_.-", 0);
	check_s("search: Cyrillic in UTF-8 %XX, ~_.- kept", u,
	        "https://api.test/v1/tracks/search?query=%D0%A1%D0%B5%D0%B2%D0%B5%D1%80%D0%BD%D1%8B%D0%B9%20%D0%B2%D0%B5%D1%82%D0%B5%D1%80~_.-&limit=20&offset=0&app_name=malvina");
	au_req_user(u, sizeof u, B, A, "nlGNe", 60);
	check_s("an artist's tracks", u, "https://api.test/v1/users/nlGNe/tracks?sort=date&limit=20&offset=60&app_name=malvina");
	au_req_track(u, sizeof u, B, "a b", "D7KyD");
	check_s("a track (its stream)", u, "https://api.test/v1/tracks?id=D7KyD&app_name=a%20b");
	int full = au_req_track(u, sizeof u, B, A, "D7KyD");
	check("  exactly room: its length", au_req_track(u, (size_t)full + 1, B, A, "D7KyD"), full);
	check("  one byte less: -1", au_req_track(u, (size_t)full, B, A, "D7KyD"), -1);
	check("  and empty", u[0], 0);
	check("urlenc", au_urlenc(u, sizeof u, "a+b c%"), 12);
	check_s("  of a+b c%", u, "a%2Bb%20c%25");
	check("urlenc: no room", au_urlenc(u, 4, "abcd"), -1);
}

static void hosts(void)
{
	struct au_hosts h;
	uint8_t in[8], o[8];
	au_hosts_reset(&h);
	check("a host", au_host_add(&h, "https://a.test/x/y.jpg"), 0);
	check("  the same host again", au_host_add(&h, "https://a.test/other"), 0);
	check("  a bare host", au_host_add(&h, "https://a.test"), 0);
	check("  not a longer one", au_host_add(&h, "https://a.testing/x"), 1);
	check("  another", au_host_add(&h, "http://b.test:81/z"), 2);
	check("  empty: none", au_host_add(&h, ""), AU_HOST_NONE);
	char lng[80];
	memset(lng, 'h', 79); lng[79] = 0;
	check("  64 bytes: none", au_host_add(&h, lng), AU_HOST_NONE);
	lng[63] = 0;
	check("  63 bytes: one", au_host_add(&h, lng), 3);
	check("path of a URL", (long)au_url_path("https://a.test/x"), 14);
	check("path of a host", (long)au_url_path("https://a.test"), 0);
	in[0] = 0; in[1] = 1; in[2] = 2; in[3] = 3;
	check("order: as given", au_host_order(&h, in, 4, o, 0) * 1000 + o[0] * 100 + o[1] * 10 + o[2], 4012);
	au_host_result(&h, 2, AU_HR_OK);
	au_host_result(&h, 0, AU_HR_FAIL);
	check("  one answered first, one failed last", au_host_order(&h, in, 4, o, 0) * 10000 + o[0] * 1000 + o[1] * 100 + o[2] * 10 + o[3], 42130);
	au_host_result(&h, 0, AU_HR_FAIL);
	check("  failed twice: left out", au_host_order(&h, in, 4, o, 0) * 1000 + o[0] * 100 + o[1] * 10 + o[2], 3213);
	check("  kept last with keep_bad", au_host_order(&h, in, 4, o, 1) * 10000 + o[3], 40000);
	au_host_result(&h, 0, AU_HR_MISSING);
	check("  a missing file: no change", au_host_order(&h, in, 4, o, 0), 3);
	au_host_result(&h, 2, AU_HR_FAIL);
	check("  answered then failed: after the untried", au_host_order(&h, in, 4, o, 0) * 1000 + o[0] * 100 + o[1] * 10 + o[2], 3132);
	au_host_result(&h, 0, AU_HR_OK);
	check("  bad, then answered: first", au_host_order(&h, in, 4, o, 0) * 10000 + o[0] * 1000 + o[1] * 100 + o[2] * 10 + o[3], 40132);
	in[4] = 1; in[5] = 9;
	check("  a duplicate and an unknown index", au_host_order(&h, in, 6, o, 0), 4);
	for (int i = 0; i < 70; i++) { char x[40]; snprintf(x, sizeof x, "https://h%d.test/", i); au_host_add(&h, x); }
	check("the table full: 64", h.n, AU_HOSTS);
	check("  a new one: none", au_host_add(&h, "https://new.test/"), AU_HOST_NONE);
	check("  a known one still found", au_host_add(&h, "http://b.test:81/"), 2);
}

static void sources(void)
{
	struct au_hosts h;
	struct au_stream s;
	struct au_pic p;
	char u[AU_URL];
	au_hosts_reset(&h);
	memset(&s, 0, sizeof s);
	strcpy(s.url, "https://s1.test/v1/x?sig=abc");
	strcpy(s.mirror[0], "https://s2.test");
	strcpy(s.mirror[1], "https://s1.test");
	strcpy(s.mirror[2], "https://s3.test");
	s.mirrors = 3;
	int a = au_stream_source(&s, &h, 0, u, sizeof u);
	check_s("stream: its URL first", u, s.url);
	int b = au_stream_source(&s, &h, 1, u, sizeof u);
	check_s("  then a mirror with its path and query", u, "https://s2.test/v1/x?sig=abc");
	check("  its own host given only once", au_stream_source(&s, &h, 3, u, sizeof u), -1);
	au_host_result(&h, a, AU_HR_FAIL);
	au_host_result(&h, a, AU_HR_FAIL);
	au_host_result(&h, b, AU_HR_FAIL);
	au_stream_source(&s, &h, 0, u, sizeof u);
	check_s("  its host bad: the untried mirror first", u, "https://s3.test/v1/x?sig=abc");
	check("  the bad one still tried, last", au_stream_source(&s, &h, 2, u, sizeof u), a);
	check("  no room: -1", au_stream_source(&s, &h, 1, u, 20), -1);
	s.cut = 1;
	check("  cut: none", au_stream_source(&s, &h, 0, u, sizeof u), -1);
	s.cut = 0; s.url[0] = 0;
	check("  none", au_stream_source(&s, &h, 0, u, sizeof u), -1);

	memset(&p, 0, sizeof p);
	memset(p.host, AU_HOST_NONE, sizeof p.host);
	strcpy(p.url, "https://p1.test/content/150x150/150x150.jpg");
	p.host[0] = (uint8_t)au_host_add(&h, p.url);
	p.host[1] = (uint8_t)au_host_add(&h, "https://p2.test");
	p.host[2] = (uint8_t)au_host_add(&h, "https://p3.test");
	au_pic_source(&p, &h, 0, 0, u, sizeof u);
	check_s("picture: its URL", u, p.url);
	au_pic_source(&p, &h, 1, 1, u, sizeof u);
	check_s("  big from a mirror (the first 150x150 of the path)", u, "https://p2.test/content/480x480/150x150.jpg");
	au_host_result(&h, p.host[0], AU_HR_FAIL);
	au_host_result(&h, p.host[0], AU_HR_FAIL);
	au_host_result(&h, p.host[2], AU_HR_OK);
	check("  the bad host left out: 2 sources", (au_pic_source(&p, &h, 0, 1, u, sizeof u) >= 0) + (au_pic_source(&p, &h, 0, 2, u, sizeof u) >= 0), 1);
	au_pic_source(&p, &h, 0, 0, u, sizeof u);
	check_s("  the one that answered first", u, "https://p3.test/content/150x150/150x150.jpg");
	check("  all bad: none", (au_host_result(&h, p.host[1], 0), au_host_result(&h, p.host[1], 0),
	                          au_host_result(&h, p.host[2], 0), au_host_result(&h, p.host[2], 0), au_pic_source(&p, &h, 0, 0, u, sizeof u)), -1);
	strcpy(p.url, "https://p1.test");
	check("  no path: none", au_pic_source(&p, &h, 0, 0, u, sizeof u), -1);
}

static void cache(void)
{
	struct au_cache c;
	const void *d;
	size_t n;
	char blob[3000];
	for (size_t i = 0; i < sizeof blob; i++) blob[i] = (char)(i * 7);
	size_t e = 1000 + 64;                 /* a blob of 1000 with its entry (a key of 3) fits in this */
	au_cache_init(&c, 3 * e);
	check("put a", au_cache_put(&c, "a:s", blob, 1000), 0);
	check("put b", au_cache_put(&c, "b:s", blob + 1, 1000), 0);
	check("put c", au_cache_put(&c, "c:s", blob + 2, 1000), 0);
	check("  three", (long)c.n, 3);
	check("get a: there", au_cache_get(&c, "a:s", &d, &n), 1);
	check("  its bytes", n == 1000 && !memcmp(d, blob, 1000), 1);
	check("put d: the least recent (b) goes", au_cache_put(&c, "d:s", blob + 3, 1000), 0);
	check("  b gone", au_cache_get(&c, "b:s", &d, &n), 0);
	check("  a kept (it was got)", au_cache_get(&c, "a:s", &d, &n), 1);
	check("  c kept", au_cache_get(&c, "c:s", &d, &n), 1);
	check("  in the budget", c.used <= c.budget, 1);
	check("none there (0 bytes)", au_cache_put(&c, "z:b", 0, 0), 0);
	check("  got: there, 0 bytes", au_cache_get(&c, "z:b", &d, &n) * 10 + (long)n, 10);
	check("replaced", au_cache_put(&c, "c:s", blob + 9, 500), 0);
	check("  the new bytes", au_cache_get(&c, "c:s", &d, &n) && n == 500 && !memcmp(d, blob + 9, 500), 1);
	check("  once: a, c, d, z", (long)c.n, 4);
	check("bigger than the budget: -1", au_cache_put(&c, "big", blob, 3 * e), -1);
	check("  the rest kept", au_cache_get(&c, "a:s", &d, &n), 1);
	check("  the old one of its key gone", au_cache_put(&c, "a:s", blob, 3 * e), -1);
	check("  (a)", au_cache_get(&c, "a:s", &d, &n), 0);
	au_cache_free(&c);
	check("freed: empty", (long)(c.n * 1000 + c.used) + (c.head != 0), 0);
	check("  get", au_cache_get(&c, "c:s", &d, &n), 0);
}

static void numbers(void)
{
	static const struct { uint32_t v; const char *s; } C[] = {
		{ 0, "0" }, { 999, "999" }, { 1000, "1,0 т" }, { 1049, "1,0 т" }, { 1050, "1,1 т" }, { 8149, "8,1 т" },
		{ 9800, "9,8 т" }, { 9949, "9,9 т" }, { 9950, "10 т" }, { 48200, "48 т" }, { 999499, "999 т" },
		{ 999500, "1,0 м" }, { 1250000, "1,3 м" }, { 9949999, "9,9 м" }, { 9950000, "10 м" }, { 4294967295u, "4295 м" } };
	char b[32];
	for (size_t i = 0; i < sizeof C / sizeof C[0]; i++) {
		char w[64];
		au_fmt_count(b, sizeof b, C[i].v, "т", "м", ',');
		snprintf(w, sizeof w, "count %lu", (unsigned long)C[i].v);
		check_s(w, b, C[i].s);
	}
	au_fmt_count(b, sizeof b, 6000, "тыс.", "млн", '.');
	check_s("count: its words and sign", b, "6.0 тыс.");
	au_fmt_time(b, sizeof b, 0); check_s("time 0", b, "0:00");
	au_fmt_time(b, sizeof b, 236); check_s("time 3:56", b, "3:56");
	au_fmt_time(b, sizeof b, 3599); check_s("time 59:59", b, "59:59");
	au_fmt_time(b, sizeof b, 3723); check_s("time 1:02:03", b, "1:02:03");
}

static struct { int ev, depth, cut; char key[AJ_KEY]; char val[AJ_VAL]; size_t vlen; } E[32];
static int ne;
static void rec(struct aj *j, int ev)
{
	if (ne == 32) return;
	E[ne].ev = ev; E[ne].depth = j->depth; E[ne].cut = j->cut; E[ne].vlen = j->vlen;
	strcpy(E[ne].key, ev >= AJ_STRING ? j->key[j->depth + 1] : j->key[j->depth]);
	strcpy(E[ne].val, ev == AJ_LONG ? j->lbuf : ev >= AJ_STRING ? j->val : "");
	ne++;
}
static int want_long(struct aj *j) { return !strcmp(j->key[j->depth + 1], "u") ? 2 : 1; }
static void scan(const char *s, char *lb, size_t lmax)
{
	static struct aj j;
	ne = 0;
	aj_init(&j, rec, want_long, 0);
	if (lb) aj_long(&j, lb, lmax);
	for (const char *c = s; *c; c++) aj_feed(&j, (const uint8_t *)c, 1);
	aj_end(&j);
	E[ne].ev = j.err ? -1 : 0;
}

static void scanner(void)            /* the scanner alone: cut values and keys, the long buffer, the escapes */
{
	char in[2000], lb[8];
	strcpy(in, "{\"t\":\"");
	for (int i = 0; i < 300; i++) strcat(in, "é");
	strcat(in, "\"}");
	scan(in, 0, 0);
	check("600 bytes of é: cut", E[1].cut, 1);
	check("  to 510 bytes (whole characters)", (long)E[1].vlen, 510);
	check("  its last byte the end of a character", (uint8_t)E[1].val[509], 0xA9);
	strcpy(in, "{\"t\":\"");
	for (int i = 0; i < 511; i++) strcat(in, "a");
	strcat(in, "\"}");
	scan(in, 0, 0);
	check("511 bytes: whole", E[1].cut * 1000 + (long)E[1].vlen, 511);
	strcpy(in, "{\"t\":\"");
	for (int i = 0; i < 510; i++) strcat(in, "a");
	strcat(in, "ЖЖ\"}");
	scan(in, 0, 0);
	check("510 + Ж: cut to 510", E[1].cut * 1000 + (long)E[1].vlen, 1510);
	strcpy(in, "{\"t\":\"");
	for (int i = 0; i < 509; i++) strcat(in, "a");
	strcat(in, "\\u0416\\ud83d\\ude00\"}");
	scan(in, 0, 0);
	check("509 + \\u0416 + an escaped emoji: the emoji left out", E[1].cut * 1000 + (long)E[1].vlen, 1511);
	scan("{\"t\":\"\\ud83d\\ude00\\/\\\"\\\\\\n\\t\\b\\f\\r\\u0041\"}", 0, 0);
	check_s("escapes and a surrogate pair", E[1].val, "\xF0\x9F\x98\x80/\"\\\n\t\b\f\rA");
	scan("{\"a_key_of_forty_characters_xxxxxxxxxxxxxx\":1}", 0, 0);
	check("a key of 40 cut to 31", (long)strlen(E[1].key), 31);
	check("  its value still given", E[1].ev, AJ_NUMBER);
	scan("{\"u\":\"abcdefghij\",\"v\":\"x\"}", lb, 7);
	check("long: AJ_LONG", E[1].ev, AJ_LONG);
	check_s("  cut to 7", E[1].val, "abcdefg");
	check("  then a string as before", E[2].ev * 10 + (E[2].val[0] == 'x'), AJ_STRING * 10 + 1);
	scan("{\"u\":\"a\\u00e9\\u0041\\/b\"}", lb, 7);
	check_s("long: \\u00e9 = ?, \\u0041 = A", E[1].val, "a?A/b");
	scan("{\"u\":null,\"w\":\"y\"}", lb, 7);
	check("long asked, null came: AJ_NULL", E[1].ev, AJ_NULL);
	check("  the next string not long", E[2].ev, AJ_STRING);
	scan("[1,-2.5e3,true,false,null]", 0, 0);
	check("bare values", E[2].ev * 1000 + E[3].ev * 100 + E[4].ev * 10 + E[5].ev - AJ_NULL, AJ_NUMBER * 1000 + AJ_TRUE * 100 + AJ_FALSE * 10);
	check_s("  a number as written", E[2].val, "-2.5e3");
	scan("{\"a\":[{\"b\":7}]}", 0, 0);
	check("depths", E[0].depth * 1000 + E[1].depth * 100 + E[2].depth * 10 + E[3].depth, 1233);
	check_s("  the key of the array", E[1].key, "a");
	check_s("  of the scalar", E[3].key, "b");
	scan("42", 0, 0);
	check("a bare number at the end: given", E[0].ev, AJ_NUMBER);
	check("  no error", E[1].ev, 0);
	scan("{\"a\":1", 0, 0);
	check("not closed: an error", E[ne].ev, -1);
	scan("{\"a\":\"\\uZZ00\"}", 0, 0);
	check("a bad \\u: an error", E[ne].ev, -1);
}

static void fields(void)             /* a track's fields cut where a character starts */
{
	char in[1200], t[300];
	struct au_list l = { 0 };
	struct au_hosts h;
	struct au_parse *p = malloc(sizeof *p);
	memset(t, 'a', 254); t[254] = 0;
	snprintf(in, sizeof in, "{\"data\":[{\"id\":\"aaaaaaaaaaaaaaaaaaaaaЖ\",\"title\":\"%sЖ\",\"is_streamable\":true,"
	         "\"access\":{\"stream\":true}}]}", t);
	au_hosts_reset(&h);
	au_parse_begin(p, &l, &h, 0);
	au_parse_feed(p, in, strlen(in));
	check("a track of a cut title", au_parse_end(p) * 10 + (long)l.n, 1);
	if (l.n) {
		check("  the title: 254 bytes, Ж left out", (long)strlen(l.t[0].title), 254);
		check("  the id: 23 bytes, its Ж whole", (long)strlen(l.t[0].id), 23);
	}
	au_list_free(&l);
	free(p);
}

int main(int argc, char **argv)
{
	if (argc != 2) { fprintf(stderr, "auhost <dir>\n"); return 2; }
	cases(argv[1]);
	scanner();
	fields();
	requests();
	hosts();
	sources();
	cache();
	numbers();
	fprintf(stderr, "n32audius: %d checks\n", checks);
	printf("N32AUDIUS END %d WRONG\n", bad);
	return bad != 0;
}
