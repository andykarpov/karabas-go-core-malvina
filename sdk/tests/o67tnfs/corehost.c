/* О67: tnfscore.c on the PC: corehost <port> <mode of tnfssrv.py>: checks; the time runs 50 times faster than its own */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <poll.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include "tnfscore.h"
#define FAST 50
static int bad, fd, stop_at = -1, nrecv;
static void check(const char *what, long got, long want) { printf("%-60s %8ld %8ld  %s\n", what, got, want, got == want ? "ok" : "WRONG"); bad += got != want; }
static uint32_t ms(void *c) { (void)c; struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)((t.tv_sec * 1000 + t.tv_nsec / 1000000) * FAST); }
static int snd(void *c, const uint8_t *b, int n) { (void)c; return send(fd, b, (size_t)n, 0) == n ? 0 : TN_ENET; }
static int rcv(void *c, uint8_t *b, int max, uint32_t w)
{
	(void)c;
	if (stop_at >= 0 && ++nrecv > stop_at) return TN_ESTOP;
	struct pollfd p = { fd, POLLIN, 0 };
	if (poll(&p, 1, (int)(w / FAST) + 1) <= 0) return 0;
	int n = (int)recv(fd, b, (size_t)max, 0);
	return n < 0 ? TN_ENET : n;
}
struct list { int n, dirs, anew; uint32_t bytes; char name[400][64]; int known; };
static int put(void *c, const struct tn_entry *e)
{
	struct list *l = c;
	if (!e) { l->n = l->dirs = 0; l->bytes = 0; l->anew++; return 0; }
	if (l->n < 400) snprintf(l->name[l->n], 64, "%s", e->name);
	l->n++; l->dirs += e->dir; l->known = e->known;
	if (!e->dir) l->bytes += e->size;
	return 0;
}
static uint8_t got[100000];
static int ngot;
static int take(void *c, const uint8_t *b, int n) { (void)c; if (ngot + n > (int)sizeof got) return TN_ELONG; memcpy(got + ngot, b, (size_t)n); ngot += n; return 0; }
static unsigned sum(void) { unsigned h = 5381; for (int k = 0; k < ngot; k++) h = h * 33 + got[k]; return h; }
int main(int c, char **v)
{
	const char *m = v[c > 2 ? 2 : 0];
	#define IS(x) (!strcmp(m, x))
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)atoi(v[1])), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (connect(fd, (struct sockaddr *)&a, sizeof a)) return 1;
	static struct tnfs t;
	static struct list l;
	t.io = (struct tn_io){ 0, snd, rcv, ms };
	int r = tn_mount(&t);
	if (IS("mute")) { check("mute: mount", r, TN_ESILENT); return bad; }
	check("mount", r, 0);
	r = tn_list(&t, "/games/c", 0, put, &l);
	if (IS("bad")) { check("bad: a list", r, TN_EBAD); return bad; }
	if (IS("norepeat")) check("the list: known not to be whole", r, TN_ESHORT);
	else { check("the list", r, 0); check("  its entries", l.n, 304); }
	check("  folders", l.dirs, 0);
	if (!IS("norepeat")) check("  the first by name", strcmp(l.name[0], "C.D.U.tap"), 0);
	int plain = IS("plain") || IS("nosys");
	check("  sizes known", l.known, !plain);
	check("  without OPENDIRX", t.plain, plain);
	memset(&l, 0, sizeof l);
	check("the root", tn_list(&t, "/", 0, put, &l), 0);
	check("  entries", l.n, 4);
	memset(&l, 0, sizeof l);
	check("a pattern", tn_list(&t, "/games/c", "*game_01*", put, &l), 0);
	check("  found", l.n, 10);
	check("no such folder", tn_list(&t, "/none", 0, put, &l), TN_ENOENT);
	r = tn_get(&t, "/games/c/C.D.U.tap", 43000, take, 0);
	if (IS("cut")) { check("cut: a file", r, TN_EBAD); return bad; }
	if (IS("short")) { check("short: a file", r, TN_ESHORT); return bad; }
	check("a file", r, 0);
	check("  bytes", ngot, 43000);
	printf("sum %u\n", sum());
	ngot = 0;
	check("a file of whole blocks", tn_get(&t, "/games/c/exact.bin", 0xFFFFFFFFu, take, 0), 0);
	check("  bytes", ngot, 1024);
	ngot = 0;
	check("an empty file", tn_get(&t, "/empty.dat", 0, take, 0), 0);
	check("  bytes", ngot, 0);
	check("no such file", tn_get(&t, "/no.tap", 0, take, 0), TN_ENOENT);
	ngot = 0;
	stop_at = 12;
	check("stopped", tn_get(&t, "/games/c/C.D.U.tap", 43000, take, 0), TN_ESTOP);
	stop_at = -1;
	ngot = 0;
	check("after it: a file", tn_get(&t, "/readme.txt", 69, take, 0), 0);
	check("  bytes", ngot, 69);
	tn_umount(&t);
	if (IS("slow")) check("slow: the repeats wait longer", t.retry >= 2000, 1);
	if (IS("ok")) {
		char b[40], p[TN_PATH] = "/";
		#define LOCAL(s, w) tn_local(b, sizeof b, s); check("a FAT name: " w, strcmp(b, w), 0)
		LOCAL("a:b?.txt", "a_b_.txt");
		LOCAL("caf\xe9.txt", "caf_.txt");
		LOCAL("Café.tap", "Café.tap");
		LOCAL("up.", "up_");
		LOCAL("..", "__");
		LOCAL("a\\..\\b", "a_.._b");
		LOCAL("", "_");
		tn_local(b, 6, "abcdé");
		check("a name cut between characters", strcmp(b, "abcd"), 0);
		check("join", tn_join(p, sizeof p, p, "games"), 0);
		check("  the root", strcmp(p, "/games"), 0);
		tn_join(p, sizeof p, p, "c");
		check("  a folder", strcmp(p, "/games/c"), 0);
		check("  too long", tn_join(p, 12, p, "abcd"), TN_ELONG);
		tn_up(p); tn_up(p);
		check("up: the root", strcmp(p, "/"), 0);
		tn_up(p);
		check("  and stays", strcmp(p, "/"), 0);
		check("match: a part", tn_match("Capman.tap", "MAN"), 1);
		check("  none", tn_match("Capman.tap", "mans"), 0);
		check("  a pattern", tn_match("Capman.tap", "c*m?n.*"), 1);
		check("  the whole name", tn_match("Capman.tap", "*man"), 0);
	}
	return bad;
}
