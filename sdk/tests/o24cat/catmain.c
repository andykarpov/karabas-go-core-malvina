/* О24 o24cat: Catalog.mvx («Каталог программ», the approved sketch o24-store.png) in the emulator in Russian: the ESP8266
 * dials srv.py on the PC, the card is SD2. /disk/mode.txt: "main", "nocard", "system", "queue", "mirror". Frames: CATSHOT <name> (shots.py). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "net.h"
#include "../../os/wm/wmsrv.h"
#include "../kernel/kernel.h"
#include "../../os/dos/pkg.h"
#include "../../os/dos/sysup.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_state_start(void);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);
int __mv_alive(mv_tid_t id);
int __mv_wm_titled(const char *t);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern uint32_t __mv_wm_upd_first_us, __mv_wm_upd_again_us;
static int bad;
static void say(const char *f, ...)
{
	char b[400];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-72s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y)
{
	say("EMU MOUSE %d %d 0 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1]);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static void click(int x, int y) { point(x, y); say("EMU MOUSE 0 0 1 0\n"); quiet(60); say("EMU MOUSE 0 0 0 0\n"); quiet(150); }
static void key(int k, int mod)
{
	if (mod) say("EMU KEYS %d %d %du %du\n", mod, k, k, mod);
	else say("EMU KEYS %d %du\n", k, k);
	quiet(150);
}
static mv_surface_t *grab;
static uint32_t screen_sum(void)
{
	struct mv_surface_info si = { .size = sizeof si };
	uint32_t h = 0;
	if (!grab || mv_screen_grab(grab, 0, 0, 0, 0) || mv_surface_info(grab, &si)) return 0;
	const uint8_t *p = mv_surface_lock(grab);
	if (!p) return 0;
	for (int y = 25; y < 600; y += 3) {
		const uint32_t *r = (const uint32_t *)(p + (uint32_t)y * si.stride);
		for (int x = 0; x < 400; x++) h = (h << 5 | h >> 27) + r[x];
	}
	mv_surface_unlock(grab);
	return h | 1;
}
static void shot(const char *name)      /* when the screen is still for 0.6 s */
{
	uint32_t was = 0;
	int same = 0;
	for (int t = 0; t < 100 && same < 3; t++) {
		uint32_t h = screen_sum();
		same = h && h == was ? same + 1 : 0;
		was = h;
		quiet(200);
	}
	check(name, same, 3);
	say("CATSHOT %s\n", name);
	say("EMU SHOTS 1 %s\n", name);
	quiet(200);
}
static int there(const char *p) { struct mv_stat st = { .size = sizeof st }; return mv_stat(p, &st) == 0; }
static int wait_for(const char *p, int on, int s)
{
	for (int k = 0; k < s * 20; k++) { if (there(p) == on) return 1; quiet(50); }
	return 0;
}
static char buf[8192];
static const char *text(const char *p)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), r = 0;
	if (fd >= 0) { r = mv_read(fd, buf, sizeof buf - 1); mv_close(fd); }
	buf[r > 0 ? r : 0] = 0;
	return buf;
}
static int same(const char *a, const char *b)
{
	static char x[4096], y[4096];
	int32_t f = mv_open(a, MV_O_RDONLY, 0), g = mv_open(b, MV_O_RDONLY, 0), n = 1, ok = f >= 0 && g >= 0;
	while (ok && n > 0) { n = mv_read(f, x, sizeof x); ok = n >= 0 && mv_read(g, y, sizeof y) == n && !memcmp(x, y, (size_t)n); }
	if (f >= 0) mv_close(f);
	if (g >= 0) mv_close(g);
	return ok;
}
static void put(const char *p, const char *t)
{
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	mv_write(fd, t, (uint32_t)strlen(t));
	mv_close(fd);
}
static char port[16];
static mv_tid_t start_cfg(const char *b, const char *arg)       /* Catalog.mvx with that catalog.cfg; the clock put back: the frames' "17:40" */
{
	put("/disk/System/Settings/catalog.cfg", b);
	static int first;                       /* forward only: else the catalogue asks by itself */
	mv_clock_set(1797724800 + 17 * 3600 + (40 + 2 * first++) * 60);      /* 2026-12-20 17:40, 17:42, .. */
	const char *av[] = { "Catalog.mvx", arg, 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Catalog.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
static mv_tid_t start(const char *server, const char *arg)
{
	char b[160];
	snprintf(b, sizeof b, "daily = 1\nserver = http://127.0.0.1:%s/%s\n", port, server);
	return start_cfg(b, arg);
}
static int ended(mv_tid_t t, int s) { for (int k = 0; k < s * 20 && __mv_alive(t); k++) quiet(50); return !__mv_alive(t); }
static void close_it(mv_tid_t t) { key(26, 224); check("Ctrl+W: the program ended", ended(t, 8), 1); }

#define P "/sd2/malvina/"
#define K PKG_DIR "/"
static void main_(void)
{
	mv_tid_t t = start("ok", 0);
	check("the first catalogue asked by itself", wait_for(K "updates.txt", 1, 40), 1);
	shot("a1");
	check("updates.txt", !strcmp(text(K "updates.txt") + 8 + 10 + 1, "Чат IRC 1.1\nРисовалка 1.4\n"), 1);
	key(59, 0);
	shot("b1");
	key(81, 0);                             /* ↓: «Рисовалка» */
	shot("b2");
	key(60, 0);
	shot("d1");
	key(58, 0);
	/* О34: «История изменений» of Paint (1.3 in the image, 1.4 here): fetched, kept on the card */
	click(300, 350);                        /* «Рисовалка» */
	shot("h0");                             /* the card: «История изменений…» */
	key(11, 224);                           /* Ctrl+H */
	check("the history fetched, kept", wait_for(K "paint.chg", 1, 20), 1);
	quiet(1500);
	shot("h1");                             /* 1.4 new, 1.3 installed, the rest under them */
	key(78, 0);                             /* PgDn */
	shot("h2");
	key(41, 0);                             /* Esc: closed */
	quiet(500);
	check("  closed", __mv_wm_titled("История изменений — Рисовалка"), 0);
	close_it(t);
	put(K "paint.chg", "= 1.3 2026-12-20\nThe one kept\nru Хранимая на карте, старая\n");   /* no connection: the kept one, older */
	t = start_cfg("daily = 1\nserver = http://127.0.0.1:1/ok\n", 0);
	quiet(4000);
	click(300, 350);
	key(11, 224);
	quiet(3000);
	shot("h5");                             /* «Хранимая на карте, старая» */
	key(41, 0);
	quiet(500);
	mv_unlink(K "paint.chg");               /* none kept, no connection */
	key(11, 224);
	quiet(3000);
	shot("h3");                             /* «История не загрузилась: нет связи», «Повторить» */
	check("  nothing kept", there(K "paint.chg"), 0);
	key(41, 0);
	close_it(t);

	t = start("slow", 0);                   /* the kept catalogue, not asked again */
	quiet(4000);
	key(78, 0);                             /* PgDn, then the mouse on «Мастерская» */
	click(300, 265);
	shot("a2");
	key(40, 0);                             /* Enter: «Установить» */
	check("the install began", wait_for(K "workshop.new/1", 1, 20), 1);
	quiet(1200);
	say("CATLOOK c1\n"); say("EMU SHOTS 1 c1\n");
	check("installed", wait_for(K "workshop.pkg", 1, 60), 1);
	check("its data", same(P "System/Games/workshop/Workshop.dat", "/disk/w.dat"), 1);
	check("its program, over the image's folder", there("/disk/Programs/Workshop.mvx") && there(P "System/Locale/ru/workshop.cat"), 1);
	check("nothing left of the fetch", there(K "workshop.new") + there(K "workshop.do"), 0);
	shot("a3");
	check("Paint: the image's", same("/disk/Programs/Paint.mvx", "/disk/m1.mvx"), 1);
	key(59, 0);
	key(40, 0);                             /* Enter: «Обновить всё» */
	check("all updated", wait_for(K "paint.pkg", 1, 30) && wait_for(K "irc.pkg", 1, 30), 1);
	shot("b3");
	check("Paint: the card's", same("/disk/Programs/Paint.mvx", "/disk/m2.mvx"), 1);
	check("updates.txt without them", strchr(text(K "updates.txt"), '\n')[1], 0);
	key(60, 0);
	key(75, 0);                             /* PgUp: the first */
	key(81, 0);
	shot("d2");
	click(600, 494);                        /* «Убрать обновление» */
	check("the update taken away", wait_for(K "paint.pkg", 0, 20), 1);
	check("Paint: the image's again", same("/disk/Programs/Paint.mvx", "/disk/m1.mvx") && !there(P "Programs/Paint.mvx"), 1);
	key(75, 0);
	click(600, 494);                        /* «Удалить…» («Мастерская») */
	shot("e1");
	key(40, 0);
	check("removed", wait_for(K "workshop.pkg", 0, 20), 1);
	quiet(500);
	check("all of it", there(P "Programs/Workshop.mvx") + there(P "System/Games/workshop/Workshop.dat") + there(P "System/Locale/ru/workshop.cat") + there(K "workshop.del"), 0);
	close_it(t);

	t = start("bad", 0);                    /* a damaged file */
	quiet(4000);
	click(300, 300);
	key(40, 0);
	check("the damaged file deleted", wait_for(K "workshop.new/1", 1, 20) && wait_for(K "workshop.new/1", 0, 40), 1);
	shot("e2");
	check("not installed", there(K "workshop.pkg") + there(P "Programs/Workshop.mvx"), 0);
	check("the good file kept", there(K "workshop.new/0"), 1);
	key(40, 0);
	close_it(t);

	t = start("cut", 0);                    /* the connection lost, then again */
	quiet(4000);
	click(300, 300);
	key(40, 0);
	check("cut off", wait_for(K "workshop.new/1", 1, 20) && wait_for(K "workshop.new/1", 0, 40), 1);
	shot("e3");
	key(40, 0);
	quiet(300);
	key(40, 0);
	check("again: installed", wait_for(K "workshop.pkg", 1, 40) && same(P "System/Games/workshop/Workshop.dat", "/disk/w.dat"), 1);
	close_it(t);

	static char was[8192];
	strcpy(was, text(K "catalog.txt"));
	t = start("sig", 0);                    /* asked by the button «Проверить» (О50); below: by the menu's Ctrl+R */
	quiet(4000);
	click(644, 86);
	quiet(4000);
	shot("e4");
	key(40, 0);
	close_it(t);
	check("a wrong signature: the kept one as it was", !strcmp(was, text(K "catalog.txt")), 1);
	t = start("old", 0);
	quiet(4000);
	key(21, 224);
	quiet(8000);
	shot("a4");
	close_it(t);
	check("an older catalogue not taken", !strcmp(was, text(K "catalog.txt")), 1);
	t = start("none", 0);                   /* 404 */
	quiet(4000);
	key(21, 224);
	quiet(6000);
	shot("e5");
	key(40, 0);
	int32_t held = mv_open("/disk/Programs/IRC.mvx", MV_O_RDONLY, 0);       /* as if it ran */
	key(60, 0);
	key(75, 0);                             /* «Чат IRC» after «Мастерская»: the second */
	key(81, 0);
	click(600, 494);
	shot("e6");
	key(40, 0);
	close_it(t);
	check("a running program's update: waits", there(K "irc.del") && there(P "Programs/IRC.mvx"), 1);
	mv_close(held);
	check("done by the start", pkg_start(0x0006) == 0 && !there(K "irc.del") && !there(P "Programs/IRC.mvx"), 1);

	/* О34: a check by another process (wm's "-check") while the window is open: the list read again, its updates shown */
	put(K "updates.txt", "checked 1797786000\n");   /* 2026-12-20 17:40: not a day; the window does not ask by itself */
	t = start("ok", 0);
	quiet(4000);
	key(59, 0);                             /* «Обновления»: none */
	put(K "updates.txt", "checked 5\n");     /* a day passed for "-check" (the window: read again, the same) */
	mv_tid_t c = start("next", "-check");
	check("  -check by another process ends", ended(c, 30), 1);
	check("  it took the next catalogue", strstr(text(K "updates.txt"), "\nAudius 1.1\n") != 0, 1);
	quiet(3000);
	shot("u1");                             /* the open window: Workshop 1.2 and Audius 1.1 to update */
	close_it(t);

	/* О31: what did not change is not fetched (run.sh counts /next/files) */
	t = start("next", 0);
	quiet(4000);
	key(21, 224);
	quiet(6000);
	held = mv_open("/disk/Programs/Workshop.mvx", MV_O_RDONLY, 0);          /* as if it ran */
	click(300, 300);
	key(40, 0);                             /* Enter: «Обновить» */
	check("Workshop 1.2: waits for its program", wait_for(K "workshop.do", 1, 30), 1);
	quiet(1500);
	check("  only the program fetched", there(K "workshop.new/0") && !there(K "workshop.new/1") && !there(K "workshop.new/2"), 1);
	key(40, 0);                             /* told: OK */
	mv_close(held);
	check("  done by the start", pkg_start(0x0006) == 0 && !there(K "workshop.do") && strstr(text(K "workshop.pkg"), "ver 12\n") != 0, 1);
	check("  the new program, the data as they were", same(P "Programs/Workshop.mvx", "/disk/m2.mvx") && same(P "System/Games/workshop/Workshop.dat", "/disk/w.dat")
	      && there(P "System/Locale/ru/workshop.cat"), 1);
	put(K "audius.do", "ver 2\nshow 2.0\nos 0.6\nfile Programs/none.mvx\n");       /* one never to be finished */
	key(58, 0);
	key(75, 0);                             /* PgUp: «Audius» */
	key(40, 0);
	check("Audius 1.1: its program from the image", wait_for(K "audius.pkg", 1, 30) && same(P "Programs/Audius.mvx", "/disk/m1.mvx") && there(P "System/Locale/ru/audius.cat"), 1);
	check("  nothing left", there(K "audius.do") + there(K "audius.new"), 0);
	/* a removal over an update that waits: the update dropped, the rest by the start */
	quiet(1000);
	put(K "workshop.do", "ver 13\nshow 1.3\nos 0.6\nfile Programs/Workshop.mvx\nfile Programs/New.mvx\n");
	put(P "Programs/New.mvx", "new\n");
	held = mv_open("/disk/Programs/Workshop.mvx", MV_O_RDONLY, 0);
	key(60, 0);                             /* «Установлено»: Audius, «Мастерская» */
	key(75, 0);
	key(81, 0);
	click(600, 494);                        /* «Удалить…» */
	key(40, 0);
	check("removed while it runs and an update waits", wait_for(K "workshop.del", 1, 20) && !there(K "workshop.do") && !there(P "Programs/New.mvx"), 1);
	shot("e7");
	key(40, 0);
	mv_close(held);
	check("  gone by the start", pkg_start(0x0006) == 0 && there(K "workshop.del") + there(K "workshop.pkg") + there(P "Programs/Workshop.mvx") + there(P "System/Games/workshop/Workshop.dat") == 0, 1);
	close_it(t);

	/* once a day */
	put(K "updates.txt", "checked 5\nOld 1\n");
	int32_t rd = mv_open(K "updates.txt", MV_O_RDONLY, 0);          /* the top bar reads the old one when the new one is ready: that one waits beside, up to a second */
	t = start("ok", "-check");
	check("the new list written beside", wait_for(K "updates.txt.part", 1, 30), 1);
	quiet(150);
	if (rd >= 0) mv_close(rd);
	check("-check ends", ended(t, 30), 1);
	check("a day passed: asked", !strncmp(text(K "updates.txt"), "checked 17977", 13) && strstr(buf, "\nЧат IRC 1.1\n"), 1);
	put(K "updates.txt", "checked 1797784800\nOld 1\n");
	check("-check ends", ended(start("ok", "-check"), 30), 1);
	check("not passed: not asked", !strcmp(text(K "updates.txt"), "checked 1797784800\nOld 1\n"), 1);

	/* the top bar: the arrow, its menu, the check it starts */
	quiet(500);
	click(690, 10);
	shot("f1");
	key(41, 0);
	__mv_wm_upd_first_us = 1000000;         /* now it may */
	put(K "updates.txt", "checked 5 off\n");
	quiet(6000);
	check("off: not asked", !strcmp(text(K "updates.txt"), "checked 5 off\n"), 1);
	shot("f2");
	put(K "updates.txt", "checked 5\n");
	for (int k = 0; k < 600 && !strstr(text(K "updates.txt"), "IRC"); k++) quiet(50);
	check("wm asks: a day passed", strstr(buf, "\nЧат IRC 1.1\n") != 0, 1);
	quiet(500);
	click(690, 10);
	shot("f3");
	key(81, 0);
	key(40, 0);
	check("the menu's row opens the catalogue", __mv_wm_titled("Каталог программ") || (quiet(3000), __mv_wm_titled("Каталог программ")), 1);
	quiet(4000);
	key(26, 224);
	quiet(2000);
	check("closed", __mv_wm_titled("Каталог программ"), 0);

	/* О34: «Будущее» 3.0 needs Malvina 9.0; 2.9 (made for 0.6) is the last for this system, 2.8 installed */
	put(K "future.pkg", "ver 1\nshow 2.8\nos 0.6\nfile System/Bin/future.mvx\n");
	t = start("olds", 0);
	quiet(4000);
	key(21, 224);                           /* Ctrl+R: the catalogue with "old" lines */
	quiet(6000);
	check("the catalogue with old taken", strstr(text(K "catalog.txt"), "\nold 2 2.9 0.6\n") != 0, 1);
	key(59, 0);
	shot("o1");                             /* «Обновления»: Будущее 2.8 -> 2.9 */
	click(600, 494);                        /* «Обновить» */
	check("2.9 installed", wait_for(K "future.pkg", 1, 30) && (quiet(3000), strstr(text(K "future.pkg"), "ver 2\nshow 2.9\nos 0.6\n") != 0), 1);
	check("  its file, not 3.0's", same(P "System/Bin/future.mvx", "/disk/m2.mvx"), 1);
	key(58, 0);
	key(81, 0);                             /* ↓: «Будущее» */
	shot("o2");                             /* «Каталог»: «Будущее» 2.9, installed, 3.0 needs 9.0 */
	close_it(t);
}
/* О31: a newer system: the image is one without the starter (its version told by version.txt: the test's kernel has none) */
static void system_(void)
{
	struct sysstate s;
	struct sys_ver v;
	mv_tid_t t = start("sysslow", 0);
	check("the catalogue asked", wait_for(K "updates.txt", 1, 40), 1);
	check("the system in updates.txt", strstr(text(K "updates.txt"), "\nMalvina 0.11\n") != 0, 1);
	key(59, 0);
	shot("s1");                             /* «Обновления»: the system first */
	key(11, 224);                           /* О34: Ctrl+H: the system's releases */
	check("the releases fetched", wait_for(K "malvina.chg", 1, 20), 1);
	quiet(1500);
	shot("h4");
	key(41, 0);
	quiet(800);
	click(600, 494);                        /* «Обновить», then «Отмена» */
	check("the fetch began", wait_for("/sd2/malvina/System/A/kernel.mvx", 1, 20), 1);
	click(600, 494);
	check("cancelled: nothing left", wait_for("/sd2/malvina/System/A", 0, 20) && !there("/sd2" SYS_STATE) && !there("/disk/Malvina.mvx"), 1);
	shot("s1c");                            /* as before, no word of "ready" */
	click(600, 494);                        /* «Обновить» */
	check("the fetch began", wait_for("/sd2/malvina/System/A/kernel.mvx", 1, 20), 1);
	quiet(300);
	say("CATLOOK s2\n"); say("EMU SHOTS 1 s2\n");
	for (int k = 0; k < 600 && sys_state(&s) < 0; k++) quiet(50);
	check("to be tried at the next start", s.slot == SYS_A && s.phase == SYS_NEW && s.prev == SYS_IMAGE, 1);
	check("its version", sys_version(SYS_A, &v) == 0 && v.ver == 26122500 && v.base == 26122108 && !strcmp(v.show, "0.11"), 1);
	check("the kernel, the files", same("/sd2/malvina/System/A/kernel.mvx", "/disk/kernel.new") && !strcmp(text("/sd2/malvina/System/A/System/Bin/cat.mvx"), "cat 1") && !strcmp(text("/sd2/malvina/System/A/Programs/Terminal.mvx"), "terminal 1"), 1);
	check("not what the image has", there("/sd2/malvina/System/A/System/Bin/ls.mvx") + there("/sd2/malvina/System/A/start.mvx"), 0);
	check("the image: the starter, its system beside", !strcmp(text("/disk/AUTORUN.MVX"), "the starter") && same("/disk/Malvina.mvx", "/disk/kernel.old") && !there("/disk/AUTORUN.NEW"), 1);
	key(60, 0);
	key(76, 224);                           /* under a question the menu's keys do nothing: not «Установлено», not «Удалить» */
	quiet(1500);
	check("under a question: not taken away", there("/sd2" SYS_STATE), 1);
	shot("s3");                             /* «Malvina 0.11 готова» */
	key(41, 0);                             /* Esc: as «Позже» */
	key(60, 0);
	shot("s4");                             /* «Установлено» */
	click(320, 494);                        /* О34: «История изменений…» of the row chosen there */
	quiet(2500);
	shot("h6");
	check("  the history from «Установлено»", __mv_wm_titled("История изменений — Malvina"), 1);
	key(41, 0);
	quiet(800);
	check("no more in updates.txt", strstr(text(K "updates.txt"), "Malvina") == 0, 1);
	click(600, 494);                        /* «Убрать обновление» */
	check("taken away", wait_for("/sd2" SYS_STATE, 0, 20), 1);
	quiet(500);
	check("  its files too", there("/sd2/malvina/System/A"), 0);
	shot("s5");
	close_it(t);

	/* one that did not come up (an image without the window of Power.mvx) */
	mv_mkdir("/sd2/malvina/System/A", 0755);
	put("/sd2/malvina/System/A/version.txt", "ver 26122500\nshow 0.11\nbase 26122108\n");
	memset(&s, 0, sizeof s);
	s.slot = SYS_A; s.phase = SYS_BAD;
	check("one that fell", sys_state_put(&s), 0);
	t = start("sysslow", 0);
	quiet(4000);
	key(59, 0);
	shot("s6");                             /* «Обновления»: to be tried again */
	key(60, 0);
	shot("s7");
	click(600, 494);                        /* «Убрать обновление» */
	check("the fallen one taken away", wait_for("/sd2" SYS_STATE, 0, 20), 1);
	quiet(500);
	check("  its files too", there("/sd2/malvina/System/A"), 0);
	shot("s8");
	close_it(t);
}
/* «Обновить всё» over failures: the queue goes on, one message at its end */
static void queue_(void)
{
	mv_tid_t t = start("gone", 0);          /* no file comes: two asked for (run.sh), not all five */
	check("the catalogue asked", wait_for(K "updates.txt", 1, 40), 1);
	quiet(500);
	key(59, 0);
	key(40, 0);                             /* Enter: «Обновить всё» */
	quiet(3000);
	shot("q1");                             /* «Не установлено: ..» */
	key(40, 0);
	close_it(t);
	check("nothing installed", there(K "audius.pkg") + there(K "irc.pkg") + there(K "nardy.pkg") + there(K "paint.pkg"), 0);

	t = start("many", 0);
	quiet(4000);
	mv_mkdir(P "Programs", 0755);
	put(P "Programs/IRC.mvx", "old\n");
	int32_t held = mv_open(P "Programs/IRC.mvx", MV_O_RDONLY, 0);           /* as if it ran */
	key(59, 0);
	key(40, 0);
	check("the one after three failures: installed", wait_for(K "paint.pkg", 1, 40), 1);
	check("broken off once: tried again", wait_for(K "audius.pkg", 1, 40), 1);
	quiet(3000);
	shot("q2");                             /* one message: Chess, Nardy damaged, IRC waits */
	check("the damaged ones not", there(K "chess.pkg") + there(K "nardy.pkg"), 0);
	check("the running one waits", there(K "irc.do") && !there(K "irc.pkg"), 1);
	key(40, 0);
	mv_close(held);
	check("  done by the start", pkg_start(0x0006) == 0 && !there(K "irc.do") && there(K "irc.pkg"), 1);
	close_it(t);
}
/* О32: «Зеркало каталога» */
#define CFG_F "/disk/System/Settings/catalog.cfg"
#define DEAD "http://127.0.0.1:1/x"
#define CDN "http://dl.karabas.uk/store/malvina"        /* never dialled here: the catalogue kept is of today */
static void type(const char *s)         /* over what the field has; small letters, digits, . / : */
{
	key(4, 224);
	for (; *s; s++) {
		if (*s == ':') { key(51, 225); continue; }
		key(*s == '.' ? 55 : *s == '/' ? 56 : *s == '0' ? 39 : *s >= '1' && *s <= '9' ? *s - '1' + 30 : *s - 'a' + 4, 0);
	}
}
static void type_at(const char *mode) { char b[80]; snprintf(b, sizeof b, "127.0.0.1:%s/%s", port, mode); type(b); }
static int cfg_has(const char *what, const char *mode)
{
	char b[160];
	if (mode) snprintf(b, sizeof b, "\n%s = http://127.0.0.1:%s/%s\n", what, port, mode);
	else snprintf(b, sizeof b, "\n%s\n", what);
	return strstr(text(CFG_F), b) != 0;
}
#define MIRROR "Зеркало каталога"
static void menu_mirror(void) { click(192, 12); click(230, 60); }
static void mirror_(void)
{
	mv_tid_t t = start_cfg("daily = 1\nserver = " DEAD "\n", 0);
	quiet(3000);
	shot("m1");                             /* no connection: «Зеркало…» in the message */
	key(41, 0);
	quiet(500);
	check("Esc: no window of mirrors", __mv_wm_titled(MIRROR), 0);
	click(192, 12);
	shot("m2");
	click(230, 60);
	check("the menu's row opens it", __mv_wm_titled(MIRROR), 1);
	shot("m3");                             /* one's own address: from the server's line */
	key(43, 0);                             /* Tab: the field */
	type("https://a.b/c");
	key(40, 0);
	shot("m4");                             /* https: refused at once */
	type_at("late");
	key(40, 0);
	quiet(1000);
	say("CATLOOK m\n"); say("EMU SHOTS 1 mlook\n");
	quiet(200);
	key(41, 0);                             /* Esc while it is asked */
	quiet(500);
	check("cancelled: closed", __mv_wm_titled(MIRROR), 0);
	quiet(5000);
	check("  the address before stays", cfg_has("server = " DEAD, 0), 1);
	menu_mirror();
	key(43, 0);
	type_at("none");
	key(40, 0);
	shot("m5");                             /* no catalogue there */
	type_at("sig");
	key(4, 224);                            /* cut and pasted: the same */
	key(27, 224);
	key(25, 224);
	key(40, 0);
	shot("m6");                             /* a wrong signature */
	check("  the address before stays", cfg_has("server = " DEAD, 0) && !there(K "catalog.txt"), 1);
	type_at("ok/catalog.txt");
	key(40, 0);
	check("taken", wait_for(K "updates.txt", 1, 30), 1);
	quiet(500);
	check("  closed", __mv_wm_titled(MIRROR), 0);
	check("  written, remembered", cfg_has("server", "ok") && cfg_has("own", "ok"), 1);
	shot("m7");                             /* named in the line below */
	close_it(t);

	t = start_cfg("daily = 1\nserver = " CDN "\nown = " DEAD "\n", 0);
	quiet(4000);
	menu_mirror();
	shot("m8");                             /* Cloudflare; one's own grey */
	key(81, 0);
	key(81, 0);                             /* ↓ ↓: one's own */
	quiet(300);
	key(40, 0);
	shot("m9");                             /* no answer; the one before named */
	check("  the address before stays", cfg_has("server = " CDN, 0), 1);
	key(41, 0);
	close_it(t);

	t = start("behind", 0);                 /* a mirror without the files */
	quiet(4000);
	key(78, 0);
	click(300, 265);                        /* «Мастерская» */
	key(40, 0);
	quiet(3000);
	shot("m10");
	click(390, 372);                        /* «Зеркало…» of the message */
	check("the message's button opens it", __mv_wm_titled(MIRROR), 1);
	key(41, 0);
	quiet(500);
	key(59, 0);
	key(40, 0);                             /* «Обновить всё»: each asked (run.sh) */
	quiet(3000);
	shot("m11");
	key(40, 0);
	close_it(t);
}
static void nocard(void)
{
	mv_tid_t t = start("ok", 0);
	quiet(9000);
	shot("n1");
	click(300, 300);
	key(40, 0);
	shot("n2");
	key(40, 0);
	close_it(t);
	check("-check without a card ends", ended(start("ok", "-check"), 30), 1);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	int sys = !strncmp(text("/disk/mode.txt"), "system", 6), many = !strncmp(buf, "queue", 5), mirror = !strncmp(buf, "mirror", 6), card = sys || many || mirror || !strncmp(buf, "main", 4);
	strcpy(port, text("/disk/port.txt"));
	*strchr(port, '\n') = 0;
	check("the settings on SD2", __mv_state_start(), card);
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	__mv_wm_upd_first_us = 4000000000u;     /* the top bar's check: not yet */
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	grab = mv_surface_new(800, 600, MV_FMT_RGB565, 0);
	struct mv_net_status ns = { .size = sizeof ns };
	int up = 0;
	for (int k = 0; k < 2000 && !up; k++) { up = mv_net_status(&ns) == 0 && (ns.joined >> MV_NET_ESP8266 & 1); if (!up) quiet(10); }
	check("the ESP8266 joined", up, 1);
	if (sys) system_();
	else if (many) queue_();
	else if (mirror) mirror_();
	else if (card) main_();
	else nocard();
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("O24CAT END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
