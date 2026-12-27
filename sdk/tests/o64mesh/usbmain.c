/* О64 o64mesh: meshcore.c on the 68000, under Malvina OS, over /dev/usb, with meshnode.py at the emulator's --usb-net. While the port
 * is open its bytes are the node's and the kernel's console is silent: 45 in the high byte is for the emulator's console. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"
#include "meshcore.h"

int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
static int bad;
static void say(const char *f, ...)
{
	char b[300];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	for (const char *s = b; *s; s++) *(volatile uint16_t *)0xE00018 = (uint16_t)(0x4500 | (uint8_t)*s);
}
static void check(const char *what, long got, long want)
{
	say("%-60s %8ld %8ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	bad += got != want;
}
static struct mc M;
static int32_t fd;
static int out(void *ctx, const uint8_t *b, int n) { (void)ctx; return (int)mv_write(fd, b, (uint32_t)n); }
static uint32_t ms(void) { return (uint32_t)(mv_time_us() / 1000); }
static int32_t most;
static void run(uint32_t t)
{
	static uint8_t b[1024];
	for (uint32_t t0 = ms(); ms() - t0 < t; mv_sleep_us(20000)) {
		int32_t n = mv_read(fd, b, sizeof b);
		if (n > most) most = n;
		mc_feed(&M, b, n > 0 ? n : 0, 1798333200 + ms() / 1000, ms());
		mc_tick(&M, 1798333200 + ms() / 1000, ms());
	}
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	__mv_fs_start();
	fd = mv_open("/dev/usb", MV_O_RDWR | MV_O_NONBLOCK, 0);
	check("/dev/usb", fd >= 0, 1);
	mv_sleep_us(100000);
	mc_init(&M, out, 0, 4);                 /* a 04 goes out in every frame: not the emulator's end */
	mc_ask(&M, ms());
	uint32_t t = ms();
	while (M.link != MC_READY && ms() - t < 8000) run(20);
	check("the node: ready", M.link, MC_READY);
	check("  its nodes", M.nnodes, 6);
	check("  not faster than the line (11520 bytes a second)", most <= 400 && most > 100, 1);
	check("  Крыша's SNR", mc_node_of(&M, 0x4B05) ? mc_node_of(&M, 0x4B05)->snr : -1, 110);
	check("  nothing thrown away", M.bad, 0);
	mc_send(&M, 0xDA0A, "полил помидоры?", 1798333200 + ms() / 1000, ms());
	t = ms();
	while (M.nmsgs < 2 && ms() - t < 60000) run(100);
	check("  no error", mc_msg_at(&M, 0)->err, 0);
	check("a message: delivered", mc_msg_at(&M, 0)->state, MC_DONE);
	check("  answered", M.nmsgs == 2 && !strcmp(mc_msg_at(&M, 1)->text, "да, утром"), 1);
	mv_close(fd);
	__mv_fs_quit();
	say("O64USB END %d WRONG\n", bad);
	return 0;
}
