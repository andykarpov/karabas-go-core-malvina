/* Н1.3 n1tlsc, the first task of the OS image: c and tls from the pack, the fs and net tasks, then the program
 * /disk/tlsprog.mvx with the mode in /disk/mode.txt (run.sh); its output goes to the console. "N1TLSC END <code>". */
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

static void say(const char *f, ...)
{
	char b[256];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[32] = "main";
	int32_t code = -1000;
	if (__mv_lib_preload("c") || __mv_fs_start() || __mv_net_start()) { say("N1TLSC: no start\n"); goto end; }
	int32_t f = mv_open("/disk/mode.txt", MV_O_RDONLY, 0);
	int32_t n = f >= 0 ? mv_read(f, mode, sizeof mode - 1) : -1;
	if (n > 0) { mode[n] = 0; while (n && (mode[n - 1] == '\n' || mode[n - 1] == ' ')) mode[--n] = 0; }
	mv_close(f);
	struct mv_net_status st = { sizeof st };
	for (int i = 0; i < 500; i++) {         /* joined (the emulator's module: its network after a reset) */
		mv_net_status(&st);
		if (st.joined) break;
		mv_sleep_us(10000);
	}
	say("n1tlsc: joined %lu, speed %lu\n", (unsigned long)st.joined, (unsigned long)st.speed);
	uint64_t t0 = mv_time_us();
	const char *av[] = { "tlsprog", mode, 0 };
	struct mv_exec x = { sizeof x, "/disk/tlsprog.mvx", av, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t c = mv_exec(&x);
	if (c < 0 || mv_proc_wait(c, &code, MV_FOREVER) != c) code = c < 0 ? c : -1001;
	say("n1tlsc: %s: %lu ms of machine time\n", mode, (unsigned long)((mv_time_us() - t0) / 1000));
end:
	__mv_net_quit();
	__mv_fs_quit();
	say("N1TLSC END %ld\n", (long)code);
	return 0;
}
