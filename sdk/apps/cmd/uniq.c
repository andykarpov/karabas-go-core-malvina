/* uniq [-c] [-d] [-u] [-i] [INPUT [OUTPUT]]: lines equal to the one before dropped; -c with the count, -d only
 * those repeated, -u only those not, -i case ignored (Latin and Cyrillic) (О9.6а) */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include "cmd.h"

#define USAGE "uniq [-cdui] [INPUT [OUTPUT]]"

static char *prev, *pk;
static size_t pn, pcap;
static long cnt;
static int oc, od, ou;

static void emit(void)
{
	if (!cnt || (od && cnt < 2) || (ou && cnt > 1)) return;
	if (oc) outf("%7ld ", cnt);
	out(prev, pn);
	outc('\n');
}

int main(int argc, char **argv)
{
	cmd_name = "uniq";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "cdui", USAGE, on, val);
	oc = on['c']; od = on['d']; ou = on['u'];
	if (argc - i > 2) cmd_usage(USAGE);
	const char *name = i < argc ? argv[i] : "-";
	int fd = cmd_open_in(name);
	if (fd < 0) return 1;
	if (i + 1 < argc) {
		int o = open(argv[i + 1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (o < 0) return err(argv[i + 1], errno);
		dup2(o, 1);
		close(o);
	}
	struct lines l;
	lines_open(&l, fd);
	char *s, *k = 0;
	size_t kcap = 0;
	ssize_t r;
	while ((r = lines_next(&l, &s)) > 0) {
		if (cmd_break()) cmd_stop();
		size_t n = (size_t)r - (s[r - 1] == '\n');
		const char *ks = s;
		if (on['i']) {
			if (n + 1 > kcap) { free(k); kcap = n + 64; k = xmalloc(kcap); }
			memcpy(k, s, n);
			u8_fold(k, n);
			ks = k;
		}
		if (cnt && n == pn && !memcmp(ks, on['i'] ? pk : prev, n)) { cnt++; continue; }
		emit();
		if (n + 1 > pcap) {
			free(prev); free(pk);
			pcap = n + 64;
			prev = xmalloc(pcap);
			pk = xmalloc(pcap);
		}
		memcpy(prev, s, n);
		memcpy(pk, ks, n);
		pn = n;
		cnt = 1;
	}
	int e = r < 0 ? errno : 0;
	emit();
	lines_close(&l);
	out_flush();
	return e ? err(name, e) : 0;
}
