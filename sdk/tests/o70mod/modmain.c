/* О70 o70mod, the first task of the OS image: mv_net_module / _next / _reply (OS-API 104) against the emulator's ZiFi32 whose
 * loaded module is modsrv.py. /disk/mode.txt: "main", "none" (no ZiFi32), "old" (its module refused). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "libs.h"
#include "fs.h"

void __mv_kdebug(const char *s);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);
mv_err_t __mv_fs_quit(void);
void __mv_stream_count(uint32_t *npipes, uint32_t *nends);

static int bad;
static void say(const char *f, ...)
{
	char b[256];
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
static long in_use(void) { uint32_t a, b; __mv_stream_count(&a, &b); return (long)(a * 1000 + b); }
static uint32_t ms(void) { return (uint32_t)(mv_time_us() / 1000); }

/* an ELF as the model wants it: 40000 bytes, the mark of the module ABI near its end */
static uint8_t elf[40000] __attribute__((aligned(4)));
static uint8_t rq[16384] __attribute__((aligned(4))), an[16384] __attribute__((aligned(4)));

static int32_t next(int32_t fd) { return mv_net_module_next(fd, rq, sizeof rq, 5000); }
static int32_t start(const char *word) { return mv_net_module(elf, sizeof elf, word); }
static void joined(void)
{
	struct mv_net_status s = { sizeof s };
	for (int i = 0; i < 300; i++) {
		mv_net_status(&s);
		if (s.joined & 1u << MV_NET_ESP32) break;
		mv_sleep_us(50000);
	}
}

static void run_main(void)
{
	long before = in_use();
	check("not an ELF", mv_net_module(rq, 1000, "echo"), MV_ENOEXEC);
	check("a word of 33", start("123456789012345678901234567890123"), MV_EINVAL);
	check("no word", start(""), MV_EINVAL);
	memcpy(elf + 39000, "SMBABI99", 8);
	check("an ELF the firmware refuses", start("echo"), MV_ENOEXEC);
	memcpy(elf + 39000, "SMBABI02", 8);
	joined();                               /* D0 left the network: joined again */
	check("nothing left of it", in_use(), before);

	int32_t fd = start("echo");
	check("a module", fd >= 0, 1);
	check("  another", start("echo"), MV_EBUSY);
	check("  a fetch beside it", mv_net_fetch("http://127.0.0.1:1/", 0), MV_EBUSY);
	check("  a sound beside it", mv_net_play(MV_PLAY_STREAM, 0, 0), MV_EBUSY);
	check("  an answer to nothing", mv_net_module_reply(fd, 0, an, 1), MV_EINVAL);
	check("  read", mv_read(fd, rq, 1), MV_EBADF);
	check("  write", mv_write(fd, rq, 1), MV_EBADF);
	check("  no room for it", mv_net_module_next(fd, rq, 0, 5000), MV_EMSGSIZE);
	struct mv_pollfd pf = { fd, MV_POLL_IN, 0 };
	check("  poll: one is here", mv_poll(&pf, 1, 0), 1);
	for (int i = 0; i < 9; i++) {
		int32_t n = next(fd);
		static const int32_t want[] = { 1, 2, 3, 4, 512, 513, 4097, 15871, 15872 };
		check("  request", n, want[i]);
		check("  its number", rq[0], 0x43);
		if (i == 2) check("  two at once", next(fd), MV_EINVAL);
		for (int32_t k = 1; k < n; k++) an[k - 1] = rq[k] ^ 0x55;
		check("  answer", mv_net_module_reply(fd, (uint32_t)i, an, (uint32_t)(n - 1)), 0);
	}
	check("  an answer too long", mv_net_module_reply(fd, 0, an, 16385), MV_EINVAL);
	check("  request", next(fd), 4);
	for (uint32_t k = 0; k < sizeof an; k++) an[k] = (uint8_t)(k * 7 + (k >> 8) + 3);
	check("  answer of 16384", mv_net_module_reply(fd, 0, an, sizeof an), 0);
	check("  its word", next(fd), 2);
	check("  all of them right there", rq[1], 0);
	check("  answer", mv_net_module_reply(fd, 0, 0, 0), 0);
	uint32_t t = ms();
	check("  no more", mv_net_module_next(fd, rq, sizeof rq, 300), MV_ETIMEDOUT);
	t = ms() - t;
	check("  after 300 ms", t >= 300 && t < 400, 1);
	check("close", mv_close(fd), 0);
	check("closed", mv_net_module_next(fd, rq, sizeof rq, 0), MV_EBADF);

	fd = start("end");
	check("one that ends by itself", fd >= 0, 1);
	check("  0", next(fd), 0);
	check("  an answer then", mv_net_module_reply(fd, 0, an, 1), MV_EPIPE);
	mv_close(fd);

	fd = start("stop");
	check("a request", next(fd), 7);
	mv_close(fd);                                   /* not answered: the module gets status 1, its next ones too */

	fd = start("fast");
	t = ms();
	for (int i = 0; i < 32; i++) { next(fd); mv_net_module_reply(fd, 0, an, sizeof an); }
	next(fd);
	t = ms() - t;
	check("32 answers of 16 KB", rq[1], 0);
	say("O70MOD %lu KB/s\n", (unsigned long)(512000 / t));
	mv_net_module_reply(fd, 0, 0, 0);
	mv_close(fd);

	fd = start("orph");                             /* the OS restarted with a module at work */
	check("an orphan", next(fd), 2);
	mv_net_module_reply(fd, 0, 0, 0);
	mv_sleep_us(100000);
	mv_close(fd);
	__mv_net_quit();
	__mv_net_start();
	joined();
	fd = start("end");
	check("after it", fd >= 0, 1);
	check("  0", next(fd), 0);
	mv_close(fd);
	for (int i = 0; i < 300 && in_use() != before; i++) mv_sleep_us(10000);
	check("all given back", in_use(), before);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[16] = "";
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t f = mv_open("/disk/mode.txt", MV_O_RDONLY, 0);
	if (f >= 0) { mv_read(f, mode, sizeof mode - 1); mv_close(f); }
	__mv_net_start();
	memcpy(elf, "\177ELF", 4);
	memcpy(elf + 39000, "SMBABI02", 8);
	if (!strncmp(mode, "none", 4)) check("no ZiFi32", start("echo"), MV_ENODEV);
	else if (!strncmp(mode, "left", 4)) check("no network", start("echo"), MV_ENETDOWN);
	else { joined(); run_main(); }
	check("net ends", __mv_net_quit(), 0);
	check("fs ends", __mv_fs_quit(), 0);
	say("O70MOD END %d WRONG\n", bad);
	return bad;
}
