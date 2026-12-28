/* О70.3 o70ftp, the first task of the OS image: fs, wm, net (the ESP8266 joined), Malvina Commander in the terminal, an FTP server in its right
 * panel (sketch o70-mcftp.png): the volumes with the servers, the dialog, a wrong password, folders both ways, "taken", F6 F7 F8 there, F3, ".."
 * off the server, mc.cfg; an idle connection dropped, a copy stopped. What came to the server: run.sh. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "net.h"
#include "libs.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
int32_t __mv_wm_start(void);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);
mv_err_t __mv_wm_desktop(int32_t on);
mv_err_t __mv_fs_quit(void);
mv_err_t __mv_wm_quit(int32_t);
void __mv_stream_count(uint32_t *nobj, uint32_t *nends);

static int bad;
static void say(const char *f, ...)
{
	char b[300];
	va_list a;
	va_start(a, f);
	vsnprintf(b, sizeof b, f, a);
	va_end(a);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-52s %ld  %s\n", what, got, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static long in_use(void) { uint32_t a, b; __mv_stream_count(&a, &b); return (long)(a * 1000 + b); }
static void emu(const char *s) { __mv_kdebug(s); mv_sleep_us(40000); }
static void keys(const char *s) { emu(s); mv_sleep_us(250000); }
extern int32_t __mv_wm_pointer[2];
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) mv_sleep_us(1000);
	mv_sleep_us(60000);
}
static void shot(const char *name)
{
	point(0, 0, 0);
	mv_sleep_us(300000);
	say("O65SHOT %s 40 46 668 436\n", name);
	char b[40];
	snprintf(b, sizeof b, "EMU SHOTS 1 %s\n", name);
	emu(b);
	mv_sleep_us(100000);
}
static char fb[2048];
static const char *slurp(const char *path)    /* a file as a string ("" none), then removed */
{
	fb[0] = 0;
	int32_t f = mv_open(path, MV_O_RDONLY, 0);
	if (f < 0) return fb;
	int32_t n = mv_read(f, fb, sizeof fb - 1);
	mv_close(f);
	fb[n > 0 ? n : 0] = 0;
	mv_unlink(path);
	return fb;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-52s %s  %s\n", what, got, ok ? "ok" : "WRONG");
	if (!ok) { say("    want %s\n", want); bad++; }
}
static int32_t ends(mv_tid_t t, uint32_t us)
{
	int32_t code = -1000;
	return mv_proc_wait(t, &code, us) == t ? code : -1000;
}
#define MC_CFG "/disk/System/Settings/mc.cfg"
static mv_tid_t mc(void)
{
	const char *av[] = { "term", "/disk/System/Bin/mc.mvx", "/disk/T", "/ram", 0 };
	struct mv_exec x = { sizeof x, "/disk/term.mvx", av, 0, "/disk", { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
/* a line typed on the US layout, key by key (HID usage codes) */
static void type(const char *s)
{
	static const char plain[] = "abcdefghijklmnopqrstuvwxyz1234567890\n\033\b\t -=[]\\\001;'`,./";
	static const char shift[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\n\033\b\t _+{}|\001:\"~<>?";
	for (; *s; s++) {
		const char *p = strchr(plain, *s);
		int sh = 0;
		if (!p) { p = strchr(shift, *s); sh = 1; }
		if (!p) continue;
		int k = 4 + (int)(p - (sh ? shift : plain));
		if (sh) say("EMU KEYS 225 %d %du 225u\n", k, k);
		else say("EMU KEYS %d %du\n", k, k);
		mv_sleep_us(30000);
	}
}
#define T0 1796810400                   /* 09.12.26 10:00 */
static void file(const char *p, uint32_t bytes, int64_t t)
{
	static char z[1024];
	memset(z, 'x', sizeof z);
	int32_t f = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	while (f >= 0 && bytes) { uint32_t n = bytes < sizeof z ? bytes : sizeof z; mv_write(f, z, n); bytes -= n; }
	if (f >= 0) mv_close(f);
	mv_utime(p, t);
}
static long size(const char *p) { struct mv_stat s = { .size = sizeof s }; return mv_stat(p, &s) ? -1 : (long)s.bytes; }
static long mtime(const char *p) { struct mv_stat s = { .size = sizeof s }; return mv_stat(p, &s) ? -1 : (long)s.mtime; }
static int wait_size(const char *p, long n) { for (int k = 0; k < 300 && size(p) != n; k++) mv_sleep_us(50000); return size(p) == n; }
static int entries(const char *dir)
{
	struct mv_dirent e = { .size = sizeof e };
	int n = 0;
	int32_t d = mv_opendir(dir);
	while (d >= 0 && mv_readdir(d, &e) == 0) n += strcmp(e.name, ".") && strcmp(e.name, "..");
	mv_close(d);
	return n;
}
#define UP "82 82u "
#define DOWN "81 81u "
#define ENTER "40 40u "
#define ALTF2 "226 59 59u 226u "
#define HOME "74 74u "
/* the network has answered: the machine runs faster than this PC's time, a server on it needs some of that too */
static void net_(void) { for (int k = 0; k < 12; k++) { emu("EMU REST 25\n"); mv_sleep_us(210000); } }
static void server(const char *port, const char *user, const char *pass)        /* the dialog's fields, from the first */
{
	type("127.0.0.1"); keys("EMU KEYS " DOWN "\n");
	type(port); keys("EMU KEYS " DOWN "\n");
	if (user) type(user);
	keys("EMU KEYS " DOWN "\n");
	if (pass) type(pass);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task", __mv_fs_start(), 0);
	check("the wm task", __mv_wm_start(), 0);
	check("the net task", __mv_net_start(), 0);
	__mv_wm_desktop(1);
	struct mv_net_status st = { sizeof st };
	for (int k = 0; k < 300 && !(mv_net_status(&st) == 0 && st.joined); k++) mv_sleep_us(50000);
	check("the network", st.joined != 0, 1);
	mv_mkdir("/disk/T", 0);
	mv_mkdir("/disk/T/up", 0);
	mv_mkdir("/disk/T/up/in", 0);
	file("/disk/T/up/in/one.txt", 100, T0);
	file("/disk/T/readme.txt", 4714, T0 - 3600);
	mv_utime("/disk/T/up", T0);
	mv_utime("/disk/T", T0);
	mv_unlink(MC_CFG);

	/* 1. the volumes, another server, a wrong password, then in (the password kept) */
	mv_tid_t t = mc();
	check("mc starts", t > 0, 1);
	net_();
	keys("EMU KEYS " ALTF2 "\n");
	shot("f1");
	type("4");
	server("47021", "user", "wrong");
	shot("f2");
	type("\n");
	net_();
	shot("f3");                             /* the name or the password is wrong */
	type("\n");
	keys("EMU KEYS " ALTF2 "\n");
	type("4");
	server("47021", "user", "secret");
	type("\t\t \n");                        /* the folder, the box: remember */
	net_();
	shot("f4");                             /* the server in the panel */

	/* 2. a folder and a file here: F5 */
	keys("EMU KEYS " HOME DOWN "73 73u 73 73u 62 62u\n");
	shot("f5");
	type("\n");
	check("F5: the file here", wait_size("/disk/T/big.bin", 200000), 1);
	check("  the folder in the folder", wait_size("/disk/T/sub/deep/x y.bin", 5000), 1);
	net_();
	check("  its time (the listing has the day)", mtime("/disk/T/big.bin"), 1672617600);
	check("  the empty one", size("/disk/T/sub/empty") >= 0, 1);
	/* 3. there: a file that is there already, a folder */
	keys("EMU KEYS 43 43u " HOME DOWN DOWN "73 73u 77 77u 73 73u 62 62u\n");      /* Tab; up, the last: readme.txt */
	shot("f6");
	type("\n");
	net_();
	shot("f7");                             /* taken */
	type("\n");
	net_();
	shot("f8");                             /* read again: up, readme.txt of 4714 */
	/* 4. F7, F6, F8 there */
	keys("EMU KEYS 43 43u 64 64u\n");
	type("made\n");
	net_();
	keys("EMU KEYS 63 63u\n");
	shot("f9");                             /* F6: a name */
	type("ren\n");
	net_();
	keys("EMU KEYS 65 65u\n");
	shot("f10");                            /* F8: for good, Cancel first */
	keys("EMU KEYS 80 80u " ENTER "\n");
	net_();
	/* 5. F3: the copy in /ram, F3: it goes; F4: no */
	keys("EMU KEYS 77 77u 60 60u\n");       /* the last: Привет мир.txt */
	net_();
	shot("f11");
	check("F3: its copy", entries("/ram"), 1);
	keys("EMU KEYS 60 60u\n");
	mv_sleep_us(200000);
	check("  F3: gone", entries("/ram"), 0);
	keys("EMU KEYS 61 61u\n");
	shot("f12");                            /* F4: to a disk first */
	type("\n");
	/* 6. the command line is on a disk; into a folder, back by "..", off the server */
	type("pwd > /disk/p.txt\n");
	net_();
	check_s("a command: in the other panel's folder", slurp("/disk/p.txt"), "/disk/T\n");
	keys("EMU KEYS " HOME DOWN ENTER "\n");
	net_();
	shot("f13");                            /* sub */
	keys("EMU KEYS " HOME ENTER "\n");
	net_();
	keys("EMU KEYS " HOME ENTER "\n");
	net_();
	keys("EMU KEYS " ALTF2 "\n");
	shot("f14");                            /* /ram again; the server in the list */
	/* 7. another server: MLSD, anonymous; it drops the connection at the 4th folder: in again, nothing seen of it */
	type("5");
	server("47022", 0, 0);
	type("\n");
	net_();
	for (int k = 0; k < 4; k++) { keys(k & 1 ? "EMU KEYS " HOME ENTER "\n" : "EMU KEYS " HOME DOWN ENTER "\n"); net_(); }
	shot("f15");
	/* 8. a slow one: the progress, Esc: nothing left */
	keys("EMU KEYS " ALTF2 "\n");
	type("6");
	server("47023", 0, 0);
	type("\n");
	net_();
	mv_unlink("/disk/T/big.bin");
	keys("EMU KEYS " HOME DOWN DOWN "62 62u\n");
	type("\n");
	net_();
	shot("f16");
	keys("EMU KEYS 41 41u\n");
	net_();
	check("Esc: stopped, no part of it", size("/disk/T/big.bin"), -1);
	keys("EMU KEYS 224 21 21u 224u\n");     /* Ctrl+R: connected again */
	net_();
	shot("f17");
	keys("EMU KEYS 67 67u\n");
	check("F10: mc ends", ends(t, 5000000), 0);
	mv_sleep_us(100000);
	check("  nothing left", in_use(), 0);
	const char *c = slurp(MC_CFG);
	check("mc.cfg: the server used last", strstr(c, "\nftp.1 = 127.0.0.1:47023/\n") != 0, 1);
	check("  before it", strstr(c, "\nftp.2 = 127.0.0.1:47022/\n") != 0, 1);
	check("  the panel's folder is the one before the server", strstr(c, "\nright = /ram\n") != 0, 1);

	/* 9. the last servers in mc.cfg: a name with its password: in at once; without: asked */
	int32_t f = mv_open(MC_CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	c = "ftp.1 = user:secret@127.0.0.1:47021/sub/deep\nftp.2 = user@127.0.0.1:47022\n";
	mv_write(f, c, (uint32_t)strlen(c));
	mv_close(f);
	t = mc();
	net_();
	keys("EMU KEYS " ALTF2 "\n");
	shot("f18");
	type("4");
	net_();
	shot("f19");                            /* its folder */
	keys("EMU KEYS " ALTF2 "\n");
	type("5");
	shot("f20");                            /* the caret on the password */
	keys("EMU KEYS 41 41u\n");
	keys("EMU KEYS 67 67u\n");
	check("F10: mc ends", ends(t, 5000000), 0);
	mv_sleep_us(100000);
	check("  nothing left", in_use(), 0);
	c = slurp(MC_CFG);
	check("mc.cfg: the password kept", strstr(c, "\nftp.1 = user:secret@127.0.0.1:47021/sub/deep\n") != 0, 1);
	say("O70FTP END %d WRONG\n", bad);
	__mv_net_quit();
	__mv_wm_quit(0);
	__mv_fs_quit();
	return bad;
}
