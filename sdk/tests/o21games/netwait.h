/* О21.10: what every game's test asks of the net dialogs (gameui.c), included after its helpers (check, win_of, keys,
 * ctl, dump_get, quiet, main_win). The program runs with a game here on the table. A game given up or failed while it
 * is made leaves that game as it was; a game the server made is removed there. */
static int nw_waits(const char *id)     /* the games of that kind waiting on the server */
{
	char q[40];
	snprintf(q, sizeof q, "waiting=%s", id);
	int n = 0;
	for (const char *p = ctl(q); *p; p++) n += *p == '\n';
	return n;
}
static int nw_held(void)                /* a reply held by the server */
{
	for (int k = 0; k < 200; k++) { if (ctl("held=1")[0] == '1') return 1; quiet(20); }
	return 0;
}
static int nw_closed(const char *t) { for (int k = 0; k < 200 && __mv_wm_titled(t); k++) quiet(20); return !__mv_wm_titled(t); }
static void nw_table(char *to, int size)        /* the dump, the times out of it */
{
	dump_get();
	int n = 0;
	for (const char *p = dmp; *p && n < size - 1; ) {
		to[n++] = *p++;
		if ((n > 3 && !strncmp(to + n - 4, "_ms=", 4)) || (n > 5 && !strncmp(to + n - 6, "draws=", 6))) while (*p == '-' || (*p >= '0' && *p <= '9')) p++;
	}
	to[n] = 0;
}
__attribute__((unused)) static void nw_open(int down)           /* F10, ↓ down times, Enter: 1 invite, 2 join, 3 my games */
{
	keys("67 67u");
	for (int k = 0; k < down; k++) keys("81 81u");
	say("EMU KEYS 40 40u\n");
	quiet(150);
}
#ifndef NW_INVITE
#define NW_INVITE nw_open(1)            /* (Ships has no such item: its «Новая игра») */
#endif
static void netwait(const char *id)
{
	static char was[sizeof dmp], now[sizeof dmp];
	int w0 = nw_waits(id);
	check("the program runs, a game on the table", app > 0 && __mv_alive(app) && num("phase") >= 0, 1);
	nw_table(was, sizeof was);
	ctl("hold=new");
	NW_INVITE;
	check("a game being made: its window is there before the server answers", win_of("Пригласить по сети", 420, 254) && nw_held() && nw_waits(id) == w0 + 1, 1);
	say("EMU KEYS 41 41u\n");
	check("  Esc: closed at once", nw_closed("Пригласить по сети"), 1);
	main_win();
	nw_table(now, sizeof now);
	check("  the game on the table as it was", strcmp(was, now), 0);
	ctl("hold=");
	for (int k = 0; k < 200 && nw_waits(id) != w0; k++) quiet(20);
	check("  the one the server had made is removed", nw_waits(id), w0);
	ctl("deny=new.many");
	NW_INVITE;
	win_of("Пригласить по сети", 420, 254);
	quiet(1500);
	check("a game refused: the window stays, says why", __mv_wm_titled("Пригласить по сети") != 0, 1);
	say("EMU KEYS 41 41u\n");
	check("  Esc: closed", nw_closed("Пригласить по сети"), 1);
	ctl("deny=");
	main_win();
	nw_table(now, sizeof now);
	check("  the game on the table as it was", strcmp(was, now), 0);
}
