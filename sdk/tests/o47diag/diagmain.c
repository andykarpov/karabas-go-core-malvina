/* О47 o47diag: the trouble on the screen (os/kernel/diag.c), the system started by the boot ROM with its boot screen.
 * /disk/case.txt: "slow" the start stands for 14 s, then goes on; "long" (О55) it takes 14 s, but goes on all the time (the disk works); "panic" a task's context in supervisor mode; "crash" a task of
 * the system crashes after the desktop; "good" nothing wrong. The frames: the emulator's --final-shot (run.sh). */
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "../../os/kernel/kernel.h"

void __mv_kdebug(const char *s);
void __mv_stage(const char *s);
int32_t __mv_fs_start(void);
int32_t __mv_wm_start(void);
mv_err_t __mv_wm_boot(int32_t step);
mv_err_t __mv_wm_desktop(int32_t on);

static int32_t bad_task(void *arg) { (void)arg; __asm__ volatile("illegal"); return 0; }
static int32_t idle_task(void *arg) { (void)arg; for (;;) mv_sleep_us(1000); return 0; }

int32_t k_init_task(void *arg)
{
	(void)arg;
	char b[16] = "";
	__mv_stage("the disk image");
	__mv_fs_start();
	int32_t fd = mv_open("/disk/case.txt", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	if (!strncmp(b, "slow", 4)) {
		mv_sleep_us(14000000);
		__mv_kdebug("O47 the start goes on\n");
	}
	if (!strncmp(b, "long", 4)) {
		for (int i = 0; i < 28; i++) {
			mv_sleep_us(500000);
			if ((fd = mv_open("/disk/long.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0)) >= 0) { mv_write(fd, b, 4); mv_close(fd); }   /* a write: a read is cached */
		}
		__mv_kdebug("O47 the long start goes on\n");
	}
	__mv_wm_start();
	__mv_wm_boot(1);
	__mv_wm_boot(2);
	__mv_wm_desktop(1);
	__mv_stage(0);
	__mv_kdebug("O47 the desktop\n");
	mv_sleep_us(1000000);
	if (!strncmp(b, "crash", 5)) {
		struct mv_spawn sp = { sizeof sp, bad_task, 0, 4096, MV_PRI_NORMAL, { 3, 0, 0 }, "a system task" };
		mv_task_spawn(&sp);
	}
	if (!strncmp(b, "panic", 5)) {
		struct mv_spawn sp = { sizeof sp, idle_task, 0, 4096, MV_PRI_NORMAL, { 0 }, "the victim" };
		mv_tid_t t = mv_task_spawn(&sp);
		mv_sleep_us(100000);
		K_PUB->tasks[t & 0xFF].ctx.sr |= 0x2000;
	}
	for (;;) mv_sleep_us(1000000);
}
