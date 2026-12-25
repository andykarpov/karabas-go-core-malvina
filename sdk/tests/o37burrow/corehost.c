/* О37 o37burrow: burrowcore.c on the PC (addresses, Gopher menus, Gemini headers and gemtext, rows). Prints "<what> ok" or
 * "<what> WRONG ..." per check and "CORE END <n> WRONG". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "burrowcore.h"

static int bad;
static void ck(const char *what, int ok) { if (ok) printf("%s ok\n", what); else { printf("%s WRONG\n", what); bad++; } }
static void cks(const char *what, const char *got, const char *want)
{
	if (!strcmp(got, want)) printf("%s ok\n", what);
	else { printf("%s WRONG: [%s], want [%s]\n", what, got, want); bad++; }
}
static int32_t mono(void *ctx, int style, const char *s, int32_t n)        /* 8 px a character */
{
	(void)ctx; (void)style;
	int c = 0;
	for (int32_t i = 0; i < n; i++) c += ((unsigned char)s[i] & 0xC0) != 0x80;
	return c * 8;
}
static void url(const char *what, const char *in, const char *want)        /* parse + format */
{
	struct bu_url u;
	char o[1200] = "(parse failed)";
	if (!bu_parse(in, &u)) bu_format(&u, o, sizeof o);
	cks(what, o, want);
}
static void res(const char *what, const char *base, const char *ref, const char *want)
{
	char o[1200] = "(failed)";
	bu_resolve(base, ref, o, sizeof o);
	cks(what, o, want);
}
int main(void)
{
	struct bu_url u;
	char o[1200];
	/* addresses */
	ck("parse: gopher", !bu_parse("gopher://gopher.floodgap.com/1/world", &u) && u.scheme == BU_GOPHER && u.port == 70 && u.type == '1'
	   && !strcmp(u.host, "gopher.floodgap.com") && !strcmp(u.path, "/world"));
	ck("parse: gopher root", !bu_parse("gopher://sdf.org", &u) && u.type == '1' && !u.path[0]);
	ck("parse: gopher port", !bu_parse("gopher://Host.ORG:7070/0/a%20b.txt", &u) && u.port == 7070 && u.type == '0'
	   && !strcmp(u.path, "/a b.txt") && !strcmp(u.host, "host.org"));
	ck("parse: gopher search", !bu_parse("gopher://h/7/v2/vs%09malvina os", &u) && u.type == '7' && !strcmp(u.path, "/v2/vs")
	   && !strcmp(u.query, "malvina os"));
	ck("parse: gemini", !bu_parse("gemini://geminiprotocol.net/docs/?q=1", &u) && u.scheme == BU_GEMINI && u.port == 1965
	   && !strcmp(u.path, "/docs/") && !strcmp(u.query, "q=1"));
	ck("parse: gemini no path", !bu_parse("GEMINI://Example.org", &u) && !strcmp(u.path, "/") && !strcmp(u.host, "example.org"));
	ck("parse: bare host = gopher", !bu_parse("sdf.org/1/users", &u) && u.scheme == BU_GOPHER && u.type == '1' && !strcmp(u.path, "/users"));
	ck("parse: empty = start", !bu_parse("  ", &u) && u.scheme == BU_START);
	ck("parse: about:start", !bu_parse("about:start", &u) && u.scheme == BU_START);
	ck("parse: https", !bu_parse("https://example.org/x", &u) && u.scheme == BU_HTTPS && u.port == 443);
	ck("parse: mailto other", !bu_parse("mailto:a@b.c", &u) && u.scheme == BU_OTHER);
	ck("parse: ftp other", !bu_parse("ftp://h/x", &u) && u.scheme == BU_OTHER);
	ck("parse: host:port gopher", !bu_parse("h.org:7070/0/x", &u) && u.scheme == BU_GOPHER && u.port == 7070);
	ck("parse: bad port", bu_parse("gemini://h:99999/", &u) == -1);
	ck("parse: no host", bu_parse("gemini:///x", &u) == -1);
	ck("parse: port junk", bu_parse("gemini://h:12x/", &u) == -1);
	url("format: gopher root", "gopher://sdf.org", "gopher://sdf.org/");
	url("format: gopher item", "gopher://h:7070/0/a%20b.txt", "gopher://h:7070/0/a%20b.txt");
	url("format: gopher search", "gopher://h/7/v2/vs%09malvina os", "gopher://h/7/v2/vs%09malvina%20os");
	url("format: default port gone", "gemini://h:1965/a", "gemini://h/a");
	url("format: gemini query", "gemini://h/s?x%20y", "gemini://h/s?x%20y");
	/* links */
	res("resolve: relative", "gemini://h/a/b/c.gmi", "d.gmi", "gemini://h/a/b/d.gmi");
	res("resolve: dot-dot", "gemini://h/a/b/c.gmi", "../d/", "gemini://h/a/d/");
	res("resolve: two dot-dots past root", "gemini://h/a/c.gmi", "../../x", "gemini://h/x");
	res("resolve: absolute path", "gemini://h:1966/a/b", "/z?q", "gemini://h:1966/z?q");
	res("resolve: network path", "gemini://h/a", "//other.org/p", "gemini://other.org/p");
	res("resolve: query only", "gemini://h/a/b?old", "?new", "gemini://h/a/b?new");
	res("resolve: scheme kept", "gemini://h/a", "gopher://g/1/x", "gopher://g/1/x");
	res("resolve: fragment dropped", "gemini://h/a/", "b#top", "gemini://h/a/b");
	res("resolve: dot", "gemini://h/a/b", "./", "gemini://h/a/");
	/* requests */
	bu_parse("gopher://h/7/vs%09two words", &u); bu_request(&u, o, sizeof o); cks("request: gopher search", o, "/vs\ttwo words\r\n");
	bu_parse("gopher://h/", &u); bu_request(&u, o, sizeof o); cks("request: gopher root", o, "\r\n");
	bu_parse("gemini://h:1966/x", &u); bu_request(&u, o, sizeof o); cks("request: gemini", o, "gemini://h:1966/x\r\n");
	/* a Gopher menu */
	char m[] = "iWelcome\tfake\t(NULL)\t0\r\n1Docs\t/docs\tg.org\t70\r\n0Read me\t/r.txt\tg.org\t7070\r\n"
	           "7Search\t/vs\tsearch.org\t70\r\nhWeb\tURL:https://example.org/\tg.org\t70\r\nplain line\r\n3Oops\t\terror.host\t1\r\n.\r\n1After\t/\th\t70\r\n";
	struct bu_item it[16];
	int n = bu_menu(m, (uint32_t)strlen(m), it, 16);
	ck("menu: 7 items, '.' ends", n == 7);
	ck("menu: info", it[0].type == 'i' && !strcmp(it[0].text, "Welcome"));
	ck("menu: dir", it[1].type == '1' && !strcmp(it[1].sel, "/docs") && !strcmp(it[1].host, "g.org") && it[1].port == 70);
	ck("menu: port", it[2].port == 7070);
	ck("menu: no tab = info", it[5].type == 'i' && !strcmp(it[5].text, "plain line"));
	ck("menu: info no link", bu_item_url(&it[0], o, sizeof o) == -1);
	ck("menu: error no link", bu_item_url(&it[6], o, sizeof o) == -1);
	bu_item_url(&it[2], o, sizeof o); cks("menu: text url", o, "gopher://g.org:7070/0/r.txt");
	bu_item_url(&it[1], o, sizeof o); cks("menu: dir url", o, "gopher://g.org/1/docs");
	bu_item_url(&it[4], o, sizeof o); cks("menu: URL: selector", o, "https://example.org/");
	/* Gemini headers */
	int st;
	char meta[64];
	ck("header: 20", bu_gem_header("20 text/gemini; lang=ru\r\nbody", 30, &st, meta, sizeof meta) == 25 && st == 20
	   && !strcmp(meta, "text/gemini; lang=ru"));
	ck("header: not whole yet", bu_gem_header("20 text/gem", 11, &st, meta, sizeof meta) == 0);
	ck("header: 10 input", bu_gem_header("10 Your name?\r\n", 15, &st, meta, sizeof meta) == 15 && st == 10 && !strcmp(meta, "Your name?"));
	ck("header: 31 redirect", bu_gem_header("31 gemini://x/\r\n", 17, &st, meta, sizeof meta) > 0 && st == 31);
	ck("header: no meta", bu_gem_header("51\r\n", 4, &st, meta, sizeof meta) == 4 && st == 51 && !meta[0]);
	ck("header: junk", bu_gem_header("HTTP/1.1 200\r\n", 14, &st, meta, sizeof meta) == -1);
	ck("header: status 70", bu_gem_header("70 x\r\n", 6, &st, meta, sizeof meta) == -1);
	/* О59.3: the gateway's address */
	char ga[90];
	ck("gate: a bare address", !bu_gate("192.168.1.5", ga, sizeof ga)); cks("gate: http and the port added", ga, "http://192.168.1.5:8059");
	ck("gate: its own port", !bu_gate(" http://pc:81/x", ga, sizeof ga)); cks("gate: the port kept", ga, "http://pc:81");
	ck("gate: none", !bu_gate("", ga, sizeof ga) && !ga[0]);
	ck("gate: not an address", bu_gate("/x", ga, sizeof ga) && bu_gate("https://pc", ga, sizeof ga) && bu_gate("pc:0", ga, sizeof ga));
	ck("gate: at home", bu_home("http://192.168.1.5:8059") && bu_home("http://10.0.0.2") && bu_home("http://172.31.0.1:1") && bu_home("http://127.0.0.1:9") && bu_home("http://pc:8059") && bu_home("http://pc.local:8059"));
	ck("gate: not at home", !bu_home("") && !bu_home("http://8.8.8.8:8059") && !bu_home("http://172.32.0.1") && !bu_home("http://gate.example.org:8059") && !bu_home("http://192.168.1.5.example.org") && !bu_home("http://192.169.1.5"));
	/* О48: files */
	ck("file: Gopher types", bu_file_type('9') && bu_file_type('5') && bu_file_type('s') && !bu_file_type('0') && !bu_file_type('1') && !bu_file_type('I') && !bu_file_type(0));
	ck("file: Gemini types", bu_file_meta("application/zip") && bu_file_meta("audio/ogg") && !bu_file_meta("text/plain") && !bu_file_meta("image/png") && !bu_file_meta(""));
	ck("file: size", bu_meta_size("application/zip; size=12345") == 12345 && bu_meta_size("a/b;x=1;size=7;y=2") == 7);
	ck("file: no size", !bu_meta_size("application/zip") && !bu_meta_size("a/b; size=12x") && !bu_meta_size("a/b; size=99999999999") && !bu_meta_size("a/b; resize=5"));
	struct bu_url fu;
	char fn[24];
	bu_parse("gopher://h/9/files/a:b?.zip", &fu); bu_file_name(&fu, fn, sizeof fn); cks("file: name for FAT", fn, "a_b_.zip");
	bu_parse("gemini://h/d/%D0%B0%20b.tar", &fu); bu_file_name(&fu, fn, sizeof fn); cks("file: name decoded", fn, "а b.tar");
	bu_parse("gemini://h/d/%2e%2E%2Fx", &fu); bu_file_name(&fu, fn, sizeof fn); cks("file: name: no way up", fn, ".._x");
	bu_parse("gemini://h/d/..%20", &fu); bu_file_name(&fu, fn, sizeof fn); cks("file: name: only dots", fn, "file");
	bu_parse("gopher://h/9/files/", &fu); bu_file_name(&fu, fn, sizeof fn); cks("file: no name", fn, "file");
	bu_parse("gopher://h/9/ааааааааааааааа", &fu); bu_file_name(&fu, fn, sizeof fn); cks("file: name cut by characters", fn, "ааааааааааа");
	/* gemtext */
	char g[] = "# Title\n## Sub\n### Small\nText line\n=> gemini://a/ Label\n=>/rel\n* item\n> quote\n```alt\n# not a head\n```\n=>\n";
	struct bu_gline gl[32];
	n = bu_gemtext(g, (uint32_t)strlen(g), gl, 32);
	ck("gemtext: 10 lines", n == 10);
	ck("gemtext: kinds", n == 10 && gl[0].kind == G_H1 && gl[1].kind == G_H2 && gl[2].kind == G_H3 && gl[3].kind == G_TEXT && gl[4].kind == G_LINK
	   && gl[5].kind == G_LINK && gl[6].kind == G_ITEM && gl[7].kind == G_QUOTE && gl[8].kind == G_PRE && gl[9].kind == G_TEXT);
	ck("gemtext: link", !strcmp(gl[4].url, "gemini://a/") && !strcmp(gl[4].text, "Label"));
	ck("gemtext: link no label", !strcmp(gl[5].url, "/rel") && !strcmp(gl[5].text, "/rel"));
	ck("gemtext: heading text", !strcmp(gl[0].text, "Title") && !strcmp(gl[6].text, "item") && !strcmp(gl[7].text, "quote"));
	ck("gemtext: pre as is", !strcmp(gl[8].text, "# not a head"));
	/* rows */
	char g2[] = "one two three four five six seven\n=> /x A link with a long label here\n```\nabcdefghijklmnopqrstuvwxyz0123456789\n```\nдва слова\n";
	struct bu_page p = { 0 };
	p.kind = BU_P_GEMTEXT;
	p.gl = gl;
	p.nitem = bu_gemtext(g2, (uint32_t)strlen(g2), gl, 32);
	ck("lay: ok", !bu_lay(&p, 15 * 8, mono, 0));
	ck("lay: words wrapped", p.nrow >= 3 && p.row[0].len == 13 && !strncmp(p.row[0].s, "one two three", 13) && !strncmp(p.row[1].s, "four five six", 13));
	int lr = -1;
	for (int k = 0; k < p.nrow; k++) if (p.row[k].link == 1) { lr = k; break; }
	ck("lay: link icon on its first row only", lr >= 0 && p.row[lr].icon == '>' && p.row[lr + 1].link == 1 && p.row[lr + 1].icon == 0);
	ck("lay: one link", p.nlink == 1);
	int pr = -1;
	for (int k = 0; k < p.nrow; k++) if (p.row[k].style == S_MONO) pr = k;
	ck("lay: pre not wrapped", pr >= 0 && p.row[pr].len == 36);
	ck("lay: UTF-8 by characters", p.row[p.nrow - 1].len == (int)strlen("два слова"));
	bu_link_url(&p, "gemini://h/a/b", 1, o, sizeof o); cks("lay: link url", o, "gemini://h/x");
	ck("lay: not a link", bu_link_url(&p, "gemini://h/a/b", 0, o, sizeof o) == -1);
	char t[] = "short\r\nabcdefghijklmnopqrstuvwxyz\r\n\r\nend\n.\r\n";
	struct bu_page tp = { 0 };
	tp.kind = BU_P_TEXT;
	tp.text = t;
	ck("text: ok", !bu_lay(&tp, 10 * 8 + 10, mono, 0));
	ck("text: long line by characters", tp.nrow == 6 && tp.row[1].len == 10 && tp.row[3].len == 6 && tp.row[4].len == 0);
	free(p.row);
	free(tp.row);
	printf("CORE END %d WRONG\n", bad);
	return bad != 0;
}
