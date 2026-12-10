/* more [FILE...]: the text a page at a time on the terminal (sketch o96a-more.png, О9.6а). The last row: the prompt,
 * black on light grey: "--More-- name (41 %)"; space / f / PgDn a page, Enter / j / Down a row, b / PgUp a page
 * back, k / Up a row back, / a pattern (case folded: Latin, Cyrillic), n the next one, q / Esc / Ctrl+C out. The
 * text as it is (no colours of its own), long lines wrapped, tabs every 8. At the end of a file: "(END)", then the
 * next file under ":: name ::". The output not a terminal: as cat. The keys: from the terminal (stdin when it is
 * one, else stderr's: `ls | more`), raw while more runs. The input is kept in memory (back needs it). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <termios.h>
#include <sys/stat.h>
#include <fcntl.h>
#include "cmd.h"
#ifdef __MALVINA_OS
#include "locale.h"
#include "l10n.h"
mv_catalog_t *l10n_cat;
#else
#include <sys/ioctl.h>
#define T(n, s) (s)
#endif

#define USAGE "more [FILE...]"

static int kfd = -1, rows = 25, cols = 80;
static struct termios t0;
static int raw_on;
static void raw(int on)
{
	if (on) {
		if (tcgetattr(kfd, &t0) != 0) return;
		struct termios t = t0;
		t.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG);
		t.c_cc[VMIN] = 1;
		t.c_cc[VTIME] = 0;
		raw_on = tcsetattr(kfd, TCSANOW, &t) == 0;
	} else if (raw_on) {
		tcsetattr(kfd, TCSANOW, &t0);
		raw_on = 0;
	}
}
static void size(void)
{
#ifdef __MALVINA_OS
	struct winsize w;
	if (tcgetwinsize(1, &w) == 0 && w.ws_row > 2 && w.ws_col > 8) { rows = w.ws_row; cols = w.ws_col; }
#else
	struct winsize w;
	if (ioctl(1, TIOCGWINSZ, &w) == 0 && w.ws_row > 2 && w.ws_col > 8) { rows = w.ws_row; cols = w.ws_col; }
#endif
}

/* ---------------------------------------------------------------- the text: in memory, split into screen rows */
static char *tx;
static size_t tn, tcap;                 /* bytes read */
static int tfd, teof;
static off_t tsize;                     /* a regular file's size (the percent), -1 not known */
static size_t *rs;                      /* the screen rows' starts */
static long nr, rcap;
static size_t done;                     /* split up to here */
static int more_in(void)                /* 0 at the end of the input */
{
	if (teof) return 0;
	if (tn + 4096 > tcap) {
		size_t c = tcap ? tcap * 2 : 16384;
		char *q = realloc(tx, c);
		if (!q) { teof = 1; return 0; }        /* no memory: the text ends here */
		tx = q; tcap = c;
	}
	ssize_t r = read(tfd, tx + tn, 4096);
	if (r <= 0) { teof = 1; return 0; }
	tn += (size_t)r;
	return 1;
}
static void row_add(size_t at)
{
	if (nr == rcap) { rcap = rcap ? rcap * 2 : 256; rs = realloc(rs, (size_t)rcap * sizeof *rs); if (!rs) { errs("memory", "out of memory"); exit(1); } }
	rs[nr++] = at;
}
static size_t row_split(size_t o)       /* where the row from o ends (its next's start); the line whole in tx */
{
	int c = 0;
	while (o < tn && tx[o] != '\n') {
		uint8_t b = (uint8_t)tx[o];
		int w = b == '\t' ? 8 - c % 8 : (b & 0xC0) == 0x80 ? 0 : 1;
		if (c + w > cols && c) return o;
		c += w;
		o++;
	}
	return o < tn ? o + 1 : o;
}
static int rows_to(long k)              /* the rows up to k split: 1 there */
{
	while (nr <= k) {
		if (done >= tn && teof) return 0;
		while (!teof && !memchr(tx + done, '\n', tn - done)) more_in();
		if (done >= tn) return 0;
		row_add(done);
		done = row_split(done);
	}
	return 1;
}
static void put_row(long k)             /* one row, its tabs as spaces, control characters as '?' */
{
	size_t e = k + 1 < nr ? rs[k + 1] : done, c = 0;
	char b[512];
	size_t n = 0;
	for (size_t o = rs[k]; o < e; o++) {
		uint8_t ch = (uint8_t)tx[o];
		if (ch == '\n' || ch == '\r') continue;
		if (ch == '\t') { do { b[n++] = ' '; c++; } while (c % 8 && n < sizeof b - 8); }
		else { b[n++] = ch < 32 || ch == 127 ? '?' : (char)ch; if ((ch & 0xC0) != 0x80) c++; }
		if (n > sizeof b - 16) { out(b, n); n = 0; }
	}
	out(b, n);
	outs("\r\n");
}

/* ---------------------------------------------------------------- the screen */
static long top, bot;                   /* the first row shown, the one after the last */
static const char *fname, *next;
static char note[200];                  /* "Not found: ..." before the prompt */
static void prompt(void)
{
	char b[400];
	int end = !rows_to(bot);
	int pc = -1;
	if (end) pc = 100;
	else if (tsize > 0) pc = (int)((off_t)rs[bot] * 100 / tsize);
	int k = snprintf(b, sizeof b, "%s%s", note, T(1, "--More--"));
	if (end) k += snprintf(b + k, sizeof b - (size_t)k, " %s", T(2, "(END)"));
	if (fname) k += snprintf(b + k, sizeof b - (size_t)k, " %s", fname);
	if (!end && pc >= 0) k += snprintf(b + k, sizeof b - (size_t)k, " (%d %%)", pc);
	if (end && next) k += snprintf(b + k, sizeof b - (size_t)k, "   (%s %s)", T(3, "next:"), next);
	(void)k;
	note[0] = 0;
	outs("\033[30;47m");
	outs(b);
	outs("\033[0m");
	out_flush();
}
static void unprompt(void) { outs("\r\033[K"); }
static void forward(long k)             /* k rows more */
{
	unprompt();
	for (long i = 0; i < k && rows_to(bot); i++) put_row(bot++);
	if (bot - top > rows - 1) top = bot - (rows - 1);
}
static void page_at(long t)             /* the page from row t, the screen cleared */
{
	if (t < 0) t = 0;
	top = bot = t;
	outs("\033[H\033[2J");
	for (int i = 0; i < rows - 1 && rows_to(bot); i++) put_row(bot++);
}

/* ---------------------------------------------------------------- the keys */
enum { K_NONE, K_PAGE, K_ROW, K_BACK, K_ROWBACK, K_FIND, K_NEXT, K_QUIT, K_HOME };
static int key_byte(int ms)             /* -1: none in ms (ms < 0: wait) */
{
	struct pollfd p = { kfd, POLLIN, 0 };
	if (ms >= 0 && poll(&p, 1, ms) <= 0) return -1;
	unsigned char c;
	ssize_t r = read(kfd, &c, 1);
	return r == 1 ? c : r == 0 ? 3 : -1;    /* the terminal gone: as Ctrl+C */
}
static int key(void)
{
	int c = key_byte(-1);
	switch (c) {
	case ' ': case 'f': case 6: return K_PAGE;
	case '\r': case '\n': case 'j': return K_ROW;
	case 'b': case 2: return K_BACK;
	case 'k': return K_ROWBACK;
	case 'g': case '<': return K_HOME;
	case '/': return K_FIND;
	case 'n': return K_NEXT;
	case 'q': case 'Q': case 3: return K_QUIT;
	case 033: {
		int d = key_byte(50);
		if (d < 0) return K_QUIT;               /* Esc alone */
		if (d != '[' && d != 'O') return K_NONE;
		int a = key_byte(50), e = a;
		while (e >= '0' && e <= '9') e = key_byte(50);
		if (a == 'B') return K_ROW;
		if (a == 'A') return K_ROWBACK;
		if (a == '6' && e == '~') return K_PAGE;
		if (a == '5' && e == '~') return K_BACK;
		return K_NONE;
	}
	}
	return K_NONE;
}
static char pat[160];
static int ask(void)                    /* "/" and the pattern typed on the prompt's row: 0 cancelled */
{
	size_t n = 0;
	pat[0] = 0;
	for (;;) {
		unprompt();
		outs("\033[30;47m/");
		outs(pat);
		outs("\033[0m");
		out_flush();
		int c = key_byte(-1);
		if (c == '\r' || c == '\n') return n > 0;
		if (c == 3 || c < 0) return 0;
		if (c == 033) { if (key_byte(50) < 0) return 0; while (key_byte(20) >= 0) ; continue; }   /* Esc; a sequence: dropped */
		if (c == 127 || c == 8) { while (n && ((uint8_t)pat[n - 1] & 0xC0) == 0x80) n--; if (n) n--; pat[n] = 0; continue; }
		if (c >= 32 && n < sizeof pat - 1) { pat[n++] = (char)c; pat[n] = 0; }
	}
}
static long find(long from)             /* the row holding the first match at or after row from's start: -1 none */
{
	char f[sizeof pat];
	size_t pn = strlen(pat);
	memcpy(f, pat, pn + 1);
	u8_fold(f, pn);
	if (!rows_to(from)) return -1;
	char *line = 0;
	size_t lcap = 0;
	for (size_t o = rs[from]; ; ) {               /* line by line from there */
		while (!teof && !memchr(tx + o, '\n', tn - o)) more_in();
		if (o >= tn) break;
		char *nl = memchr(tx + o, '\n', tn - o);
		size_t len = nl ? (size_t)(nl - (tx + o)) : tn - o;
		if (len + 1 > lcap) { lcap = len + 1; free(line); line = xmalloc(lcap); }
		memcpy(line, tx + o, len);
		line[len] = 0;
		u8_fold(line, len);
		char *m = strstr(line, f);
		if (m) {
			size_t at = o + (size_t)(m - line);
			free(line);
			long k = from;
			while (rows_to(k + 1) && rs[k + 1] <= at) k++;
			return k;
		}
		o += len + (nl ? 1 : 0);
	}
	free(line);
	return -1;
}
/* one file: 1 go on, 0 quit */
static int page(int fd, const char *name, const char *nx, int first)
{
	tfd = fd; teof = 0; tn = 0; nr = 0; done = 0; top = bot = 0;
	fname = name; next = nx;
	struct stat st;
	tsize = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) ? st.st_size : -1;
	if (!first) { unprompt(); outf(":: %s ::\r\n", name ? name : "stdin"); }
	forward(rows - 1 - (first ? 0 : 1));
	for (;;) {
		prompt();
		int end = !rows_to(bot);
		switch (key()) {
		case K_PAGE: if (end) { unprompt(); return 1; } forward(rows - 1); break;
		case K_ROW: if (end) { unprompt(); return 1; } forward(1); break;
		case K_BACK: page_at(top - (rows - 1)); break;
		case K_ROWBACK: page_at(top - 1); break;
		case K_HOME: page_at(0); break;
		case K_FIND:
			if (!ask()) { unprompt(); break; }
			/* fall through */
		case K_NEXT: {
			if (!pat[0]) { unprompt(); break; }
			long k = find(top + 1);
			if (k < 0) { unprompt(); snprintf(note, sizeof note, "%s \xC2\xAB%s\xC2\xBB  ", T(4, "Not found:"), pat); }
			else page_at(k);
			break;
		}
		case K_QUIT: unprompt(); return 0;
		default: unprompt();
		}
	}
}

int main(int argc, char **argv)
{
	cmd_name = "more";
#ifdef __MALVINA_OS
	l10n_cat = mv_cat_open("commands");
#endif
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "", USAGE, on, val), bad = 0;
	if (!isatty(1)) {                        /* not a terminal: as cat */
		char b[4096];
		ssize_t r;
		int n = argc - i;
		for (int k = i; k < argc || (!n && k == i); k++) {
			int fd = n ? cmd_open_in(argv[k]) : 0;
			if (fd < 0) { bad = 1; continue; }
			while ((r = cmd_read(fd, b, sizeof b)) > 0) out(b, (size_t)r);
			if (r < 0) bad |= err(n ? argv[k] : "stdin", errno);
			if (fd) close(fd);
		}
		out_flush();
		return bad;
	}
	kfd = isatty(0) ? 0 : isatty(2) ? 2 : -1;
#ifndef __MALVINA_OS
	if (kfd == 2) { int t = open("/dev/tty", O_RDONLY); if (t >= 0) kfd = t; }
#endif
	if (kfd < 0) { errs("the keys", "no terminal"); return 1; }
	size();
	raw(1);
	int first = 1;
	if (i == argc) {
		if (kfd == 0) { raw(0); errs("stdin", "the terminal: a file is needed"); cmd_usage(USAGE); }
		page(0, 0, 0, 1);
	}
	for (int k = i; k < argc; k++) {
		int fd = open(argv[k], O_RDONLY);
		if (fd < 0 || is_dir(argv[k])) {
			int e = fd < 0 ? errno : EISDIR;
			if (fd >= 0) close(fd);
			unprompt();
			bad |= err(argv[k], e);
			out_flush();
			continue;
		}
		int go = page(fd, argv[k], k + 1 < argc ? argv[k + 1] : 0, first);
		first = 0;
		close(fd);
		if (!go) break;
	}
	out_flush();
	raw(0);
	free(tx);
	free(rs);
	return bad;
}
