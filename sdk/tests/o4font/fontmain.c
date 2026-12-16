/* О4.6 o4font: fonts from /disk/System/Fonts and the glyph cache (docs/OS-API.md 47).
 * The choice of the file (family, style, the nearest size), the cache (one load for every task, the memory
 * of a failed or killed load given back), the text calls, the cost; a frame of the system set drawn in a
 * window, every string printed as "FONTTEXT ..." so that fontcheck.py draws the same from the TrueType
 * files and compares the frame pixel by pixel. */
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
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int __mv_wm_no_cursor;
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
	say("%-60s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static int32_t err(void) { return -K_PUB->cur->errno_; }
static struct mv_mem_info mem(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m; }
static struct mv_font_metrics metrics(mv_font_t *f) { struct mv_font_metrics m = { sizeof m }; mv_font_metrics(f, &m); return m; }

/* the frame: every string drawn is said for the checker */
static mv_surface_t *S;
static mv_rect_t CL = { 0, 0, 800, 600 };
static void clip(const mv_rect_t *r) { mv_clip(S, r); CL = r ? *r : (mv_rect_t){ 0, 0, 800, 600 }; }
static const char *const STYLE[4] = { "Regular", "Bold", "Italic", "BoldItalic" };
static void fill(int x, int y, int w, int h, mv_color_t c)
{
	mv_fill(S, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h }, c);
	say("FONTFILL %d %d %d %d %08lX\n", x, y, w, h, (unsigned long)c);
}
static int32_t text(const char *fam, uint32_t flags, uint32_t px, int32_t x, int32_t y, mv_color_t c, const char *s, int32_t n)
{
	mv_font_t *f = mv_font_open(fam, px, flags);
	if (!f) { check("  a font of the frame opens", err(), 0); return 0; }
	struct mv_font_metrics m = metrics(f);
	int32_t adv = mv_text(S, f, x, y, s, n, c);
	char hex[300];
	int32_t len = n < 0 ? (int32_t)strlen(s) : n;
	for (int32_t i = 0; i < len && i < 140; i++) snprintf(hex + 2 * i, 3, "%02x", (uint8_t)s[i]);
	mv_rect_t cl = CL;
	say("FONTTEXT %s %s %lu %ld %ld %08lX %d %d %d %d %ld %s\n", (flags & MV_FONT_MONO) ? "MalvinaMono" : "MalvinaSans",
	    STYLE[m.style & 3], (unsigned long)m.px, (long)x, (long)y, (unsigned long)c, cl.x, cl.y, cl.w, cl.h, (long)adv, hex);
	return adv;
}

/* a task that opens a font and says what it got */
struct opener { uint32_t px, flags; volatile int started, done; mv_font_t *volatile f; mv_tid_t t; };
static int32_t opener(void *arg)
{
	struct opener *o = arg;
	o->started = 1;
	o->f = mv_font_open("Malvina Sans", o->px, o->flags);
	o->done = 1;
	for (;;) quiet(1000);
	return 0;
}
static void spawn(struct opener *o)
{
	struct mv_spawn sp = { sizeof sp, opener, o, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "opener" };
	o->t = mv_task_spawn(&sp);
}
static void end(struct opener *o) { mv_task_kill(o->t); while (__mv_alive(o->t)) quiet(1); }

static void choice(const char *what, const char *name, uint32_t px, uint32_t flags, uint32_t want_px, uint32_t want_style)
{
	mv_font_t *f = mv_font_open(name, px, flags);
	struct mv_font_metrics m = metrics(f);
	check(what, f ? (long)(m.px * 10 + m.style) : -1, (long)(want_px * 10 + want_style));
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	/* before dos: no font, and that is not remembered */
	check("no dos: no font (MV_ENOENT)", (long)mv_font_open(0, 13, 0), 0);
	check("  errno", err(), MV_ENOENT);
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(60);

	/* the first load: its cost in memory and time; a block below it freed after: the cache is at the top */
	uint32_t below = mv_vram_alloc(1024 * 1024, 0);
	struct mv_mem_info m0 = mem();
	uint32_t t0 = (uint32_t)mv_time_us();
	mv_font_t *f13 = mv_font_open("Malvina Sans", 13, 0);
	uint32_t load_us = (uint32_t)mv_time_us() - t0;
	struct mv_mem_info m1 = mem();
	check("Malvina Sans 13 opens (dos up now)", f13 != 0, 1);
	struct mv_font_metrics m = metrics(f13);
	check("  metrics: the size", m.px, 13);
	check("  metrics: ascent + descent = the line", m.ascent + m.descent, m.line_height);
	check("  metrics: the struct's size", m.size, sizeof m);
	uint32_t sram_cost = m0.sram_free - m1.sram_free, vram_cost = m0.vram_free - m1.vram_free;
	check("  video memory: one piece of the cache, 256 KB", vram_cost, 256 * 1024);
	mv_vram_free(below);
	struct mv_mem_info mb = mem();
	check("  the piece at the top: the free video memory in one gap", (long)mb.vram_largest, (long)mb.vram_free);
	check("  the system's (owner 0)", (long)k_vram_owned(0), 256 * 1024);
	check("the same again: the same font", (long)mv_font_open("liberation sans", 13, 0), (long)f13);
	t0 = (uint32_t)mv_time_us();
	for (int i = 0; i < 20; i++) mv_font_open("Malvina Sans", 13, 0);
	uint32_t hit_us = ((uint32_t)mv_time_us() - t0) / 20;
	struct mv_mem_info m2 = mem();
	check("  no memory taken", m2.sram_free == m1.sram_free && m2.vram_free == mb.vram_free, 1);
	check("name NULL: the system's (Malvina Sans)", (long)mv_font_open(0, 13, 0), (long)f13);
	check("\"MalvinaSans\" without the space", (long)mv_font_open("MalvinaSans", 13, 0), (long)f13);
	check("\"Liberation Sans\": the old name, an alias", (long)mv_font_open("Liberation Sans", 13, 0), (long)f13);
	check("\"Liberation Mono\": the old name, an alias", (long)mv_font_open("Liberation Mono", 13, 0), (long)mv_font_open("Malvina Mono", 13, 0));
	mv_font_close(f13);
	check("closed: still in the cache", (long)mv_font_open(0, 13, 0), (long)f13);
	struct mv_mem_info c0 = mem();
	t0 = (uint32_t)mv_time_us();
	mv_font_open(0, 10, 0);
	uint32_t load2_us = (uint32_t)mv_time_us() - t0;
	struct mv_mem_info c1 = mem();
	check("the first load: + the directory's table (48 x 70 bytes)", (long)(sram_cost - (c0.sram_free - c1.sram_free) + 32) / 64, (48 * 70 + 32) / 64);
	sram_cost = c0.sram_free - c1.sram_free;
	say("cost: the first font (the directory read) %lu us; a font loaded %lu us (%lu bytes of SRAM: its glyph table), "
	    "from the cache %lu us\n", (unsigned long)load_us, (unsigned long)load2_us, (unsigned long)sram_cost, (unsigned long)hit_us);

	/* the choice */
	choice("15: 14 and 16 as near, the smaller", 0, 15, 0, 14, 0);
	choice("17: 16 (of 16 and 18)", 0, 17, 0, 16, 0);
	choice("19: 18", 0, 19, 0, 18, 0);
	choice("30: 24, the largest", 0, 30, 0, 24, 0);
	choice("1: 10, the smallest", 0, 1, 0, 10, 0);
	choice("bold 12", 0, 12, MV_FONT_BOLD, 12, MV_FONT_BOLD);
	choice("italic 22: 20 (of 20 and 24)", 0, 22, MV_FONT_ITALIC, 20, MV_FONT_ITALIC);
	choice("bold italic: no such style, bold", 0, 13, MV_FONT_BOLD | MV_FONT_ITALIC, 13, MV_FONT_BOLD);
	choice("mono 14: Malvina Mono 13", "Malvina Sans", 14, MV_FONT_MONO, 13, 0);
	choice("mono bold 15: bold 16 (of 13 and 16)", 0, 15, MV_FONT_MONO | MV_FONT_BOLD, 16, MV_FONT_BOLD);
	choice("\"Malvina Mono\" by name", "Malvina Mono", 16, 0, 16, 0);
	check("an unknown family: none", (long)mv_font_open("Comic Sans", 13, 0), 0);
	check("  errno MV_ENOENT", err(), MV_ENOENT);
	mv_font_t *mono = mv_font_open(0, 13, MV_FONT_MONO);
	struct mv_font_metrics mm = metrics(mono);
	check("mono: every glyph max_advance wide", mv_text_width(mono, "iW.Ж", -1), 4 * mm.max_advance);
	struct mv_font_metrics small = { 12 };
	mv_font_metrics(f13, &small);
	check("an old, short metrics struct: only its fields", small.size == 12 && small.descent == m.descent && small.line_height == 0, 1);

	/* damaged files: none, nothing kept */
	struct mv_mem_info b0 = mem();
	check("a cut file: none", (long)mv_font_open("BadFont", 13, 0), 0);
	check("  errno MV_EIO", err(), MV_EIO);
	check("a glyph outside the atlas: none", (long)mv_font_open("BadFont", 14, 0), 0);
	check("  errno MV_EINVAL", err(), MV_EINVAL);
	check("not a font file: none", (long)mv_font_open("BadFont", 15, 0), 0);
	check("  errno MV_EINVAL", err(), MV_EINVAL);
	check("unsorted code points: none", (long)mv_font_open("BadFont", 16, 0), 0);
	for (int i = 0; i < 5; i++) mv_font_open("BadFont", 13 + (uint32_t)i % 4, 0);
	struct mv_mem_info b1 = mem();
	check("  after 9 tries: SRAM as before", (long)b1.sram_free, (long)b0.sram_free);
	check("  video memory as before", (long)b1.vram_free, (long)b0.vram_free);

	/* two tasks: one load */
	static struct opener o1 = { 18, MV_FONT_BOLD }, o2 = { 18, MV_FONT_BOLD };
	struct mv_mem_info a0 = mem();
	spawn(&o1); spawn(&o2);
	while (!o1.done || !o2.done) quiet(1);
	check("two tasks open bold 18 at once: one font", o1.f && o1.f == o2.f, 1);
	end(&o1); end(&o2);
	struct mv_mem_info a1 = mem();
	check("  loaded once (the SRAM of one font)", (long)(a0.sram_free - a1.sram_free + 32) / 64, (long)(sram_cost + 32) / 64);
	check("  their ends leave it in the cache", (long)mv_font_open(0, 18, MV_FONT_BOLD), (long)o1.f);

	/* a task killed while it loads: its memory back, the next one loads the font whole */
	static const uint32_t delay_us[] = { 300, 8000, 20000, 32000, 44000, 54000 };   /* a load: ~57 ms */
	static const uint32_t kpx[] = { 10, 11, 12, 14, 16, 24 };
	int mid = 0, whole = 0;
	for (int i = 0; i < 6; i++) {
		static struct opener k;
		k = (struct opener){ kpx[i], MV_FONT_ITALIC };
		struct mv_mem_info k0 = mem();
		spawn(&k);
		while (!k.started) quiet(0);
		mv_sleep_us(delay_us[i]);
		int was_done = k.done;
		end(&k);
		mid += !was_done;

		struct mv_mem_info k1 = mem();
		mv_font_t *f = mv_font_open(0, kpx[i], MV_FONT_ITALIC);
		struct mv_mem_info k2 = mem();
		struct mv_font_metrics km = metrics(f);
		if (0) say("kill %d: after %lu us %s; SRAM kept by it %ld, the font %d px style %lu, its SRAM %ld\n", i, (unsigned long)delay_us[i],
		    was_done ? "loaded" : "loading", (long)k0.sram_free - (long)k1.sram_free, f ? (int)km.px : -1, (unsigned long)km.style,
		    (long)k1.sram_free - (long)k2.sram_free);
		whole += f && km.px == kpx[i] && km.style == MV_FONT_ITALIC
		         && (was_done ? k1.sram_free == k2.sram_free : k0.sram_free - k2.sram_free + 24 - sram_cost < 48)
		         && (was_done ? f == k.f : 1);
	}
	check("killed while loading, to the end of the file (of 6 tries)", mid >= 5, 1);
	check("  after each: the font whole; with the next load, one font's memory", whole, 6);

	/* a load keeps the caller's window into video memory (a locked surface) */
	mv_surface_t *ls = mv_surface_new(16, 4, MV_FMT_RGB565, MV_SURF_CLEAR);
	uint16_t *lp = mv_surface_lock(ls);
	check("a locked surface across a load: the font", mv_font_open(0, 20, MV_FONT_BOLD) != 0, 1);
	for (int i = 0; i < 16; i++) lp[i] = (uint16_t)(0x1234 + i);
	uint16_t back[16];
	mv_get(ls, &(mv_rect_t){ 0, 0, 16, 1 }, back, 32);
	int same = 0;
	for (int i = 0; i < 16; i++) same += back[i] == 0x1234 + i;
	check("  its pointer still writes the surface", same, 16);
	mv_surface_free(ls);

	/* the text calls */
	check("mv_text_width \"Hello\" = the advance of mv_text", mv_text_width(f13, "Hello", -1), ({
		mv_surface_t *t = mv_surface_new(100, 30, MV_FMT_RGB565, 0); int32_t a = mv_text(t, f13, 3, 20, "Hello", -1, 0xFF000000u); mv_sync(); mv_surface_free(t); a; }));
	int32_t hel = mv_text_width(f13, "Hel", 3);
	check("mv_text_fit: \"Hello\" in the width of \"Hel\"", mv_text_fit(f13, "Hello", -1, hel), 3);
	check("  one pixel less: \"He\"", mv_text_fit(f13, "Hello", -1, hel - 1), 2);
	check("  Cyrillic: whole characters (bytes)", mv_text_fit(f13, "Привет", -1, mv_text_width(f13, "При", -1) + 1), 6);
	check("  bytes stop it", mv_text_fit(f13, "Hello", 2, 1000), 2);
	check("a broken sequence: U+FFFD for one byte", mv_text_width(f13, "\xD0(", -1), mv_text_width(f13, "\xEF\xBF\xBD(", -1));
	check("a cut sequence at the end: U+FFFD", mv_text_width(f13, "\xD0\x9F", 1), mv_text_width(f13, "\xEF\xBF\xBD", -1));
	check("no such glyph (U+4E00): '?'", mv_text_width(f13, "\xE4\xB8\x80", -1), mv_text_width(f13, "?", -1));
	check("bad arguments: 0", mv_text(0, f13, 0, 0, "x", -1, 0) + mv_text_width((mv_font_t *)S, "x", -1) + mv_text_width(0, "x", -1), 0);

	/* the frame */
	struct mv_win_new nw = { sizeof nw, "fonts", 0, 0, 800, 600, 0, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&nw);
	check("a window for the frame", w != 0, 1);
	S = mv_win_surface(w);
	fill(0, 0, 800, 600, 0xFFF0F2F5u);
	static const uint8_t sizes[] = { 10, 11, 12, 13, 14, 16, 18, 20, 24 };
	int32_t y = 14;
	for (int i = 0; i < 9; i++) {
		char b[80];
		snprintf(b, sizeof b, "%d px: Окно «Малвина» — The quick fox", sizes[i]);
		text(0, 0, sizes[i], 8, y, 0xFF202020u, b, -1);
		snprintf(b, sizeof b, "жирный %d", sizes[i]);
		text(0, MV_FONT_BOLD, sizes[i], 470, y, 0xFF202020u, b, -1);
		snprintf(b, sizeof b, "наклонный %d", sizes[i]);
		text(0, MV_FONT_ITALIC, sizes[i], 620, y, 0xFF202020u, b, -1);
		y += sizes[i] + 9;
	}
	text(0, MV_FONT_MONO, 13, 8, y + 6, 0xFF202020u, "C:\\> dir /w   Ёлка.txt   1 234 байт   {}[]()<>|=+-*/%&#@!?   mono 13", -1);
	y += 24;
	text(0, MV_FONT_MONO, 16, 8, y + 6, 0xFF202020u, "┌──────┐ ░▒▓█ mono 16 ←↑→↓ №1 €5", -1);
	y += 28;
	fill(0, y, 800, 60, 0xFF203040u);
	text(0, 0, 13, 8, y + 22, 0xFFE6EBF0u, "Рабочий стол — светлый текст на тёмном, 13", -1);
	text(0, MV_FONT_BOLD, 13, 8, y + 46, 0xFFE6EBF0u, "Корзина, жирный 13", -1);
	text(0, 0, 16, 400, y + 34, 0x80FFD040u, "полупрозрачный цвет 16", -1);
	y += 80;
	text(0, 0, 13, 8, y, 0xFF202020u, "Битый UTF-8: [\xD0(] [\xFF] обрезано: [\xE2\x80", -1);
	text(0, 0, 13, 400, y, 0xFF202020u, "Нет глифа: [\xE4\xB8\x80] [\xF0\x9F\x98\x80]", -1);
	y += 22;
	text(0, MV_FONT_BOLD, 20, 8, y + 10, 0xFFC03020u, "Цвет и нечётные места: x = 9, 11, 13", -1);
	text(0, 0, 11, 9, y + 30, 0xFF2050C0u, "x = 9", -1);
	text(0, 0, 11, 61, y + 30, 0xFF2050C0u, "x = 61", -1);
	text(0, 0, 11, 133, y + 30, 0xFF2050C0u, "x = 133 (bytes 9 of 30: \"x = 133 (b\")", 10);
	y += 44;
	/* clipping: left edge on odd and even places, bottom and right edges */
	fill(0, y, 800, 40, 0xFFFFFFFFu);
	clip(&(mv_rect_t){ 13, (int16_t)y, 300, 30 });
	text(0, MV_FONT_BOLD, 24, 4, y + 22, 0xFF000000u, "Wклип слева 13", -1);
	clip(&(mv_rect_t){ 330, (int16_t)y, 200, 18 });
	text(0, MV_FONT_BOLD, 24, 322, y + 22, 0xFF000000u, "Wснизу и справа обрезано", -1);
	clip(&(mv_rect_t){ 560, (int16_t)(y + 8), 230, 22 });
	text(0, 0, 24, 555, y + 22, 0xFF000000u, "jклип 560 и сверху", -1);
	clip(0);
	mv_sync();
	mv_win_update(w, 0);
	quiet(100);

	/* the cost of drawing */
	static const char line[] = "The quick brown fox jumps over the lazy dog. Съешь же ещё этих";
	int nch = 0;
	for (const char *p = line; *p; p++) nch += (*p & 0xC0) != 0x80;
	mv_surface_t *t = mv_surface_new(800, 30, MV_FMT_RGB565, 0);
	mv_sync();
	t0 = (uint32_t)mv_time_us();
	for (int i = 0; i < 20; i++) mv_text(t, f13, 0, 20, line, -1, 0xFF000000u);
	mv_sync();
	uint32_t draw = (uint32_t)mv_time_us() - t0;
	t0 = (uint32_t)mv_time_us();
	for (int i = 0; i < 20; i++) mv_text_width(f13, line, -1);
	uint32_t width = (uint32_t)mv_time_us() - t0;
	say("cost: mv_text 13 px %lu us a glyph (%d glyphs a line), mv_text_width %lu us a glyph\n",
	    (unsigned long)(draw / 20 / (uint32_t)nch), nch, (unsigned long)(width / 20 / (uint32_t)nch));
	mv_surface_free(t);

	say("EMU SHOTS 1 font\n");
	quiet(100);
	uint32_t cache = k_vram_owned(0);
	say("cache: %lu KB of video memory (the system's) for the fonts opened\n", (unsigned long)(cache >> 10));
	check("the cache: the system's, in 256 KB pieces", cache >= 512 * 1024 && !(cache & 0x3FFFF), 1);
	mv_win_close(w);
	say("O4FONT END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
