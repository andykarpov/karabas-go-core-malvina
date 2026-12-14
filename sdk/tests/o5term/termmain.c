/* О5.3 o5term, the first task of the OS image: fs, wm and the desktop, then /disk/term.mvx running
 * /disk/sessprog.mvx (the session of the sketch o5-term.png A). The frame goes to termcheck.py. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "locale.h"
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
extern int32_t __mv_wm_pointer[2];
static void point(int x, int y, int buttons, int wheel)
{
	say("EMU MOUSE %d %d %d %d\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons, wheel);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) mv_sleep_us(1000);
	mv_sleep_us(60000);
}
/* the content's origin on the screen (term.c's window at 40, 46; frame.h: a border, the title bar 24) and a cell */
#define CX0 41
#define CY0 71
static void at_cell(int c, int r, int dx, int buttons) { point(CX0 + 4 + c * 8 + dx, CY0 + 4 + r * 16 + 8, buttons, 0); }
static char fb[600];
static const char *slurp(const char *path)    /* a file of the disk as a string ("" none), then removed */
{
	fb[0] = 0;
	int32_t f = mv_open(path, MV_O_RDONLY, 0);
	if (f < 0) return fb;
	int32_t n = mv_read(f, fb, sizeof fb - 1);
	mv_close(f);
	fb[n > 0 ? n : 0] = 0;
	mv_unlink(path);
	return fb;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-52s %s  %s\n", what, got, ok ? "ok" : "WRONG");
	if (!ok) { say("    want %s\n", want); bad++; }
}
static const char *joined(const char *s)     /* "[a b][c]" -> "[a b c]": reads may join keys */
{
	static char j[600];
	int n = 0;
	for (; *s && n < (int)sizeof j - 1; s++) {
		if (s[0] == ']' && s[1] == '[') { j[n++] = ' '; s++; continue; }
		j[n++] = *s;
	}
	j[n] = 0;
	return j;
}
static int32_t ends(mv_tid_t t, uint32_t us)
{
	int32_t code = -1000;
	return mv_proc_wait(t, &code, us) == t ? code : -1000;
}

static mv_tid_t term_of(const char *prog, const char *a1, const char *a2, const char *a3)
{
	const char *av[] = { "term", prog, a1, a2, a3, 0 };
	struct mv_exec x = { sizeof x, "/disk/term.mvx", av, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
static mv_tid_t term(const char *a1, const char *a2, const char *a3) { return term_of("/disk/sessprog.mvx", a1, a2, a3); }

/* a line typed on the US layout, key by key (HID usage codes) */
static void type(const char *s)
{
	static const char plain[] = "abcdefghijklmnopqrstuvwxyz1234567890\n\033\b\t -=[]\\\001;'`,./";   /* \001: the non-US key 50 */
	static const char shift[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\n\033\b\t _+{}|\001:\"~<>?";
	for (; *s; s++) {
		const char *p = strchr(plain, *s);
		int sh = 0;
		if (!p) { p = strchr(shift, *s); sh = 1; }
		if (!p) continue;
		int k = 4 + (int)(p - (sh ? shift : plain));
		if (sh) say("EMU KEYS 225 %d %du 225u\n", k, k);
		else say("EMU KEYS %d %du\n", k, k);
		mv_sleep_us(30000);
	}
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

	/* 1. the sketch's session; "lua.mvx" selected by the mouse as on the sketch: the frame */
	uint64_t t0 = mv_time_us();
	mv_tid_t t = term(0, 0, 0);
	check("term starts", t > 0, 1);
	mv_sleep_us(1500000);
	say("cost: the terminal up with the session %lu us (with 1.5 s of waiting)\n", (unsigned long)(mv_time_us() - t0));
	at_cell(32, 5, 1, 0);
	at_cell(32, 5, 1, 1);
	at_cell(35, 5, 1, 1);
	at_cell(38, 5, 6, 1);
	at_cell(38, 5, 6, 0);
	point(0, 0, 0, 0);                      /* the pointer out of the frame's way */
	mv_sleep_us(200000);
	emu("EMU SHOTS 1 t1\n");
	mv_sleep_us(100000);
	emu("EMU KEYS 224 225 6 6u 225u 224u\n");   /* Ctrl+Shift+C */
	mv_sleep_us(200000);
	static char clip[64];
	int32_t n = mv_clip_get("text/plain;charset=utf-8", clip, sizeof clip - 1);
	clip[n > 0 ? n : 0] = 0;
	check_s("Ctrl+Shift+C: the selection to the clipboard", clip, "lua.mvx");
	mv_clip_put("text/plain;charset=utf-8", "ab\ncd", 5);
	emu("EMU KEYS 224 225 25 25u 225u 224u\n");   /* Ctrl+Shift+V: two lines */
	mv_sleep_us(300000);
	check_s("Ctrl+Shift+V: the lines to the program", slurp("/disk/got.txt"), "ab\n");
	emu("EMU KEYS 40 40u\n");              /* Enter: the second line too */
	mv_sleep_us(200000);
	check_s("  Enter: the second", slurp("/disk/got.txt"), "cd\n");
	emu("EMU KEYS 7 7u 40 40u\n");          /* d, Enter */
	mv_sleep_us(200000);
	check_s("a key", slurp("/disk/got.txt"), "d\n");
	emu("EMU KEYS 224 7 7u 224u\n");        /* Ctrl+D: the end of its input */
	check("Ctrl+D: the program ends, the terminal too", ends(t, 3000000), 0);
	mv_sleep_us(100000);
	check("no terminal left", in_use(), 0);
	uint32_t m1 = sram_free();
	say("memory: %ld bytes less after the first terminal (the fonts' cache, the icons')\n", (long)m0 - (long)m1);

	/* 2. keys in raw mode, Ctrl+C to the program, a new size */
	t = term("keys", 0, 0);
	mv_sleep_us(1200000);
	emu("EMU KEYS 82 82u 74 74u 76 76u 58 58u\n");
	mv_sleep_us(100000);
	emu("EMU KEYS 224 4 4u 224u 41 41u\n");
	mv_sleep_us(100000);
	emu("EMU KEYS 42 42u 43 43u 40 40u\n");
	mv_sleep_us(100000);
	emu("EMU KEYS 224 48 48u 224u 224 49 49u 224u 224 47 47u 224u\n");   /* Ctrl+] Ctrl+\\ Ctrl+[ */
	mv_sleep_us(400000);
	check_s("keys: Up Home Del F1 Ctrl+A Esc BS Tab Enter Ctrl+] Ctrl+\\ Ctrl+[", joined(slurp("/disk/keys.txt")),
	        "[1b 5b 41 1b 5b 48 1b 5b 33 7e 1b 4f 50 01 1b 7f 09 0d 1d 1c 1b]");
	emu("EMU KEYS 62 62u 67 67u 69 69u\n");          /* О9.1: F5 F10 F12 (F11 is wm's: full screen, OS-API 80) */
	mv_sleep_us(100000);
	emu("EMU KEYS 225 65 65u 225u 224 60 60u 224u\n");   /* Shift+F8, Ctrl+F3 */
	mv_sleep_us(100000);
	emu("EMU KEYS 226 80 80u 226u 225 43 43u 225u 226 27 27u 226u\n");   /* Alt+Left, Shift+Tab, Alt+X */
	emu("EMU KEYS 224 30 30u 224u\n");   /* О9.4: Ctrl+1 */
	mv_sleep_us(400000);
	check_s("keys: F5 F10 F12 Shift+F8 Ctrl+F3 Alt+Left Shift+Tab Alt+X Ctrl+1 (as xterm)", joined(slurp("/disk/keys.txt")),
	        "[1b 5b 31 35 7e 1b 5b 32 31 7e 1b 5b 32 34 7e 1b 5b 31 39 3b 32 7e 1b 5b 31 3b 35 52 1b 5b 31 3b 33 44 1b 5b 5a 1b 78 1b 5b 32 37 3b 35 3b 34 39 7e]");
	emu("EMU KEYS 224 6 6u 224u\n");        /* Ctrl+C */
	mv_sleep_us(300000);
	check_s("Ctrl+C: MV_SIG_BREAK to the program", slurp("/disk/keys.txt"), "[INT]");
	point(40 + 666 + 2, 46 + 434 + 2, 0, 0);          /* the bottom right corner, outside */
	point(40 + 666 + 2, 46 + 434 + 2, 1, 0);
	point(40 + 666 + 2 - 80, 46 + 434 + 2 - 48, 1, 0);
	point(40 + 666 + 2 - 80, 46 + 434 + 2 - 48, 0, 0);
	mv_sleep_us(400000);
	check_s("a new size: MV_SIG_WINCH, 70x22", slurp("/disk/keys.txt"), "[W 70x22]");
	emu("EMU KEYS 20 20u\n");              /* q */
	check("q: it ends", ends(t, 3000000), 0);

	/* 3. 600 lines, then the session: the wheel shows 3 lines of the history */
	t = term("flood", "600", 0);
	mv_sleep_us(4000000);
	say("cost: 600 lines + the session through the terminal: %s\n", slurp("/disk/cost.txt"));
	point(400, 300, 0, 1);
	point(0, 0, 0, 0);
	mv_sleep_us(300000);
	emu("EMU SHOTS 1 t2\n");
	mv_sleep_us(100000);
	emu("EMU KEYS 224 7 7u 224u\n");
	check("Ctrl+D ends it", ends(t, 3000000), 0);

	/* 4. closed while its program lives and takes no Ctrl+C: it goes */
	t = term("hold", 0, 0);
	mv_sleep_us(1200000);
	point(40 + 666 - 1 - 12, 46 + 1 + 12, 0, 0);
	point(40 + 666 - 1 - 12, 46 + 1 + 12, 1, 0);
	point(40 + 666 - 1 - 12, 46 + 1 + 12, 0, 0);
	t0 = mv_time_us();
	check("the window closed: the terminal ends", ends(t, 3000000), 0);
	check("  within 1 s", mv_time_us() - t0 < 1000000, 1);
	mv_sleep_us(100000);
	check("  no terminal left", in_use(), 0);

	/* 4b. -hold (OS-API 61 ж): the program ended, the window stays with its line; a key: nothing; Enter closes it */
	t = term_of("-hold", "/disk/sessprog.mvx", "bye", 0);
	mv_sleep_us(1500000);
	check("-hold: the program ended (bye), the terminal stays", ends(t, 300000), -1000);
	emu("EMU KEYS 4 4u 44 44u\n");          /* a, Space: nothing */
	mv_sleep_us(200000);
	check("  a key, Space: still there", ends(t, 300000), -1000);
	point(0, 0, 0, 0);
	emu("EMU SHOTS 1 t7\n");
	mv_sleep_us(100000);
	emu("EMU KEYS 40 40u\n");              /* Enter */
	check("  Enter: it ends", ends(t, 3000000), 0);
	mv_sleep_us(100000);
	check("  no terminal left", in_use(), 0);
	t = term_of("-hold", "/disk/sessprog.mvx", "bye", 0);
	mv_sleep_us(1500000);
	emu("EMU KEYS 41 41u\n");              /* Esc */
	check("  again, Esc: it ends", ends(t, 3000000), 0);

	/* 5. the Lua REPL (О5.4) in the terminal: a line, Ctrl+C at the prompt (a new one, lua lives on), Ctrl+D */
	mv_unlink("/disk/r.txt");
	t = term_of("/disk/lua.mvx", 0, 0, 0);
	mv_sleep_us(2000000);
	type("io.open('/disk/r.txt','w'):write(6*7):close()\n");
	mv_sleep_us(500000);
	check_s("lua in the terminal: a line run", slurp("/disk/r.txt"), "42");
	emu("EMU KEYS 224 6 6u 224u\n");        /* Ctrl+C at the prompt */
	mv_sleep_us(300000);
	type("io.open('/disk/r.txt','w'):write('after'):close()\n");
	mv_sleep_us(500000);
	check_s("  Ctrl+C at the prompt: lua lives on", slurp("/disk/r.txt"), "after");
	type("for i = 1, 3 do print(i, i * i, 'квадрат' == 1) end\n");
	type("x = {1, 2, 3}; print(#x, x)\n");
	mv_sleep_us(500000);
	point(0, 0, 0, 0);
	emu("EMU SHOTS 1 t3\n");
	mv_sleep_us(100000);
	emu("EMU KEYS 224 7 7u 224u\n");        /* Ctrl+D: the end of its input */
	check("  Ctrl+D: lua ends, the terminal too", ends(t, 3000000), 0);
	mv_sleep_us(100000);
	check("  no terminal left", in_use(), 0);

	/* 6. the shell (О5.5): term.mvx with no program runs sh (PATH: /disk/System/Bin) */
	mv_unlink("/disk/r.txt");
	{
		const char *av[] = { "term", 0 };
		struct mv_exec x = { sizeof x, "/disk/term.mvx", av, 0, "/disk", { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		t = mv_exec(&x);
	}
	mv_sleep_us(2000000);
	type("echo 42 > r.txt\n");
	mv_sleep_us(500000);
	check_s("sh in the terminal: a line run", slurp("/disk/r.txt"), "42\n");
	type("echo lost");
	emu("EMU KEYS 224 6 6u 224u\n");        /* Ctrl+C in a line */
	mv_sleep_us(300000);
	type("echo after >r.txt\n");
	mv_sleep_us(500000);
	check_s("  Ctrl+C in a line: a new one", slurp("/disk/r.txt"), "after\n");
	type("for i in 1 2 3; do echo line $i; done\n");
	mv_sleep_us(800000);
	type("cd System; echo $PATH; nosuch\n");
	mv_sleep_us(800000);
	type("ec\t'Tab: the name' | cat\n");
	mv_sleep_us(800000);
	type("cat /disk/r.txt | wc");
	mv_sleep_us(300000);
	point(0, 0, 0, 0);
	emu("EMU SHOTS 1 t4\n");
	mv_sleep_us(100000);
	emu("EMU KEYS 224 4 4u 224u\n");        /* Ctrl+A, Ctrl+K: the line gone */
	emu("EMU KEYS 224 14 14u 224u\n");
	mv_sleep_us(200000);
	type("exit\n");
	check("  exit: sh ends, the terminal too", ends(t, 3000000), 0);
	mv_sleep_us(100000);
	check("  no terminal left", in_use(), 0);

	/* 6b. the commands (О5.6) in the terminal: ls in columns, ls -l, df, ps */
	{
		const char *av[] = { "term", 0 };
		struct mv_exec x = { sizeof x, "/disk/term.mvx", av, 0, "/disk", { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		t = mv_exec(&x);
	}
	mv_sleep_us(2000000);
	type("ls System/Bin\n");
	mv_sleep_us(1000000);
	type("ls -l\n");
	mv_sleep_us(1000000);
	type("df\n");
	mv_sleep_us(1000000);
	type("ps\n");
	mv_sleep_us(1000000);
	point(0, 0, 0, 0);
	emu("EMU SHOTS 1 t5\n");
	mv_sleep_us(100000);
	type("exit\n");
	check("the commands in the terminal: exit", ends(t, 3000000), 0);
	mv_sleep_us(100000);
	check("  no terminal left", in_use(), 0);

	/* 6c0. locale's keymaps directly: the names, RU's letters (33, each with an upper case by Shift and by Caps),
	 * its own keys, Ctrl gives no character */
	{
		char nm[8];
		check("keymaps: two", mv_keymap_count(), 2);
		check_s("  0: EN", mv_keymap_name(0, nm, sizeof nm) == 0 ? nm : "?", "EN");
		check_s("  1: RU", mv_keymap_name(1, nm, sizeof nm) == 0 ? nm : "?", "RU");
		check("  2: none", mv_keymap_name(2, nm, sizeof nm), MV_EINVAL);
		check("  select 2: refused", mv_keymap_select(2), MV_EINVAL);
		check("  EN: the key a", (long)mv_key_char(0x04, 0), 'a');
		check("  select RU", mv_keymap_select(1), 0);
		int letters = 0, upper = 0, caps = 0;
		for (uint32_t k = 0x04; k <= 0x38; k++) {
			uint32_t lo = mv_key_char(k, 0);
			if (lo < 0x430 || lo > 0x451) continue;
			letters++;
			uint32_t up = lo == 0x451 ? 0x401 : lo - 0x20;
			upper += mv_key_char(k, MV_MOD_SHIFT) == up;
			caps += mv_key_char(k, MV_MOD_CAPS) == up && mv_key_char(k, MV_MOD_CAPS | MV_MOD_SHIFT) == lo;
		}
		check("  RU: 33 letters", letters, 33);
		check("  RU: Shift gives the capital", upper, 33);
		check("  RU: Caps too, Caps+Shift the small", caps, 33);
		check("  RU: ; is ж", (long)mv_key_char(0x33, 0), 0x436);
		check("  RU: ` is ё", (long)mv_key_char(0x35, 0), 0x451);
		check("  RU: / is .", (long)mv_key_char(0x38, 0), '.');
		check("  RU: Shift+/ is ,", (long)mv_key_char(0x38, MV_MOD_SHIFT), ',');
		check("  RU: Shift+3 is №", (long)mv_key_char(0x20, MV_MOD_SHIFT), 0x2116);
		check("  RU: Caps on a digit: none", (long)mv_key_char(0x1E, MV_MOD_CAPS), '1');
		check("  RU: Ctrl+C: no character", (long)mv_key_char(0x06, MV_MOD_CTRL), 0);
		check("  back to EN", mv_keymap_select(0), 0);
	}

	/* 6c. the keymaps (О5.7, OS-API 59): Ctrl+Shift to RU and back, Caps on Russian letters, Ctrl+Shift+C
	 * (the terminal's copy) does not switch */
	{
		const char *av[] = { "term", 0 };
		struct mv_exec x = { sizeof x, "/disk/term.mvx", av, 0, "/disk", { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		t = mv_exec(&x);
	}
	mv_sleep_us(2000000);
#define CHORD() emu("EMU KEYS 224 225 225u 224u\n")
#define CAPS() emu("EMU KEYS 57 57u\n")
	type("echo ");
	CHORD();
	type("ghbdtn");
	CHORD();
	type(" > r.txt\n");
	mv_sleep_us(500000);
	type("echo ");
	CHORD();
	CAPS();
	type("vbh");
	CAPS();
	type(" ");
	emu("EMU KEYS 224 225 6 6u 225u 224u\n");   /* Ctrl+Shift+C: no switch */
	type("f");
	CHORD();
	type(" >> r.txt; cat r.txt\n");
	mv_sleep_us(800000);
	type("grep -i ");
	CHORD();
	type("vbh");
	CHORD();
	type(" r.txt\n");
	mv_sleep_us(800000);
	check_s("keymaps: RU by Ctrl+Shift, Caps, Ctrl+Shift+C stays", slurp("/disk/r.txt"), "привет\nМИР а\n");
	CHORD();
	type("ghbdtn? vbh");                     /* RU: "привет, мир" (the comma is Shift + the "/" key there, typed as "?") */
	mv_sleep_us(300000);
	point(0, 0, 0, 0);
	emu("EMU SHOTS 1 t6\n");
	mv_sleep_us(100000);
	CHORD();
	emu("EMU KEYS 224 4 4u 224u\n");        /* Ctrl+A, Ctrl+K: the line gone */
	emu("EMU KEYS 224 14 14u 224u\n");
	type("exit\n");
	check("  exit", ends(t, 3000000), 0);
	mv_sleep_us(100000);
	check("  no terminal left", in_use(), 0);

	/* 7. the session again: nothing more stays */
	t = term(0, 0, 0);
	mv_sleep_us(1500000);
	emu("EMU KEYS 224 7 7u 224u\n");
	check("the session again, Ctrl+D", ends(t, 3000000), 0);
	mv_sleep_us(100000);
	say("memory: %ld bytes less after all than after the first\n", (long)m1 - (long)sram_free());
	check("memory back", (long)m1 - (long)sram_free() <= 0, 1);
	say("O5TERM END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	return bad;
}
