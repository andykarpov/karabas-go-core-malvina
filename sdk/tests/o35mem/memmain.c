/* О35 o35mem: what every program takes of the memory (a measurement, not a check). For each program of mem.lst (run.sh, from
 * packages/): started alone on the desktop, 1.5 s later its tasks counted (SRAM each owns, stacks, the deepest a stack went,
 * video memory), the drop of the free SRAM and video memory (the rest of the drop: what the system took for it - libraries,
 * windows' records), the image from the file's header (code + data, bss, the stack it asks), then it is stopped and the free
 * memory read again (what stays: libraries kept). Then all of them started one after another, none stopped, till one does not
 * start: how many fit. Lines "MEM ..." / "FILL ..." for memtable.py. */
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
extern hw_win_t __mv_wm_hw[8];
static void say(const char *f, ...)
{
	char b[600];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static int layers(void) { int n = 0; for (int k = 0; k < 8; k++) n += __mv_wm_hw[k].ctrl & 1; return n; }
static struct mv_mem_info mem(void) { struct mv_mem_info m = { .size = sizeof m }; mv_mem_info(&m); return m; }
static mv_tid_t start(const char *path)
{
	struct mv_exec x = { sizeof x, path, 0, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	int base = layers();
	mv_tid_t a = mv_exec(&x);
	if (a <= 0) return a;
	for (int k = 0; k < 800 && layers() <= base && __mv_alive(a); k++) quiet(10);
	quiet(1500);
	return a;
}
static void stop(mv_tid_t a)
{
	mv_task_kill(a);
	for (int k = 0; k < 500 && __mv_alive(a); k++) quiet(10);
	quiet(300);
}
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void header(const char *path, uint32_t h[4])        /* the image, bss, stack, the file's length */
{
	uint8_t b[28] = { 0 };
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	h[0] = h[1] = h[2] = h[3] = 0;
	if (fd < 0) return;
	if (mv_read(fd, b, sizeof b) == (int32_t)sizeof b) { h[0] = be32(b + 12); h[1] = be32(b + 16); h[2] = be32(b + 20); }
	int64_t end = 0;
	if (!mv_seek(fd, 0, MV_SEEK_END, &end)) h[3] = (uint32_t)end;
	mv_close(fd);
}
struct own { int tasks; uint32_t mem, stack, used, vram; };
int32_t __mv_lib_loaded(uint32_t *n);
static void tasks(const char *when)     /* every task and what it owns; the libraries loaded */
{
	static uint32_t ids[128];
	int32_t n = mv_task_list(ids, 128);
	for (int32_t j = 0; j < n && j < 128; j++) {
		struct mv_task_info in = { .size = sizeof in };
		if (mv_task_info((mv_tid_t)ids[j], &in) < 0 || in.state == MV_TASK_DONE) continue;
		say("TASK %s %s %lu %lu\n", when, in.name[0] ? in.name : "-", (unsigned long)in.mem_bytes, (unsigned long)in.vram_bytes);
	}
	struct mv_task_info k = { .size = sizeof k };
	(void)k;
	say("LIBS %s %ld\n", when, (long)__mv_lib_loaded(0));
}
static struct own owned(mv_tid_t proc)
{
	static uint32_t ids[128];
	struct own o = { 0 };
	int32_t n = mv_task_list(ids, 128);
	for (int32_t j = 0; j < n && j < 128; j++) {
		struct mv_task_info in = { .size = sizeof in };
		if (mv_task_info((mv_tid_t)ids[j], &in) < 0 || in.state == MV_TASK_DONE || in.process != proc) continue;
		o.tasks++;
		o.mem += in.mem_bytes;
		o.stack += in.stack_size;
		o.used += in.stack_used;
		o.vram += in.vram_bytes;
	}
	return o;
}

int32_t k_init_task(void *arg)
{
	static char lst[2048];
	static const char *path[64], *name[64];
	(void)arg;
	__mv_fs_start();
	__mv_wm_no_cursor = 1;
	__mv_wm_start();
	quiet(40);
	__mv_wm_desktop(1);
	quiet(500);
	int32_t fd = mv_open("/disk/mem.lst", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, lst, sizeof lst - 1);
	if (fd >= 0) mv_close(fd);
	lst[n > 0 ? n : 0] = 0;
	int np = 0;
	for (char *p = lst, *e; (e = strchr(p, '\n')) != 0 && np < 64; p = e + 1) {      /* "chess /disk/Programs/Games/Chess.mvx" */
		*e = 0;
		char *f = strchr(p, ' ');
		if (!f) continue;
		*f++ = 0;
		name[np] = p;
		path[np++] = f;
	}
	struct mv_mem_info m = mem();
	tasks("base");
	say("MEMBASE %lu %lu %lu %lu %lu\n", (unsigned long)m.sram_total, (unsigned long)m.sram_free, (unsigned long)m.sram_largest,
		(unsigned long)m.vram_total, (unsigned long)m.vram_free);
	for (int i = 0; i < np; i++) {
		uint32_t h[4];
		header(path[i], h);
		struct mv_mem_info a = mem();
		mv_tid_t t = start(path[i]);
		struct mv_mem_info b = mem();
		struct own o = t > 0 ? owned(t) : (struct own){ 0 };
		if (t > 0) stop(t);
		struct mv_mem_info c = mem();
		say("LIBSAFTER %s %ld\n", name[i], (long)__mv_lib_loaded(0));
		say("MEM %s %lu %lu %lu %lu %d %lu %lu %lu %lu %ld %ld %ld %d\n", name[i], (unsigned long)h[0], (unsigned long)h[1],
			(unsigned long)h[2], (unsigned long)h[3], o.tasks, (unsigned long)o.mem, (unsigned long)o.stack, (unsigned long)o.used,
			(unsigned long)o.vram, (long)a.sram_free - (long)b.sram_free, (long)a.vram_free - (long)b.vram_free,
			(long)a.sram_free - (long)c.sram_free, (int)(t > 0));
	}
	/* all at once, none stopped */
	static mv_tid_t run[64];
	int nr = 0;
	for (int i = 0; i < np; i++) {
		mv_tid_t t = start(path[i]);
		m = mem();
		say("FILL %s %d %lu %lu %lu\n", name[i], (int)(t > 0 && __mv_alive(t)), (unsigned long)m.sram_free,
			(unsigned long)m.sram_largest, (unsigned long)m.vram_free);
		if (t > 0) run[nr++] = t;
	}
	for (int i = nr - 1; i >= 0; i--) stop(run[i]);
	m = mem();
	say("MEMSTOPPED %lu\n", (unsigned long)m.sram_free);
	if (np) stop(start(path[np - 1]));      /* libraries nobody uses go at the next start (__mv_lib_gc) */
	tasks("end");
	m = mem();
	say("MEMEND %lu %lu\n", (unsigned long)m.sram_free, (unsigned long)m.vram_free);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return 0;
}
