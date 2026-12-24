/* О53 o53rip: apps/bbs/rip.c on the PC: the parser, the flood against a slow plain one, rubbish; the scenes *.rip by their sums
 * (each was looked at beside RIPterm 1.54's own screen, ripterm.py). riphost <dir of the scenes> [-u: print the sums] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rip.h"
#include "ripcmd.h"
#include "bbscore.h"
#include "riptext.h"
#include "pcfiles.h"
#include <stdlib.h>
#include <unistd.h>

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
static void b36(char *s, int v) { static const char d[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"; s[0] = d[v / 36 % 36]; s[1] = d[v % 36]; s[2] = 0; }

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
	fresh(); in("!|1Zab|1D\\|x|#\r\n"); ok("what is not done here is given on, | behind a backslash inside", other, "1Zab;1D|x;#;");
	fresh(); R.off = 1; in("!|X0101\r\n"); ok("switched off: all is text", plain, "!|X0101\r\n");
	fresh(); in("!|v0A0A1010|c05|X0000|X5050|E\r\n"); num("E clears the viewport", at(10, 10), 0);
	fresh(); in("!|v0A0A1010|c05|X0000|X5050\r\n"); num("the viewport moves the origin", at(10, 10), 5); num("... and cuts", (long)sum(), (fresh(), pic[10 * RIP_W + 10] = 5, (long)sum()));
	fresh(); in("!|v00000000|X0101\r\n"); num("no viewport: nothing drawn", at(1, 1), 0);
	fresh(); rip_seen(&R); in("!|X0101|X0303\r\n"); num("what has changed: from", R.dx0, 1); num("... to", R.dy1, 3);
	fresh(); in("!|Y01000400|m0000|TAB\r\n"); num("the place behind a text", R.x, 19 + 20); num("a text's width", rip_width(&R, "AB", 2), 39);
	fresh(); num("light grey", (long)rip_rgb(R.pal[7]), 0xAAAAAA); num("brown", (long)rip_rgb(R.pal[6]), 0xAA5500); num("yellow", (long)rip_rgb(R.pal[14]), 0xFFFF55);
}

static void aside(void)                 /* what a click does comes between two pieces of what the BBS sends */
{
	fresh(); in("!|c04|X01"); rip_do(&R, "1K", 2); in("01\r\nq");
	num("half a command, a click's own, the rest: the dot", at(1, 1), 4); ok("... no text of it", plain, "q");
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

/* ---- what is sent (ripcmd.c): RIPterm's own answers to the same questions, 2026-12-23, but where a comment says else */
static struct ripc C;
static char said[6000], vars[600];
static void env(void *c, struct ripc_env *e) { (void)c; *e = (struct ripc_env){ 2026, 12, 23, 23, 34, 56, 320, 100, 5, 0, 1, 1, 0, 0, 79, 42, 0, 0, 0, 1 }; }
static void act(void *c, const char *n) { (void)c; add(said, "{", 1); add(said, n, strlen(n)); add(said, "}", 1); }
static int get(void *c, const char *n, char *b, int size)
{
	char k[40];
	(void)c;
	snprintf(k, sizeof k, ";%s=", n);
	const char *p = strstr(vars, k), *e = p ? strchr(p + 1, ';') : 0;
	if (!e) return -1;
	return snprintf(b, (size_t)size, "%.*s", (int)(e - p) - (int)strlen(k), p + strlen(k));
}
static void set(void *c, const char *n, const char *v) { (void)c; if (!*vars) strcpy(vars, ";"); if (strlen(vars) + strlen(v) < 550) { strcat(vars, n); strcat(vars, "="); strcat(vars, v); strcat(vars, ";"); } }
static const char *shown(int r)
{
	if (r == RIPC_ASK) { add(said, "?", 1); add(said, C.ask.kind == RIPC_VAR ? C.ask.name : C.ask.q, strlen(C.ask.kind == RIPC_VAR ? C.ask.name : C.ask.q)); return said; }
	for (int i = 0; i < C.n; i++) { char t[8]; uint8_t k = (uint8_t)C.out[i]; snprintf(t, sizeof t, k == 13 ? "\\r" : k < 32 ? "\\x%02x" : "%c", k); add(said, t, strlen(t)); }
	return said;
}
static const char *ask(const char *q) { *said = 0; return shown(ripc_query(&C, q, (int)strlen(q))); }
static const char *reply(const char *a) { *said = 0; return shown(ripc_answer(&C, a)); }
static const char *key(int k) { *said = 0; int i = rip_key(&R, k); return i < 0 ? "none" : shown(ripc_click(&C, &R, i)); }
static void chosen(void *c, int i) { (void)c; ripc_chosen(&C, &R, i); }
static void anew(void) { fresh(); R.field = chosen; ripc_init(&C); C.env = env; C.act = act; C.get = get; C.set = set; vars[0] = 0; }
static void but(int k, char style, int grp, int on, const char *cmd)    /* the button of the key k; style 'r' radio, 'c' box, else 0 */
{
	char b[700], x0[3], x1[3], key[3], g[3];
	b36(x0, (k - 'A') * 24);
	b36(x1, (k - 'A') * 24 + 20);
	b36(key, k);
	b36(g, grp);
	snprintf(b, sizeof b, "!|1B000002%s000F010B0307%s%s0C02000000|1U%s0A%s0U%s%d0<><>%s\n", style == 'r' ? "0DMQ" : "00ZM", g, style == 'c' ? "01" : "00", x0, x1, key, on, cmd);
	in(b);
}
static void answers(void)
{
	static const char *const q[][2] = { { "a^m", "a\\r" }, { "^@^A^z^[", "\\x00\\x01\\x1a\\x1b" }, { "^^m`mb``", "^m\\rb`" }, { "^1^ ^{^", "^1^ ^{^" }, { "$$ a $5 b $x", "$$ a $5 b $x" }, { "$RIPVER$", "RIPSCRIP015400" },
		{ "$date$ $MONTH$ $MONTHNUM$ $DAY$ $DOY$", "12/23/26 December 12 23 357" }, { "$YEAR$ $FYEAR$ $TIME$ $HOUR$ $MHOUR$ $MIN$ $SEC$ $AMPM$", "26 2026 23:34:56 11 23 34 56 PM" }, { "$DATETIME$", "Wed Dec 23 23:34:56 2026" },
		{ "$DOW$ $ADOW$ $WDAY$ $WOY$ $WOYM$", "Wednesday Wed 3 51 51" }, { "$X$ $Y$ $XY$ $XYM$ $M$ $MSTAT$", "0320 0100 0320:0100 0320:0100:101 101 YES" }, { "$TWIN$ $TWFONT$ $TWH$ $TWW$ $TWX0$ $TWY0$ $TWX1$ $TWY1$", "YES 1 43 80 0 0 79 42" },
		{ "$CURX$ $CURY$ $CURSOR$ $STATBAR$", "1 1 NO YES" }, { "[1:]A$?$B^m [1]x $?1$", "[1:]A$?$B\\r [1]x $?1$" }, { "(( a)b %~_", "(( a)b %~_" }, { "$TIMEZONE$", "NONE" } };
	anew();
	for (unsigned i = 0; i < sizeof q / sizeof q[0]; i++) ok(q[i][0], ask(q[i][0]), q[i][1]);
	ok("what a variable does comes first, in turn", ask("a$MKILL$b$SAVE3$c$>PIC.RIP$"), "{MKILL}{SAVE3}{>PIC.RIP}abc"); ok("a program of ours is not started: only named", ask("$APP1$"), "{APP1}");
	ok("a variable not known: asked", ask("I am $full_name$^m"), "?FULL_NAME"); ok("... the answer in its place", reply("Ann"), "I am Ann\\r"); ok("... not asked again", ask("$FULL_NAME$"), "Ann");
	ok("no answer: empty", (ask("<$OTHER$>"), reply(0)), "<>");
	ok("a list", ask("s((*To?::Sysop@The _H_ead,Joe,x^m@M))^m"), "?To?"); num("... its lines", C.ask.n, 3); ok("... a line", C.ask.text[0], "The Head"); num("... its letter", C.ask.key[0], 'H'); num("... * : one must be taken", C.ask.must, 1);
	ok("... the choice", reply(C.ask.val[2]), "sx\\r\\r"); ok("two lists", ask("((A?::a,b))-((B?::c))-$NEW$"), "?A?"); ok("... the second", reply("b"), "?B?"); ok("... then a variable", reply("c"), "?NEW"); ok("... all together", reply("v"), "b-c-v");
	ok("nothing taken", (ask("x((::a))y"), reply(0)), "xy"); ok("an answer nobody waits for", reply("z"), "");
	ok("D: asks", (*said = 0, shown(ripc_define(&C, "00300CITY,8:?Where?Rome", 23))), "?CITY"); ok("... the question", C.ask.q, "Where"); ok("... what is there now", C.ask.def, "Rome"); num("... may not be empty", C.ask.must, 1); num("... to be kept", C.ask.save, 1);
	ok("... nothing is sent", reply("Oslo"), ""); ok("... it is known", ask("$CITY$"), "Oslo"); ok("D, not interactive, known: quiet", (*said = 0, shown(ripc_define(&C, "00400CITY:", 10))), "");
	ok("D may not change a built-in one", (*said = 0, shown(ripc_define(&C, "00000DATE:?x?y", 14))), "");
}
static void templates(void)
{
	static const char *const b1[][2] = { { "[1:]A$?$B^m", "" }, { "[1]mid", "AmidB\\r" }, { "[2:]<$?$>", "" }, { "[12]q", "<AqB\\r>" }, { "[21]q", "A<q>B\\r" }, { "[121]q", "A<AqB\\r>B\\r" }, { "x[1]y[]z", "xAyB\\rz" }, { "[1:]K[1]u[]v", "Kv" },
		{ "$?1$", "K" }, { "$?2$", "<$?$>" }, { "$?9$", "" /* RIPterm: what it had last */ }, { "[9]zz", "zz" /* the same */ }, { "[3:]$?1$!", "" }, { "$?3$", "K!" /* by the specification; RIPterm: as it is */ }, { "[4:]$?3$+$?1$", "" },
		{ "$?4$", "K!+K" /* the same */ }, { "[4]w", "K!+K" }, { "[]HELLO", "HELLO" }, { "[?]x a[b]c", "[?]x a[b]c" }, { "[1:", "[1:" } };
	for (unsigned i = 0; i < sizeof b1 / sizeof b1[0]; i++) { if (!i) anew(); in("!|1K\n"); but('A', 0, 0, 0, b1[i][0]); ok(b1[i][0], key('a'), b1[i][1]); }
	anew(); but('A', 'r', 1, 1, "[1:]r1"); but('B', 'r', 1, 0, "[1:]r2"); but('C', 0, 0, 0, "<$?1$>");
	const int xa = 10, xb = 34, y = 15;             /* a dot of each: turned round 8, else 7 */
	ok("a radio button came chosen: its template", key('C'), "<r1>"); num("... it looks so", at(xa, y), 8);
	ok("another one", key('B'), ""); num("... is chosen", at(xb, y), 8); num("... the first is not", at(xa, y), 7); ok("... its template", key('C'), "<r2>"); key('B'); num("again: it stays", at(xb, y), 8);
	anew(); but('A', 'c', 2, 1, "[2:]c1"); but('B', 'c', 2, 0, "[2:]c2"); but('C', 0, 0, 0, "<$?2$>"); but('D', 'c', 3, 1, "[2:]other");
	but('E', 0, 0, 0, "x");
	ok("a box: both", (key('B'), key('C')), "<c1c2>"); ok("... without the first", (key('A'), key('C')), "<c2>"); num("... it looks so", at(xa, y), 7); ok("... none", (key('B'), key('C')), "<>");
	anew(); in("!|1M00000014140100000go^M\n"); *said = 0; ok("a field that clears: first that, then its command", shown(ripc_click(&C, &R, 0)), "{RESET}go\\r");
	anew(); but('A', 0, 0, 0, "[1:]$?2$$?2$$?2$$?2$$?2$$?2$$?2$$?2$$?2$[2:]$?1$$?1$$?1$$?1$$?1$$?1$[1212121212]$?1$"); key('A'); num("templates in a ring: an end, and not too long", C.n <= RIPC_OUT - 1, 1);
	int high = 0;
	anew();
	for (int k = 0; k < 20000; k++) {
		static const char *const w[] = { "[1:]", "[2:]", "[12]", "[]", "$?1$", "$?2$", "$?$", "((", "))", "::", ",", "@", "_", "*", "^", "^M", "$", "$X$", "$NAME$", "$MKILL$", "[", "]", "abc", "\\", "$>A.RIP$", "(((a::b", "`" };
		char t[400] = "";
		seed = (uint32_t)k * 31 + 7;
		for (int n = rnd(14); n; n--) strcat(t, w[rnd((int)(sizeof w / sizeof w[0]))]);
		if (rnd(60) == 0) for (int n = 0; n < 390; n++) t[n] = "$?1$$?2$"[n & 7], t[n + 1] = 0;
		in("!|1K\n");
		but('A' + rnd(3), "\0rc"[rnd(3)], rnd(3), rnd(2), t);
		if (!R.nf) { in("\n"); continue; }     /* a \\ at its end: the line went on */
		int r = rnd(4) ? ripc_click(&C, &R, rnd(R.nf)) : rnd(3) ? ripc_query(&C, t, (int)strlen(t)) : ripc_define(&C, t, (int)strlen(t));
		for (int i = 0; r == RIPC_ASK && i < 40; i++) r = ripc_answer(&C, rnd(3) ? "v^M" : 0);
		high += r == RIPC_ASK || C.n < 0 || C.n >= RIPC_OUT || C.nt > RIPC_TPL;
		vars[0] = said[0] = 0;
	}
	num("20000 commands of rubbish: too long, asking for ever", high, 0);
}

/* ---- the text window (riptext.c): RIPterm's ways, looked at beside it, 2026-12-23 */
static struct ript X;
static char back[200];
static int often;
static void xtext(void *c, const uint8_t *b, uint32_t n) { (void)c; if (!often) ript_feed(&X, b, n); else while (n--) { ript_feed(&X, b++, 1); ript_flush(&X); } }
static void xother(void *c, const char *s, int n) { (void)c; ript_command(&X, s, n); }
static void xbefore(void *c) { (void)c; ript_flush(&X); }
static void xsend(void *c, const uint8_t *b, uint32_t n) { (void)c; add(back, (const char *)b, n); }
static void xquery(void *c) { (void)c; add(back, "Q", 1); }
static void win(void) { fresh(); ript_init(&X, &R, BB_CP437); X.send = xsend; R.text = xtext; R.other = xother; R.before = xbefore; R.query = xquery; back[0] = 0; }
static int two(int cx, int cy)          /* a place of 8 x 8: its colours, the ground * 16 + the letter's; a blank: ground * 17 */
{
	int n[16] = { 0 }, g = 0, f = -1;
	ript_flush(&X);
	for (int i = 0; i < 64; i++) n[at(cx * 8 + (i & 7), cy * 8 + (i >> 3))]++;
	for (int i = 0; i < 16; i++) if (n[i] > n[g]) g = i;
	for (int i = 0; i < 16; i++) if (i != g && n[i]) f = f < 0 ? i : 99;
	return g * 16 + (f < 0 ? g : f);
}
static void window(void)
{
	win(); in("ab\033[1;34;47mc\033[0;5;31md\033[0;7me"); num("a letter: light grey on black", two(0, 0), 7); num("bold blue on grey", two(2, 0), 0x79); num("blinking: a bright one", two(3, 0), 12); num("inverse", two(4, 0), 0x70);
	num("the cursor", X.x, 5); in("\r\nx\r\n!|*\r\ny"); num("*: white, home", two(0, 0), 15); num("... empty", two(0, 1), 0);
	win(); in("!|S0104|B0000HR9P|w020214050|1\r\n"); in("!|w02020605000\r\nabcdefg"); num("no wrap: the last one is written over", two(6, 2) == 0x07, 1); num("... nothing behind it", two(7, 2), 0x44); num("only the letters' places are painted", two(2, 3), 0x44);
	win(); in("!|w0202060510\r\nabcde"); num("the last place taken: the cursor waits", X.y * 10 + X.x, 5); in("f"); num("... the next one is below", X.y * 10 + X.x, 11); in("\r\n!|w0202060510\r\n"); num("the same window: the cursor stays", X.y * 10 + X.x, 20); in("\r\n!|w0202060410\r\n"); num("another one: home", X.y * 10 + X.x, 0);
	win(); in("!|S0104|B0000HR9P|w0202060310\r\n\033[42m1\r\n2\r\n3"); num("scrolled: the new line in the ground's colour", two(5, 3), 0x22); num("... the others as they were", two(5, 2), 0x44); in("\033[45m\033[2J"); num("2J: the same", two(6, 2), 0x55); in("\r\n!|e\r\nz"); num("e: black, white letters", two(2, 2), 15); in("\033[44mz!\r\n!|g0401|>\r\n"); num("g, >: the text's ground", two(6, 3), 0x11);
	win(); in("!|S0104|B0000HR9P|w0000000000\r\nabc"); num("no window: the text is lost", two(0, 0), 0x44); in("\r\n!|w0000050500\r\nabc"); num("... again one", two(0, 0), 7);
	win(); in("!|wZZZZZZZZ19\r\nabc"); num("a window outside of the screen: not taken", two(0, 0), 7); in("\r\n!|w0Z0M1Z1Z14\r\nabcdefgh\r\ni\r\nj"); num("... cut at the edge", X.x1 * 100 + X.y1, 3924);
	win(); in("\033[!\033[0!"); ok("ESC[!, ESC[0!: we are asked twice", back, "QQ"); in("\r\n\033[1!!|X0101\r\n\033[!"); ok("ESC[1! off: no commands, but it may ask", back, "QQQ"); num("... seen as text", two(0, 1) != 0, 1); in("\033[2!!|c04|X3030\r\n"); num("ESC[2! on, still at the line's start", at(108, 108), 4);
	win(); in("abc\033[1;1H!|X3030\r\n"); num("!| behind letters and a sequence: text", at(108, 108), 0); in("\r\n\033[0m\033[5C!|X3030\r\n"); num("... behind sequences alone: a command", at(108, 108), 15); in("\t!|X3131\r\n"); num("... behind a tab", at(109, 109), 15);
	win(); in("\033[3;7H\033[6n\033[5n\033[255n"); ok("where the cursor is, the size", back, "\033[3;7R\033[0n\033[43;80R");
	win(); X.cp = BB_UTF8; in("\xD0\x96\xE2\x96\x88"); num("UTF-8: two places", X.x, 2); num("... a full block", two(1, 0), 0x77);
	win(); in("\033(Bz\033]0;name\007\033[?25l"); num("a charset, a title, the cursor off: no letters of them", X.x, 1); num("... it is off", X.cursor, 0);
	/* kept as characters or painted at once: the same picture */
	static uint8_t one[RIP_W * RIP_H_];
	static const char *const w[] = { "\r\n", "\r\n\n", "\n", "\033[L", "\033[2M", "\033[M", "\033M", "\033[2;4r", "\033[r", "\033[44m", "\033[0;1m", "\033[7m", "\033[K", "\033[1K", "\033[J", "\033[1J", "\033[2J", "\033[S", "\033[3T", "\033[2@", "\033[P", "\033[4X", "\033[H", "\033[3;5H",
		"\033[A", "\033[2B", "\t", "\b", "\f", "abc", "Hello", "\xB0\xDB\xC4", "\r\n!|e\r\n", "\r\n!|w0203080712\r\n", "\r\n!|w0A050K0810\r\n", "\r\n!|w0503090711\r\n", "\r\n!|w1A021J0A13\r\n", "\r\n!|w020C0A0H14\r\n", "\r\n!|c04|B05053A2A\r\n", "\r\n!|g0201|>\r\n", "\r\n!|*\r\n", "\033[99;99Hx" };
	int wrong = 0, out = 0;
	for (int k = 0; k < 1500; k++) {
		static char s[4000];
		s[0] = 0;
		seed = (uint32_t)k * 13 + 1;
		for (int i = 0; i < 8; i++) strcat(s, "row of text\r\n");
		for (int n = rnd(60); n; n--) strcat(s, w[rnd((int)(sizeof w / sizeof w[0]))]);
		for (often = 1; often >= 0; often--) {
			win();
			in("!|S0105|B0000HR9P|w0101080510\r\n");
			in(s);
			ript_flush(&X);
			out += X.y < 0 || X.y > X.y1 - X.y0 || X.x < 0 || X.x > X.x1 - X.x0 + 1;
			if (often) memcpy(one, pic, sizeof one);
		}
		often = 0;
		wrong += memcmp(one, pic, sizeof one) != 0;
	}
	num("1500 texts: painted at once and later: not the same", wrong, 0); num("... the cursor outside", out, 0);
	win();
	for (int k = 0; k < 3000; k++) { uint8_t b[200]; seed = (uint32_t)k; int n = rnd(200); for (int i = 0; i < n; i++) b[i] = (uint8_t)(rnd(3) ? "\033[;0123456789HJKLMPSTXr@m!|w\r\n"[rnd(31)] : rnd(256)); X.cp = k & 3; rip_feed(&R, b, (uint32_t)n); if (k & 1) ript_flush(&X); out += X.y < 0 || X.y >= RIPT_H || X.x < 0 || X.x > RIPT_W; }
	for (int i = 0; i < 32; i++) out += mem[i] != 0x5A5A5A5A || mem[32 + RIP_W * RIP_H_ / 4 + i] != 0x5A5A5A5A;
	num("3000 texts of rubbish: outside of the picture", out, 0);
}

/* ---- ripfile.c: RIPterm's own file, its answers, its screens (ic*.rip were compared dot for dot, 2026-12-24) */
static const char *named(const char *s, const char *ext) { static char b[RIPF_NAME]; return ripf_name(b, s, (int)strlen(s), ext) ? b : "no"; }
static const char *there(const char *s) { static char b[200]; int n = ripf_query(&F, s, (int)strlen(s), b, sizeof b); b[n] = 0; for (char *c = b; *c; c++) if (*c == '\r') *c = ';'; return b; }
static void fother(void *c, const char *s, int n) { if (!ripf_command(&F, s, n)) cmd(c, s, n); }
static char dir[60];
static void folder(void) { win(); rip_seen(&R); pc_files(dir, &R); R.other = fother; }
static void put(const char *name, const void *b, size_t n) { char p[200]; snprintf(p, sizeof p, "%s/%s", dir, name); FILE *f = fopen(p, "wb"); if (f) { fwrite(b, 1, n, f); fclose(f); } }
static void puts1(const char *name, const char *s) { put(name, s, strlen(s)); }
static size_t load(const char *name, void *b, size_t n) { char p[200]; snprintf(p, sizeof p, "%s/%s", dir, name); FILE *f = fopen(p, "rb"); size_t k = f ? fread(b, 1, n, f) : 0; if (f) fclose(f); return k; }
static void files(void)
{
	static const uint8_t T13[46] = { 0x0c, 0, 4, 0, 0, 0x78, 3, 0x88, 0x1c, 8, 0xe0, 8, 0, 0x78, 3, 0x88, 0x1c, 8, 0xe0, 8, 0, 0x78, 3, 0x88, 0x1c, 8, 0xe0, 8, 0, 0x78, 3, 0x88, 0x1c, 8, 0xe0, 8, 0, 0x78, 3, 0x88, 0x1c, 8, 0xe0, 8 };
	static const char draw[] = "!|S0101|B0A0A0C0E|S0102|B0D0A0F0E|S0104|B0G0A0I0E|S0108|B0J0A0L0E|S010F|B0M0A0M0E|1C0A0A0M0E0\r\n";
	static uint8_t b[120000];
	strcpy(dir, "/tmp/riphostXXXXXX");
	if (!mkdtemp(dir)) { bad++; return; }
	ok("a name", named("t13", ".ICN"), "T13.ICN"); ok("... its own ending", named("t13.hic", ".ICN"), "T13.HIC"); ok("... none", named("t13", 0), "T13"); ok("a folder in it", named("..\\..\\x/C:a.icn", 0), "A.ICN");
	ok("only dots", named("..", ".ICN"), "no"); ok("only a folder", named("a/", ".ICN"), "no"); ok("empty", named("", ".ICN"), "no"); ok("signs FAT has not", named("a*b?\001\x90.rip", 0), "A_B___.RIP");
	ok("a long one keeps its ending", named("abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz.icn", 0), "ABCDEFGHIJKLMNOPQRSTUVWXYZA.ICN"); ok("dots at the end", named("a.icn. .", 0), "A.ICN");
	folder(); in(draw); in("!|1W0t13\r\n");
	num("an icon written: its length", (long)load("T13.ICN", b, sizeof b), 46); num("... RIPterm's own bytes", memcmp(b, T13, 46), 0);
	folder(); in("!|v0A0A1010|1I0101000" "10T13\r\n"); num("shown: in the viewport's corner", at(11, 11), 1); num("... past its edge", at(23, 15), 15); num("... the clipboard stays empty", R.cw, 0); num("... what changed", R.dx1, 23); num("... to the row", R.dy1, 15);
	folder(); in("!|1I0101011" "10T13|1P0A0A00\r\n"); num("clipboard 1: on it too", at(22, 14), 15); num("... its width", R.cw, 13);
	folder(); in("!|1IHG01000" "10T13\r\n"); num("too far right: nothing", at(628, 1) + at(639, 1), 0); folder(); in("!|1IHE019M" "0" "10T13|1I019M000" "10T13\r\n"); num("a mode there is not: nothing", at(626, 1), 0); num("the bottom cuts it", at(1, 349), 1);
	folder(); in("!|1I0101000" "10nofile\r\n"); num("none: the box, dotted", at(3, 1) + at(4, 1), 24); num("... its corner", at(1, 38), 0);
	ok("|1F 0", there("000000T13.ICN"), "1"); ok("|1F 1", there("010000t13.icn"), "1;"); ok("|1F 2", there("020000T13.ICN"), "1.46;"); ok("|1F 3", there("030000T13.ICN"), "1.46.12/24/26.00:10:20;"); ok("|1F 4", there("040000T13.ICN"), "1.T13.ICN:46.12/24/26.00:10:20;");
	ok("... none", there("040000t13"), "0.T13:0.00/00/00.00:00:00;"); ok("... none, 0", there("000000NOFILE.ICN"), "0"); ok("... none, 3", there("030000NOFILE.ICN"), "0;"); ok("... no folder but this one", there("010000/etc/passwd"), "0;"); ok("... no name", there("010000"), "");
	folder(); in("!|1W0EMPTY\r\n"); ok("no clipboard: no file", there("010000EMPTY.ICN"), "0;");
	folder(); in(draw); pc_fail = 2; in("!|1W0HALF\r\n"); pc_fail = -1; ok("a card that is full: no half of it", there("010000HALF.ICN"), "0;");
	folder(); in(draw); in("!|1W0t13\r\n"); num("over an old one: one file", F.files, 1); num("... its bytes once", F.bytes, 46); F.files = RIPF_FILES; in("!|1W0NEW|1W0T13\r\n"); ok("too many files: no new one", there("010000NEW.ICN"), "0;"); num("... an old one may change", F.files, RIPF_FILES);
	F.files = 1; F.bytes = RIPF_BYTES - 45; in("!|1W0NEW\r\n"); ok("too many bytes", there("010000NEW.ICN"), "0;"); F.bytes--; in("!|1W0NEW\r\n"); ok("... just enough", there("010000NEW.ICN"), "1;"); num("a size from nowhere", ripf_room(&F, "X", 0xFFFFFFFFu), 0);
	folder(); in(draw); in("!|1W0RUN.EXE|1W0T.HIC\r\n"); ok("a clipboard is an icon, not a program", there("010000RUN.EXE"), "0;"); ok("... or a pressed one", there("010000T.HIC"), "1;");
	/* pictures */
	puts1("A.RIP", "!|c05|X0202"); puts1("B.RIP", "one\r\n!|c03|X03"); puts1("LOOP.RIP", "!|1R00000000LOOP|1R00000000LOOP\r\n"); puts1("ASK.RIP", "\033[!\033[1!!|X0505");
	folder(); in("!|c04|1R00000000a.rip|X0101\r\n"); num("a picture played", at(2, 2), 5); num("... what follows on the line, in its colour", at(1, 1), 5);
	folder(); R.text = text; in("!|c04|X01"); ripf_play(&F, "B", 1); in("01\r\nq"); num("a picture from a click, amid a command: the command", at(1, 1), 3); num("... its own last one, cut short", at(3, 0), 3); ok("... its text", plain, "one\r\nq");
	folder(); in("!|1R00000000LOOP\r\n"); num("a picture in itself: an end", F.deep + pc_open, 0); F.work = 40; in("!|1R00000000LOOP\r\n"); num("... not more than its share", F.work, 0);
	puts1("D1.RIP", "!|1R00000000D2"); puts1("D2.RIP", "!|1R00000000D3"); puts1("D3.RIP", "!|1R00000000D4"); puts1("D4.RIP", "!|X0404|1R00000000D5"); puts1("D5.RIP", "!|X0606");
	folder(); in("!|1R00000000D1\r\n"); num("a picture in a picture: four deep", at(4, 4), 15); num("... no fifth", at(6, 6), 0);
	folder(); back[0] = 0; ripf_play(&F, "ASK", 3); ok("a file asks nothing of the BBS", back, ""); num("... switches nothing off", R.off, 0); num("... draws", at(5, 5), 15);
	/* hot buttons */
	put("HOT.ICN", T13, 46); memcpy(b, T13, 46); for (int v = 0; v < 5; v++) memset(b + 4 + v * 8, 0, 8), b[4 + v * 8 + 2] = b[4 + v * 8 + 3] = 0xFF; put("HOT.HIC", b, 46);
	for (int inv = 0; inv < 2; inv++) {
		folder(); b36((char *)b, 0); char s[200], g[5];
		int fl = 1024 + 128 + 4096 + 512 + 2 * inv; b36(g, fl / 1296); b36(g + 2, fl % 1296);
		snprintf(s, sizeof s, "!|1B000002%s010F080F080700000000000000|1U0A0A000041" "00HOT<><>x\r\n", g); in(s);
		uint32_t was = sum();
		num(inv ? "a hot button" : "a hot button that is not to be turned round", at(10, 10), 1); num("... its edge", at(12, 9), 15); rip_press(&R, 0, 1); num("... pressed: its other picture as it is", at(10, 10), 4); num("... its edge turned round", at(12, 9), 0); rip_press(&R, 0, 0); num("... let go", (long)sum(), (long)was);
		snprintf(s, sizeof s, "!|1K|1U0A0A000041" "00T13<><>x\r\n"); in(s); was = sum(); rip_press(&R, 0, 1); num("... without the other picture: turned round", at(10, 10), 14); rip_press(&R, 0, 0); num("... let go", (long)sum(), (long)was);
	}
	/* rubbish: broken icons, any names */
	int high = 0;
	for (int k = 0; k < 3000; k++) {
		seed = (uint32_t)k * 77 + 5;
		int n = rnd(60);
		for (int i = 0; i < n; i++) b[i] = (uint8_t)(rnd(256) >> rnd(8));
		if (n > 3 && rnd(2)) b[1] = b[3] = (uint8_t)rnd(3);
		put("R.ICN", b, (size_t)n);
		folder();
		char s[200], x[3], y[3]; b36(x, rnd(1296)); b36(y, rnd(1296));
		snprintf(s, sizeof s, "!|1I%s%s0%d%d10R|1P0000%02d0|1W0Q%d\r\n", x, y, rnd(6), rnd(2), rnd(5), rnd(3));
		in(s);
		high += pc_open != 0 || F.deep || R.cw > RIP_W || R.ch > RIP_H_;
	}
	num("broken icons: nothing is broken by them", high, 0);
	snprintf((char *)b, 100, "rm -r %s", dir); if (system((char *)b)) bad++;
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
		{ "buttons.rip", 0xc1b30c89 }, { "labels.rip", 0x633eebb6 }, { "labels2.rip", 0x98cf1087 }, { "clip.rip", 0x75c133d7 }, { "region.rip", 0x7fea3c89 }, { "text.rip", 0x12b67c8b } };
	if (argc < 2) return 2;
	parser();
	aside();
	fields();
	answers();
	templates();
	floods();
	rubbish();
	window();
	files();
	for (unsigned i = 0; i < sizeof S / sizeof S[0]; i++) {
		char p[400], g[20], w[20];
		static char b[20000];
		snprintf(p, sizeof p, "%s/%s", argv[1], S[i].f);
		FILE *f = fopen(p, "rb");
		size_t n = f ? fread(b, 1, sizeof b, f) : 0;
		if (f) fclose(f);
		win();
		rip_feed(&R, (uint8_t *)b, (uint32_t)n);
		ript_flush(&X);
		sprintf(g, "%08x", sum());
		sprintf(w, "%08x", S[i].sum);
		if (argc > 2) printf("{ \"%s\", 0x%s },\n", S[i].f, g); else ok(S[i].f, g, w);
	}
	printf(bad ? "riphost: %d WRONG\n" : "riphost: ok\n", bad);
	return bad != 0;
}
