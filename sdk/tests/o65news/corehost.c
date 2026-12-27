/* О65 o65news: apps/news/newscore.c on the PC. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "newscore.h"

static int bad;
static void check(const char *what, long got, long want)
{
	printf("%-60s %8ld %8ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	bad += got != want;
}
static char *own(const char *s) { char *p = malloc(strlen(s) + 1); return strcpy(p, s); }
static int32_t width(void *ctx, int kind, const char *s, int32_t n)
{
	int32_t k = 0;
	(void)ctx;
	for (int32_t i = 0; i < n; i++) k += ((unsigned char)s[i] & 0xC0) != 0x80;
	return k * (kind == NW_TITLE ? 2 : 1);
}
static void wrapped(const char *what, const char *s, int32_t w, int max, const char *want)      /* the rows with | between */
{
	struct nw_row r[20];
	char b[300] = "";
	int n = nw_wrap(s, w, width, 0, NW_TEXT, r, max);
	for (int i = 0; i < n; i++) sprintf(b + strlen(b), "%s%.*s", i ? "|" : "", (int)r[i].n, r[i].s);
	check(what, strcmp(b, want), 0);
	if (strcmp(b, want)) printf("   got %s\n", b);
}

int main(void)
{
	struct nw_list l;
	check("a list", nw_list_read(&l, own("@1798311120\n1/76\n5|2026-12-25 10:00:00|Second\n7|2026-12-26 09:05:00|First | and more \n5|2026-12-24 10:00:00|The same number\n"
	                                     "8|2026-12-24 10:00:00|Second\n9|2026-12-23 08:00:00|Old\n10|2026-12-23 08:00:00|Old too\nnoise\n11|yesterday|Bad\n12|2026-12-23 08:00:00|\n")), NW_OK);
	check("  its rows", l.n, 4);
	check("  its time", (long)l.got, 1798311120);
	check("  the newest first", (long)(l.it[0].id * 1000 + l.it[1].id * 100 + l.it[2].id * 10 + l.it[3].id), 7000 + 500 + 90 + 10);
	check("  a title with a bar, trimmed", strcmp(l.it[0].title, "First | and more"), 0);
	nw_list_free(&l);
	check("an empty list", nw_list_read(&l, own("1/0\n")) == NW_OK && l.n == 0, 1);
	nw_list_free(&l);
	check("an error", nw_list_read(&l, own("ERROR: invalid category: 1")), NW_E_SERVER);
	nw_list_free(&l);
	check("a page of HTML", nw_list_read(&l, own("<html>\n<body>\n")), NW_E_FORMAT);
	nw_list_free(&l);
	check("nothing", nw_list_read(&l, own("")), NW_E_FORMAT);
	nw_list_free(&l);

	struct nw_art a;
	check("an article", nw_art_read(&a, own("A title\n2026-12-26 18:40:00\nexample.org\n1/1\nOne.  \n\nWHAT NOW?\nSo:\t* a \t*\t* b\nCAT FALLS\n04:14\nNow Playing\n"
	                                        "0 seconds of 4 minutes, 14 seconds\n* c\nNASA\n3:15 is the time.\nEnd\n\n\n\n")), NW_OK);
	char b[400] = "";
	for (int i = 0; i < a.n; i++) sprintf(b + strlen(b), "%d%s|", a.par[i].kind, a.par[i].s);
	check("  its paragraphs", strcmp(b, "0One.|1WHAT NOW?|0So:|2a|2b|2c|1NASA|03:15 is the time.|0End|"), 0);
	check("  title, source", strcmp(a.title, "A title") || strcmp(a.source, "example.org"), 0);
	int n = nw_art_text(&a, b, sizeof b);
	check("  as a text", strcmp(b, "A title\nexample.org, 2026-12-26 18:40\n\nOne.\n\nWHAT NOW?\n\nSo:\n\n* a\n* b\n* c\n\nNASA\n\n3:15 is the time.\n\nEnd\n"), 0);
	check("  cut: its whole length told", nw_art_text(&a, b, 10), n);
	struct nw_page p;
	struct nw_look k = { 12, 24, 18, 2, width, 0 };
	check("  laid out", nw_lay(&p, &a, &k), NW_OK);
	check("  rows: the title's 2, the source, 10", p.n, 13);
	check("  the title's two rows", p.l[0].n == 1 && p.l[1].n == 5 && p.l[1].y - p.l[0].y == 24 && p.l[0].first && !p.l[1].first, 1);
	check("  the source's", p.l[2].kind == NW_FROM && !p.l[2].s, 1);
	int up = 1;
	for (int i = 1; i < p.n; i++) up &= p.l[i].y > p.l[i - 1].y;
	check("  each lower than the one before", up && p.h > p.l[p.n - 1].y, 1);
	nw_page_free(&p);
	nw_art_free(&a);
	char *big = malloc(9000);
	strcpy(big, "T\n2026-12-26 18:40:00\ns\n1/1\n");
	for (int i = 0; i < 1000; i++) strcat(big, "wordy ");
	check("a paragraph of 1000 words", nw_art_read(&a, big) == NW_OK && nw_lay(&p, &a, &k) == NW_OK, 1);
	check("  by two in a row", p.n, 2 + 500);
	nw_page_free(&p);
	nw_art_free(&a);
	check("an article's error", nw_art_read(&a, own("ERROR: no such article")), NW_E_SERVER);
	nw_art_free(&a);
	check("without a date", nw_art_read(&a, own("a\nb\nc\nd\n")), NW_E_FORMAT);
	nw_art_free(&a);
	check("the title only", nw_art_read(&a, own("a")), NW_E_FORMAT);
	nw_art_free(&a);

	wrapped("rows by words", "one two  three four", 9, 20, "one two|three|four");
	wrapped("exactly", "one two", 7, 20, "one two");
	wrapped("a long word cut", "abcdefghij kl", 4, 20, "abcd|efgh|ij|kl");
	wrapped("a long word after another", "a bcdefg", 4, 20, "a|bcde|fg");
	wrapped("two rows, all the rest in the last", "one two three four", 7, 2, "one two|three four");
	wrapped("cut at whole letters", "жжжжж", 2, 20, "жж|жж|ж");
	wrapped("narrower than a letter", "жж", 0, 20, "ж|ж");
	wrapped("nothing", "  ", 7, 2, "");

	int d[5];
	check("a date", nw_date("2026-12-26 18:40:00", d) && d[0] == 2026 && d[1] == 12 && d[2] == 26 && d[3] == 18 && d[4] == 40, 1);
	check("a 13th month", nw_date("2026-13-26 18:40:00", d), 0);
	check("cut short", nw_date("2026-12-26", d), 0);
	nw_name("Village clock's 1st: \"runs\" / backwards!", b, 60);
	check("a file's name", strcmp(b, "Village clocks 1st runs backwards"), 0);
	nw_name("Researchers teach an old plotter to draw snowflakes", b, 40);
	check("  cut at a word", strcmp(b, "Researchers teach an old plotter to"), 0);
	nw_name("???", b, 40);
	check("  of nothing", strcmp(b, "article"), 0);

	static struct nw_marks m;
	for (uint32_t i = 1; i <= NW_MARKS + 2; i++) nw_mark(&m, i);
	nw_mark(&m, 50);
	check("marks: the oldest go", m.n == NW_MARKS && !nw_marked(&m, 2) && nw_marked(&m, 3) && nw_marked(&m, NW_MARKS + 2), 1);
	printf("corehost: %d WRONG\n", bad);
	return bad != 0;
}
