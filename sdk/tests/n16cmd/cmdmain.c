/* Н1.6 n16cmd, the first task of the OS image: the network commands of apps/cmd (ping, host, nslookup, ifconfig,
 * wget, curl, nc, date -n) run from /disk (stdout and stderr to /ram/o) against the emulator's ESP8266 / ZiFi32 and
 * servers on the PC (tests/n16cmd/servers.py: their ports in /disk/ports.txt). /disk/mode.txt:
 *   esp   the ESP8266 joined, no ZiFi32: http, https (lib tls, the CA of tests/n1tlsc), gopher over sockets
 *   zifi  both joined: wget / curl through the ZiFi32 (its https:// = plain HTTP to that port: the ZiFi's User-Agent)
 *   none  the ESP8266 not joined, no ZiFi32: every command says so */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "locale.h"
#include "libs.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);

static int bad;
static void say(const char *f, ...)
{
	char b[400];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-56s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static const char *vis(const char *s)
{
	static char v[1200];
	size_t n = 0;
	for (; *s && n < sizeof v - 6; s++) {
		if (*s == '\n') { v[n++] = '\\'; v[n++] = 'n'; }
		else if (*s == '\r') { v[n++] = '\\'; v[n++] = 'r'; }
		else if ((unsigned char)*s < 32) n += (size_t)snprintf(v + n, 6, "^%c", *s + '@');
		else v[n++] = *s;
	}
	v[n] = 0;
	return v;
}

/* a command /disk/<name>.mvx with argv from a line (spaces split), stdin a file of /ram (or a descriptor) */
static char out[8000];
static int32_t code;
static mv_tid_t start(const char *line, int32_t in)
{
	static char buf[300];
	static const char *av[12];
	snprintf(buf, sizeof buf, "%s", line);
	int n = 0;
	for (char *p = strtok(buf, " "); p && n < 11; p = strtok(0, " ")) av[n++] = p;
	av[n] = 0;
	static char path[64];
	snprintf(path, sizeof path, "/disk/%s.mvx", av[0]);
	mv_unlink("/ram/o");
	int32_t f = mv_open("/ram/o", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	int32_t own = in >= 0 ? in : mv_open("/ram/in", MV_O_RDONLY, 0);
	struct mv_exec x = { sizeof x, path, av, 0, "/ram", { own, f, f }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	mv_close(f);
	if (in < 0 && own >= 0) mv_close(own);
	return t;
}
static const char *finish(mv_tid_t t, uint32_t secs)
{
	code = -1000;
	if (t >= 0 && mv_proc_wait(t, &code, secs * 1000000u) != t) { say("   (still running: stopped)\n"); mv_signal(t, MV_SIG_BREAK); mv_proc_wait(t, &code, 5000000); code = -1000; }
	int32_t f = mv_open("/ram/o", MV_O_RDONLY, 0);
	int32_t n = f >= 0 ? mv_read(f, out, sizeof out - 1) : 0;
	mv_close(f);
	out[n > 0 ? n : 0] = 0;
	return out;
}
static void stdin_is(const char *s)
{
	int32_t f = mv_open("/ram/in", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	mv_write(f, s, (uint32_t)strlen(s));
	mv_close(f);
}
/* the output: exactly want (exact), or has every piece of want ("a|b|c": each a substring) */
static void run(const char *line, const char *want, int exact, int32_t want_code, uint32_t secs)
{
	uint64_t t0 = mv_time_us();
	const char *got = finish(start(line, -1), secs);
	int ok = code == want_code;
	if (exact) ok = ok && !strcmp(got, want);
	else {
		char w[400];
		snprintf(w, sizeof w, "%s", want);
		for (char *p = strtok(w, "|"); p; p = strtok(0, "|")) if (!strstr(got, p)) { ok = 0; say("   missing '%s'\n", vis(p)); }
	}
	char what[80];
	snprintf(what, sizeof what, "%.50s", line);
	say("%-56s %5lu ms  %s\n", what, (unsigned long)((mv_time_us() - t0) / 1000), ok ? "ok" : "WRONG");
	if (!ok) { say("   got  '%s' (code %ld)\n", vis(got), (long)code); say("   want '%s' (code %ld)\n", vis(want), (long)want_code); bad++; }
}
/* a file of /ram: its size and whether it has the servers' pattern */
static long file_pattern(const char *path)
{
	int32_t f = mv_open(path, MV_O_RDONLY, 0);
	if (f < 0) return f;
	static uint8_t b[2048];
	long n = 0;
	int ok = 1;
	for (int32_t k; (k = mv_read(f, b, sizeof b)) > 0;)
		for (int32_t j = 0; j < k; j++, n++) if (b[j] != (uint8_t)((n * 7 + (n >> 8)) & 255)) ok = 0;
	mv_close(f);
	mv_unlink(path);
	return ok ? n : -n - 1;
}
static uint32_t links(void)
{
	struct mv_net_status s = { .size = sizeof s };
	return mv_net_status(&s) == 0 ? s.links : 99;
}

static unsigned long P_H, P_S, P_G, P_L, P_U, P_N, P_T, P_F;
static int64_t now;
static char mode[8];

static void esp(void)
{
	char c[160];
	run("ifconfig", "esp8266  joined \"simnet\"  inet |links 0 of 5\nzifi32   not on this board\n", 0, 0, 5);
	run("ifconfig x", "usage: ifconfig", 0, 2, 5);
	run("host localhost", "localhost has address 127.0.0.1\n", 1, 0, 10);
	run("host nosuch.invalid localhost", "host: nosuch.invalid: not found\nlocalhost has address 127.0.0.1\n", 1, 1, 10);
	/* the real module on a name unknown: no answer within net.c's 10 s, DNS Fail later (esp8266.c: *.slow, 15 s), "busy p..."
	 * meanwhile: the next name must wait for it, not take its DNS Fail (board, 2026-12-13) */
	run("host x.slow localhost", "host: x.slow: not found (no answer from the DNS)\nlocalhost has address 127.0.0.1\n", 1, 1, 60);
	run("host", "usage: host NAME...", 0, 2, 5);
	run("nslookup localhost", "Name:    localhost\nAddress: 127.0.0.1\n", 1, 0, 10);
	run("ping -c 2 localhost", "PING localhost (127.0.0.1)\nreply from 127.0.0.1: seq=1 time=|reply from 127.0.0.1: seq=2 time=|--- localhost ping ---\n2 sent, 2 received, 0% lost\nmin/avg/max = ", 0, 0, 10);
	run("ping -c 0 localhost", "ping: 0: not a count", 0, 2, 5);
	run("ping nosuch.invalid", "ping: nosuch.invalid: ", 0, 1, 10);
	/* Ctrl+C: the summary of what was sent */
	uint64_t t0 = mv_time_us();
	mv_tid_t t = start("ping localhost", -1);
	mv_sleep_us(2500000);
	mv_signal(t, MV_SIG_BREAK);
	finish(t, 5);
	check("ping, Ctrl+C after 2.5 s: code 0", code, 0);
	check("  3 sent, 3 received", strstr(out, "3 sent, 3 received, 0% lost\n") != 0, 1);
	check("  stopped at once (< 3 s)", mv_time_us() - t0 < 3000000, 1);

	snprintf(c, sizeof c, "wget http://localhost:%lu/len/5000", P_H);
	run(c, "wget: http://localhost:|/len/5000 -> 5000\n|wget: 5000: 5000 bytes in |, ESP8266\n", 0, 0, 20);
	check("  /ram/5000: 5000 bytes, the pattern", file_pattern("/ram/5000"), 5000);
	snprintf(c, sizeof c, "wget -q -O f http://localhost:%lu/302", P_H);
	run(c, "", 1, 0, 20);
	check("  a redirect followed: 10 bytes", file_pattern("/ram/f"), 10);
	snprintf(c, sizeof c, "wget -O f http://localhost:%lu/302", P_H);
	run(c, "wget: redirected to http://localhost:|/len/10\n", 0, 0, 20);
	mv_unlink("/ram/f");
	snprintf(c, sizeof c, "wget -q http://localhost:%lu/loop", P_H);
	run(c, "wget: localhost: too many redirects\n", 1, 1, 30);
	snprintf(c, sizeof c, "wget -O f http://localhost:%lu/loop", P_H);
	run(c, "wget: localhost: too many redirects\n", 0, 1, 30);
	int nr = 0;
	for (const char *p = out; (p = strstr(p, "redirected to")); p++) nr++;
	check("  5 redirects followed", nr, 5);
	snprintf(c, sizeof c, "wget -q -O f http://localhost:%lu/nolen/3000", P_H);
	run(c, "", 1, 0, 20);
	check("  no length: 3000 bytes", file_pattern("/ram/f"), 3000);
	snprintf(c, sizeof c, "wget -q -O f http://localhost:%lu/cut/1000", P_H);
	run(c, "wget: cut: 500 of 1000 bytes came\n", 1, 1, 20);
	check("  the part kept: 500", file_pattern("/ram/f"), 500);
	snprintf(c, sizeof c, "wget -q http://localhost:%lu/404", P_H);
	run(c, "wget: localhost: HTTP 404\n", 1, 1, 20);
	check("  no file", mv_open("/ram/404", MV_O_RDONLY, 0), MV_ENOENT);
	snprintf(c, sizeof c, "wget -q -O f http://localhost:%lu/", P_N);
	run(c, "wget: localhost: ", 0, 1, 20);
	run("wget ftp://x/y", "wget: ftp://x/y: not a URL (https://, http://, gopher://)\nusage: wget", 0, 2, 5);
	run("wget http://localhost:99999/", "not a URL", 0, 2, 5);
	snprintf(c, sizeof c, "curl http://localhost:%lu/ua", P_H);
	run(c, "User-Agent: Malvina-curl\n", 1, 0, 20);
	snprintf(c, sizeof c, "curl -s http://localhost:%lu/404", P_H);
	run(c, "", 1, 1, 20);
	snprintf(c, sizeof c, "curl -o f http://localhost:%lu/len/100", P_H);
	run(c, "", 1, 0, 20);
	check("  curl -o: 100 bytes", file_pattern("/ram/f"), 100);
	snprintf(c, sizeof c, "curl gopher://localhost:%lu/0hello", P_G);
	run(c, "gopher hello\r\n.\r\n", 1, 0, 20);
	/* https through lib tls: the name in the certificate (localhost), then one it does not have (127.0.0.1) */
	snprintf(c, sizeof c, "curl https://localhost:%lu/ua", P_S);
	run(c, "User-Agent: Malvina-curl\n", 1, 0, 120);
	snprintf(c, sizeof c, "wget -O f https://localhost:%lu/len/20000", P_S);
	run(c, "wget: no ZiFi32: TLS here|wget: f: 20000 bytes in ", 0, 0, 120);
	check("  https: 20000 bytes", file_pattern("/ram/f"), 20000);
	snprintf(c, sizeof c, "curl https://127.0.0.1:%lu/ua", P_S);
	run(c, "curl: 127.0.0.1: TLS: the certificate is for another name\n", 1, 1, 120);
	/* Ctrl+C in the middle of a slow download */
	snprintf(c, sizeof c, "wget -q -O f http://localhost:%lu/slow/20000", P_H);
	t = start(c, -1);
	struct mv_stat st = { .size = sizeof st };
	for (int k = 0; k < 600 && !(mv_stat("/ram/f", &st) == 0 && st.bytes > 0); k++) mv_sleep_us(50000);   /* the PC's 0.5 s */
	mv_signal(t, MV_SIG_BREAK);
	finish(t, 5);
	check("wget, Ctrl+C in a slow download: 130", code, 130);
	long part = file_pattern("/ram/f");
	say("  (the part: %ld bytes)\n", part);
	check("  a part of it in the file", part > 0 && part < 20000, 1);

	/* nc: a line and its answer, UDP, refused, Ctrl+C while waiting */
	stdin_is("hi there\n");
	snprintf(c, sizeof c, "nc localhost %lu", P_L);
	run(c, "got hi there\n", 1, 0, 20);
	stdin_is("abc");
	snprintf(c, sizeof c, "nc -u localhost %lu", P_U);
	run(c, "u:abc", 1, 0, 20);
	snprintf(c, sizeof c, "nc localhost %lu", P_N);
	run(c, "nc: localhost: ", 0, 1, 20);
	run("nc localhost", "usage: nc [-u] HOST PORT", 0, 2, 5);
	int32_t pp[2];
	mv_pipe(pp);
	snprintf(c, sizeof c, "nc localhost %lu", P_L);
	t = start(c, pp[0]);
	mv_close(pp[0]);
	mv_sleep_us(2000000);
	mv_signal(t, MV_SIG_BREAK);
	finish(t, 5);
	mv_close(pp[1]);
	check("nc waiting for stdin, Ctrl+C: 130", code, 130);

	/* telnet: the options, the login typed after the prompt came (a pipe), 0xFF both ways, Ctrl+] q, refused */
	static const char *const tl[3] = { "andy\n", "a\xff" "b\n", "\x1dq" };
	static const char *const tw[3] = {
		"Trying localhost...\nConnected to localhost.\nEscape character is '^]'.\nlogin: andy\r\nhello andy tt=VT100 naws=80x24 do=1,3 will=24,31\r\n\nConnection closed by foreign host.\n",
		"login: a\xff" "b\r\nhello a\xff" "b tt=VT100 ",
		"login: \nConnection closed.\n" };
	for (int k = 0; k < 3; k++) {
		int32_t pi[2], po[2];                   /* stdin and stdout: pipes (a file of /ram shows nothing before its close) */
		mv_pipe(pi);
		mv_pipe(po);
		const char *av[] = { "telnet", "localhost", 0, 0 };
		char ps[8];
		snprintf(ps, sizeof ps, "%lu", P_T);
		av[2] = ps;
		struct mv_exec x = { sizeof x, "/disk/telnet.mvx", av, 0, "/ram", { pi[0], po[1], po[1] }, 0, MV_PRI_NORMAL, { 0 } };
		t = mv_exec(&x);
		mv_close(pi[0]);
		mv_close(po[1]);
		size_t n = 0;
		int seen = 0, sent = 0;
		for (int j = 0; j < 800; j++) {         /* «login: » in the output: then typed; to the end */
			struct mv_pollfd pf = { po[0], MV_POLL_IN, 0 };
			if (mv_poll(&pf, 1, 25000) <= 0) continue;
			int32_t r = mv_read(po[0], out + n, (uint32_t)(sizeof out - 1 - n));
			if (r <= 0) break;
			n += (size_t)r;
			out[n] = 0;
			if (!sent && strstr(out, "login: ")) { seen = 1; sent = 1; mv_write(pi[1], tl[k], (uint32_t)strlen(tl[k])); mv_close(pi[1]); }
		}
		if (!sent) mv_close(pi[1]);
		mv_close(po[0]);
		code = -1000;
		if (mv_proc_wait(t, &code, 5000000) != t) { mv_signal(t, MV_SIG_BREAK); mv_proc_wait(t, &code, 5000000); }
		int ok = seen && code == 0 && (k == 0 ? !strcmp(out, tw[k]) : strstr(out, tw[k]) != 0);
		say("%-56s %s\n", k == 0 ? "telnet: options, login" : k == 1 ? "telnet: 0xFF both ways" : "telnet: Ctrl+] q", ok ? "ok" : "WRONG");
		if (!ok) { say("   got  '%s' (code %ld, login seen %d)\n", vis(out), (long)code, seen); say("   want '%s'\n", vis(tw[k])); bad++; }
	}
	snprintf(c, sizeof c, "telnet localhost %lu", P_N);
	run(c, "Trying localhost...\n|telnet: localhost: ", 0, 1, 20);
	run("telnet", "usage: telnet HOST [PORT]", 0, 2, 5);

	/* ftp: a session from stdin (the commands, the password of «user» on the next line), transfers both ways */
	stdin_is("pwd\nls\ndir pub\ncd pub\npwd\ncd nope\ncdup\nget hello.txt\nget big.bin b.bin\nput b.bin up.bin\n"
	         "get up.bin u2.bin\nget nosuch\nfrob\nuser andy\nsecret\npwd\nquit\n");
	snprintf(c, sizeof c, "ftp localhost %lu", P_F);
	run(c, "Connected to localhost.\n220-Welcome to the Malvina test FTP\n220 ready\n331 Password, please.\n230 Logged in.\n200 Type set to I.\n"
	       "|257 \"/\"\n|big.bin\r\nhello.txt\r\nmy notes.txt\r\npub\r\n226 Done.\n|227 Entering Passive Mode|250 OK.\n|257 \"/pub\"\n"
	       "|550 No such directory.\n|10 bytes in |20000 bytes in |550 No such file.\n|ftp: frob: not a command"
	       "|Password: 230 Logged in.\n200 Type set to I.\nftp> 257 \"/\"\n|221 Bye.\n", 0, 0, 60);
	{
		int32_t f = mv_open("/ram/hello.txt", MV_O_RDONLY, 0);
		char hb[32] = "";
		int32_t n = f >= 0 ? mv_read(f, hb, sizeof hb - 1) : 0;
		mv_close(f);
		hb[n > 0 ? n : 0] = 0;
		check("  get hello.txt: its text", !strcmp(hb, "hello ftp\n"), 1);
		mv_unlink("/ram/hello.txt");
	}
	check("  get big.bin b.bin: 20000 bytes, the pattern", file_pattern("/ram/b.bin"), 20000);
	check("  put, get back: the same 20000", file_pattern("/ram/u2.bin"), 20000);
	check("  get nosuch: no file left", mv_open("/ram/nosuch", MV_O_RDONLY, 0), MV_ENOENT);
	check("  the password not shown", strstr(out, "secret") == 0, 1);
	/* 426 after the data: all of SIZE came = taken; fewer = failed, no file */
	stdin_is("get rst.txt\nget cut.txt\nquit\n");
	run(c, "|ftp> 227 Entering Passive Mode|426 Transfer failed.\n(all 10 bytes came: taken)\n|ftp> 227 Entering Passive Mode"
	       "|426 Transfer failed.\nftp> 221 Bye.\n", 0, 0, 60);
	{
		int32_t f = mv_open("/ram/rst.txt", MV_O_RDONLY, 0);
		char hb[32] = "";
		int32_t n = f >= 0 ? mv_read(f, hb, sizeof hb - 1) : 0;
		mv_close(f);
		hb[n > 0 ? n : 0] = 0;
		check("  get rst.txt (426, all came): kept", !strcmp(hb, "all of it\n"), 1);
		mv_unlink("/ram/rst.txt");
		f = mv_open("/ram/cut.txt", MV_O_RDONLY, 0);
		check("  get cut.txt (426, 4 of 16): no file", f < 0, 1);
		if (f >= 0) { mv_close(f); mv_unlink("/ram/cut.txt"); }
	}
	/* names with spaces: get "a b" "c d", mkdir / cd the rest of the line, quote with its words */
	stdin_is("get \"my notes.txt\" \"m n.txt\"\nmkdir new dir\ncd new dir\npwd\nquote SIZE /my notes.txt\nquit\n");
	run(c, "|257 \"/new dir\" created.\n|250 OK.\n|257 \"/new dir\"\n|213 10\n|221 Bye.\n", 0, 0, 60);
	{
		int32_t f = mv_open("/ram/m n.txt", MV_O_RDONLY, 0);
		char hb[32] = "";
		int32_t n = f >= 0 ? mv_read(f, hb, sizeof hb - 1) : 0;
		mv_close(f);
		hb[n > 0 ? n : 0] = 0;
		check("  get \"my notes.txt\" \"m n.txt\": its text", !strcmp(hb, "spaces ok\n"), 1);
		mv_unlink("/ram/m n.txt");
	}
	stdin_is("user andy\nbad\n");                 /* a wrong password; stdin's end = quit */
	run(c, "530 Login incorrect.\n|221 Bye.\n", 0, 0, 30);
	snprintf(c, sizeof c, "ftp localhost %lu", P_N);
	run(c, "ftp: localhost: ", 0, 1, 20);
	run("ftp", "usage: ftp HOST [PORT]", 0, 2, 5);
	stdin_is("");

	/* date -n: the board's clock local (the zone of locale.cfg added), then in UTC (as it is) */
	struct mv_locale_cfg l0 = { .size = sizeof l0 }, l;
	mv_locale_get(&l0);
	l = l0;
	l.rtc = MV_RTC_LOCAL;
	l.tz = 3 * 3600;
	check("locale: local clock, +03:00", mv_locale_set(&l), 0);
	check("  now.txt read", now > 1700000000, 1);
	mv_clock_set(1000000000);
	run("date -n", "the board's clock is local: the zone +03:00 of locale.cfg taken\n", 0, 0, 10);
	int64_t nt = 0;
	mv_net_time(&nt);                       /* the network's time now (the PC's; now.txt is older under load) */
	int64_t d = mv_clock() - (nt + 3 * 3600);
	check("  the clock = the network's + 3 h (+-5 s)", d > -5 && d < 5, 1);
	l.rtc = MV_RTC_UTC;
	check("locale: UTC clock", mv_locale_set(&l), 0);
	mv_clock_set(1000000000);
	run("date -n", "\n", 0, 0, 10);
	check("  in UTC: no note", strstr(out, "local") == 0, 1);
	mv_net_time(&nt);
	d = mv_clock() - nt;
	check("  the clock = the network's (+-5 s)", d > -5 && d < 5, 1);
	check("locale back", mv_locale_set(&l0), 0);
	run("date -x", "usage: date", 0, 2, 5);
}

static void zifi(void)
{
	char c[160];
	run("ifconfig", "esp8266  joined \"simnet\"|zifi32   joined  inet 192.168.", 0, 0, 5);   /* --zifi-state 1: no name known */
	snprintf(c, sizeof c, "wget http://localhost:%lu/len/5000", P_H);
	run(c, "wget: 5000: 5000 bytes in |, ZiFi32\n", 0, 0, 20);
	check("  /ram/5000: 5000 bytes", file_pattern("/ram/5000"), 5000);
	snprintf(c, sizeof c, "curl https://localhost:%lu/ua", P_H);
	run(c, "User-Agent: ZiFi/1.0\n", 1, 0, 20);
	snprintf(c, sizeof c, "wget -q http://localhost:%lu/302", P_H);
	run(c, "wget: http://localhost:|/302: the server did not answer 2xx (the ZiFi32 does not say what)\n", 0, 1, 20);
	snprintf(c, sizeof c, "wget -q -O f http://localhost:%lu/cut/1000", P_H);
	run(c, "wget: cut: ", 0, 1, 20);
	check("  the part kept: 500", file_pattern("/ram/f"), 500);
	snprintf(c, sizeof c, "curl gopher://localhost:%lu/0hello", P_G);
	run(c, "gopher hello\r\n.\r\n", 1, 0, 20);
	snprintf(c, sizeof c, "curl http://localhost:%lu/", P_N);
	run(c, "curl: http://localhost:|: no connection (or no TLS) to the host\n", 0, 1, 20);
}

static void none(void)
{
	char c[160];
	run("ifconfig", "esp8266  not joined\n         uart |zifi32   not on this board\n", 0, 0, 5);
	run("host localhost", "host: localhost: ", 0, 1, 10);
	run("ping -c 1 localhost", "ping: localhost: ", 0, 1, 10);
	snprintf(c, sizeof c, "wget -q http://localhost:%lu/len/10", P_H);
	run(c, "wget: localhost: ", 0, 1, 20);
	run("date -n", "date: the network's time: ", 0, 1, 10);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	char b[128];
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task", __mv_fs_start(), 0);
	mv_sleep_us(50000);
	int32_t f = mv_open("/disk/ports.txt", MV_O_RDONLY, 0);
	int32_t n = f >= 0 ? mv_read(f, b, sizeof b - 1) : 0;
	mv_close(f);
	b[n > 0 ? n : 0] = 0;
	check("ports.txt", sscanf(b, "%lu %lu %lu %lu %lu %lu %lu %lu", &P_H, &P_S, &P_G, &P_L, &P_U, &P_N, &P_T, &P_F), 8);
	f = mv_open("/disk/now.txt", MV_O_RDONLY, 0);
	n = f >= 0 ? mv_read(f, b, sizeof b - 1) : 0;
	mv_close(f);
	b[n > 0 ? n : 0] = 0;
	now = strtoll(b, 0, 10);
	f = mv_open("/disk/mode.txt", MV_O_RDONLY, 0);
	n = f >= 0 ? mv_read(f, mode, sizeof mode - 1) : 0;
	mv_close(f);
	mode[n > 0 ? n : 0] = 0;
	if (n > 0 && mode[n - 1] == '\n') mode[n - 1] = 0;
	check("the net task", __mv_net_start(), 0);
	/* the modules ready: the ESP8266 joined (esp, zifi), the ZiFi32 too (zifi) */
	struct mv_net_status s = { .size = sizeof s };
	uint32_t want = !strcmp(mode, "zifi") ? 3 : !strcmp(mode, "esp") ? 1 : 0;
	for (int k = 0; k < 300; k++) {
		if (mv_net_status(&s) == 0 && s.joined == want && (want || s.modules)) break;
		mv_sleep_us(50000);
	}
	check("the modules joined", (long)s.joined, (long)want);
	stdin_is("");
	if (!strcmp(mode, "esp")) esp();
	else if (!strcmp(mode, "zifi")) zifi();
	else none();
	check("no links left", links(), 0);
	check("the net task quits", __mv_net_quit(), 0);
	check("the fs task quits", __mv_fs_quit(), 0);
	say("N16CMD %s END %d WRONG\n", mode, bad);
	return 0;
}
