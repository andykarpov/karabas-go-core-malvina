/* О7.3 o7img: mv_image_load / _ex / mv_image_info (OS-API 65) on the files of imgcheck.py. /disk/cases.txt, a line a
 * case: "L <n> <file> <format> <max_w> <max_h> <stop after k bands, 0: never> <ex: 1, the plain slot: 0>" or
 * "I <n> <file>". A load writes /disk/out/<n>.raw (w, h big-endian 32 bit, then the pixels) and prints
 * "CASE n err w h bands: y0-y1 ..."; "INFO n err kind w h bits flags". imgcheck.py compares them with its own decode,
 * point by point. "cost:" lines: the load's time. Then correction 66: a surface made by a thread outlives it, one made by
 * the first task is freed by a thread. Б1.4: mv_image_save - surfaces of patterns saved as /disk/out/sN.png, loaded
 * back point by point; their pixels also as sN.raw (imgcheck.py saves: the PNG by PIL against them); refusals. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "../kernel/kernel.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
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

static char bands[1200];
static int nband, stop_after;
static int32_t on_band(void *arg, mv_surface_t *s, uint32_t y0, uint32_t y1)
{
	(void)arg; (void)s;
	size_t l = strlen(bands);
	if (l < sizeof bands - 24) snprintf(bands + l, sizeof bands - l, " %u-%u", (unsigned)y0, (unsigned)y1);
	nband++;
	return stop_after && nband >= stop_after;
}

static uint16_t rowbuf[2048];
static int save(const char *n, mv_surface_t *s)
{
	struct mv_surface_info si = { sizeof si, 0, 0, 0, 0, 0 };
	mv_surface_info(s, &si);
	char p[64];
	snprintf(p, sizeof p, "/disk/out/%s.raw", n);
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	if (fd < 0) return fd;
	uint32_t hd[2] = { si.w, si.h };
	int e = mv_write(fd, hd, 8) == 8 ? 0 : -1;
	for (uint32_t y = 0; !e && y < si.h; y++) {
		mv_rect_t r = { 0, (int16_t)y, (int16_t)si.w, 1 };
		if (mv_get(s, &r, rowbuf, sizeof rowbuf) || mv_write(fd, rowbuf, si.w * 2) != (int32_t)(si.w * 2)) e = -1;
	}
	mv_close(fd);
	return e;
}

static uint32_t seed;
static uint32_t rnd(void) { seed = seed * 1103515245u + 12345u; return seed >> 16; }
static mv_surface_t *pattern(uint32_t w, uint32_t h, uint32_t fmt, uint32_t sd)   /* flat blocks, gradients, noise */
{
	mv_surface_t *s = mv_surface_new(w, h, fmt, 0);
	if (!s) return 0;
	seed = sd;
	for (uint32_t y = 0; y < h; y++) {
		for (uint32_t x = 0; x < w; x++) {
			uint32_t c, band = (x / 40 + y / 30) % 4;
			if (band == 0) c = 0x1234 + (y / 30) * 0x0841;                  /* flat */
			else if (band == 1) c = (x * 7 + y * 3) & 0xFFFF;               /* gradient */
			else if (band == 2) c = rnd();                                  /* noise */
			else c = (x & 1) ? 0xFFFF : 0x0000;                            /* stripes */
			rowbuf[x] = (uint16_t)c;
		}
		mv_put(s, 0, (int32_t)y, rowbuf, w, 1, w * 2, fmt);
	}
	return s;
}
static long differ(mv_surface_t *a, mv_surface_t *b)  /* points that differ; -1 other sizes */
{
	struct mv_surface_info ia = { sizeof ia, 0, 0, 0, 0, 0 }, ib = ia;
	if (!a || !b || mv_surface_info(a, &ia) || mv_surface_info(b, &ib) || ia.w != ib.w || ia.h != ib.h) return -1;
	static uint16_t r2[2048];
	long n = 0;
	for (uint32_t y = 0; y < ia.h; y++) {
		mv_rect_t r = { 0, (int16_t)y, (int16_t)ia.w, 1 };
		mv_get(a, &r, rowbuf, sizeof rowbuf);
		mv_get(b, &r, r2, sizeof r2);
		for (uint32_t x = 0; x < ia.w; x++) n += rowbuf[x] != r2[x];
	}
	return n;
}
static void saves(void)
{
	static const struct { const char *n; uint32_t w, h, fmt; } S[] = {
		{ "s1", 300, 170, MV_FMT_RGB565 }, { "s2", 37, 23, MV_FMT_ARGB4444 }, { "s3", 1, 1, MV_FMT_RGB565 },
		{ "s4", 2047, 3, MV_FMT_RGB565 }, { "s5", 640, 400, MV_FMT_RGB565 } };
	for (unsigned k = 0; k < sizeof S / sizeof S[0]; k++) {
		char p[40], what[80];
		snprintf(p, sizeof p, "/disk/out/%s.png", S[k].n);
		mv_surface_t *s = pattern(S[k].w, S[k].h, S[k].fmt, k + 1);
		uint64_t t0 = mv_time_us();
		mv_err_t e = mv_image_save(s, p);
		if (S[k].w == 640) say("cost: mv_image_save 640 x 400 RGB565 (blocks, gradients, noise): %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
		snprintf(what, sizeof what, "save %s %lu x %lu %s", S[k].n, (unsigned long)S[k].w, (unsigned long)S[k].h, S[k].fmt ? "ARGB4444" : "RGB565");
		check(what, e, 0);
		mv_surface_t *l = mv_image_load(p, S[k].fmt);
		check("  loaded back: points that differ", differ(s, l), 0);
		check("  its pixels dumped", save(S[k].n, s), 0);
		mv_surface_free(l);
		mv_surface_free(s);
	}
	mv_surface_t *f = mv_surface_new(640, 400, MV_FMT_RGB565, MV_SURF_CLEAR);
	uint64_t t1 = mv_time_us();
	check("save 640 x 400 of one colour", mv_image_save(f, "/disk/out/flat.png"), 0);
	say("cost: mv_image_save 640 x 400 of one colour: %lu ms\n", (unsigned long)((mv_time_us() - t1) / 1000));
	mv_surface_free(f);
	check("save: no surface", mv_image_save(0, "/disk/out/x.png"), MV_EINVAL);
	mv_surface_t *s = pattern(8, 8, MV_FMT_RGB565, 9);
	check("save: no path", mv_image_save(s, 0), MV_EINVAL);
	check("save: into no folder: refused", mv_image_save(s, "/disk/nofolder/x.png") < 0, 1);
	mv_surface_t *a4 = mv_surface_new(8, 8, MV_FMT_A4, 0);
	check("save: an A4 surface refused", mv_image_save(a4, "/disk/out/a4.png"), MV_EINVAL);
	int32_t fd = mv_open("/disk/out/a4.png", MV_O_RDONLY, 0);
	check("  no file left", fd < 0, 1);
	if (fd >= 0) mv_close(fd);
	mv_surface_free(a4);
	mv_surface_free(s);
}

static char cases[8192];
static mv_surface_t *made;              /* correction 66: a surface is its process's, not its task's */
static int32_t maker(void *a) { (void)a; made = mv_surface_new(64, 32, MV_FMT_RGB565, MV_SURF_CLEAR); return 0; }
static int32_t freer(void *a) { mv_surface_free(a); return 0; }
static void thread(int32_t (*f)(void *), void *a)
{
	struct mv_spawn sp = { sizeof sp, f, a, 0, MV_PRI_NORMAL, { 0 }, "o7img thread" };
	mv_tid_t t = mv_task_spawn(&sp);
	if (t > 0) mv_task_wait(t, 0, MV_FOREVER);
}
static uint32_t vram_free(void)
{
	struct mv_mem_info m = { sizeof m, 0, 0, 0, 0, 0, 0 };
	mv_mem_info(&m);
	return m.vram_free;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t fd = mv_open("/disk/cases.txt", MV_O_RDONLY, 0);
	int32_t n = fd < 0 ? fd : mv_read(fd, cases, sizeof cases - 1);
	if (fd >= 0) mv_close(fd);
	check("cases.txt read", n > 0, 1);
	if (n < 0) n = 0;
	cases[n] = 0;
	mv_mkdir("/disk/out", 0);
	struct mv_mem_info m0 = { sizeof m0, 0, 0, 0, 0, 0, 0 }, m1 = m0;
	mv_mem_info(&m0);
	for (char *l = cases; *l;) {
		char *e = strchr(l, '\n');
		if (e) *e = 0;
		char kind = 0, name[16], file[64];
		unsigned fmt = 0, mw = 0, mh = 0, st = 0, ex = 1;
		if (sscanf(l, "%c %15s %63s %u %u %u %u %u", &kind, name, file, &fmt, &mw, &mh, &st, &ex) >= 3) {
			char path[80];
			snprintf(path, sizeof path, "/disk/%s", file);
			if (kind == 'I') {
				struct mv_image_info in;
				memset(&in, 0, sizeof in);
				in.size = sizeof in;
				mv_err_t r = mv_image_info(path, &in);
				say("INFO %s %d %u %u %u %u %u\n", name, (int)r, (unsigned)in.kind, (unsigned)in.w, (unsigned)in.h, (unsigned)in.bits, (unsigned)in.flags);
			} else if (kind == 'L') {
				bands[0] = 0; nband = 0; stop_after = (int)st;
				struct mv_image_load how = { sizeof how, path, fmt, mw, mh, on_band, 0 };
				uint64_t t0 = mv_time_us();
				K_PUB->cur->errno_ = 0;
				mv_surface_t *s = ex ? mv_image_load_ex(&how) : mv_image_load(path, fmt);
				uint32_t us = (uint32_t)(mv_time_us() - t0);
				int err = s ? 0 : -(int)K_PUB->cur->errno_;
				struct mv_surface_info si = { sizeof si, 0, 0, 0, 0, 0 };
				if (s) mv_surface_info(s, &si);
				say("CASE %s %d %u %u bands:%s\n", name, err, (unsigned)si.w, (unsigned)si.h, bands);
				if (!strncmp(name, "cost", 4)) say("cost: %s %u x %u: %u ms\n", file, (unsigned)si.w, (unsigned)si.h, (unsigned)(us / 1000));
				if (s) { check("  saved", save(name, s), 0); mv_surface_free(s); }
			}
		}
		if (!e) break;
		l = e + 1;
	}
	saves();
	uint32_t v0 = vram_free();              /* correction 66 */
	thread(maker, 0);
	check("a thread's surface, the thread ended: its video memory kept", (long)(v0 - vram_free()), 64 * 32 * 2);
	struct mv_surface_info si = { sizeof si, 0, 0, 0, 0, 0 };
	check("  its record kept", made && mv_surface_info(made, &si) == 0 && si.w == 64, 1);
	mv_surface_free(made);                  /* "mv_free: ... is not a block" were its record the thread's */
	check("  freed by another task of the process: the video memory back", (long)vram_free(), (long)v0);
	made = mv_surface_new(64, 32, MV_FMT_RGB565, 0);
	thread(freer, made);
	check("this task's surface freed by a thread: the video memory back", (long)vram_free(), (long)v0);
	mv_mem_info(&m1);
	check("the video memory back", m1.vram_free, m0.vram_free);
	check("the heap back", m1.sram_free, m0.sram_free);
	say("O7IMG END %d WRONG\n", bad);
	__mv_fs_quit();
	mv_sleep_us(60000);
	return 0;
}
