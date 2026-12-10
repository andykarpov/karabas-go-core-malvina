/* Б1.2 b1note: notecore.c (Notepad's rows, moves, view, search count, replace) and edcore's ed_match / ed_find_back
 * on the PC. A line a check: "what got want ok|WRONG"; the last line the count. */
#include <stdio.h>
#include <string.h>
#include "notecore.h"
#include "keys.h"

static int bad, good;
static void check(const char *what, long got, long want)
{
	printf("%-64s %8ld %8ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got == want) good++; else bad++;
}
static void load(struct ed *e, const char *t) { ed_free(e); ed_init(e); ed_load(e, t, (int32_t)strlen(t)); }
static char out[4096];
static const char *text(struct ed *e) { int32_t n = ed_save(e, out); out[n] = 0; return out; }
static void key(struct ed *e, struct nview *v, uint32_t k, int32_t h) { if (!nc_key(e, v, k, h)) ed_key(e, k, h); }

int main(void)
{
	struct ed e;
	ed_init(&e);
	/* rows: "aaa bbb ccc" by 8 (and 7: the space hangs): "aaa bbb " | "ccc"; by 6: "aaa " "bbb " "ccc"; a long word cut */
	load(&e, "aaa bbb ccc\nabcdefghij\n\nx\ty z\n   ");
	check("next by 8: after the space", nc_next(&e, 0, 0, 8), 8);
	check("next by 8 then: the end", nc_next(&e, 0, 8, 8), 11);
	check("rows by 8", nc_rows(&e, 0, 8), 2);
	check("rows by 7: the space past the edge hangs", nc_rows(&e, 0, 7), 2);
	check("rows by 6", nc_rows(&e, 0, 6), 3);
	check("next by 6: after aaa_", nc_next(&e, 0, 0, 6), 4);
	check("rows by 3: the spaces hang", nc_rows(&e, 0, 3), 3);
	check("next by 3: aaa + space", nc_next(&e, 0, 0, 3), 4);
	check("a word longer than the row: cut at 4", nc_next(&e, 1, 0, 4), 4);
	check("rows of it by 4", nc_rows(&e, 1, 4), 3);
	check("an empty line: 1 row", nc_rows(&e, 2, 4), 1);
	check("a tab: x then column 8 (by 11: one row)", nc_rows(&e, 3, 11), 1);
	check("  by 9: the space hangs, z (byte 4) on the next", nc_next(&e, 3, 0, 9), 4);
	check("a tab: by 8 the tab's end is 8, fits; y on the next", nc_next(&e, 3, 0, 8), 2);
	check("spaces only: 1 row by 2", nc_rows(&e, 4, 2), 1);
	check("no wrap: a row", nc_rows(&e, 0, NC_NOWRAP), 1);
	int32_t s;
	check("row of byte 9 by 8", nc_row(&e, 0, 9, 8, &s), 1);
	check("its start", s, 8);
	check("row of byte 8 (a row's start) by 8", nc_row(&e, 0, 8, 8, &s), 1);
	check("row of byte 11 (the end) by 8", nc_row(&e, 0, 11, 8, 0), 1);
	check("row of byte 7 by 8", nc_row(&e, 0, 7, 8, 0), 0);
	check("start of row 2 by 6", nc_start(&e, 0, 2, 6), 8);
	check("start of row 9 by 6: the last's", nc_start(&e, 0, 9, 6), 8);
	check("col of byte 10 in the row at 8", nc_col(&e, 0, 8, 10), 2);
	check("col after a tab", nc_col(&e, 3, 0, 2), 8);
	check("x at row 0 col 99 by 8: before its end", nc_x_at(&e, 0, 0, 99, 8), 7);
	check("x at row 1 col 99 by 8: the line's end", nc_x_at(&e, 0, 1, 99, 8), 11);
	check("x at row 1 col 1 by 8", nc_x_at(&e, 0, 1, 1, 8), 9);
	check("x at col 5 in a tab: before it", nc_x_at(&e, 3, 0, 5, NC_NOWRAP), 1);
	check("x at col 8: after the tab", nc_x_at(&e, 3, 0, 8, NC_NOWRAP), 2);
	/* UTF-8: columns by characters */
	load(&e, "абв где жзи");
	check("utf-8: next by 4 (абв + the space)", nc_next(&e, 0, 0, 4), 7);
	check("utf-8: col of byte 6", nc_col(&e, 0, 0, 6), 3);
	check("utf-8: x at col 2", nc_x_at(&e, 0, 0, 2, NC_NOWRAP), 4);

	/* moves by rows: "aaa bbb ccc ddd" by 8: "aaa bbb " "ccc ddd"; then "e" */
	struct nview v = { 8, 0, 0, 0, -1 };
	load(&e, "aaa bbb ccc ddd\ne\nfff ggg hhh");
	e.y = 0; e.x = 2;
	key(&e, &v, K_DOWN, 5);
	check("Down: row 1 of line 0, col 2", e.x, 10);
	check("  line", e.y, 0);
	key(&e, &v, K_DOWN, 5);
	check("Down: line 1, col 1 (its end)", e.x, 1);
	check("  line", e.y, 1);
	key(&e, &v, K_DOWN, 5);
	check("Down: line 2 col 2 (the column kept)", e.x, 2);
	key(&e, &v, K_UP, 5); key(&e, &v, K_UP, 5);
	check("Up Up: line 0 row 1 col 2", e.x, 10);
	check("  line", e.y, 0);
	key(&e, &v, K_END, 5);
	check("End on the last row: the line's end", e.x, 15);
	key(&e, &v, K_UP, 5);
	check("Up from col 7: row 0 before its end (byte 7)", e.x, 7);
	key(&e, &v, K_HOME, 5);
	check("Home: the row's start", e.x, 0);
	key(&e, &v, K_DOWN | K_SHIFT, 5);
	check("Shift+Down selects: anchor line", e.ay, 0);
	check("  anchor byte", e.ax, 0);
	check("  cursor", e.x, 8);
	key(&e, &v, K_END, 5);
	check("End (a row's end not the last: the line's end): no selection", e.ay, -1);
	e.y = 0; e.x = 9;
	key(&e, &v, K_HOME, 5);
	check("Home on row 1: byte 8", e.x, 8);
	e.y = 0; e.x = 3;
	key(&e, &v, K_END, 5);
	check("End on row 0: before its last (the space)", e.x, 7);
	e.y = 0; e.x = 3;
	key(&e, &v, K_UP, 5);
	check("Up on the first row: its start", e.x, 0);
	e.y = 2; e.x = 9;
	key(&e, &v, K_DOWN, 5);
	check("Down on the last row: the end", e.x, 11);
	e.y = 0; e.x = 1; v.want = -1;
	key(&e, &v, K_PGDN, 3);
	check("PgDn by 3: 2 rows down: line 1", e.y, 1);
	check("  the top moved 2 rows: line 1", v.tl, 1);
	key(&e, &v, 'X', 3);
	check("a character: edcore's", (long)strcmp(text(&e), "aaa bbb ccc ddd\neX\nfff ggg hhh"), 0);
	check("Ctrl+Home: edcore's", nc_key(&e, &v, K_HOME | K_CTRL, 3), 0);

	/* the view */
	v = (struct nview){ 8, 0, 0, 0, -1 };
	load(&e, "aaa bbb ccc ddd\ne\nfff ggg hhh\nz");
	e.y = 3; e.x = 0;
	nc_show(&e, &v, 2, 8);
	check("show the last line in 2 rows: top line 2", v.tl, 2);
	check("  its row 1", v.tr, 1);
	e.y = 0; e.x = 9;
	nc_show(&e, &v, 2, 8);
	check("show line 0 row 1: top", v.tl, 0);
	check("  row", v.tr, 1);
	nc_scroll(&e, &v, -5);
	check("scroll up 5: the start", v.tl * 10 + v.tr, 0);
	nc_scroll(&e, &v, 3);
	check("scroll down 3: line 2 row 0", v.tl * 10 + v.tr, 20);
	nc_scroll(&e, &v, 99);
	check("scroll down far: the last row", v.tl * 10 + v.tr, 30);
	v.tl = 0; v.tr = 0;
	int32_t y, x;
	nc_hit(&e, &v, 1, 2, &y, &x);
	check("hit row 1 col 2: line 0 byte 10", y * 100 + x, 10);
	nc_hit(&e, &v, 2, 9, &y, &x);
	check("hit row 2 col 9: line 1 its end", y * 100 + x, 101);
	nc_hit(&e, &v, 0, 30, &y, &x);
	check("hit row 0 past it: before its end", y * 100 + x, 7);
	nc_hit(&e, &v, 9, 0, &y, &x);
	check("hit below: the text's end", y * 100 + x, 301);
	struct nview nw = { NC_NOWRAP, 0, 0, 0, -1 };
	e.y = 0; e.x = 15;
	nc_show(&e, &nw, 3, 6);
	check("no wrap: left so the cursor shows", nw.left, 10);
	nc_hit(&e, &nw, 0, 2, &y, &x);
	check("no wrap: hit col 2 + left 10", x, 12);
	e.y = 0; e.x = 0;
	nc_show(&e, &nw, 3, 6);
	check("no wrap: back to the left", nw.left, 0);

	/* search: count, back, replace */
	load(&e, "стр Стр\nабв стр\nстрстр");
	int32_t at;
	check("count (case)", nc_count(&e, "стр", 0, &at), 4);
	check("count (any case)", nc_count(&e, "стр", 1, &at), 5);
	check("  none selected: at 0", at, 0);
	e.y = 1; e.x = 0;
	ed_find(&e, "стр", 1);
	check("find from line 1: there, byte 7", e.ay * 100 + e.ax, 107);
	nc_count(&e, "стр", 1, &at);
	check("  it is the 3rd", at, 3);
	check("back: the one before (line 0, byte 7)", ed_find_back(&e, "стр", 1), 1);
	check("  where", e.ay * 100 + e.ax, 7);
	ed_find_back(&e, "стр", 1);
	check("back again: line 0 byte 0", e.ay * 100 + e.ax, 0);
	ed_find_back(&e, "стр", 1);
	check("back round: the last (line 2 byte 6)", e.ay * 100 + e.ax, 206);
	check("back: not there", ed_find_back(&e, "xyz", 1), 0);
	e.y = 0; e.x = 1; e.ay = -1;            /* the only "Стр" after the cursor on its own line: found round */
	check("back round to the start's line, after it", ed_find_back(&e, "Стр", 0) * 1000 + e.ay * 100 + e.ax, 1007);
	check("match at line 1 byte 7", ed_match(&e, 1, 7, "СТР", 1, &x), 1);
	check("  its end", x, 13);
	check("no match there by case", ed_match(&e, 1, 7, "СТР", 0, &x), 0);
	check("match out of the line: none", ed_match(&e, 9, 0, "a", 0, &x), 0);
	e.y = 0; e.x = 1; e.ay = -1;
	check("replace: none selected - the first found", nc_replace(&e, "стр", "X", 0), 1);
	check("  nothing replaced", (long)strcmp(text(&e), "стр Стр\nабв стр\nстрстр"), 0);
	nc_replace(&e, "стр", "X", 0);
	check("replace: the selected one, then the next", (long)strcmp(text(&e), "стр Стр\nабв X\nстрстр"), 0);
	check("  the next selected: line 2", e.ay * 100 + e.ax, 200);
	ed_undo(&e);
	check("undo: one step", (long)strcmp(text(&e), "стр Стр\nабв стр\nстрстр"), 0);
	e.y = 1; e.x = 5; e.ay = -1;
	check("replace all (any case)", nc_replace_all(&e, "стр", "ab", 1), 5);
	check("  the text", (long)strcmp(text(&e), "ab ab\nабв ab\nabab"), 0);
	check("  the cursor kept (line 1)", e.y, 1);
	check("  nothing selected", e.ay, -1);
	ed_undo(&e);
	check("undo: all back in one step", (long)strcmp(text(&e), "стр Стр\nабв стр\nстрстр"), 0);
	ed_redo(&e);
	check("redo", (long)strcmp(text(&e), "ab ab\nабв ab\nabab"), 0);
	check("replace all: none", nc_replace_all(&e, "zz", "y", 0), 0);
	check("replace all: an empty what", nc_replace_all(&e, "", "y", 0), 0);
	load(&e, "a\r\nb a\r\n");
	nc_replace_all(&e, "a", "cc", 0);
	check("replace all keeps CR LF", (long)strcmp(text(&e), "cc\r\nb cc\r\n"), 0);
	e.y = 1; e.x = 3;
	load(&e, "aXa\naXab");
	e.y = 1; e.x = 3;                       /* before b: not at the end (the end would hide a wrong place) */
	nc_replace_all(&e, "X", "YYY", 0);
	check("replace all: the cursor after a longer one moves on", e.x, 5);
	load(&e, "ab");                         /* Б1.2 board: undo back to the saved text: no "*" */
	e.y = 0; e.x = 2;
	ed_insert(&e, "c", 1);
	ed_saved(&e);
	check("saved: not changed", e.changed, 0);
	ed_insert(&e, "d", 1);
	check("  a change after it", e.changed, 1);
	ed_undo(&e);
	check("  undone to the saved text: not changed", e.changed * 10 + !strcmp(text(&e), "abc"), 1);
	ed_undo(&e);
	check("  once more: changed", e.changed, 1);
	ed_redo(&e);
	check("  redone to it: not changed", e.changed, 0);
	ed_undo(&e); ed_insert(&e, "x", 1);     /* a new change over the undone: the saved text out of the redo */
	ed_undo(&e);
	check("  a branch undone: changed (abc gone from reach)", e.changed * 10 + !strcmp(text(&e), "ab"), 11);
	load(&e, "");                           /* typed, saved mid-word, typed on: undo stops at the saved text */
	ed_key(&e, 'a', 3); ed_key(&e, 'b', 3);
	ed_saved(&e);
	ed_key(&e, 'c', 3);
	ed_undo(&e);
	check("  saved mid-word: undo back to it", e.changed * 10 + !strcmp(text(&e), "ab"), 1);
	load(&e, "");
	e.undo_max = 8;                         /* the list overflows: the loaded text out of reach */
	for (int k = 0; k < 20; k++) ed_insert(&e, "z", 1);
	while (ed_undo(&e)) ;
	check("  undo all after an overflow: still changed", e.changed * 10 + (e.l[0].n > 0), 11);
	ed_free(&e);
	printf("notehost: %d checks ok, %d WRONG\n", good, bad);
	return bad != 0;
}
