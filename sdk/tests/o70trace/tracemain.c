/* О70.2 o70trace, the first task of the OS image: the command traceroute; its module in the ZiFi32 = tests/o70trace/host.c (the same trace.c
 * on the PC, a made up net). /disk/mode.txt: "main", "none" (no ZiFi32), "left" (not on a network). */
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

static int bad;
static void say(const char *f, ...)
{
	char b[900];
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
static char out[4000];
/* what came, its times as N: they must be more than 0 and under 60 ms */
static void times(void)
{
	char *o = out;
	for (char *p = out; *p;) {
		char *e = p;
		int v = 0;
		while (*e >= '0' && *e <= '9') v = v * 10 + *e++ - '0';
		if (e > p && *e == '.' && e[1] >= '0' && e[1] <= '9' && !strncmp(e + 2, " ms", 3) && v < 60) { *o++ = 'N'; p = e + 2; }
		else if (e > p) { while (p < e) *o++ = *p++; }
		else *o++ = *p++;
	}
	*o = 0;
}
static void run(const char *line, const char *want, int32_t want_code, int stop)
{
	char buf[200];
	const char *av[12];
	int n = 0;
	int32_t code = -1000;
	snprintf(buf, sizeof buf, "traceroute %s", line);
	for (char *p = strtok(buf, " "); p && n < 11; p = strtok(0, " ")) av[n++] = p;
	av[n] = 0;
	int32_t o = mv_open("/ram/o", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	struct mv_exec x = { sizeof x, "/disk/System/Bin/traceroute.mvx", av, 0, "/ram", { -1, o, o }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	mv_close(o);
	if (stop) {
		struct mv_stat s = { .size = sizeof s };
		for (int k = 0; k < 6000 && (mv_stat("/ram/o", &s) || s.bytes < 120); k++) mv_sleep_us(10000);
		mv_signal(t, MV_SIG_BREAK);
	}
	if (mv_proc_wait(t, &code, 300000000) != t) { mv_signal(t, MV_SIG_BREAK); mv_proc_wait(t, &code, 5000000); code = -1000; }
	int32_t f = mv_open("/ram/o", MV_O_RDONLY, 0), k = f >= 0 ? mv_read(f, out, sizeof out - 1) : 0;
	mv_close(f);
	out[k > 0 ? k : 0] = 0;
	times();
	int ok = code == want_code && !strcmp(out, want);
	say("traceroute %-40s %s\n", line, ok ? "ok" : "WRONG");
	if (!ok) { say("   got '%s' (code %ld, want %ld)\n", out, (long)code, (long)want_code); say("   not '%s'\n", want); bad++; }
}
static uint8_t elf[1000] __attribute__((aligned(4)));

int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[16] = "";
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t f = mv_open("/disk/mode.txt", MV_O_RDONLY, 0);
	if (f >= 0) { mv_read(f, mode, sizeof mode - 1); mv_close(f); }
	__mv_net_start();
	if (!strncmp(mode, "none", 4)) run("1.1.1.1", "traceroute: no ZiFi32: only it can do this (Karabas Mini G)\n", 1, 0);
	else if (!strncmp(mode, "left", 4)) run("1.1.1.1", "traceroute: the ZiFi32: not on a Wi-Fi network (Settings, Network)\n", 1, 0);
	else {
		struct mv_net_status s = { sizeof s };
		for (int i = 0; i < 300 && !(mv_net_status(&s) == 0 && s.joined & 1u << MV_NET_ESP32); i++) mv_sleep_us(50000);
		run("", "usage: traceroute [-m HOPS] HOST\n", 2, 0);
		run("-m 65 1.1.1.1", "traceroute: 65: not a number of hops (1 to 64)\nusage: traceroute [-m HOPS] HOST\n", 2, 0);
		run("near.test", "traceroute to near.test (1.1.1.1), 30 hops at most\n 1  192.168.1.1  N ms  N ms  *\n 2  *  *  *\n 3  1.1.1.1  N ms  N ms  N ms\n", 0, 0);
		run("-m 3 2.2.2.2", "traceroute to 2.2.2.2 (2.2.2.2), 3 hops at most\n 1  192.168.1.1  N ms  N ms  N ms\n"
			" 2  10.0.0.1  N ms  10.0.0.2  N ms  10.0.0.1  N ms\n 3  *  *  *\n2.2.2.2 did not answer within 3 hops\n", 1, 0);
		run("3.3.3.3", "traceroute to 3.3.3.3 (3.3.3.3), 30 hops at most\n 1  192.168.1.1  N ms  N ms  N ms\n 2  10.0.0.1  N ms  N ms  N ms  not let through\n", 1, 0);
		run("4.4.4.4", "traceroute to 4.4.4.4 (4.4.4.4), 30 hops at most\ntraceroute: the ZiFi32: no socket (error 105)\n", 1, 0);
		run("no.test", "traceroute: no.test: not found\n", 1, 0);
		run("a-name-of-thirty-characters.test", "traceroute: a-name-of-thirty-characters.test: the name is too long: give its address\n", 1, 0);
		run("2.2.2.2", "traceroute to 2.2.2.2 (2.2.2.2), 30 hops at most\n 1  192.168.1.1  N ms  N ms  N ms\n"
			" 2  10.0.0.1  N ms  10.0.0.2  N ms  10.0.0.1  N ms\n", 130, 1);
		memcpy(elf, "\177ELF", 4);
		memcpy(elf + 900, "SMBABI02", 8);
		int32_t fd = mv_net_module(elf, sizeof elf, "1.1.1.1 1");
		check("another module", fd >= 0, 1);
		run("1.1.1.1", "traceroute: the ZiFi32: busy: File Sharing, a sound or a download is at it\n", 1, 0);
		mv_close(fd);
	}
	mv_unlink("/ram/o");
	check("net ends", __mv_net_quit(), 0);
	check("fs ends", __mv_fs_quit(), 0);
	say("O70TRACE END %d WRONG\n", bad);
	return bad;
}
