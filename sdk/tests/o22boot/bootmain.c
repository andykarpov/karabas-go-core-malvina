/* О22 o22boot: mv_boot (correction 91) and Files' question before it. The machine is busy: a file written and not
 * closed, a voice playing, the ESP's sound on, a window, the mouse's sprite. Then (DIRECT) mv_boot itself, its errors
 * first, or (else) Files: Enter on bare.mvx, Отмена, again, Запустить. run.sh reads the rest: the probe's lines, the disk. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
extern hw_win_t __mv_wm_hw[8];
static int bad;
static void check(const char *what, long got, long want)
{
	char b[200];
	snprintf(b, sizeof b, "%-64s %8ld %8ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	__mv_kdebug(b);
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
__attribute__((unused)) static void keys(const char *s) { __mv_kdebug("EMU KEYS "); __mv_kdebug(s); __mv_kdebug("\n"); quiet(250); }
__attribute__((unused)) static void typed(const char *s)   /* US keys: a-z, '/', '.', ' ', '|', '\n' */
{
	char b[40];
	for (; *s; s++) {
		int k = *s >= 'a' && *s <= 'z' ? 4 + *s - 'a' : *s == '/' ? 56 : *s == '.' ? 55 : *s == ' ' ? 44 : *s == '\n' ? 40 : 0;
		if (*s == '|') snprintf(b, sizeof b, "225 49 49u 225u");
		else snprintf(b, sizeof b, "%d %du", k, k);
		keys(b);
	}
}
static int windows(int w, int h)
{
	int n = 0;
	for (int k = 0; k < 7; k++) if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == w && (!h || __mv_wm_hw[k].h == h)) n++;
	return n;
}
__attribute__((unused)) static int wait_win(int w, int h, int n) { for (int k = 0; k < 600; k++) { if (windows(w, h) == n) return 1; quiet(10); } return 0; }
__attribute__((unused)) static int alert(int n) { return wait_win(302, 0, n); }

static int32_t writer(void *arg)        /* another task's open file: written all the time, neither synced nor closed */
{
	(void)arg;
	static char b[700];
	memset(b, 'w', sizeof b);
	int32_t fd = mv_open("/disk/open.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	for (;;) { mv_write(fd, b, sizeof b); quiet(5); }       /* while mv_boot reads the program too: after its mv_open, which syncs */
	return 0;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the wm task starts", __mv_wm_start(), 0);
	mv_font_open(0, 13, 0);
	check("the desktop on", __mv_wm_desktop(1), 0);
	struct mv_spawn sp = { sizeof sp, writer, 0, 4096, MV_PRI_NORMAL, { 0 }, "writer" };
	mv_task_spawn(&sp);
	quiet(300);
#ifdef DIRECT
	static int8_t tone[512] __attribute__((aligned(4)));
	for (int i = 0; i < 512; i++) tone[i] = (int8_t)(i & 32 ? 60 : -60);
	SNDV_ADDR(0) = (uint32_t)tone; SNDV_LEN(0) = 512; SNDV_STEP(0) = 256; SNDV_VOLL(0) = SNDV_VOLR(0) = 200;
	SNDV_CTRL(0) = SNDV_ON; SNDV_AVAIL(0) = 60000;
	SND_ESP = 1; NET_RX_THRESH = 9;
	check("no such file", mv_boot("/disk/none.mvx"), MV_ENOENT);
	check("a folder", mv_boot("/disk/Programs") < 0, 1);
	check("not a program", mv_boot("/disk/text.mvx"), MV_ENOEXEC);
	check("cut short", mv_boot("/disk/short.mvx"), MV_ENOEXEC);
	check("its stack above the memory", mv_boot("/disk/stack.mvx"), MV_ENOEXEC);
	check("loaded over the vectors", mv_boot("/disk/low.mvx"), MV_ENOEXEC);
	struct mv_mem_info mi = { sizeof mi };
	mv_mem_info(&mi);
	void *all = mv_alloc(mi.sram_largest - 100000, 0);
	check("no memory for it", mv_boot("/disk/bare.mvx"), MV_ENOMEM);
	mv_free(all);
	struct mv_stat st = { sizeof st };
	check("after the errors the system goes on", mv_stat("/disk/bare.mvx", &st), 0);
	uint32_t size = DIRECT[0] == 'h' ? 1228800 : 1572864, at = (uint32_t)mv_alloc(size, 0), to = HIGH_AT;
	mv_free((void *)at);
	char b[80];
	snprintf(b, sizeof b, "its copy in the heap at %06lX, it goes to %06lX\n", (unsigned long)at, (unsigned long)to);
	__mv_kdebug(b);
	check("over itself", to < at ? to + size > at : at + size > to, 1);
	check("  up / down", to > at, DIRECT[0] == 'h');
	__mv_kdebug(bad ? "O22BOOT WRONG\n" : "O22BOOT GO\n");
	check("does not come back", mv_boot("/disk/" DIRECT), 12345);
#elif defined(TERM)
	/* the shell of the Terminal (2026-12-22): the same question on the terminal; "n": not started, the system goes on; "y": started */
	const char *av[] = { "Terminal.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Terminal.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	check("the Terminal starts", mv_exec(&x) > 0, 1);
	quiet(3000);
	int base = 0;
	for (int k = 0; k < 7; k++) base += __mv_wm_hw[k].ctrl & 1;
	typed("/disk/zbare.mvx\n");
	quiet(1000);
	typed("n\n");
	quiet(800);
	struct mv_stat st = { sizeof st };
	check("n: the system goes on", mv_stat("/disk/zbare.mvx", &st), 0);
	typed("/disk/zbare.mvx | cat\n");      /* not alone: told, not asked */
	quiet(1000);
	check("  a pipe: the system goes on", mv_stat("/disk/zbare.mvx", &st), 0);
	typed("/disk/zbare.mvx\n");
	quiet(1000);
	__mv_kdebug("EMU SHOTS 1 term\n");
	quiet(100);
	check("its window", base > 0, 1);
	__mv_kdebug(bad ? "O22BOOT WRONG\n" : "O22BOOT GO\n");
	typed("y\n");
	quiet(5000);
	check("does not come back", 0, 1);
#else
	const char *av[] = { "Files.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Files.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	check("Files starts", mv_exec(&x) > 0, 1);
	check("its window", wait_win(700, 476, 1), 1);
	quiet(800);
	keys("77 77u");                         /* End: zbare.mvx, the last one */
	keys("40 40u");
	check("Enter on a bare program: asked", alert(1), 1);
	quiet(300);
	__mv_kdebug("EMU SHOTS 1 ask\n");
	quiet(100);
	keys("41 41u");
	check("Esc: the question gone, the system goes on", alert(0), 1);
	struct mv_stat st = { sizeof st };
	check("  and its files", mv_stat("/disk/zbare.mvx", &st), 0);
	keys("40 40u");
	check("Enter again: asked again", alert(1), 1);
	__mv_kdebug(bad ? "O22BOOT WRONG\n" : "O22BOOT GO\n");
	keys("40 40u");                         /* Запустить */
	quiet(5000);
	check("does not come back", 0, 1);
#endif
	__mv_kdebug("\x04");
	return 0;
}
