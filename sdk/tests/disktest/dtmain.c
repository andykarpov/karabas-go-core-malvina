/* disktest in the emulator, the first task of the OS image: /disk/args.txt is its command line, its output on the debug console */
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "libs.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);

int32_t k_init_task(void *arg)
{
	static char line[300], b[2000];
	const char *av[12];
	int n = 0;
	int32_t code = -1, r;
	(void)arg;
	__mv_lib_preload("c");
	__mv_fs_start();
	__mv_net_start();
	struct mv_net_status s = { .size = sizeof s };
	for (int k = 0; k < 300 && !(mv_net_status(&s) == 0 && s.joined); k++) mv_sleep_us(50000);
	int32_t f = mv_open("/disk/args.txt", MV_O_RDONLY, 0);
	mv_read(f, line, sizeof line - 1);
	mv_close(f);
	for (char *p = strtok(line, " \n"); p && n < 11; p = strtok(0, " \n")) av[n++] = p;
	av[n] = 0;
	f = mv_open("/ram/o", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	struct mv_exec x = { sizeof x, "/disk/disktest.mvx", av, 0, "/ram", { f, f, f }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	mv_close(f);
	if (t >= 0) mv_proc_wait(t, &code, 600000000);
	f = mv_open("/ram/o", MV_O_RDONLY, 0);
	while ((r = mv_read(f, b, sizeof b - 1)) > 0) { b[r] = 0; __mv_kdebug(b); }
	mv_close(f);
	__mv_net_quit();
	__mv_fs_quit();
	snprintf(b, sizeof b, "DISKTEST CODE %ld\n", (long)code);
	__mv_kdebug(b);
	return 0;
}
