/* О7.3 o7img: mv_image_load / _ex / mv_image_info (OS-API 65) on the files of imgcheck.py. /disk/cases.txt, a line a
 * case: "L <n> <file> <format> <max_w> <max_h> <stop after k bands, 0: never> <ex: 1, the plain slot: 0>" or
 * "I <n> <file>". A load writes /disk/out/<n>.raw (w, h big-endian 32 bit, then the pixels) and prints
 * "CASE n err w h bands: y0-y1 ..."; "INFO n err kind w h bits flags". imgcheck.py compares them with its own decode,
 * point by point. "cost:" lines: the load's time. */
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

static char cases[8192];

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
	mv_mem_info(&m1);
	check("the video memory back", m1.vram_free, m0.vram_free);
	check("the heap back", m1.sram_free, m0.sram_free);
	say("O7IMG END %d WRONG\n", bad);
	__mv_fs_quit();
	mv_sleep_us(60000);
	return 0;
}
