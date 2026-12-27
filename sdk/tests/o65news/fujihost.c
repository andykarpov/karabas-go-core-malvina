/* О65 o65news: the FujiNet layer (sdk/ext/fujinet) on the PC against newssrv.py.   fujihost <port> */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "fujinet-network.h"
#include "fujinet-fuji.h"

static int bad;
static void check(const char *what, long got, long want)
{
	printf("%-60s %8ld %8ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	bad += got != want;
}
static char url[200];
static const char *port;
static const char *at(const char *path) { snprintf(url, sizeof url, "N:HTTP://127.0.0.1:%s%s", port, path); return url; }
static char b[40000];
static long all(int step)               /* what is left, by step bytes: its length, or the error (negative) */
{
	long n = 0;
	int k;
	while ((k = network_read("N:", b + n, (uint16_t)step)) > 0) n += k;
	b[n] = 0;
	return k < 0 ? k : n;
}
static void text(const char *path, int trans, int step, const char *want)
{
	char w[100];
	snprintf(w, sizeof w, "%s, line ends %d, by %d: opened", path, trans, step);
	check(w, network_open(at(path), OPEN_MODE_READ, (uint8_t)trans), FN_ERR_OK);
	long n = all(step);
	snprintf(w, sizeof w, "%s, line ends %d, by %d: the text", path, trans, step);
	check(w, n == (long)strlen(want) && !strcmp(b, want), 1);
	check("  then the end", fn_network_error, NETWORK_ERROR_END_OF_FILE);
}
static void fails(const char *path, int code)
{
	check(path, network_open(at(path), OPEN_MODE_READ, 0), FN_ERR_IO_ERROR);
	check("  its code", fn_network_error, code);
	check("  nothing to read", network_read("N:", b, 10), -FN_ERR_IO_ERROR);
}
static void *breaks(void *a) { (void)a; usleep(300000); fn_malvina_break(1); return 0; }

int main(int argc, char **argv)
{
	uint16_t bw;
	uint8_t c, e;
	if (argc < 2) return 2;
	port = argv[1];
	setvbuf(stdout, 0, _IOLBF, 0);
	check("init", network_init(), FN_ERR_OK);
	for (int step = 1; step < 9; step += step == 1 ? 1 : 5) {
		text("/len", 0, step, "first\r\nsecond\r\n");
		text("/end", 0, step, "first\r\nsecond\r\n");
		text("/chunk", 0, step, "first\r\nsecond\r\n");
		text("/chunk", OPEN_TRANS_CRLF, step, "first\nsecond\n");
		text("/cr", OPEN_TRANS_CRLF, step, "a\rb\nc\r");
		text("/cr", OPEN_TRANS_CR, step, "a\nb\n\nc\n");
		text("/cr", OPEN_TRANS_LF, step, "a\rb\r\nc\r");
	}
	text("/zero", 0, 5, "");
	text("/move", 0, 100, "first\r\nsecond\r\n");
	text("/move2", 0, 100, "first\r\nsecond\r\n");
	check("/big", network_open(at("/big"), 4, 0), 0);
	check("  its length", all(8192), 21000);
	check("  its end", strcmp(b + 21000 - 7, "002999\n"), 0);
	fails("/404", NETWORK_ERROR_FILE_NOT_FOUND);
	fails("/500", NETWORK_ERROR_SERVER_GENERAL);
	fails("/403", NETWORK_ERROR_ACCESS_DENIED);
	fails("/loop", NETWORK_ERROR_CLIENT_GENERAL);
	fails("/noise", NETWORK_ERROR_GENERAL);
	fails("/empty", NETWORK_ERROR_CONNECTION_RESET);
	check("/short: opened", network_open(at("/short"), 4, 0), 0);
	check("  what came", network_read("N:", b, 100), 15);
	check("  then an error, no end", network_read("N:", b, 100), -FN_ERR_IO_ERROR);
	check("  its code", fn_network_error, NETWORK_ERROR_CONNECTION_RESET);
	check("/cutchunk: opened", network_open(at("/cutchunk"), 4, 0), 0);
	check("  what came", network_read("N:", b, 100), 9);
	check("  then an error, no end", network_read("N:", b, 100), -FN_ERR_IO_ERROR);

	check("/slow: opened", network_open(at("/slow"), 4, 0), 0);
	check("  the first bytes", network_read_nb("N:", b, 100), 3);
	check("  the status, nothing there", network_status("N:", &bw, &c, &e), 0);
	check("  bytes, connected, code", bw * 10000L + c * 1000 + e, 1001);
	check("  the rest waited for", network_read("N:", b, 100), 3);
	network_status("N:", &bw, &c, &e);
	check("  the end: bytes, connected, code", bw * 10000L + c * 1000 + e, NETWORK_ERROR_END_OF_FILE);
	check("/stuck: opened", network_open(at("/stuck"), 4, 0), 0);
	check("  the first bytes", network_read("N:", b, 3), 3);
	check("  nothing for FN_WAIT_S", network_read("N:", b, 3), -FN_ERR_IO_ERROR);
	check("  its code", fn_network_error, NETWORK_ERROR_GENERAL_TIMEOUT);
	pthread_t t;
	check("/stuck: again", network_open(at("/stuck"), 4, 0), 0);
	network_read("N:", b, 3);
	pthread_create(&t, 0, breaks, 0);
	check("  broken by another task", network_read("N:", b, 3), -FN_ERR_IO_ERROR);
	check("  its code", fn_network_error, NETWORK_ERROR_CONNECTION_ABORTED);
	pthread_join(t, 0);
	fails("/len", NETWORK_ERROR_CONNECTION_ABORTED);
	fn_malvina_break(0);

	char u2[200];
	snprintf(u2, sizeof u2, "n2:http://127.0.0.1:%s/len", port);
	check("two at once: N1:", network_open(at("/end"), 4, 0), 0);
	check("  N2:", network_open(u2, OPEN_MODE_HTTP_GET_H, 0), 0);
	check("  N1: a little", network_read("N1:", b, 3), 3);
	check("  N2: its first", network_read("N2:", b + 3, 5) == 5 && !memcmp(b, "firfirst", 8), 1);
	check("  N2: closed", network_close("N2:"), 0);
	check("  N1: goes on", network_read("N:", b, 2) == 2 && !memcmp(b, "st", 2), 1);
	check("  N2: gone", network_read("N2:", b, 1), -FN_ERR_IO_ERROR);
	check("  its code", fn_network_error, NETWORK_ERROR_NOT_CONNECTED);
	check("closed", network_close("N1:"), 0);
	check("closed twice", network_close("N1:"), 0);

	static const struct { const char *s; int mode, code; } wrong[] = {
		{ "HTTP://127.0.0.1/", 4, NETWORK_ERROR_INVALID_DEVICESPEC }, { "N9:HTTP://127.0.0.1/", 4, NETWORK_ERROR_INVALID_DEVICESPEC },
		{ "N:TCP://127.0.0.1:1/", 4, NETWORK_ERROR_NOT_IMPLEMENTED }, { "N:HTTP://127.0.0.1/", OPEN_MODE_HTTP_POST, NETWORK_ERROR_NOT_IMPLEMENTED },
		{ "N:nothing", 4, NETWORK_ERROR_INVALID_DEVICESPEC }, { "N:HTTP:///x", 4, NETWORK_ERROR_INVALID_DEVICESPEC },
		{ "N:HTTP://127.0.0.1/a b", 4, NETWORK_ERROR_INVALID_DEVICESPEC }, { "N:HTTP://127.0.0.1:/", 4, NETWORK_ERROR_INVALID_DEVICESPEC },
		{ "N:HTTP://127.0.0.1:1/", 4, NETWORK_ERROR_CONNECTION_REFUSED },
	};
	for (unsigned i = 0; i < sizeof wrong / sizeof *wrong; i++) {
		check(wrong[i].s, network_open(wrong[i].s, (uint8_t)wrong[i].mode, 0) != FN_ERR_OK, 1);
		check("  its code", fn_network_error, wrong[i].code);
	}

	uint8_t k[300], r[300];
	uint16_t n;
	for (int i = 0; i < 300; i++) k[i] = (uint8_t)i;
	fuji_set_appkey_details(0xB00C, 1, DEFAULT);
	check("a key not there", fuji_read_appkey(7, &n, r) || n, 0);
	check("65 bytes: too many", fuji_write_appkey(7, 65, k), 0);
	check("64 bytes written", fuji_write_appkey(7, 64, k), 1);
	check("read", fuji_read_appkey(7, &n, r) && n == 64 && !memcmp(k, r, 64), 1);
	check("another key: not there", fuji_read_appkey(8, &n, r), 0);
	fuji_set_appkey_details(0xB00C, 2, SIZE_256);
	check("another program: not there", fuji_read_appkey(7, &n, r), 0);
	check("256 bytes", fuji_write_appkey(7, 256, k) && fuji_read_appkey(7, &n, r) && n == 256 && !memcmp(k, r, 256), 1);
	check("shorter again", fuji_write_appkey(7, 3, k) && fuji_read_appkey(7, &n, r) && n == 3, 1);
	printf("fujihost: %d WRONG\n", bad);
	return bad != 0;
}
