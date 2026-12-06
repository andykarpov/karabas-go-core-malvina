/* О5.3 o5term, the first task of the OS image: fs, wm and the desktop, then /disk/term.mvx running
 * /disk/sessprog.mvx (the session of the sketch o5-term.png A). The frame goes to termcheck.py. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "libs.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
int32_t __mv_wm_start(void);
mv_err_t __mv_wm_desktop(int32_t on);
mv_err_t __mv_fs_quit(void);
mv_err_t __mv_wm_quit(int32_t);
void __mv_stream_count(uint32_t *nobj, uint32_t *nends);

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
	say("%-52s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static uint32_t sram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.sram_free; }
static long in_use(void) { uint32_t a, b; __mv_stream_count(&a, &b); return (long)(a * 1000 + b); }
static void emu(const char *s) { __mv_kdebug(s); mv_sleep_us(40000); }

static mv_tid_t term(const char *a1, const char *a2, const char *a3)
{
	const char *av[] = { "term", "/disk/sessprog.mvx", a1, a2, a3, 0 };
	struct mv_exec x = { sizeof x, "/disk/term.mvx", av, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task", __mv_fs_start(), 0);
	check("the wm task", __mv_wm_start(), 0);
	__mv_wm_desktop(1);
	mv_sleep_us(100000);
	uint32_t m0 = sram_free();

	uint64_t t0 = mv_time_us();
	mv_tid_t t = term(0, 0, 0);
	check("term starts", t > 0, 1);
	emu("EMU MOUSE -2000 -2000 0 0\n");        /* the pointer out of the frame's way */
	mv_sleep_us(1500000);
	say("cost: the terminal up with the session %lu us (with 1.5 s of waiting)\n", (unsigned long)(mv_time_us() - t0));
	emu("EMU SHOTS 1 t1\n");
	mv_sleep_us(100000);

	emu("EMU KEYS 7 7u 40 40u\n");          /* d, Enter */
	mv_sleep_us(200000);
	emu("EMU KEYS 224 7 7u 224u\n");         /* Ctrl+D: the end of its input */
	int32_t code = -1000;
	check("Ctrl+D: the program ends, the terminal too", mv_proc_wait(t, &code, 3000000) == t ? code : -1000, 0);
	mv_sleep_us(100000);
	check("no terminal left", in_use(), 0);
	uint32_t m1 = sram_free();
	say("memory: %ld bytes less after the first terminal (the fonts' cache, the icons')\n", (long)m0 - (long)m1);
	t = term(0, 0, 0);                      /* again: nothing more may stay */
	mv_sleep_us(1500000);
	emu("EMU KEYS 224 7 7u 224u\n");
	check("the second: Ctrl+D on an empty line ends it", mv_proc_wait(t, &code, 3000000) == t ? code : -1000, 0);
	mv_sleep_us(100000);
	say("memory: %ld bytes less after the second than after the first\n", (long)m1 - (long)sram_free());
	check("memory back after the second", (long)m1 - (long)sram_free() <= 0, 1);
	say("O5TERM END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	return bad;
}
