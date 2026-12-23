/* disktest [-n PASSES] [-r ROUNDS] [-b] FILE [HOST PORT]: does this machine flip bits? (О52: 1 MB sent back from SD2 had three
 * bits set that the card does not have.) Writes nothing to a disk. A pass of a file = every 16 KB read and summed (as the BBS
 * program sends a file), against sums two readings agreed on.
 *   1 memory alone: a big block filled, compared at once and a second later, ROUNDS times
 *   2 the sums of FILE       3 PASSES of FILE, the net quiet; the big block compared after each
 *   4 with HOST: PASSES / 4 of FILE, each piece sent to HOST after its sum (dtsrv.py compares it there), the block too
 * A wrong piece: summed again where it lies (right now = the reading of memory failed, not what is in it), read again beside,
 * the bytes that differ said with their place in the file and in memory. -b: spoils one bit of a piece itself (does it see it?). */
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "exec.h"
#include "cmd.h"

#define USAGE "disktest [-n PASSES] [-r ROUNDS] [-b] FILE [HOST PORT]"
#define PIECE 16384
#define PIECES 256
static uint32_t T[256], sum[PIECES];
static uint32_t *big, words;
static uint8_t *a, *b;
static int file, net = -1, spoil;
static uint32_t size, bad_mem, bad_read, bad_net;
static char kept[6000];
static uint32_t nkept;

static int all(const void *p, uint32_t n)
{
	const uint8_t *s = p;
	while (n && net >= 0) {
		ssize_t k = send(net, s, n, 0);
		if (k <= 0) { if (cmd_break()) cmd_stop(); close(net); net = -1; outf("the connection is lost: %s\n", strerror(errno)); return -1; }
		s += k;
		n -= (uint32_t)k;
	}
	return net < 0 ? -1 : 0;
}
static void say(const char *f, ...)             /* on the screen and to HOST (before it is there: kept) */
{
	char t[240], h[260];
	va_list ap;
	va_start(ap, f);
	int n = vsnprintf(t, sizeof t, f, ap);
	va_end(ap);
	if (n > (int)sizeof t - 1) n = sizeof t - 1;
	out(t, (size_t)n);
	out_flush();
	if (net >= 0) { n = snprintf(h, sizeof h, "LOG %s", t); all(h, (uint32_t)n); }
	else if (nkept + (uint32_t)n + 4 < sizeof kept) nkept += (uint32_t)snprintf(kept + nkept, sizeof kept - nkept, "LOG %s", t);
}
static uint32_t secs(void) { return (uint32_t)(mv_time_us() / 1000000); }
static uint32_t crc(const uint8_t *p, uint32_t n) { uint32_t c = ~0u; while (n--) c = c >> 8 ^ T[(c ^ *p++) & 0xFF]; return ~c; }

static uint32_t word(uint32_t seed, uint32_t i) { uint32_t x = (i + seed) * 0x9E3779B1u; return x ^ x >> 15; }
static void fill(uint32_t seed) { for (uint32_t i = 0; i < words; i++) big[i] = word(seed, i); }
static void compare(uint32_t seed, const char *when)
{
	int said = 0;
	for (uint32_t i = 0; i < words; i++) {
		uint32_t g = ((volatile uint32_t *)big)[i], w = word(seed, i);
		if (g == w) continue;
		uint32_t again = ((volatile uint32_t *)big)[i];
		bad_mem++;
		if (said++ < 8) say("MEMORY %s: at %06lx %08lx, must be %08lx, read again %08lx: %s\n", when, (unsigned long)(uintptr_t)(big + i),
		                    (unsigned long)g, (unsigned long)w, (unsigned long)again, again == w ? "only that reading" : "it is in the memory");
		big[i] = w;
	}
}
static uint32_t length(uint32_t k) { uint32_t n = size - k * PIECE; return n > PIECE ? PIECE : n; }
static int get(uint32_t k, uint8_t *p)
{
	uint32_t n = length(k), got = 0;
	if (lseek(file, (off_t)k * PIECE, SEEK_SET) < 0) return -1;
	while (got < n) {
		ssize_t r = cmd_read(file, p + got, n - got);
		if (r <= 0) return -1;
		got += (uint32_t)r;
	}
	return 0;
}
static void wrong(uint32_t k, const char *when)         /* a's sum is not the piece's */
{
	uint32_t n = length(k), again = crc(a, n);
	int said = 0;
	bad_read++;
	say("PIECE %lu %s: summed again: %s\n", (unsigned long)k, when, again == sum[k] ? "right (only that reading of memory)" : "wrong (it is in the memory)");
	if (again == sum[k]) return;
	for (int t = 0; t < 4; t++) if (get(k, b) == 0 && crc(b, n) == sum[k]) break;
	if (crc(b, n) != sum[k]) { say("  read again: wrong four times more\n"); return; }
	for (uint32_t i = 0; i < n && said < 12; i++)
		if (a[i] != b[i]) { said++; say("  file %06lx, memory %06lx, sector byte %3lu: %02x, must be %02x\n", (unsigned long)(k * PIECE + i), (unsigned long)(uintptr_t)(a + i), (unsigned long)(i & 511), a[i], b[i]); }
	if (!said) say("  now the same as what is read again\n");
}
static void pass(const char *when, uint32_t seed)
{
	char h[40];
	uint32_t t = secs(), was = bad_read + bad_mem;
	for (uint32_t k = 0; k * PIECE < size; k++) {
		uint32_t n = length(k);
		if (cmd_break()) cmd_stop();
		if (get(k, a) < 0) { say("the file: a reading failed\n"); bad_read++; return; }
		if (spoil && k == 1) { a[1234] ^= 4; spoil = 0; }
		if (crc(a, n) != sum[k]) wrong(k, when);
		if (net >= 0) {
			int l = snprintf(h, sizeof h, "DAT %lu %lu\n", (unsigned long)(k * PIECE), (unsigned long)n);
			if (all(h, (uint32_t)l) || all(a, n)) return;
		}
	}
	compare(seed, when);
	say("%s: %lu s, %s\n", when, (unsigned long)(secs() - t), bad_read + bad_mem == was ? "ok" : "WRONG");
}
static int dial(const char *host, const char *port)
{
	struct addrinfo h = { 0 }, *ai = 0;
	h.ai_family = AF_INET;
	h.ai_socktype = SOCK_STREAM;
	int fd = -1;
	if (getaddrinfo(host, port, &h, &ai)) return errs(host, "not found"), -1;
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd >= 0 && connect(fd, ai->ai_addr, ai->ai_addrlen) < 0) { err(host, errno); close(fd); fd = -1; }
	freeaddrinfo(ai);
	return fd;
}

int main(int argc, char **argv)
{
	unsigned char on[128] = { 0 };
	char *val[128] = { 0 }, w[40];
	cmd_name = "disktest";
	int i = cmd_opts(argc, argv, "n:r:b", USAGE, on, val);
	if (argc - i != 1 && argc - i != 3) cmd_usage(USAGE);
	int passes = val['n'] ? atoi(val['n']) : 20, rounds = val['r'] ? atoi(val['r']) : 10;
	spoil = on['b'];
	for (uint32_t k = 0; k < 256; k++) { uint32_t c = k; for (int j = 0; j < 8; j++) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1; T[k] = c; }
	if ((file = open(argv[i], O_RDONLY)) < 0) return err(argv[i], errno);
	off_t e = lseek(file, 0, SEEK_END);
	if (e <= 0 || e > PIECES * PIECE) return errs(argv[i], "from 1 byte to 4 MB, please");
	size = (uint32_t)e;
	a = malloc(PIECE);
	b = malloc(PIECE);
	struct mv_mem_info mi = { .size = sizeof mi };
	mv_mem_info(&mi);
	for (words = 512 * 1024; words > 16384 && !(big = malloc((words + 98304) * 4)); words -= 16384) {}      /* 384 KB left to the others */
	if (!a || !b || !big) return errs("memory", "too little");
	big = realloc(big, words * 4);
	if (!big) return errs("memory", "too little");
	say("disktest: %s, %lu bytes; the block: %lu KB at %06lx, the piece at %06lx\n", argv[i], (unsigned long)size, (unsigned long)(words / 256), (unsigned long)(uintptr_t)big, (unsigned long)(uintptr_t)a);

	for (int r = 1; r <= rounds; r++) {
		if (cmd_break()) cmd_stop();
		uint32_t was = bad_mem;
		fill((uint32_t)r * 77777);
		compare((uint32_t)r * 77777, "at once");
		sleep(1);
		compare((uint32_t)r * 77777, "a second later");
		if (r == rounds || bad_mem != was) say("memory alone, round %d: %s\n", r, bad_mem == was ? "ok" : "WRONG");
	}
	uint32_t whole = 0;
	for (uint32_t k = 0; k * PIECE < size; k++) {
		uint32_t n = length(k), c1, c2 = 0;
		int t = 0;
		do {
			if (get(k, a) || get(k, b)) return errs(argv[i], "a reading failed");
			c1 = crc(a, n);
			c2 = crc(b, n);
			if (c1 != c2) { bad_read++; say("PIECE %lu: two readings differ\n", (unsigned long)k); }
		} while (c1 != c2 && ++t < 8);
		sum[k] = c1;
		whole = (whole << 1 | whole >> 31) ^ c1;
	}
	say("the sums: %08lx\n", (unsigned long)whole);
	fill(5);
	for (int r = 1; r <= passes; r++) { snprintf(w, sizeof w, "quiet pass %d", r); pass(w, 5); }
	say("without the net: memory %lu, readings %lu wrong\n", (unsigned long)bad_mem, (unsigned long)bad_read);
	if (argc - i == 3) {
		int fd = dial(argv[i + 1], argv[i + 2]);
		if (fd < 0) return 2;
		net = fd;
		all(kept, nkept);
		for (int r = 1; r <= (passes + 3) / 4 && net >= 0; r++) { snprintf(w, sizeof w, "pass %d with the net", r); pass(w, 5); }
		bad_net = net < 0;
	}
	say("END memory %lu, readings %lu wrong%s\n", (unsigned long)bad_mem, (unsigned long)bad_read, bad_net ? ", the net lost" : "");
	if (net >= 0) { sleep(2); close(net); }
	out_flush();
	return bad_mem || bad_read || bad_net;
}
