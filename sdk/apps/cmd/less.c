/* less [-N] [-S] [FILE...]: the text on the terminal's own screen (the alternate one: the shell's screen back after q),
 * back and forth anywhere (sketch b3-less.png, Б3). The last row: the status, black on light grey: ":" (or what is
 * typed, or a message) on the left; the flags, the name, the lines shown "of" all (once known) and the percent on
 * the right. Keys: Space f PgDn / b PgUp a page, Enter j Down / k Up a line, d / u half a page, g Home < / G End > the
 * start / end, /text ?text a search forward / back (all the matches on the screen highlighted; case folded for Latin
 * and Cyrillic unless the text has a capital), n / N the next / previous match, Esc u no highlighting, -N line
 * numbers, -S long lines cut (Left / Right half a screen sideways), F wait for new lines (as tail -f; Ctrl+C stops),
 * = the file's numbers, :n / :p the next / previous file, h the help, q Q Ctrl+C out. A file is opened only while
 * it is read (FAT locks a file open for reading against writers: PLAY_STATS appends to its file each second); a pipe
 * is read as it is needed. The keys: from the terminal (stdin when it is one, else stderr's: `ls | less`), raw.
 * The output not a terminal: as cat. */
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
struct mv_tstr { unsigned id; const char *s; };
#define TS(n, s) { (n), (s) }
#define TT(x) ((x).s)
#endif

#define USAGE "less [-N] [-S] [FILE...]"
#define NUMW 7                          /* "%6d " */
#define MAXC 160                        /* the widest screen handled */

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
	struct winsize w;
#ifdef __MALVINA_OS
	if (tcgetwinsize(1, &w) == 0 && w.ws_row > 2 && w.ws_col > 16) { rows = w.ws_row; cols = w.ws_col; }
#else
	if (ioctl(1, TIOCGWINSZ, &w) == 0 && w.ws_row > 2 && w.ws_col > 16) { rows = w.ws_row; cols = w.ws_col; }
#endif
	if (cols > MAXC) cols = MAXC;
}

/* ---------------------------------------------------------------- the text: in memory, split into lines */
static char *tx;
static size_t tn, tcap;                 /* bytes read */
static const char *tpath;               /* a regular file: opened for each read; 0: tfd (a pipe, the terminal) */
static int tfd, teof, tshort;           /* tshort: out of memory, the rest not read */
static off_t tsize;                     /* a regular file's size, -1 not known */
static size_t *ls;                      /* the lines' starts */
static long nl, lcap;
static size_t done;                     /* split up to here */
static int partial;                     /* the last line has no '\n' (it may still grow: F) */
static int more_in(void)                /* 0 at the end of the input */
{
	if (teof) return 0;
	if (tn + 16384 > tcap) {
		size_t c = tcap ? tcap + tcap / 2 + 16384 : 32768;
		char *q = realloc(tx, c);
		if (!q) { teof = tshort = 1; return 0; }   /* no memory: the text ends here */
		tx = q; tcap = c;
	}
	ssize_t r;
	if (tpath) {
		int fd = open(tpath, O_RDONLY);
		r = fd < 0 ? -1 : lseek(fd, (off_t)tn, SEEK_SET) < 0 ? -1 : read(fd, tx + tn, 16384);
		if (fd >= 0) close(fd);
	} else
		r = read(tfd, tx + tn, 16384);
	if (r <= 0) { teof = 1; return 0; }
	tn += (size_t)r;
	return 1;
}
static void line_add(size_t at)
{
	if (nl == lcap) {
		lcap = lcap ? lcap * 2 : 256;
		size_t *q = realloc(ls, (size_t)lcap * sizeof *ls);
		if (!q) { errs("memory", "out of memory"); exit(1); }
		ls = q;
	}
	ls[nl++] = at;
}
static int lines_to(long k)             /* the lines up to k known: 1 there */
{
	while (nl <= k) {
		char *e;
		while (!(e = memchr(tx + done, '\n', tn - done)) && more_in()) ;
		if (e) { line_add(done); done = (size_t)(e - tx) + 1; continue; }
		if (done < tn) { line_add(done); done = tn; partial = 1; continue; }   /* the last one, no '\n' */
		return 0;
	}
	return 1;
}
static void all_lines(void) { lines_to(0x7FFFFFFF); }
static const char *line(long k, size_t *len)
{
	size_t s = ls[k], e = k + 1 < nl ? ls[k + 1] : done;
	if (e > s && tx[e - 1] == '\n') e--;
	if (e > s && tx[e - 1] == '\r') e--;
	*len = e - s;
	return tx + s;
}
static void text_reset(void)
{
	tn = 0; nl = 0; done = 0; teof = tshort = partial = 0;
}

/* ---------------------------------------------------------------- the screen rows of a line */
static int num, chop;                   /* -N, -S */
static int shift;                       /* -S: the columns left out on the left */
static int width(void) { return cols - (num ? NUMW : 0); }
static int layout(long k, int want, const uint8_t *hit);
static int rows_of(long k) { return chop ? 1 : layout(k, -1, 0); }   /* the screen rows of line k */

/* the position: the top row shown is row tr of line tl */
static long tl;
static int tr;
static int page_rows(void) { return rows - 1; }
static int step_down(long *l, int *r)   /* the next row: 0 none */
{
	if (*r + 1 < rows_of(*l)) { (*r)++; return 1; }
	if (!lines_to(*l + 1)) return 0;
	(*l)++; *r = 0;
	return 1;
}
static int step_up(long *l, int *r)
{
	if (*r > 0) { (*r)--; return 1; }
	if (*l == 0) return 0;
	(*l)--; *r = rows_of(*l) - 1;
	return 1;
}
static void down(int n) { while (n-- > 0 && step_down(&tl, &tr)) ; }   /* past the end: clamp() at the drawing */
static void up(int n) { while (n-- > 0 && step_up(&tl, &tr)) ; }
static void clamp(void)                 /* no rows after the text's end while the text is longer than a page */
{
	if (nl == 0) { tl = 0; tr = 0; return; }
	if (tl >= nl) { tl = nl - 1; tr = 0; }
	if (tr >= rows_of(tl)) tr = rows_of(tl) - 1;
	long l = tl;
	int r = tr, n = 1;
	while (n < page_rows() && step_down(&l, &r)) n++;
	if (n < page_rows()) up(page_rows() - n);
}
static void to_end(void)
{
	all_lines();
	if (nl == 0) return;
	tl = nl - 1; tr = rows_of(tl) - 1;
	clamp();
}

/* ---------------------------------------------------------------- the search */
static char pat[160];                   /* the last searched; hl: highlighted */
static int hl, back_dir;                /* back_dir: the last search was "?" */
static int pat_case;                    /* the pattern has a capital: the case kept */
static char *lb;
static size_t lbcap;
static const char *cmp_line(long k, size_t *n)   /* line k as compared (folded unless pat_case), 0-ended */
{
	const char *p = line(k, n);
	if (*n + 1 > lbcap) { lbcap = *n + 64; free(lb); lb = xmalloc(lbcap); }
	memcpy(lb, p, *n);
	lb[*n] = 0;
	for (size_t i = 0; i < *n; i++) if (!lb[i]) lb[i] = 1;   /* NULs do not end it */
	if (!pat_case) u8_fold(lb, *n);
	return lb;
}
static char fpat[sizeof pat];
static void pat_set(void)
{
	size_t n = strlen(pat);
	memcpy(fpat, pat, n + 1);
	u8_fold(fpat, n);
	pat_case = strcmp(fpat, pat) != 0;
	if (pat_case) memcpy(fpat, pat, n + 1);
}
static int has(long k)
{
	size_t n;
	return strstr(cmp_line(k, &n), fpat) != 0;
}
static long find(long from, int dir)    /* the first line with a match from line from on (dir 1 down, -1 up): -1 */
{
	for (long k = from; k >= 0 && lines_to(k); k += dir) if (has(k)) return k;
	return -1;
}
static long count(void)                 /* the matches in the whole file (a pipe: in what is read) */
{
	if (tpath) all_lines();
	long c = 0;
	size_t fl = strlen(fpat);
	for (long k = 0; k < nl; k++) {
		size_t n;
		const char *p = cmp_line(k, &n);
		for (const char *m = p; (m = strstr(m, fpat)); m += fl) c++;
	}
	return c;
}

/* ---------------------------------------------------------------- one screen row: cells, then out */
static struct cell { char b[4]; uint8_t n, hit; } cell[MAXC];
static int layout(long k, int want, const uint8_t *hit)
{
	/* want < 0: the rows of line k (wrapped). Else the cells of its row want (-S: the columns shift.. of it); 1 when
	 * (-S) the line goes on past the right edge. A tab: to the next column of 8 (of the row when wrapped); a
	 * control character '?'; a UTF-8 character one column. */
	size_t n;
	const char *p = line(k, &n);
	int w = width(), c = 0, row = 0;
	if (want >= 0) for (int i = 0; i < w; i++) { cell[i].b[0] = ' '; cell[i].n = 1; cell[i].hit = 0; }
	for (size_t o = 0; o < n; ) {
		uint8_t b = (uint8_t)p[o];
		size_t len = 1;
		if (b >= 0xC0) while (len < 4 && o + len < n && ((uint8_t)p[o + len] & 0xC0) == 0x80) len++;
		int d = b == '\t' ? 8 - c % 8 : 1;
		if (!chop && c + d > w && c) { row++; c = 0; if (b == '\t') d = 8; }
		if (want >= 0 && !chop && row > want) break;
		if (want >= 0 && (chop || row == want)) {
			if (chop && c + d > shift + w) return 1;
			for (int i = 0; i < d; i++) {
				int x = chop ? c + i - shift : c + i;
				if (x < 0 || x >= w) continue;
				struct cell *e = &cell[x];
				e->hit = hit && hit[o];
				if (b == '\t' || i) { e->b[0] = ' '; e->n = 1; }
				else if (b < 32 || b == 127 || (b >= 0x80 && b < 0xC0)) { e->b[0] = '?'; e->n = 1; }
				else { memcpy(e->b, p + o, len); e->n = (uint8_t)len; }
			}
		}
		c += d;
		o += len;
	}
	return want < 0 ? row + 1 : 0;
}
static void at(int r, int c) { outf("\033[%d;%dH", r + 1, c + 1); }
static void draw_row(int y, long k, int r)
{
	at(y, 0);
	if (num) {
		if (r == 0) outf("\033[90m%6ld\033[0m ", k + 1);
		else outs("       ");
	}
	uint8_t *hit = 0;
	if (hl && fpat[0]) {
		size_t n, fl = strlen(fpat);
		const char *q = cmp_line(k, &n);
		for (const char *m = q; (m = strstr(m, fpat)); m += fl) {
			if (!hit && !(hit = calloc(n + 1, 1))) break;
			memset(hit + (m - q), 1, fl);
		}
	}
	int w = width(), wide = layout(k, r, hit);
	free(hit);
	int last = w - 1;                                       /* the cells out up to the last one not blank */
	while (last >= 0 && cell[last].b[0] == ' ' && !cell[last].hit) last--;
	if (wide) last = w - 2;
	int on = 0;
	for (int x = 0; x <= last; x++) {
		if (cell[x].hit != on) { outs(cell[x].hit ? "\033[30;43m" : "\033[0m"); on = cell[x].hit; }
		out(cell[x].b, cell[x].n);
	}
	if (on) outs("\033[0m");
	if (wide) { at(y, cols - 1); outs("\033[30;47m>\033[0m"); }
	else outs("\033[K");
}

/* ---------------------------------------------------------------- the screen */
static char msg[200];                   /* the status's left side, once */
static const char *fname;
static int nfiles, fi, following;
static long bot;                        /* the last line shown */
static int known(void)                  /* all the lines known */
{
	if (tpath && !following && tn >= (size_t)tsize) all_lines();   /* all read: split it all (no waiting) */
	return teof && done >= tn && !following;
}
static int pct(void)                    /* how far the screen's end is: -1 not known */
{
	if (nl == 0) return 100;
	if (known()) return (int)((bot + 1) * 100 / nl);
	if (tsize > 0) { size_t e = bot + 1 < nl ? ls[bot + 1] : done; return (int)((off_t)e * 100 / tsize); }
	return -1;
}
static int bare;                        /* the status: its left side only (the help) */
static void status(const char *left, int cur)
{
	char rt[300];
	size_t k = 0;
#define ADD(...) (k += (size_t)snprintf(rt + k, k < sizeof rt ? sizeof rt - k : 0, __VA_ARGS__), k = k < sizeof rt ? k : sizeof rt - 1)
#define DOT " \xC2\xB7 "
	rt[0] = 0;
	if (num || chop) { ADD("%s%s%s" DOT, num ? "-N" : "", num && chop ? " " : "", chop ? "-S" : ""); }
	if (chop && shift) { ADD(T(20, "column %d"), shift + 1); ADD(DOT); }
	if (fname) ADD("%s" DOT, fname);
	if (nfiles > 1) { ADD(T(21, "file %d of %d"), fi + 1, nfiles); ADD(DOT); }
	if (nl == 0) ADD("%s", T(22, "empty"));
	else {
		ADD(T(23, "lines %ld\xE2\x80\x93%ld"), tl + 1, bot + 1);
		if (known()) ADD(T(24, " of %ld"), nl);
		int p = pct();
		if (p >= 0) ADD(DOT "%d %%", p);
	}
	if (tshort) { ADD(DOT); ADD("%s", T(25, "out of memory: the rest not read")); }
	int lw = (int)u8_cols(left), rw = bare ? 0 : (int)u8_cols(rt);
	if (lw + 2 + rw > cols) rw = 0;                         /* no room: the left side wins */
	at(rows - 1, 0);
	outs("\033[30;47m");
	outs(left);
	for (int i = lw; i < cols - rw - 1; i++) outc(' ');
	if (rw) { outs(rt); outc(' '); }
	outs("\033[0m");
	at(rows - 1, cur >= 0 ? cur : lw);
	out_flush();
}
static void draw(void)
{
	size();
	clamp();
	long l = tl;
	int r = tr, y = 0;
	bot = tl;
	if (lines_to(l))
		for (; y < page_rows(); y++) {
			draw_row(y, l, r);
			bot = l;
			if (!step_down(&l, &r)) { y++; break; }
		}
	for (; y < page_rows(); y++) { at(y, 0); outs("\033[K"); }
	status(msg[0] ? msg : following ? T(26, "Waiting for new lines\xE2\x80\xA6 Ctrl+C \xE2\x80\x94 stop") : ":", msg[0] || following ? -1 : 1);
	msg[0] = 0;
}

/* ---------------------------------------------------------------- the keys */
enum { K_NONE, K_PAGE, K_BACK, K_DOWN, K_UP, K_HALF, K_HALFBACK, K_HOME, K_END, K_FIND, K_RFIND, K_NEXT, K_PREV,
       K_LEFT, K_RIGHT, K_DASH, K_COLON, K_FOLLOW, K_INFO, K_HELP, K_ESC, K_QUIT, K_U };
static int key_byte(int ms)             /* -1: none in ms (ms < 0: wait) */
{
	struct pollfd p = { kfd, POLLIN, 0 };
	if (ms >= 0 && poll(&p, 1, ms) <= 0) return -1;
	unsigned char c;
	ssize_t r = read(kfd, &c, 1);
	return r == 1 ? c : r == 0 ? 3 : -1;    /* the terminal gone: as Ctrl+C */
}
static int key_of(int c)
{
	switch (c) {
	case ' ': case 'f': case 6: case 'z': return K_PAGE;
	case 'b': case 2: case 'w': return K_BACK;
	case '\r': case '\n': case 'j': case 'e': case 5: case 14: return K_DOWN;
	case 'k': case 'y': case 25: case 16: case 11: return K_UP;
	case 'd': case 4: return K_HALF;
	case 'u': return K_U;
	case 21: return K_HALFBACK;
	case 'g': case '<': return K_HOME;
	case 'G': case '>': return K_END;
	case '/': return K_FIND;
	case '?': return K_RFIND;
	case 'n': return K_NEXT;
	case 'N': return K_PREV;
	case '-': return K_DASH;
	case ':': return K_COLON;
	case 'F': return K_FOLLOW;
	case '=': case 7: return K_INFO;
	case 'h': case 'H': return K_HELP;
	case 'q': case 'Q': case 3: return K_QUIT;
	case 033: {
		int d = key_byte(50);
		if (d < 0) return K_ESC;                /* Esc alone */
		if (d == 'u') return K_ESC + 100;       /* Esc u typed fast */
		if (d != '[' && d != 'O') return K_NONE;
		int a = key_byte(50), e = a;
		while ((e >= '0' && e <= '9') || e == ';') e = key_byte(50);
		switch (a) {
		case 'A': return K_UP;
		case 'B': return K_DOWN;
		case 'C': return K_RIGHT;
		case 'D': return K_LEFT;
		case 'H': return K_HOME;
		case 'F': return K_END;
		case '1': return e == '~' ? K_HOME : K_NONE;
		case '4': return e == '~' ? K_END : K_NONE;
		case '5': return e == '~' ? K_BACK : K_NONE;
		case '6': return e == '~' ? K_PAGE : K_NONE;
		}
		return K_NONE;
	}
	}
	return K_NONE;
}
static int ask(char lead, char *buf, size_t cap)   /* a text typed on the status row after lead: 0 cancelled */
{
	size_t n = 0;
	buf[0] = 0;
	for (;;) {
		char l[sizeof pat + 2];
		snprintf(l, sizeof l, "%c%s", lead, buf);
		status(l, -1);
		int c = key_byte(-1);
		if (c == '\r' || c == '\n') return 1;
		if (c == 3 || c < 0) return 0;
		if (c == 033) { if (key_byte(50) < 0) return 0; while (key_byte(20) >= 0) ; continue; }   /* Esc; a sequence: dropped */
		if (c == 127 || c == 8) {
			if (!n) return 0;
			while (n && ((uint8_t)buf[n - 1] & 0xC0) == 0x80) n--;
			if (n) n--;
			buf[n] = 0;
			continue;
		}
		if (c >= 32 && n < cap - 1) { buf[n++] = (char)c; buf[n] = 0; }
	}
}
static long found = -1;                 /* the line of the last match */
static void search(int dir, int again)  /* again (n, N): on from the last match when it is on the screen; else from
                                         * the top line (forward) or the last one shown (back), those included */
{
	if (!pat[0]) { snprintf(msg, sizeof msg, "%s", T(27, "No previous search")); return; }
	hl = 1;
	long from = again && found >= tl && found <= bot ? found + dir : dir > 0 ? tl : bot;
	long k = from < 0 ? -1 : find(from, dir);
	if (k < 0) { snprintf(msg, sizeof msg, T(28, "Not found: \xC2\xAB%s\xC2\xBB"), pat); return; }
	found = k;
	tl = k; tr = 0;
	snprintf(msg, sizeof msg, T(29, "found: %ld"), count());
}

static void help(void)                  /* one page (b3-less.png L5); any key: back */
{
	static const struct { struct mv_tstr k, t; } H[] = {   /* the keys: k.id 0 as they are */
		{ { 0, "" }, TS(40, "less \xE2\x80\x94 keys") },
		{ TS(57, "Space f PgDn"), TS(41, "a page forward          b PgUp      a page back") },
		{ { 0, "Enter j \xE2\x86\x93" }, TS(42, "a line forward          k \xE2\x86\x91         a line back") },
		{ { 0, "d" }, TS(43, "half a page forward     u           half a page back") },
		{ { 0, "g Home <" }, TS(44, "the start               G End >     the end") },
		{ TS(58, "/text"), TS(45, "search forward          ?text       search back") },
		{ { 0, "n" }, TS(46, "the next one            N           the previous one") },
		{ { 0, "Esc u" }, TS(47, "no highlighting") },
		{ { 0, "-N" }, TS(48, "line numbers on / off   -S          long lines cut") },
		{ { 0, "\xE2\x86\x90 \xE2\x86\x92" }, TS(49, "sideways half a screen (with -S)") },
		{ { 0, "F" }, TS(50, "wait for new lines (as tail -f), Ctrl+C \xE2\x80\x94 stop") },
		{ { 0, "=" }, TS(51, "the name, lines, bytes, %") },
		{ { 0, ":n :p" }, TS(52, "the next / previous file") },
		{ { 0, "h" }, TS(53, "this help               q Q Ctrl+C  out") },
		{ { 0, "" }, TS(54, "The search ignores case (Latin, Cyrillic) unless the text has a capital.") },
		{ { 0, "" }, TS(55, "less FILE...   less < file   ls -l | less   less -N -S FILE") },
	};
	size();
	outs("\033[H\033[2J");
	for (unsigned i = 0, y = 1; i < sizeof H / sizeof H[0]; i++, y++) {
		if (i == 14) y++;                       /* a blank row before the notes */
		at((int)y, 2);
		const char *t = TT(H[i].t), *k = H[i].k.id ? TT(H[i].k) : H[i].k.s;
		if (k[0]) { outs("\033[1;97m"); outs(k); outs("\033[0m"); at((int)y, 18); outs(t); }
		else if (i == 0) { outs("\033[1;97m"); outs(t); outs("\033[0m"); }
		else outs(t);
	}
	bare = 1;
	status(T(56, "Help \xE2\x80\x94 q back"), -1);
	bare = 0;
	key_byte(-1);
}

/* ---------------------------------------------------------------- F: new lines as they come */
static void follow(void)
{
	following = 1;
	size_t was = (size_t)-1;                /* drawn with this much text (a redraw only when it changed) */
	for (;;) {
		if (partial) { nl--; done = ls[nl]; partial = 0; }   /* the last line, no '\n' yet: it may grow */
		if (tpath) {
			struct stat st;
			if (stat(tpath, &st) == 0) {
				if (st.st_size < (off_t)tn) { text_reset(); was = (size_t)-1; }   /* truncated: from the start */
				tsize = st.st_size;
			}
			teof = 0;
			while (more_in()) ;
		} else {                                /* a pipe: what is there now, no waiting */
			struct pollfd p = { tfd, POLLIN, 0 };
			while (!teof && poll(&p, 1, 0) > 0) more_in();
		}
		to_end();
		if (tn != was) { draw(); was = tn; }
		int c = key_byte(250);
		if (c == 3 || c == 'q' || c == 'Q') break;
	}
	following = 0;
}

/* ---------------------------------------------------------------- one file: K_QUIT, or 1 / -1 the next / previous */
static char **files;
static int view(void)
{
	int last_esc = 0;
	for (;;) {
		draw();
		int c = key_byte(-1);
		int k = key_of(c);
		if (k == K_ESC + 100) { hl = 0; continue; }
		if (k == K_U) k = last_esc ? (hl = 0, K_NONE) : K_HALFBACK;
		last_esc = k == K_ESC;
		int h = page_rows() / 2;
		switch (k) {
		case K_PAGE: down(page_rows()); break;
		case K_BACK: up(page_rows()); break;
		case K_DOWN: down(1); break;
		case K_UP: up(1); break;
		case K_HALF: down(h); break;
		case K_HALFBACK: up(h); break;
		case K_HOME: tl = 0; tr = 0; break;
		case K_END: to_end(); break;
		case K_FIND: case K_RFIND: {
			char b[sizeof pat];
			if (!ask(k == K_FIND ? '/' : '?', b, sizeof b)) break;
			if (b[0]) { memcpy(pat, b, sizeof pat); pat_set(); }
			back_dir = k == K_RFIND;
			search(back_dir ? -1 : 1, 0);
			break;
		}
		case K_NEXT: search(back_dir ? -1 : 1, 1); break;
		case K_PREV: search(back_dir ? 1 : -1, 1); break;
		case K_LEFT: if (chop) { shift -= width() / 2; if (shift < 0) shift = 0; } break;
		case K_RIGHT: if (chop) shift += width() / 2; break;
		case K_DASH: {
			status("-", 1);
			int o = key_byte(-1);
			if (o == 'N') { num = !num; snprintf(msg, sizeof msg, "%s", num ? T(30, "line numbers: on") : T(31, "line numbers: off")); }
			else if (o == 'S') { chop = !chop; shift = 0; tr = 0; snprintf(msg, sizeof msg, "%s", chop ? T(32, "long lines: cut") : T(33, "long lines: wrapped")); }
			else if (o != 033 && o != 3) snprintf(msg, sizeof msg, "%s", T(34, "-N or -S"));
			break;
		}
		case K_COLON: {
			status(":", 1);
			int o = key_byte(-1);
			if (o == 'n') { if (fi + 1 < nfiles) return 1; snprintf(msg, sizeof msg, "%s", T(35, "No next file")); }
			else if (o == 'p') { if (fi > 0) return -1; snprintf(msg, sizeof msg, "%s", T(36, "No previous file")); }
			else if (o == 'q' || o == 'Q') return K_QUIT;
			break;
		}
		case K_FOLLOW: follow(); break;
		case K_INFO: {
			all_lines();
			snprintf(msg, sizeof msg, T(37, "%s \xC2\xB7 lines: %ld \xC2\xB7 bytes: %lu \xC2\xB7 %d %%"), fname ? fname : "stdin",
			         nl, (unsigned long)tn, pct());
			break;
		}
		case K_HELP: help(); break;
		case K_QUIT: return K_QUIT;
		}
	}
}
static int load(int k)                  /* file k to view: 0 it cannot be read (a message) */
{
	text_reset();
	tl = 0; tr = 0; shift = 0; found = -1;
	const char *f = files[k];
	fname = f;
	if (!f || !strcmp(f, "-")) { tpath = 0; tfd = 0; tsize = -1; fname = 0; return 1; }
	struct stat st;
	if (stat(f, &st) != 0) { snprintf(msg, sizeof msg, "%s: %s", f, cmd_strerror(errno)); return 0; }
	if (S_ISDIR(st.st_mode)) { snprintf(msg, sizeof msg, "%s: %s", f, cmd_strerror(EISDIR)); return 0; }
	if (S_ISREG(st.st_mode)) { tpath = f; tsize = st.st_size; }
	else {                                  /* not a plain file: kept open */
		tpath = 0; tsize = -1;
		if ((tfd = open(f, O_RDONLY)) < 0) { snprintf(msg, sizeof msg, "%s: %s", f, cmd_strerror(errno)); return 0; }
	}
	return 1;
}

int main(int argc, char **argv)
{
	cmd_name = "less";
#ifdef __MALVINA_OS
	l10n_cat = mv_cat_open("commands");
#endif
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "NS", USAGE, on, val), bad = 0;
	if (!isatty(1)) {                        /* not a terminal: as cat */
		char b[4096];
		ssize_t r;
		int n = argc - i;
		for (int k = i; k < argc || (!n && k == i); k++) {
			int fd = n ? cmd_open_in(argv[k]) : 0;
			if (fd < 0) { bad = 1; continue; }
			if (n && is_dir(argv[k])) { bad |= err(argv[k], EISDIR); close(fd); continue; }
			while ((r = cmd_read(fd, b, sizeof b)) > 0) out(b, (size_t)r);
			if (r < 0) bad |= err(n ? argv[k] : "stdin", errno);
			if (fd) close(fd);
		}
		out_flush();
		return bad;
	}
	num = on['N'] > 0;
	chop = on['S'] > 0;
	kfd = isatty(0) ? 0 : isatty(2) ? 2 : -1;
#ifndef __MALVINA_OS
	if (kfd == 2) { int t = open("/dev/tty", O_RDONLY); if (t >= 0) kfd = t; }
#endif
	if (kfd < 0) { errs("the keys", "no terminal"); return 1; }
	static char *dash[] = { "-", 0 };
	if (i == argc) {
		if (kfd == 0) { errs("stdin", "the terminal: a file is needed"); cmd_usage(USAGE); }
		files = dash; nfiles = 1;
	} else {
		files = argv + i; nfiles = argc - i;
		for (int k = 0; k < nfiles; k++) {      /* the ones that cannot be read: said now, left out */
			struct stat st;
			if (!strcmp(files[k], "-")) continue;
			int e = stat(files[k], &st) != 0 ? errno : S_ISDIR(st.st_mode) ? EISDIR : 0;
			if (!e) continue;
			bad |= err(files[k], e);
			memmove(files + k, files + k + 1, (size_t)(nfiles - k - 1) * sizeof *files);
			nfiles--; k--;
		}
		if (!nfiles) return bad;
	}
	size();
	raw(1);
	outs("\033[?1049h\033[H\033[2J");
	for (fi = 0; fi < nfiles; ) {
		if (!load(fi)) { bad = 1; }
		int r = view();
		if (!tpath && tfd > 0) close(tfd);
		if (r == K_QUIT) break;
		fi += r;
	}
	outs("\033[?1049l");
	out_flush();
	raw(0);
	free(tx); free(ls); free(lb);
	return bad;
}
