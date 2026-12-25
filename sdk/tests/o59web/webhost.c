/* О59 o59web: apps/burrow/webcore.c on the PC. No arguments: the checks ("<what> ok" / "<what> WRONG ...", "WEB END <n> WRONG").
 * webhost FILE [WIDTH]: a page's rows, to look at (8 pixels a letter). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "webcore.h"
#include "gif.h"

static int bad;
static void ck(const char *what, int ok) { printf("%s %s\n", what, ok ? "ok" : "WRONG"); bad += !ok; }
static void cks(const char *what, const char *got, const char *want)
{
	if (!strcmp(got, want)) printf("%s ok\n", what);
	else { printf("%s WRONG: [%s], want [%s]\n", what, got, want); bad++; }
}
static int32_t mono(void *ctx, int style, const char *s, int32_t n)
{
	(void)ctx; (void)style;
	int32_t c = 0;
	for (int32_t i = 0; i < n; i++) c += ((unsigned char)s[i] & 0xC0) != 0x80;
	return c * 8;
}
/* the rows as text: "indent|kind letter|pieces", a link {..}, bold *..*, an object <kind name=value> */
static char out[1 << 20];
static char *buf;
static struct bh_doc d;
static void dump(int32_t width)
{
	char *o = out, *oe = out + sizeof out - 400;
	*o = 0;
	if (bh_lay(&d, width, mono, 0)) { strcpy(out, "(lay failed)"); return; }
	for (int32_t i = 0; i < d.nrow && o < oe; i++) {
		struct bh_row *r = &d.row[i];
		o += sprintf(o, "%d%c", r->indent, "P123M-"[r->kind]);
		if (r->num >= 0) o += sprintf(o, "#%d", r->num);
		if (r->quote) o += sprintf(o, ">");
		o += sprintf(o, "|");
		for (int32_t k = r->seg; k < r->seg + r->nseg && o < oe; k++) {
			struct bh_seg *g = &d.seg[k];
			if (g->obj >= 0) { struct bh_obj *b = &d.obj[g->obj]; o += sprintf(o, "<%d %.60s=%.60s>", b->kind, b->name, b->value); continue; }
			o += sprintf(o, "%s%s%.*s%s%s", g->link >= 0 ? "{" : "", g->style == BS_BOLD ? "*" : "", (int)(g->len > 200 ? 200 : g->len), g->s, g->style == BS_BOLD ? "*" : "", g->link >= 0 ? "}" : "");
		}
		o += sprintf(o, "\n");
	}
}
static void page(const char *html)
{
	bh_free(&d);
	free(buf);
	uint32_t n = (uint32_t)strlen(html);
	buf = malloc(n + 1);                    /* its own size: ASan sees a byte past */
	memcpy(buf, html, n + 1);
	if (bh_parse(&d, buf, n)) ck("parse", 0);
}
static void rows(const char *what, const char *html, int32_t cols, const char *want) { page(html); dump(cols * 8); cks(what, out, want); }
/* what must hold for any page */
static int sane(int32_t width)
{
	int32_t y = 0, s = 0;
	for (int32_t i = 0; i < d.nrow; i++) {
		struct bh_row *r = &d.row[i];
		if (r->y < y || r->h <= 0 || r->seg != s) return 0;
		y = r->y + r->h;
		s += r->nseg;
		int32_t x = 0;
		for (int32_t k = r->seg; k < s; k++) {
			struct bh_seg *g = &d.seg[k];
			if (g->x < x || g->link >= d.nlink || g->obj >= d.nobj) return 0;
			x = g->x + g->w;
			if (g->obj < 0 && (g->s < buf || g->len < 0)) return 0;
		}
		if (x > width + 8 && r->nseg > 1) return 0;
	}
	return s == d.nseg && y <= d.height;
}
static uint32_t rnd = 1;
static uint32_t rn(uint32_t n) { rnd = rnd * 1103515245u + 12345u; return (rnd >> 12) % n; }
static const char RICH[] = "<!DOCTYPE html><html><head><title>A &amp; B</title><meta charset=utf-8><style>p{}</style><script>if(a<b)x('</p>')</script></head><body>"
	"<h1 align=center>Head</h1><p>One <b>two <a href=\"/x?a=1&amp;b=2\">three</a></b> four.<ul><li>a<li>b<ol><li>c</ol></ul><pre> x\n  y</pre>"
	"<table><tr><td>1<td>2</table><form action=/s><input name=q value='v'><select name=s><option value=1>uno<option selected>due</select><textarea name=t>a\nb</textarea>"
	"<input type=submit value=Go></form><img src=a.png width=100 height=50 alt=pic><blockquote>q &copy; &#1078;</blockquote><hr>end<!-- c --></body></html>";

int main(int argc, char **argv)
{
	if (argc > 1) {
		FILE *f = fopen(argv[1], "rb");
		if (!f) return 1;
		char *b = malloc(1 << 22);
		uint32_t n = (uint32_t)fread(b, 1, 1 << 22, f), m;
		fclose(f);
		int cs = bh_sniff(argc > 3 ? argv[3] : "", b, n), w = argc > 2 ? atoi(argv[2]) : 694;
		buf = bh_utf8(b, n, cs, &m);
		bh_parse(&d, buf, m);
		dump(w);
		printf("charset %d, title [%s], %d blocks, %d runs, %d links, %d objects, %d rows, height %d, scripts %d, chars %d, needs scripts %d, sane %d\n%s", cs, d.title,
		       (int)d.nbl, d.nrun, d.nlink, d.nobj, d.nrow, d.height, d.scripts, d.chars, bh_needs_scripts(&d), sane(w), out);
		bh_free(&d); free(buf); free(b);
		return 0;
	}
	/* HTTP */
	struct bh_head h;
	const char *a = "HTTP/1.1 301 Moved\r\nContent-Type: Text/HTML; charset=\"KOI8-R\"\r\nlocation: https://h/x\r\nContent-Length: 12\r\n\r\nbody";
	ck("http: whole", bh_http(a, (uint32_t)strlen(a), &h) == (int)strlen(a) - 4 && h.status == 301 && h.length == 12 && !h.chunked);
	cks("http: type", h.type, "text/html"); cks("http: charset", h.charset, "KOI8-R"); cks("http: location", h.location, "https://h/x");
	int early = 0;
	for (uint32_t n = 0; n < strlen(a) - 4; n++) early |= bh_http(a, n, &h) != 0;
	ck("http: not whole yet", !early);
	ck("http: bare newlines", bh_http("HTTP/1.0 200 OK\nA: b\n\nx", 23, &h) == 22 && h.status == 200);
	ck("http: not HTTP", bh_http("<html>", 6, &h) == -1 && bh_http("HTTP/1.0 zz\r\n\r\n", 15, &h) == -1);
	bh_http("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", 47, &h);
	ck("http: chunked told", h.chunked);
	char c1[] = "5\r\nhello\r\n6;x=1\r\n world\r\n0\r\n\r\n";
	int32_t cn = bh_unchunk(c1, sizeof c1 - 1);
	ck("chunks", cn == 11 && !memcmp(c1, "hello world", 11));
	char c2[] = "a\r\nhel";
	ck("chunks: cut", bh_unchunk(c2, sizeof c2 - 1) == 3 && !memcmp(c2, "hel", 3));
	char c3[] = "zz\r\n", c4[] = "FFFFFFFFF\r\nx";
	ck("chunks: wrong", bh_unchunk(c3, 4) == -1 && bh_unchunk(c4, sizeof c4 - 1) == -1);
	/* charsets */
	uint32_t n;
	char *u = bh_utf8("\xCF\xF0\xE8\xE2\xE5\xF2 \xB9", 8, BC_1251, &n); cks("cp1251", u, "Привет №"); free(u);
	u = bh_utf8("\xF0\xD2\xC9\xD7\xC5\xD4", 6, BC_KOI8, &n); cks("koi8-r", u, "Привет"); free(u);
	u = bh_utf8("caf\xE9 \x93x\x94", 8, BC_1252, &n); cks("cp1252", u, "café “x”"); free(u);
	u = bh_utf8("\xEF\xBB\xBFж\xFF!", 7, BC_UTF8, &n); cks("utf-8: mark dropped, a bad byte", u, "ж\xEF\xBF\xBD!"); free(u);
	ck("sniff: told", bh_sniff("koi8-r", "<meta charset=utf-8>", 20) == BC_KOI8);
	ck("sniff: meta", bh_sniff("", "<meta http-equiv=x content='text/html; charset=windows-1251'>", 61) == BC_1251 && bh_sniff("", "<META CHARSET=\"koi8-r\">", 23) == BC_KOI8);
	ck("sniff: bytes utf-8", bh_sniff("", "просто текст", (uint32_t)strlen("просто текст")) == BC_UTF8);
	ck("sniff: bytes cp1251", bh_sniff("", "\xCF\xF0\xE8\xE2\xE5\xF2\xCF\xF0\xE8\xE2\xE5\xF2\xCF\xF0\xE8\xE2\xE5\xF2\xCF\xF0\xE8\xE2\xE5\xF2 abc", 28) == BC_1251);
	ck("sniff: bytes koi8-r", bh_sniff("", "\xF0\xD2\xC9\xD7\xC5\xD4\xD2\xC9\xD7\xC5\xD4\xD2\xC9\xD7\xC5\xD4\xD2\xC9\xD7\xC5\xD4\xD2\xC9\xD7 abc", 28) == BC_KOI8);
	ck("sniff: bytes latin", bh_sniff("", "caf\xE9 au lait", 12) == BC_1252);
	/* text */
	rows("words, spaces", "  one \n two<b> three</b>four  <i>five</i>", 80, "0P|one two* three*four five\n");
	rows("a link inside", "<p>see <a href=/x>the rules</a>, then", 80, "0P|see {the rules}, then\n");
	cks("link: address", d.link[0], "/x");
	rows("wrap: words", "<p>one two three four", 9, "0P|one two\n0P|three\n0P|four\n");
	rows("wrap: a word over runs stays whole", "<p>one tw<b>oth</b>ree", 10, "0P|one\n0P|tw*oth*ree\n");
	rows("wrap: a long word cut", "<p>ab abcdefghijkl", 5, "0P|ab\n0P|abcde\n0P|fghij\n0P|kl\n");
	rows("wrap: UTF-8", "<p>жжжжжжж", 5, "0P|жжжжж\n0P|жж\n");
	rows("entities", "&lt;b&gt; &copy;&nbsp;&#1078;&#x436; &mdash; a&b &bogus; ?x=1&copy=2 &#150;", 80, "0P|<b> ©\xC2\xA0жж — a&b &bogus; ?x=1&copy=2 –\n");
	rows("blocks", "a<p>b<div>c</div>d<br>e<br><br>f", 80, "0P|a\n0P|b\n0P|c\n0P|d\n0P|e\n0P|\n0P|f\n");
	rows("headings", "<h1>A</h1><h2>B</h2><h4>C</h4>t", 80, "01|A\n02|B\n03|C\n0P|t\n");
	rows("lists", "<ul><li>a<li>b<ol start=3><li>c<li>d</ol><li>e</ul>f", 80, "20P#0|a\n20P#0|b\n40P#3|c\n40P#4|d\n20P#0|e\n0P|f\n");
	rows("list: the point at its first row only", "<ul><li>aaa bbb</ul>", 6, "20P#0|aaa\n20P|bbb\n");
	rows("pre", "<pre>\na  b\n\n c&lt;</pre>x  y", 80, "0M|a  b\n0M|\n0M| c<\n0P|x y\n");
	rows("pre: cut by letters", "<pre>abcdefgh", 5, "0M|abcde\n0M|fgh\n");
	rows("quote, rule", "<blockquote>q</blockquote><hr>z", 80, "14P>|q\n0-|\n0P|z\n");
	rows("table: cells on a row", "<table><tr><th>a<td>b<tr><td>c<td>d</table>", 80, "0P|*a*b\n0P|cd\n");
	ck("table: a space between", d.seg[1].x == d.seg[0].x + 8 + 20 && d.nseg == 4);
	rows("spaces at a link's edges", "a <a href=x> b <b>c</b> </a> d", 80, "0P|a {b}{* c*} d\n");
	rows("dropped", "a<script>if(x<y)z('<p>')</script><style>b{}</style><!-- <p> x -->b<svg><text>q</text></svg>", 80, "0P|ab\n");
	ck("scripts counted", d.scripts == 1 && bh_needs_scripts(&d));
	page("<title> A &amp;\n B </title><base href='http://h/d/'>x"); cks("title", d.title, "A & B"); cks("base", d.base, "http://h/d/");
	rows("a mere <", "1 < 2 <3", 80, "0P|1 < 2 <3\n");
	rows("a quote with >", "<a href='x' title=\"a>b\">t</a>", 80, "0P|{t}\n");
	rows("a quote never closed", "<a href=\"x>t</a> u", 80, "0P|{t} u\n");
	page("<a href=\"?a=1&amp;b=2&c=3\">t</a>"); cks("link: entities", d.link[0], "?a=1&b=2&c=3");
	rows("not links", "<a name=x>t</a><a href='#top'>u</a><a href='javascript:x()'>v</a>", 80, "0P|tuv\n");
	rows("center", "<center>ab</center>cd", 10, "0P|ab\n0P|cd\n");
	ck("center: x", d.seg[0].x == 32 && d.seg[1].x == 0);
	rows("p align=center ends", "<p align=center>ab</p><div align=center>ef</div>cd", 10, "0P|ab\n0P|ef\n0P|cd\n");
	ck("p align=center: x", d.seg[0].x == 32 && d.seg[1].x == 32 && d.seg[2].x == 0);
	/* objects */
	rows("form", "<form action=/s method=GET>Find: <input name=q size=10 value='a&amp;b'><input type=hidden name=k value=1><input type=submit value=Go></form>", 80,
	     "0P|Find: <1 q=a&b><7 =Go>\n");
	ck("form: its objects", d.nform == 1 && !strcmp(d.form[0].action, "/s") && !d.form[0].post && d.nobj == 3 && d.obj[1].kind == BO_HIDDEN && d.obj[2].form == 0 && d.obj[0].dw == 94);
	page("<select name=s><option value=1>uno <b>x</b><option selected>due &lt;</select> after");
	ck("select", d.nobj == 1 && d.obj[0].nopt == 2 && d.obj[0].opt == 1 && !memcmp(d.obj[0].opts, "1\0uno x\0\1\0due <\0", 16));
	rows("select: text after", "<select name=s><option>a</select> after", 80, "0P|<6 s=> after\n");
	rows("textarea", "<textarea name=t>a &amp;\n<b></textarea>z", 80, "0P|<3 t=a &\n<b>>z\n");
	rows("button", "<button name=b>Go <i>now</i></button>", 80, "0P|<7 b=Go now>\n");
	page("<input type=checkbox name=c checked><input type=radio name=r>"); ck("check, radio", d.obj[0].kind == BO_CHECK && d.obj[0].on && d.obj[1].kind == BO_RADIO && !d.obj[1].on);
	rows("image", "a<img src=p.png width=1000 height=500 alt=Pic><img src=dot.gif width=1 height=1><img src='data:xx'>", 50, "0P|a\n0P|<0 p.png=Pic>\n");
	ck("image: fits the page", d.obj[0].dw == 400 && d.obj[0].dh == 200 && d.row[1].h == 206);
	page("<p>one <a href=x>two</a>"); dump(400);
	const struct bh_seg *g = bh_seg_at(&d, 36, 10);
	ck("the segment at a point", g && g->link == 0 && bh_seg_at(&d, 4, 10)->link == -1 && !bh_seg_at(&d, 300, 10) && !bh_seg_at(&d, 4, 100));
	/* a form's query */
	page("<form action=/s><input name=q value='a b&amp;\xD0\xB6\xE2\x82\xAC\xE4\xB8\xAD'><input type=checkbox name=c checked><input type=checkbox name=d><input type=radio name=r value=2 checked>"
	     "<select name=s><option value=1>uno<option selected>due</select><input type=submit name=go value=Go><input type=submit name=no value=No></form><input name=z value=1><input value=x>");
	char q[200];
	bh_query(&d, 0, 5, BC_UTF8, q, sizeof q); cks("query: utf-8", q, "q=a+b%26%D0%B6%E2%82%AC%E4%B8%AD&c=on&r=2&s=due&go=Go");
	bh_query(&d, 0, -1, BC_1251, q, sizeof q); cks("query: cp1251, no button", q, "q=a+b%26%E6%88%26%2320013%3B&c=on&r=2&s=due");
	bh_query(&d, 0, -1, BC_KOI8, q, sizeof q); ck("query: koi8-r", !strncmp(q, "q=a+b%26%D6%26%238364%3B", 24));
	bh_query(&d, -1, -1, BC_UTF8, q, sizeof q); cks("query: outside the form", q, "z=1");
	ck("query: too long", bh_query(&d, 0, -1, BC_UTF8, q, 20) == -1 && strlen(q) < 20);
	const char *ov;
	ck("option", !strcmp(bh_option(&d.obj[4], 0, &ov), "uno") && !strcmp(ov, "1") && !strcmp(bh_option(&d.obj[4], 1, &ov), "due") && !strcmp(ov, "due") && !bh_option(&d.obj[4], 2, 0));
	/* GIF: gif.h by mkgif.py (PIL's files, the pixels wanted) */
	for (unsigned k = 0; k < sizeof GIFS / sizeof GIFS[0]; k++) {
		int gw = 0, gh = 0;
		uint16_t *px = 0;
		int r = bh_gif(GIFS[k].b, GIFS[k].n, 0x1234, &gw, &gh, &px);
		ck(GIFS[k].name, !r && gw == GIFS[k].w && gh == GIFS[k].h && !memcmp(px, GIFS[k].px, (size_t)gw * (size_t)gh * 2));
		free(px);
		for (int f = 0; f < 600; f++) {         /* cut, spoiled: no crash */
			uint32_t m = f % 2 ? rn(GIFS[k].n) : GIFS[k].n;
			uint8_t *t = malloc(m + 1);
			memcpy(t, GIFS[k].b, m);
			if (m) for (uint32_t i = rn(6); i--;) t[rn(m)] = (uint8_t)rn(256);
			px = 0;
			if (!bh_gif(t, m, 0, &gw, &gh, &px)) free(px);
			free(t);
		}
	}
	/* any bytes: no crash (ASan), the rows sane at any width */
	int ok = 1;
	for (int k = 0; k < 4000 && ok; k++) {
		char t[sizeof RICH];
		uint32_t m = k % 2 ? rn(sizeof RICH) : sizeof RICH - 1;
		memcpy(t, RICH, sizeof t);
		for (uint32_t i = rn(12); i--;) t[rn(sizeof RICH - 1)] = "<>&;\"'/= \n!-a\xD0"[rn(14)];
		t[m] = 0;
		page(t);
		int32_t w = 40 + (int32_t)rn(700);
		if (bh_lay(&d, w, mono, 0) || !sane(w)) { printf("fuzz %d, width %d: [%s]\n", k, (int)w, t); ok = 0; }
	}
	ck("fuzz", ok);
	bh_free(&d);
	free(buf);
	printf("WEB END %d WRONG\n", bad);
	return bad != 0;
}
