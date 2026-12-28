/* О9.6 o9sc: Malvina Commander's menus on the host (apps/mc/menu.c): F9's bar and drop-downs (keys, separators,
 * the right edge), F2's mc.menu (the parser, %f %s %d %D quoted: checked by the host's own /bin/sh, the keys, the
 * list scrolled), mc.cfg (parsed, written, read back; garbage and cut files). */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "keys.h"

static int checks, bad;
static void eq(const char *what, long long got, long long want)
{
	checks++;
	if (got != want) { bad++; printf("WRONG %s: %lld, want %lld\n", what, got, want); }
}
static void eqs(const char *what, const char *got, const char *want)
{
	checks++;
	if (strcmp(got, want)) { bad++; printf("WRONG %s: \"%s\", want \"%s\"\n", what, got, want); }
}
static void out(void *c, const char *s, int n) { (void)c; (void)s; (void)n; }
static struct scr S;
static int ch(int x, int y) { return S.cell[y][x].ch; }

/* ---------------------------------------------------------------- F9 */
static void menus(void)
{
	static struct menu m;
	memset(&m, 0, sizeof m);
	m.n = 5;
	m.name[0] = "Левая"; m.name[1] = "Файл"; m.name[2] = "Команды"; m.name[3] = "Настройки"; m.name[4] = "Правая";
	struct mi a[] = { { "По имени", "Ctrl+F3", 1, 10 }, { "По времени", "Ctrl+F5", 0, 11 }, { 0, 0, 0, 0 }, { "Том…", "Alt+F1", 0, 12 } };
	struct mi f[] = { { "Просмотр", "F3", 0, 20 }, { 0, 0, 0, 0 }, { "Правка", "F4", 0, 21 }, { 0, 0, 0, 0 } };
	memcpy(m.it[0], a, sizeof a); m.ni[0] = 4;
	memcpy(m.it[1], f, sizeof f); m.ni[1] = 4;
	for (int i = 2; i < 5; i++) { memcpy(m.it[i], a, sizeof a); m.ni[i] = 4; }
	m.it[4][1].t = "Очень длинный пункт меню справа";   /* past the right edge unless clamped */
	m.open = -1;
	eq("closed: a key", menu_key(&m, K_DOWN), MENU_CLOSED);
	menu_open(&m, 0);
	eq("open: the first item", m.cur, 0);
	menu_key(&m, K_DOWN); menu_key(&m, K_DOWN);
	eq("Down over the separator", m.cur, 3);
	menu_key(&m, K_DOWN);
	eq("Down round", m.cur, 0);
	menu_key(&m, K_UP);
	eq("Up round", m.cur, 3);
	menu_key(&m, K_UP);
	eq("Up over the separator", m.cur, 1);
	eq("Enter: its id", menu_key(&m, K_ENTER), 11);
	eq("Enter: closed", m.open, -1);
	menu_open(&m, 0);
	menu_key(&m, K_LEFT);
	eq("Left from the first: the last", m.open, 4);
	menu_key(&m, K_RIGHT); menu_key(&m, K_RIGHT);
	eq("Right", m.open, 1);
	menu_key(&m, K_END);
	eq("End: the last item, not a separator at the end", m.cur, 2);
	menu_key(&m, K_HOME);
	eq("Home", m.cur, 0);
	eq("Ctrl+key: nothing", menu_key(&m, K_CTRL | K_DOWN), MENU_GOING);
	eq("Esc", menu_key(&m, K_ESC), MENU_CLOSED);
	eq("Esc: closed", m.open, -1);
	menu_open(&m, 1);
	eq("F9 closes", menu_key(&m, K_F9), MENU_CLOSED);
	menu_open(&m, 1);
	eq("F10 closes", menu_key(&m, K_F10), MENU_CLOSED);

	sc_init(&S, 80, 25, out, 0);
	sc_clear(&S, 7, SC_DEF);
	menu_open(&m, 0);
	menu_draw(&S, &m);
	eq("bar: the open menu's name white on black", S.cell[0][3].bg * 100 + S.cell[0][3].fg, 15);
	eq("bar: another's black on cyan", S.cell[0][12].bg * 100 + S.cell[0][12].fg, 600);
	eq("bar: the whole row", S.cell[0][79].bg, 6);
	eq("drop-down: its corner", ch(1, 1), 0x250C);
	eq("the mark of what is on", ch(2, 2), 0x2022);
	eq("the chosen: on blue", S.cell[2][5].bg, 4);
	eq("another: on grey", S.cell[3][5].bg, 7);
	eq("the separator", ch(1, 4), 0x251C);
	int w = 0;
	while (ch(1 + w, 1) != 0x2510 && w < 80) w++;
	eq("the key at the right", ch(1 + w - 2, 2), '3');
	sc_clear(&S, 7, SC_DEF);
	menu_open(&m, 4);
	menu_draw(&S, &m);
	int r = 79;
	while (r > 0 && ch(r, 1) != 0x2510) r--;
	checks++;
	if (r < 70 || r > 78) { bad++; printf("WRONG right edge: the menu's corner at %d\n", r); }
	eq("right edge: nothing past", S.cell[2][79].bg == 7, 0);
	sc_resize(&S, 30, 25);
	sc_clear(&S, 7, SC_DEF);
	menu_open(&m, 4);
	menu_draw(&S, &m);
	r = 29;
	while (r > 0 && ch(r, 1) != 0x2510) r--;
	checks++;
	if (r <= 0 || r > 29) { bad++; printf("WRONG narrow: the corner at %d\n", r); }
}

/* ---------------------------------------------------------------- F2: the parser, the quoting by the host's sh */
static void through_sh(const char *what, const char *cmd, const char *want)   /* printf '[%s]' <cmd's words> */
{
	char line[2048], got[2048] = "";
	snprintf(line, sizeof line, "printf '[%%s]' %s", cmd);
	FILE *p;
	char q[2300];
	int k = 0;                              /* the line as a sh word for popen: its own quoting */
	q[k++] = '\'';
	for (const char *s = line; *s && k < (int)sizeof q - 8; s++) { if (*s == '\'') { memcpy(q + k, "'\\''", 4); k += 4; } else q[k++] = *s; }
	q[k++] = '\''; q[k] = 0;
	char sh[2400];
	snprintf(sh, sizeof sh, "/bin/sh -c %s", q);
	p = popen(sh, "r");
	if (p) { size_t n = fread(got, 1, sizeof got - 1, p); got[n] = 0; pclose(p); }
	eqs(what, got, want);
}
static void user_menu(void)
{
	static struct um u;
	const char *t[UM_NDEF + 1] = { "# the comment\n# two lines", "Last 20 lines", "Page by page", "Lines words bytes",
		"Run in Lua", "Run as sh", "Space", "A copy .bak" };
	char d[2048];
	int n = um_default(d, sizeof d, t);
	eq("default: made", n > 0, 1);
	eq("default: its items", um_parse(&u, d), UM_NDEF);
	eq("default: h", u.e[0].key, 'h');
	eqs("default: its title", u.e[0].title, "Last 20 lines");
	eqs("default: its command", u.e[0].cmd, "tail -n 20 %f");
	eqs("default: the last", u.e[6].cmd, "cp %f %f.bak");
	eq("default: too small a buffer", um_default(d, 40, t), -1);

	um_parse(&u, "# c\r\n\r\nx Two lines\r\n\techo 1\r\n    echo 2  \r\nn No command\r\n# c\r\nж Кириллица\r\n  ls\r\n");
	eq("CRLF: items", u.n, 2);
	eqs("two commands joined", u.e[0].cmd, "echo 1\necho 2");
	eq("a Cyrillic key", u.e[1].key, 0x436);
	eqs("its title", u.e[1].title, "Кириллица");
	um_parse(&u, "\techo orphan\nq\n\tls\nz Last no command\n");
	eq("an orphan command, an item without a title, the last without command", u.n, 1);
	eqs("no title: the line", u.e[0].title, "q");
	char big[4096];
	int k = snprintf(big, sizeof big, "a Long\n");
	for (int i = 0; i < 50; i++) k += snprintf(big + k, sizeof big - (size_t)k, "\techo %d0123456789\n", i);
	snprintf(big + k, sizeof big - (size_t)k, "b Short\n\tls\n");
	um_parse(&u, big);
	eq("too long commands: the item left out", u.n, 1);
	eqs("the next kept", u.e[0].title, "Short");
	k = 0;
	for (int i = 0; i < UM_MAX + 5; i++) k += snprintf(big + k, sizeof big - (size_t)k, "%c Item %d\n\tls\n", 'a' + i % 26, i);
	eq("at most UM_MAX", um_parse(&u, big), UM_MAX);
	char tl[200] = "t ";
	for (int i = 0; i < 40; i++) strcat(tl, "ж");
	strcat(tl, "\n\tls\n");
	um_parse(&u, tl);
	eq("a long title: cut on a character", strlen(u.e[0].title) % 2 == 0 && strlen(u.e[0].title) < UM_TITLE, 1);

	const char *sel[] = { "a b.txt", "it's", "x;rm -rf y", "Файл $HOME `id`" };
	struct um_ctx c = { "it's a \"file\"; $x", "/disk/My Docs", "/ram", sel, 4 };
	char o[1024];
	eq("expand", um_expand("printf x %f %d %D %s %% %q", &c, o, sizeof o) > 0, 1);
	through_sh("%f %d %D %s through sh", o + 9 /* after "printf x " */,
		"[it's a \"file\"; $x][/disk/My Docs][/ram][a b.txt][it's][x;rm -rf y][Файл $HOME `id`][%][%q]");
	c.ns = 0;
	um_expand("%s", &c, o, sizeof o);
	through_sh("%s none selected: the file", o, "[it's a \"file\"; $x]");
	c.f = 0;
	um_expand("%f.bak", &c, o, sizeof o);
	through_sh("no file: empty", o, "[.bak]");
	c.f = "n.txt";
	um_expand("cp %f %f.bak", &c, o, sizeof o);
	eqs("cp %f %f.bak", o, "cp 'n.txt' 'n.txt'.bak");
	eq("too long", um_expand("%f", &c, o, 7), -1);
	eq("just fits", um_expand("%f", &c, o, 8), 7);
	eq("a % at the end", um_expand("a %", &c, o, sizeof o), 3);
	eq("quote: too small", um_quote(o, 5, "it's"), -1);

	um_default(d, sizeof d, t);
	um_parse(&u, d);
	u.cur = 0;
	eq("Up: round", (um_key(&u, K_UP), u.cur), UM_NDEF - 1);
	eq("Down: round", (um_key(&u, K_DOWN), u.cur), 0);
	eq("a key: at once", um_key(&u, 'w'), 2);
	eq("a key, upper case", um_key(&u, 'D'), 5);
	eq("no such key", um_key(&u, 'q'), MENU_GOING);
	eq("Enter", (u.cur = 3, um_key(&u, K_ENTER)), 3);
	eq("Esc", um_key(&u, K_ESC), MENU_CLOSED);
	eq("F2", um_key(&u, K_F2), MENU_CLOSED);
	eq("Ctrl+w: not the key", um_key(&u, K_CTRL | 'w'), MENU_GOING);
	um_parse(&u, "Ж Big\n\tls\n");
	eq("Cyrillic key, other case", um_key(&u, 0x436), 0);
	um_parse(&u, "Ё Yo\n\tls\n");
	eq("Ё / ё", um_key(&u, 0x451), 0);

	k = 0;
	for (int i = 0; i < UM_MAX; i++) k += snprintf(big + k, sizeof big - (size_t)k, "%c Item %d\n\tls\n", 'a' + i, i);
	um_parse(&u, big);
	sc_init(&S, 80, 25, out, 0);
	sc_clear(&S, 7, SC_DEF);
	um_key(&u, K_END);
	um_draw(&S, &u, "User menu", "hint");
	int vis = 25 - 8;
	eq("scrolled: the top", u.top, UM_MAX - vis);
	int found = 0;
	for (int y = 0; y < 25; y++) for (int x = 0; x < 80; x++) if (S.cell[y][x].bg == 4 && ch(x, y) == 'x') found = 1;
	eq("the chosen shown", found, 1);
	um_key(&u, K_HOME);
	sc_clear(&S, 7, SC_DEF);
	um_draw(&S, &u, "User menu", "hint");
	eq("Home: back to the top", u.top, 0);
	um_parse(&u, "");
	sc_clear(&S, 7, SC_DEF);
	um_draw(&S, &u, "User menu", "hint");
	eq("empty: Enter nothing", um_key(&u, K_ENTER), MENU_GOING);
}

/* ---------------------------------------------------------------- mc.cfg */
static void cfg(void)
{
	struct mcfg c, r;
	cfg_defaults(&c);
	eq("defaults: hidden shown", c.hidden, 1);
	eq("defaults: remember", c.remember, 1);
	cfg_parse(&c, "# x\r\nleft = /disk/My Docs \r\nright=/ram\nsort.left = time\nsort.right= size\nhidden = 0\nremember = 1\n");
	eqs("left (spaces kept inside)", c.path[0], "/disk/My Docs");
	eqs("right", c.path[1], "/ram");
	eq("sort.left", c.sort[0], 2);
	eq("sort.right", c.sort[1], 3);
	eq("hidden", c.hidden, 0);
	char b[2048];
	eq("format", cfg_format(&c, b, sizeof b) > 0, 1);
	cfg_defaults(&r);
	cfg_parse(&r, b);
	eq("read back", !memcmp(&r, &c, sizeof r), 1);
	c.remember = 0;
	cfg_format(&c, b, sizeof b);
	eq("remember off: no paths", strstr(b, "\nleft =") == 0 && strstr(b, "sort.left = time"), 1);
	cfg_defaults(&r);
	cfg_parse(&r, "left = relative\nsort.left = sideways\nhidden = yes\nremember=2\nright\n= /x\n\x01\xFF garbage");
	eqs("garbage: the path stays", r.path[0], "");
	eq("garbage: the sort stays", r.sort[0], 0);
	eq("garbage: hidden stays", r.hidden, 1);
	eq("garbage: remember stays", r.remember, 1);
	cfg_defaults(&r);
	cfg_parse(&r, "left = /disk/Do");     /* cut in the middle: what is there is read */
	eqs("cut file", r.path[0], "/disk/Do");
	char lp[CFG_PATH + 20] = "left = /";
	memset(lp + 8, 'a', CFG_PATH);
	lp[8 + CFG_PATH] = 0;
	cfg_defaults(&r);
	cfg_parse(&r, lp);
	eqs("too long a path: skipped", r.path[0], "");
	eq("format: too small", cfg_format(&c, b, 20), -1);

	/* О70.3 the last FTP servers */
	struct mcftp a = { "ftp.gnu.org", "", "", "", "" }, u = { "192.168.1.10", "2121", "us:er", "p@ss/%: w", "/pub/a b/Документы" }, w = { "third", "", "", "", "/" };
	char q[4096];
	cfg_defaults(&c);
	cfg_ftp_first(&c, &a);
	cfg_ftp_first(&c, &u);
	eqs("ftp: the last first", c.ftp[0].host, "192.168.1.10");
	eqs("  the one before it", c.ftp[1].host, "ftp.gnu.org");
	eq("  format", cfg_format(&c, q, sizeof q) > 0, 1);
	eq("  its line", strstr(q, "\nftp.1 = us%3Aer:p%40ss%2F%25%3A%20w@192.168.1.10:2121/pub/a%20b/Документы\nftp.2 = ftp.gnu.org\n") != 0, 1);
	cfg_defaults(&r);
	cfg_parse(&r, q);
	eq("  read back", !memcmp(r.ftp, c.ftp, sizeof r.ftp), 1);
	cfg_ftp_first(&c, &a);
	eq("  used again: first, once", !strcmp(c.ftp[0].host, "ftp.gnu.org") && !strcmp(c.ftp[1].host, "192.168.1.10"), 1);
	cfg_ftp_first(&c, &w);
	eq("  a third: the oldest goes", !strcmp(c.ftp[0].host, "third") && !strcmp(c.ftp[1].host, "ftp.gnu.org"), 1);
	cfg_defaults(&r);
	cfg_parse(&r, "ftp.1 = user@h:21\nftp.2 = a%4\nftp.3 = x\nftp.0 = x\nftp.1x = y");
	eq("  a name, no password", !strcmp(r.ftp[0].user, "user") && !r.ftp[0].pass[0] && !strcmp(r.ftp[0].host, "h") && !strcmp(r.ftp[0].port, "21") && !r.ftp[0].dir[0], 1);
	eq("  a broken one skipped", r.ftp[1].host[0], 0);
	cfg_parse(&r, "ftp.1 = @\nftp.2 = user:pass@/x");
	eq("  no host: skipped", !strcmp(r.ftp[0].host, "h") && !r.ftp[1].host[0], 1);
	char big2[700] = "ftp.2 = h/";
	memset(big2 + 10, 'd', 600);
	cfg_parse(&r, big2);
	eq("  too long: skipped", r.ftp[1].host[0], 0);
}

int main(void)
{
	menus();
	user_menu();
	cfg();
	printf("o9mn: %d checks, %d wrong\n", checks, bad);
	return bad != 0;
}
