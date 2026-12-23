/* О6.1: the desktop to use on the board (no checks): the menu at the sign (the programs of /disk/Programs), the
 * Dock's pins (/disk/System/Settings/dock.cfg), menus with icons, scrolled; the programs of autostart.cfg opened at the
 * start (О26; none at first), the rest by the mouse; О7.5: snd runs (the player, the
 * volume in the top bar, the system sounds); О8: the boot ROM's boot screen goes on with the start's steps until the
 * desktop; Н1.2: the net task (the ESP8266 looked for without waiting). Runs until the machine is reset. */
#include <stdarg.h>
#include <stdio.h>
#include "exec.h"
#include "dos.h"
#include "libs.h"

void __mv_kdebug(const char *s);
void __mv_stage(const char *s);         /* О47: shown when the start takes long (kernel/diag.c) */
int32_t __mv_fs_start(void);
int32_t __mv_state_start(void);         /* О23: the settings on SD2 (os/dos/fs.h) */
int32_t __mv_wm_start(void);
int32_t __mv_snd_start(void);
int32_t __mv_net_start(void);
mv_err_t __mv_wm_desktop(int32_t on);
int32_t __mv_sys_up(void);              /* О31: a system of the SD2 card came up: started without a trial from now on */
int32_t __mv_wm_autostart(void);        /* О26: the programs of autostart.cfg */
mv_err_t __mv_wm_boot(int32_t step);   /* О8: the boot screen's steps (os/wm/wmsrv.h WM_BOOT_*) */
static void say(const char *f, ...)
{
	char b[200];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	__mv_stage("the C library");
	long c = __mv_lib_preload("c");
	__mv_stage("the disk image");
	long fs = __mv_fs_start(), st = __mv_state_start();
	__mv_stage("the windows and the locale");
	long wm = __mv_wm_start();   /* in this order: wm reads locale.cfg
	                                        * from the disk (О6.3; the arguments of one call: any order, gcc took wm first) */
	__mv_stage("the sound");
	__mv_wm_boot(1);                        /* О8: «Звук…» on the boot screen */
	say("o6demo: the settings on SD2: %ld, at %lu ms\n", st, (unsigned long)(mv_time_us() / 1000));
	long snd = __mv_snd_start();            /* О7.5: the sound (sound.cfg read: the disk is there) */
	__mv_stage("the network");
	long net = __mv_net_start();            /* Н1.2: does not wait for the module (the calls do) */
	__mv_stage("the desktop");
	__mv_wm_boot(2);                        /* «Рабочий стол…» */
	say("o6demo: c %ld, fs %ld, wm %ld, snd %ld, net %ld\n", c, fs, wm, snd, net);
	say("o6demo: desktop %ld\n", (long)__mv_wm_desktop(1));
	__mv_stage("the mark that the system works");
	__mv_sys_up();
	__mv_stage(0);
	say("o6demo: started at the start: %ld\n", (long)__mv_wm_autostart());   /* О26: autostart.cfg */
	for (;;) mv_sleep_us(10000000);
}
