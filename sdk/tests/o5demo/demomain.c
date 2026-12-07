/* О5.8: the terminal to use on the board (no checks): the desktop, a terminal with sh (PATH /disk/System/Bin: the
 * commands of О5.6, lua), the keymaps EN / RU by Ctrl+Shift. When the terminal ends (exit, its window closed),
 * a new one opens. Runs until the machine is reset. */
#include <stdarg.h>
#include <stdio.h>
#include "exec.h"
#include "dos.h"
#include "libs.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
int32_t __mv_wm_start(void);
mv_err_t __mv_wm_desktop(int32_t on);
static void say(const char *f, ...)
{
	char b[200];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	long c = __mv_lib_preload("c"), fs = __mv_fs_start(), wm = __mv_wm_start();   /* in this order: wm reads the disk */
	say("o5demo: c %ld, fs %ld, wm %ld\n", c, fs, wm);
	__mv_wm_desktop(1);
	for (int n = 1;; n++) {
		const char *av[] = { "term", 0 };
		struct mv_exec x = { sizeof x, "/disk/term.mvx", av, 0, "/disk", { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		mv_tid_t t = mv_exec(&x);
		say("o5demo: terminal %d: %ld\n", n, (long)t);
		if (t < 0) { mv_sleep_us(2000000); continue; }
		int32_t code = 0;
		mv_proc_wait(t, &code, MV_FOREVER);
		say("o5demo: terminal %d ended, code %ld\n", n, (long)code);
		mv_sleep_us(300000);
	}
}
