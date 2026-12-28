/* О70.4 o70ssh, the first task of the OS image: fs, wm, net (the ESP8266 joined); the command ssh against tests/o70ssh/sshsrv.py: first with files
 * for its input and output (the key asked about, codes, stderr, a key that has changed), then typed into the terminal: the question, the password,
 * the shell raw, a new size of the window, ~. */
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
static int32_t ends(mv_tid_t t, uint32_t us)
{
	int32_t code = -1000;
	return mv_proc_wait(t, &code, us) == t ? code : -1000;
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
/* the network has answered: the machine runs faster than this PC's time, a server on it needs some of that too */
static void net_(void) { for (int k = 0; k < 12; k++) { emu("EMU REST 25\n"); mv_sleep_us(210000); } }

#define HOSTS "/disk/System/Settings/ssh_hosts.cfg"
#define P "47031"
static char out[40000];
static int32_t code;
static void put(const char *path, const char *s)
{
	int32_t f = mv_open(path, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	mv_write(f, s, (uint32_t)strlen(s));
	mv_close(f);
}
static int32_t get(const char *path)
{
	int32_t f = mv_open(path, MV_O_RDONLY, 0), n = f >= 0 ? mv_read(f, out, sizeof out - 1) : 0;
	mv_close(f);
	out[n > 0 ? n : 0] = 0;
	return n;
}
/* ssh with its input from a file; its output has each of want ("a|b"), its code */
static int32_t run(const char *line, const char *in, const char *want, int32_t want_code)
{
	char buf[200], w[600];
	const char *av[12];
	int n = 0;
	put("/ram/in", in);
	snprintf(buf, sizeof buf, "ssh %s", line);
	for (char *p = strtok(buf, " "); p && n < 11; p = strtok(0, " ")) av[n++] = p;
	av[n] = 0;
	int32_t i = mv_open("/ram/in", MV_O_RDONLY, 0), o = mv_open("/ram/o", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	struct mv_exec x = { sizeof x, "/disk/System/Bin/ssh.mvx", av, 0, "/ram", { i, o, o }, 0, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	mv_tid_t t = mv_exec(&x);
	mv_close(i);
	mv_close(o);
	code = -1000;
	if (mv_proc_wait(t, &code, 120000000) != t) { mv_signal(t, MV_SIG_BREAK); mv_proc_wait(t, &code, 5000000); code = -1000; }
	int32_t k = get("/ram/o");
	int ok = code == want_code;
	snprintf(w, sizeof w, "%s", want);
	for (char *p = strtok(w, "|"); p; p = strtok(0, "|")) if (!strstr(out, p)) { ok = 0; say("   missing '%s'\n", p); }
	say("ssh %-48s %6lu ms  %s\n", line, (unsigned long)((mv_time_us() - t0) / 1000), ok ? "ok" : "WRONG");
	if (!ok) { say("   got '%.200s' (code %ld, want %ld)\n", out, (long)code, (long)want_code); bad++; }
	return k;
}
static void until(const char *path) { struct mv_stat s = { .size = sizeof s }; for (int k = 0; k < 200 && mv_stat(path, &s); k++) mv_sleep_us(100000); }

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

	/* 1. files for its input and output */
	run("", "", "usage: ssh [-tT]", 2);
	run("-p 47039 user@127.0.0.1 x", "", "ssh: 127.0.0.1: ", 255);
	run("-p " P " user@127.0.0.1 x", "no\n", "is not known yet. Its RSA key is|SHA256:|the server's key is not accepted", 255);
	check("  not kept", get(HOSTS), 0);
	run("-p " P " user@127.0.0.1 hello world", "yes\nsecret\n", "(yes / no) user@127.0.0.1's password: [hello world]\n", 0);
	get(HOSTS);
	check("  its key kept", !strncmp(out, "127.0.0.1:" P " rsa-sha2-256 SHA256:", 36) && strlen(out) == 36 + 43 + 1, 1);
	run("-p " P " -l user 127.0.0.1 exit 7", "secret\n", "", 7);
	check("  nothing asked but the password", !strcmp(out, "user@127.0.0.1's password: "), 1);
	run("-p " P " user@127.0.0.1 cat", "secret\none\ntwo\n", "password: one\ntwo\n", 0);
	run("-p " P " user@127.0.0.1 err", "secret\n", "to out\n|to err\n", 0);
	run("-p " P " user@127.0.0.1 kill", "secret\n", "ssh: 127.0.0.1: KILL: the command was stopped", 255);
	int32_t n = run("-p " P " user@127.0.0.1 big 30000", "secret\n", "", 0);
	size_t h = strlen("user@127.0.0.1's password: "), miss = 0;
	for (uint32_t i = 0; i < 30000; i++) miss += (uint8_t)out[h + i] != (uint8_t)(i * 7 + (i >> 8));
	check("  30000 bytes", n == (int32_t)h + 30000 && !miss, 1);
	run("-p " P " user@127.0.0.1 x", "a\nb\nc\n", "Permission denied, please try again.|ssh: 127.0.0.1: permission denied", 255);
	put(HOSTS, "other:22 rsa-sha2-256 SHA256:x\n127.0.0.1:" P " rsa-sha2-256 SHA256:AAAA\n");
	run("-p " P " user@127.0.0.1 x", "yes\nsecret\n", "HAS CHANGED|it was  SHA256:AAAA|it is   SHA256:|the server's key is not accepted", 255);
	check("  no password asked for", strstr(out, "password") == 0, 1);
	put(HOSTS, "127.0.0.1:" P " ecdsa-sha2-nistp256 SHA256:x\n");
	run("-p " P " user@127.0.0.1 x", "", "HAS CHANGED|it was  SHA256:x", 255);     /* the kind it had is asked for */
	run("-p 47032 user@127.0.0.1 x", "", "is of no kind known here", 255);
	put(HOSTS, "127.0.0.1:47033 ecdsa-sha2-nistp256 SHA256:x\n");
	run("-p 47033 user@127.0.0.1 x", "yes\nsecret\n", "IS OF ANOTHER KIND|it was  ecdsa-sha2-nistp256 SHA256:x|it is   SHA256:|the server's key is not accepted", 255);
	check("  no question", strstr(out, "yes / no") == 0 && strstr(out, "password") == 0, 1);
	mv_unlink(HOSTS);

	/* 2. in the terminal */
	const char *av[] = { "term", "/disk/System/Bin/sh.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/term.mvx", av, 0, "/disk", { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	mv_sleep_us(1500000);
	type("ssh -p " P " user@127.0.0.1\n");
	mv_sleep_us(12000000); net_();
	shot("s1");
	type("yes\n");
	mv_sleep_us(3000000); net_();
	type("secret\n");
	mv_sleep_us(1000000); net_();
	type("hello\n"); net_();
	keys("EMU KEYS 224 6 6u 224u\n"); net_();               /* Ctrl+C: the server's */
	type("size\n"); net_();
	point(40 + 666 + 2, 46 + 434 + 2, 0);
	point(40 + 666 + 2, 46 + 434 + 2, 1);
	point(40 + 666 + 2 - 80, 46 + 434 + 2 - 48, 1);
	point(40 + 666 + 2 - 80, 46 + 434 + 2 - 48, 0);
	mv_sleep_us(1000000); net_();
	shot("s2");
	type("exit\n"); net_();
	type("echo $? > /ram/c.txt\n");
	until("/ram/c.txt");
	mv_sleep_us(500000);
	get("/ram/c.txt");
	check("exit: the code of its shell", !strcmp(out, "3\n"), 1);
	type("ssh -p " P " user@127.0.0.1\n");
	mv_sleep_us(12000000); net_();
	type("secret\n");
	mv_sleep_us(1000000); net_();
	type("a~.b\n"); net_();                                  /* not after Enter: the server's */
	type("~~x\n"); net_();
	type("~."); net_();
	shot("s3");
	type("exit\n");
	check("the shell ends", ends(t, 5000000), 0);
	mv_sleep_us(100000);
	check("  nothing left", in_use(), 0);
	mv_unlink("/ram/in"); mv_unlink("/ram/o"); mv_unlink("/ram/c.txt");
	say("O70SSH END %d WRONG\n", bad);
	__mv_net_quit();
	__mv_wm_quit(0);
	__mv_fs_quit();
	return bad;
}
