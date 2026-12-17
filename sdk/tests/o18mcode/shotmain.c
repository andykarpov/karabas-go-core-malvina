/* О18 o18shots: the frames of Malvina Code (sketch docs/sketches/o18-mcode.png C1-C5) on the board's image, the first
 * task of the image (tests/o6demo/mk_o6_img.sh; run: shots.sh, Russian as it is, English without locale.cfg): the
 * system as on the board, the Terminal in /disk, "code" in it with a fixed seed; the questions typed (Russian on the RU
 * layout, Ctrl+Shift). Each frame cut to the Terminal's window. Not a pixel test: frames to look at (make o18shots). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "locale.h"
#include "libs.h"
#include "wmsrv.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
int32_t __mv_snd_start(void);
int32_t __mv_net_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern hw_win_t __mv_wm_hw[8];
extern int32_t __mv_wm_clock_delta;

static int bad;
static void say(const char *f, ...)
{
	char b[300];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-60s %6ld %6ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(300); }
/* a character's key on the US layout (HID usage codes; as tests/o13shots) */
static void key(char ch)
{
	static const char plain[] = "abcdefghijklmnopqrstuvwxyz1234567890\n\033\b\t -=[]\\\001;'`,./";
	static const char shift[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\n\033\b\t _+{}|\001:\"~<>?";
	const char *p = strchr(plain, ch);
	int sh = 0;
	if (!p) { p = strchr(shift, ch); sh = 1; }
	if (!p) return;
	int k = 4 + (int)(p - (sh ? shift : plain));
	if (sh) say("EMU KEYS 225 %d %du 225u\n", k, k);
	else say("EMU KEYS %d %du\n", k, k);
	quiet(30);
}
static void type(const char *s) { for (; *s; s++) key(*s); }
/* UTF-8 Russian on the RU layout (ЙЦУКЕН on the US keys): the letters and blanks */
static void type_ru(const char *s)
{
	static const char *const ru = "йцукенгшщзхъфывапролджэячсмитьбюё";
	static const char us[] = "qwertyuiop[]asdfghjkl;'zxcvbnm,.`";
	while (*s) {
		unsigned char c = (unsigned char)*s;
		if (c < 0x80) { key(*s++); continue; }
		int found = 0;
		for (int i = 0; us[i]; i++)
			if (!strncmp(s, ru + 2 * i, 2)) { key(us[i]); found = 1; break; }
		s += 2;
		if (!found) say("type_ru: a character not typed\n");
	}
}
static void layout(void) { keys("224 225 225u 224u"); }   /* Ctrl+Shift: the next layout */

static int base_set;
static int windows(void)
{
	int n = 0;
	for (int k = 0; k < 8; k++) n += __mv_wm_hw[k].ctrl & 1;
	return n;
}
static void shot(const char *name)
{
	point(790, 590, 0);
	quiet(400);
	int x0 = 800, y0 = 600, x1 = 0, y1 = 0;
	for (int k = 0; k < 8; k++) {
		const hw_win_t *w = &__mv_wm_hw[k];
		if (!(w->ctrl & 1) || (base_set >> k & 1)) continue;
		if (w->x < x0) x0 = w->x;
		if (w->y < y0) y0 = w->y;
		if (w->x + w->w > x1) x1 = w->x + w->w;
		if (w->y + w->h > y1) y1 = w->y + w->h;
	}
	if (x1 > x0) say("MCODECROP %s %d %d %d %d\n", name, x0 - 20, y0 - 20, x1 + 20, y1 + 24);
	say("MCODESHOT %s\n", name);
	say("EMU SHOTS 1 %s\n", name);
	quiet(300);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("c", __mv_lib_preload("c") >= 0, 1);
	check("the fs task starts", __mv_fs_start(), 0);
	check("the wm task starts", __mv_wm_start(), 0);
	check("the snd task starts", __mv_snd_start() >= 0, 1);
	check("the net task starts", __mv_net_start() >= 0, 1);
	mv_clock_set((int64_t)20804 * 86400 + 10 * 3600 + 30 * 60);   /* 2026-12-17 10:30 */
	__mv_wm_clock_delta = 0;
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(1500);
	int base = windows();
	for (int k = 0; k < 8; k++) base_set |= (__mv_wm_hw[k].ctrl & 1) << k;
	int ru = !strcmp(mv_lang(), "ru");
	say("MCODELANG %s\n", mv_lang());

	const char *av[] = { "/disk/Programs/Terminal.mvx", 0 };
	struct mv_exec x = { sizeof x, av[0], av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_tid_t app = mv_exec(&x);
	for (int k = 0; k < 1500 && windows() <= base; k++) quiet(10);
	check("the Terminal's window", windows() > base, 1);
	quiet(1500);
	type(ru ? "code -s 7\n" : "mcode -s 7\n");   /* both names */
	quiet(2500);
	shot("c1-start");

	if (ru) { layout(); type_ru("напиши мне операционную систему"); layout(); }
	else type("write me an operating system");
	key('\n');
	quiet(1200);
	shot("c2-think");
	quiet(6000);
	shot("c3-answer");

	type("/clear\n");
	quiet(1500);
	if (ru) { layout(); type_ru("почини баг в ядре"); layout(); }
	else type("fix the bug in the kernel");
	key('\n');
	quiet(7000);
	if (ru) { layout(); type_ru("какая сегодня погода"); layout(); }
	else type("what is the weather like today");
	key('\n');
	quiet(7000);
	shot("c4-show");

	type("/clear\n");
	quiet(1500);
	type("/help\n");
	quiet(800);
	type("/cost\n");
	quiet(800);
	type("/model\n");
	quiet(800);
	shot("c5-help");

	/* a new size: the window maximised by its title's middle button (the screen made again, as /clear) */
	for (int k = 0; k < 8; k++) {
		const hw_win_t *w = &__mv_wm_hw[k];
		if (!(w->ctrl & 1) || (base_set >> k & 1)) continue;
		point(w->x + w->w - 37, w->y + 13, 1);
		point(w->x + w->w - 37, w->y + 13, 0);
		break;
	}
	quiet(1500);
	if (ru) { layout(); type_ru("кто ты"); layout(); }
	else type("who are you");
	key('\n');
	quiet(7000);
	shot("c7-resized");

	/* О18.2 C6: online, the server (fakesrv.py of shots.sh on this PC) through the ZiFi32 */
	keys("224 6 6u 224u");
	quiet(800);
	static char url[200];
	int32_t fd = mv_open("/disk/url.txt", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, url, sizeof url - 1);
	if (fd >= 0) mv_close(fd);
	url[n > 0 ? n : 0] = 0;
	check("the server's URL", n > 20, 1);
	keys("224 15 15u 224u");                /* Ctrl+L: the shell's screen cleared */
	quiet(600);
	type("code -s 7 -o -u ");
	type(url);
	key('\n');
	quiet(2500);
	if (ru) { layout(); type_ru("привет"); layout(); }
	else type("hello there");
	key('\n');
	quiet(4000);
	shot("c8-online");
	if (ru) { layout(); type_ru("покажи что умеешь"); layout(); }
	else type("show me what you can do");
	key('\n');
	quiet(4000);
	shot("c9-online-show");

	keys("224 6 6u 224u");                  /* Ctrl+C: the Terminal's shell again */
	quiet(800);
	type("echo $?\n");
	quiet(800);
	shot("c6-bye");
	check("code ended, the Terminal stays", __mv_alive(app) != 0, 1);

	/* О19: local, its own model (sdk/llm/code.mvl, put in the image by shots.sh); the emulator counts MULS as a 68000
	 * (~70 clocks, TG68K ~12): its times here are ~2-3 times the board's */
	keys("224 6 6u 224u");
	quiet(800);
	keys("224 15 15u 224u");
	quiet(600);
	type("code -s 7 -l\n");
	quiet(2500);
	if (ru) { layout(); type_ru("что такое рекурсия"); layout(); }
	else type("what is recursion");
	key('\n');
	quiet(9000);
	shot("c10-local-thinking");
	quiet(90000);
	shot("c11-local");
	if (ru) { layout(); type_ru("почини баг"); layout(); }
	else type("fix the bug");
	key('\n');
	quiet(150000);
	shot("c12-local-show");
	if (ru) { layout(); type_ru("расскажи анекдот"); layout(); }
	else type("tell me a joke");
	key('\n');
	quiet(14000);
	shot("c13-local-typing");
	keys("41 41u");                         /* Esc: stopped between tokens */
	quiet(3000);
	shot("c14-local-esc");

	keys("224 6 6u 224u");
	quiet(800);
	mv_task_kill(app);
	for (int k = 0; k < 500 && (__mv_alive(app) || windows() > base); k++) quiet(10);

	say("O18SHOTS END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
