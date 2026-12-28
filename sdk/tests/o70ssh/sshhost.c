/* О70.4 o70ssh: common/sshcore.c on the PC: sshhost -t: Poly1305, Base64; sshhost PORT USER ANSWERS KNOWN TERM CMD [SIZE]: a session with a
 * server of 127.0.0.1: ANSWERS "a,b,c" to its questions, KNOWN the kind of its key or "-", TERM or "-", CMD or "-" (the shell); its input: ours;
 * SIZE "CxR": told once the shell runs. Its output goes to stdout, what else is told to stderr; the last line there: "R <result> <code> <error>". */
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <unistd.h>
#include "sshcore.h"

static int fd, chop;
static char answers[200], *next_;
static int c_send(void *c, const void *p, size_t n) { (void)c; return send(fd, p, n, MSG_NOSIGNAL) == (ssize_t)n ? 0 : -1; }
static long c_recv(void *c, void *p, size_t n) { (void)c; return recv(fd, p, chop && n > (size_t)chop ? (size_t)chop : n, 0); }
static void c_rnd(void *c, void *p, size_t n) { (void)c; if (getrandom(p, n, 0) != (ssize_t)n) abort(); }
static int c_hostkey(void *c, const char *alg, const uint8_t fp[32]) { char b[60]; (void)c; ssh_b64(b, fp, 32); fprintf(stderr, "key %s SHA256:%s\n", alg, b); return getenv("NOKEY") != 0; }
static int c_ask(void *c, const char *prompt, char *b, size_t n, int echo)
{
	(void)c;
	fprintf(stderr, "ask \"%s\" %d\n", prompt, echo);
	if (!next_) return -1;
	char *a = next_, *e = strchr(a, ',');
	if (e) *e = 0;
	next_ = e ? e + 1 : 0;
	return snprintf(b, n, "%s", a);
}
static void c_say(void *c, const char *p, size_t n) { (void)c; fprintf(stderr, "say \"%.*s\"\n", (int)n, p); }
static void c_data(void *c, int err, const uint8_t *p, size_t n) { (void)c; fflush(stdout); if (write(err ? 2 : 1, p, n) != (ssize_t)n) abort(); }

static int hex(uint8_t *o, const char *h) { int n = 0; for (; h[0] && h[1]; h += 2) { unsigned v; sscanf(h, "%2x", &v); o[n++] = (uint8_t)v; } return n; }
static int self(void)
{
	static const struct { const char *key, *msg, *tag; } v[] = {    /* RFC 8439: 2.5.2, A.3 2, 7-11 */
		{ "85d6be7857556d337f4452fe42d506a80103808afb0db2fd4abff6af4149f51b", "43727970746f6772617068696320466f72756d2052657365617263682047726f7570", "a8061dc1305136c6c22b8baf0c0127a9" },
		{ "0000000000000000000000000000000036e5f6b5c5e06070f0efca96227a863e", "416e79", 0 },
		{ "0200000000000000000000000000000000000000000000000000000000000000", "ffffffffffffffffffffffffffffffff", "03000000000000000000000000000000" },
		{ "02000000000000000000000000000000ffffffffffffffffffffffffffffffff", "02000000000000000000000000000000", "03000000000000000000000000000000" },
		{ "0100000000000000000000000000000000000000000000000000000000000000", "fffffffffffffffffffffffffffffffff0ffffffffffffffffffffffffffffff11000000000000000000000000000000", "05000000000000000000000000000000" },
		{ "0100000000000000000000000000000000000000000000000000000000000000", "fffffffffffffffffffffffffffffffffbfefefefefefefefefefefefefefefe01010101010101010101010101010101", "00000000000000000000000000000000" },
		{ "0200000000000000000000000000000000000000000000000000000000000000", "fdffffffffffffffffffffffffffffff", "faffffffffffffffffffffffffffffff" },
		{ "0100000000000000040000000000000000000000000000000000000000000000", "e33594d7505e43b900000000000000003394d7505e4379cd01000000000000000000000000000000000000000000000001000000000000000000000000000000", "14000000000000005500000000000000" },
		{ "0100000000000000040000000000000000000000000000000000000000000000", "e33594d7505e43b900000000000000003394d7505e4379cd010000000000000000000000000000000000000000000000", "13000000000000000000000000000000" } };
	int bad = 0;
	for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) {
		uint8_t k[32], m[200], t[16], w[16];
		hex(k, v[i].key);
		int n = hex(m, v[i].msg);
		ssh_poly1305(t, k, m, (size_t)n);
		if (!v[i].tag) continue;
		hex(w, v[i].tag);
		if (memcmp(t, w, 16)) { printf("Poly1305 %zu  WRONG\n", i); bad++; }
	}
	char b[60];
	ssh_b64(b, (const uint8_t *)"Man", 3);
	if (strcmp(b, "TWFu")) { printf("Base64 %s  WRONG\n", b); bad++; }
	ssh_b64(b, (const uint8_t *)"Ma\xff?", 4);
	if (strcmp(b, "TWH/Pw")) { printf("Base64 %s  WRONG\n", b); bad++; }
	/* the tags of random messages, for python to look at */
	srandom(7);
	for (int i = 0; i < 400; i++) {
		uint8_t k[32], m[100], t[16];
		size_t n = (size_t)random() % 100;
		for (int j = 0; j < 32; j++) k[j] = random() % 4 ? (uint8_t)random() : 255;
		for (size_t j = 0; j < n; j++) m[j] = random() % 3 ? 255 : (uint8_t)random();
		ssh_poly1305(t, k, m, n);
		printf("P ");
		for (int j = 0; j < 32; j++) printf("%02x", k[j]);
		printf(" -");
		for (size_t j = 0; j < n; j++) printf("%02x", m[j]);
		printf(" ");
		for (int j = 0; j < 16; j++) printf("%02x", t[j]);
		printf("\n");
	}
	return bad;
}
int main(int c, char **v)
{
	if (c == 2) return self();
	static struct ssh S;
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)atoi(v[1])), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	chop = getenv("CHOP") ? atoi(getenv("CHOP")) : 0;
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (connect(fd, (void *)&a, sizeof a)) { perror("connect"); return 2; }
	snprintf(answers, sizeof answers, "%s", v[3]);
	next_ = answers;
	S.send = c_send; S.recv = c_recv; S.rnd = c_rnd; S.hostkey = c_hostkey; S.ask = c_ask; S.say = c_say; S.data = c_data;
	S.known = strcmp(v[4], "-") ? v[4] : 0;
	const char *term = strcmp(v[5], "-") ? v[5] : 0, *cmd = strcmp(v[6], "-") ? v[6] : 0;
	int r = ssh_start(&S);
	if (!r) fprintf(stderr, "server %s\n", S.server);
	if (!r) r = ssh_login(&S, v[2]);
	if (!r) r = ssh_session(&S, cmd, term, 80, 24, 0x7F);
	int cols, rows;
	if (!r && c > 7 && sscanf(v[7], "%dx%d", &cols, &rows) == 2) r = ssh_size(&S, cols, rows);
	static char b[5000];
	size_t have = 0, from = 0;
	int in = 1;
	while (!r) {
		struct pollfd p[2] = { { fd, POLLIN, 0 }, { 0, POLLIN, 0 } };
		poll(p, in && !have ? 2 : 1, 20000);
		if (p[0].revents) r = ssh_pump(&S);
		if (!r && in && !have && p[1].revents) {
			ssize_t k = read(0, b, sizeof b);
			if (k <= 0) { in = 0; r = ssh_eof(&S); } else { have = (size_t)k; from = 0; }
		}
		while (!r && have) {
			long k = ssh_write(&S, b + from, have);
			if (k < 0) r = (int)k;
			if (k <= 0) break;
			have -= (size_t)k;
			from += (size_t)k;
		}
	}
	fflush(stdout);
	fprintf(stderr, "R %d %d %s\n", r, S.code, S.err);
	return 0;
}
