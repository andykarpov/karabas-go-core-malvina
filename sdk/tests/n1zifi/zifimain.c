/* Н1.4 n1zifi, the first task of the OS image: the ZiFi32 driver of the net task (os/net/net.c) and mv_net_fetch
 * against the emulator's ZiFi32 (src/emu/zifi32.c) and servers on the PC (tests/n1zifi/servers.py: their ports in
 * /disk/ports.txt). /disk/mode.txt: "main" (--zifi), "restart" (--zifi --zifi-faults 1), "none" (no ZiFi32), "file"
 * (esp32.net in the image), "kept" (--zifi-state 1), "saved" (--zifi-state 2). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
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
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-52s %s  %s\n", what, got, ok ? "ok" : "WRONG");
	if (!ok) { say("    want %s\n", want); bad++; }
}
static long in_use(void) { uint32_t a, b; __mv_stream_count(&a, &b); return (long)(a * 1000 + b); }
static uint8_t pat(uint32_t i) { return (uint8_t)((i * 7 + (i >> 8)) & 255); }
static void wait_free(long want) { for (int i = 0; i < 300 && in_use() != want; i++) mv_sleep_us(10000); }
static uint32_t port_http, port_gopher;
static char url[200];

static const char *u(const char *scheme, uint32_t port, const char *path)
{
	snprintf(url, sizeof url, "%s://127.0.0.1:%lu%s", scheme, (unsigned long)port, path);
	return url;
}

/* all of a fetch: the bytes that came (compared with the pattern: bad = -1 at the first wrong one), its end */
static volatile int32_t lp_r, lp_got, lp_done;
static int32_t low_main(void *arg)      /* Н3.3: a fetch of a task below hog_main */
{
	struct mv_net_fetch f = { sizeof f, 0 };
	int32_t fd = mv_net_fetch((const char *)arg, &f), n = 0, r;
	static uint8_t lb[512];
	lp_r = fd < 0 ? fd : 0;
	if (fd >= 0) { while ((r = mv_read(fd, lb, sizeof lb)) > 0) n += r; mv_close(fd); lp_got = n; }
	lp_done = 1;
	return 0;
}
static int32_t hog_main(void *arg)      /* 1.5 s of the CPU (the net task above it, the low caller under) */
{
	(void)arg;
	uint64_t t = mv_time_us();
	while (mv_time_us() - t < 1500000) { }
	return 0;
}
static long got_n;
static int32_t drain(int32_t fd, uint32_t piece, uint32_t pause_us)
{
	static uint8_t b[4096];
	got_n = 0;
	for (;;) {
		int32_t r = mv_read(fd, b, piece);
		if (r <= 0) return r;
		for (int32_t i = 0; i < r; i++) if (b[i] != pat((uint32_t)got_n + (uint32_t)i)) { got_n = -1; return 1; }
		got_n += r;
		if (pause_us) mv_sleep_us(pause_us);
	}
}

static long esp32_joined(void)
{
	struct mv_net_status st = { sizeof st };
	mv_net_status(&st);
	return (long)((st.joined >> MV_NET_ESP32) & 1);
}
static void wait_joined(int secs) { for (int i = 0; i < secs * 100 && !esp32_joined(); i++) mv_sleep_us(10000); }

static void read_file(const char *path, char *b, uint32_t n)
{
	int32_t f = mv_open(path, MV_O_RDONLY, 0);
	int32_t k = f >= 0 ? mv_read(f, b, n - 1) : -1;
	b[k > 0 ? k : 0] = 0;
	if (f >= 0) mv_close(f);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	char b[256], mode[16];
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task starts", __mv_fs_start(), 0);
	read_file("/disk/ports.txt", b, sizeof b);
	unsigned long p0 = 0, p1 = 0;
	check("the ports of the PC's servers", sscanf(b, "%lu %lu", &p0, &p1), 2);
	port_http = (uint32_t)p0; port_gopher = (uint32_t)p1;
	read_file("/disk/mode.txt", mode, sizeof mode);
	for (char *c = mode; *c; c++) if (*c == '\n') *c = 0;
	struct mv_net_status st = { sizeof st };
	struct mv_net_fetch fi = { sizeof fi };
	int32_t fd;

	check("before the net task: MV_ENOSYS", mv_net_fetch(u("http", port_http, "/len/1"), &fi), MV_ENOSYS);
	check("the net task starts", __mv_net_start(), 0);

	if (!strcmp(mode, "none")) {             /* a board without the ZiFi32 */
		uint64_t t = mv_time_us();
		check("none: fetch MV_ENODEV", mv_net_fetch(u("http", port_http, "/len/1"), &fi), MV_ENODEV);
		check("  after the probes, in 4 s", mv_time_us() - t < 4000000, 1);
		mv_net_status(&st);
		check("  status: the ESP8266 only", (long)st.modules, 1 << MV_NET_ESP8266);
		struct mv_net_ap ap[2];
		check("  scan MV_ENODEV", mv_net_scan(MV_NET_ESP32, ap, 2), MV_ENODEV);
		check("  join MV_ENODEV", mv_net_join(MV_NET_ESP32, "simnet", "x"), MV_ENODEV);
		goto end;
	}

	mv_net_status(&st);
	for (int i = 0; i < 400 && st.modules != 3; i++) { mv_sleep_us(10000); mv_net_status(&st); }   /* looked for */
	check("ZiFi32 found", (long)st.modules, 3);
	if (!strcmp(mode, "file") || !strcmp(mode, "kept") || !strcmp(mode, "saved")) {
		/* file: /disk/System/esp32.net in the image; kept: the module joined already (another core, kept over a core
		 * load); saved: the module keeps a network (AP_CONNECT without a name). Joined with no mv_net_join. */
		if (!strcmp(mode, "kept")) check("kept: joined at once", esp32_joined(), 1);
		wait_joined(10);
		check("joined by itself", esp32_joined(), 1);
		mv_net_status(&st);
		check("  its address", (long)st.ip[MV_NET_ESP32], (long)MV_NET_IP(192, 168, 1, 101));
		check("fetch", (fd = mv_net_fetch(u("http", port_http, "/len/3000"), &fi)) >= 0, 1);
		check("  all of it", drain(fd, 4096, 0) * 100000 + got_n, 3000);
		mv_close(fd);
		goto end;
	}
	if (!strcmp(mode, "restart")) {          /* the module restarts at the 5th STREAM_READ: the stream ends, it joins again */
		check("join", mv_net_join(MV_NET_ESP32, "simnet", "secret"), 0);
		check("fetch", (fd = mv_net_fetch(u("http", port_http, "/len/20000"), &fi)) >= 0, 1);
		int32_t r = drain(fd, 4096, 0);
		check("  the restart ends it: MV_ECONNRESET", r, MV_ECONNRESET);
		check("  what came was right", got_n >= 0 && got_n < 20000, 1);
		mv_close(fd);
		wait_joined(10);
		check("  joined again by itself", esp32_joined(), 1);
		check("fetch again", (fd = mv_net_fetch(u("http", port_http, "/len/2000"), &fi)) >= 0, 1);
		check("  all of it", drain(fd, 4096, 0) * 100000 + got_n, 2000);
		mv_close(fd);
		goto end;
	}

	/* main */
	mv_unlink("/disk/System/esp32.net");
	check("not joined: fetch MV_ENETDOWN", mv_net_fetch(u("http", port_http, "/len/1"), &fi), MV_ENETDOWN);
	check("  joined: no", esp32_joined(), 0);
	struct mv_net_ap ap[4];
	check("scan ESP32: 3 networks", mv_net_scan(MV_NET_ESP32, ap, 4), 3);
	check_s("  the first", ap[0].ssid, "simnet");
	check("  its signal, channel, password", ap[0].rssi * 100 + ap[0].channel * 10 + ap[0].secure, -4000 + 10 + 1);
	check("  the second: open", ap[1].secure, 0);
	check("join with a wrong password: MV_EACCES", mv_net_join(MV_NET_ESP32, "simnet", "bad"), MV_EACCES);
	check("  not joined", esp32_joined(), 0);
	check("join: a long password MV_EINVAL", mv_net_join(MV_NET_ESP32, "simnet", "0123456789012345678901234567890123456789012345678901234567890123"), MV_EINVAL);
	check("join", mv_net_join(MV_NET_ESP32, "simnet", "secret"), 0);
	mv_net_status(&st);
	check("  joined", (long)st.joined, 3);
	check("  its address", (long)st.ip[MV_NET_ESP32], (long)MV_NET_IP(192, 168, 1, 101));
	check_s("  its network", st.ssid[MV_NET_ESP32], "simnet");
	read_file("/disk/System/esp32.net", b, sizeof b);
	check_s("  kept in /disk/System/esp32.net", b, "simnet\nsecret\n");

	/* fetches */
	check("bad URL: MV_EINVAL", mv_net_fetch("ftp://127.0.0.1/x", &fi), MV_EINVAL);
	check("no URL: MV_EFAULT", mv_net_fetch(0, &fi), MV_EFAULT);
	check("a space in the URL: MV_EINVAL", mv_net_fetch("http://a b/", &fi), MV_EINVAL);
	fd = mv_net_fetch(u("https", port_http, "/len/100000"), &fi);
	check("https 100000 bytes", fd >= 0, 1);
	check("  its length", (long)fi.length, 100000);
	check("  write: MV_EBADF (read only)", mv_write(fd, "x", 1), MV_EBADF);
	check("  a second fetch: MV_EBUSY", mv_net_fetch(u("http", port_http, "/len/1"), &fi), MV_EBUSY);
	uint32_t ip = 0;
	check("  the ESP8266 meanwhile: resolve", mv_net_resolve("localhost", &ip), 0);
	uint64_t t = mv_time_us();
	check("  all of it, then the end", drain(fd, 4096, 0) * 1000000 + got_n, 100000);
	t = mv_time_us() - t;
	say("  %lu bytes in %lu ms\n", 100000ul, (unsigned long)(t / 1000));
	check("  after the end: 0 again", mv_read(fd, b, 10), 0);
	mv_close(fd);
	fd = mv_net_fetch(u("http", port_http, "/len/30000"), &fi);
	check("closed at once: the next fetch opens", fd >= 0, 1);
	check("  a slow reader (300 B, 20 ms): all of it", drain(fd, 300, 20000) * 1000000 + got_n, 30000);
	mv_close(fd);
	fd = mv_net_fetch(u("http", port_http, "/nolen/5000"), &fi);
	check("no Content-Length", fd >= 0, 1);
	check("  length unknown", (long)fi.length, (long)MV_NET_FETCH_UNKNOWN);
	check("  all of it, then the end", drain(fd, 4096, 0) * 1000000 + got_n, 5000);
	mv_close(fd);
	fd = mv_net_fetch(u("http", port_http, "/cut/10000"), &fi);
	check("cut short", fd >= 0, 1);
	check("  half, then MV_ECONNRESET", drain(fd, 4096, 0) * 100000L + got_n, MV_ECONNRESET * 100000L + 5000);
	mv_close(fd);
	fd = mv_net_fetch(u("http", port_http, "/slow/4000"), &fi);
	check("a slow server", fd >= 0, 1);
	check("  all of it", drain(fd, 4096, 0) * 1000000 + got_n, 4000);
	mv_close(fd);
	{                                       /* Н3.3: a caller below a busy task runs only after all of it came
	                                         * (the socket DOWN, no error): still opened, all there */
		static char lurl[160];
		snprintf(lurl, sizeof lurl, "%s", u("http", port_http, "/len/300"));
		lp_r = 1; lp_got = -1; lp_done = 0;
		struct mv_spawn lp = { sizeof lp, low_main, lurl, 4096, MV_PRI_IDLE, { 0 }, "low fetch" };
		struct mv_spawn hg = { sizeof hg, hog_main, 0, 4096, MV_PRI_NORMAL, { 0 }, "hog" };
		check("a low caller's fetch starts", mv_task_spawn(&lp) > 0, 1);
		mv_sleep_us(30000);                 /* it asked and waits */
		check("  a busy task above it", mv_task_spawn(&hg) > 0, 1);
		for (int k = 0; k < 400 && !lp_done; k++) mv_sleep_us(10000);
		check("  the fetch opened after the end (Н3.3)", lp_r, 0);
		check("  all of it", lp_got, 300);
	}
	check("not found: MV_ENOENT", mv_net_fetch(u("http", port_http, "/404"), &fi), MV_ENOENT);
	check("a redirect: MV_ENOENT (not followed)", mv_net_fetch(u("http", port_http, "/302"), &fi), MV_ENOENT);
	check("nobody there: MV_EHOSTUNREACH", mv_net_fetch(u("http", 1, "/"), &fi), MV_EHOSTUNREACH);
	snprintf(url, sizeof url, "gopher://127.0.0.1:%lu/0/hello", (unsigned long)port_gopher);   /* the firmware skips "0/" */
	fd = mv_net_fetch(url, 0);
	check("gopher (no info asked)", fd >= 0, 1);
	{
		int32_t k = 0, r;
		while ((r = mv_read(fd, b + k, sizeof b - 1 - k)) > 0) k += r;
		b[k] = 0;
		check_s("  its text", b, "gopher hello\r\n.\r\n");
	}
	mv_close(fd);
	fd = mv_net_fetch(u("http", port_http, "/len/50000"), &fi);
	check("closed before the end", fd >= 0, 1);
	check("  a piece", mv_read(fd, b, 100) > 0, 1);
	mv_close(fd);
	fd = mv_net_fetch(u("http", port_http, "/len/3"), &fi);
	check("  the next fetch opens", fd >= 0, 1);
	check("  all of it", drain(fd, 4096, 0) * 1000000 + got_n, 3);
	mv_close(fd);
	wait_free(0);
	check("nothing in use", in_use(), 0);

	/* the next start joins by itself (esp32.net); leave forgets it */
	check("net ends", __mv_net_quit(), 0);
	check("net starts again", __mv_net_start(), 0);
	wait_joined(10);
	check("  joined by itself", esp32_joined(), 1);
	check("leave", mv_net_join(MV_NET_ESP32, 0, 0), 0);
	check("  not joined", esp32_joined(), 0);
	check("  esp32.net gone", mv_open("/disk/System/esp32.net", MV_O_RDONLY, 0), MV_ENOENT);
end:
	wait_free(0);
	check("nothing in use", in_use(), 0);
	check("net ends", __mv_net_quit(), 0);
	check("fs ends", __mv_fs_quit(), 0);
	say("N1ZIFI END %d WRONG\n", bad);
	return bad;
}
