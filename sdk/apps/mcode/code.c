/* code / mcode [-o | --online] [QUESTION...]: Malvina Code (О18, sketch docs/sketches/o18-mcode.png), a joke AI assistant in
 * the manner of Claude Code. On a terminal: a box with the bow, then questions typed on the input line kept at the
 * bottom (rows-3 .. rows: a rule, "> ", a rule, the hint; the talk scrolls in a region above it), a spinner with a
 * verb while it "thinks" (10-25 frames of 200 ms; Esc or Ctrl+C stops it), the answer (mtext.c), its time and tokens.
 * Commands: /help (or ?), /clear, /cost, /model [N], /online, /offline, /about, /exit (and Ctrl+C, Ctrl+D). The line
 * editor is the shell's (apps/sh/edit.c: arrows, history); Esc alone clears the line. Questions as operands, or a
 * stdin / stdout that is not a terminal: the answers as plain text, no waiting. Online (-o, --online, /online; О18.2):
 * the questions go to karabas.uk (net.c), the spinner turns until the reply (Esc drops it); no reply in 20 s or a bad
 * one: an answer of mine and a note. Local (-l, --local, /local; О19): its own little model (local.c, llm.c; the file
 * /disk/System/Bin/code.mvl, loaded at the first question) makes the answer up a token at a time under the spinner, Esc
 * stops it between tokens; no model file: an answer of mine and a note. Hidden for the tests: -m FILE (the model), -s SEED (the answers), -f MS (a frame of the spinner; the
 * times shown count 200 ms a frame whatever it is), -u URL (the server), -t MS (its time out). Exit 0, 2 bad usage. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <poll.h>
#include <termios.h>
#include <time.h>
#include <errno.h>
#include <signal.h>
#include "cmd.h"
#include "edit.h"
#include "mcode.h"
#ifdef __MALVINA_OS
#include "exec.h"
mv_catalog_t *l10n_cat;
#else
#include <sys/ioctl.h>
#endif

#define USAGE "code [-o | --online | -l | --local] [QUESTION...]"
#define MODEL "/disk/System/Bin/code.mvl"                  /* О19: its own model (sdk/llm/export.py) */
#define SERVER "http://karabas.uk/api/malvina/code"     /* О18.2: karabas-go-api (docs/API.md there) */
#define VERSION "0.1"
#define FRAMES "\xC2\xB7\xE2\x80\xA2*+*\xE2\x80\xA2"     /* · • * + * • */
#define BOX 4                           /* the rows of the input box at the bottom */

#define C_OFF  "\033[0m"
#define C_DIM  "\033[90m"
#define C_ACC  "\033[1;94m"             /* the blue of Malvina's hair */
#define C_BOW  "\033[95m"
#define C_KNOT "\033[35m"
#define C_USR  "\033[1;97m"
#define C_TOOL "\033[1;32m"
#define C_DEL  "\033[31m"
#define C_ADD  "\033[32m"

static int kfd = 0, rows = 25, cols = 80, frame_ms = 200, tty, online, local, net_ms = 20000;
static const char *server = SERVER, *model = MODEL;
static char sid[9];                     /* the session of the server (no repeats there): random */
static struct termios t0;
static int raw_on;
static struct mc M;
static struct ed E;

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
static int size(void)                   /* 1: the size changed */
{
	struct winsize w;
	int r = rows, c = cols;
#ifdef __MALVINA_OS
	if (tcgetwinsize(1, &w) == 0 && w.ws_row > BOX + 4 && w.ws_col > 30) { r = w.ws_row; c = w.ws_col; }
#else
	if (ioctl(1, TIOCGWINSZ, &w) == 0 && w.ws_row > BOX + 4 && w.ws_col > 30) { r = w.ws_row; c = w.ws_col; }
#endif
	if (c > 160) c = 160;
	int ch = r != rows || c != cols;
	rows = r;
	cols = c;
	return ch;
}
static void ed_out(void *ctx, const char *s, size_t n) { (void)ctx; out(s, n); out_flush(); }
static long now_ms(void)
{
#ifdef __MALVINA_OS
	return (long)(mv_time_us() / 1000);
#else
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}
static void sleep_ms(int ms)
{
#ifdef __MALVINA_OS
	mv_sleep_us((uint32_t)ms * 1000);
#else
	usleep((useconds_t)ms * 1000);
#endif
}
static const char *lang(void)           /* the answers' language: Russian for each with a catalog (О33: uk, ol, zm too, the user 2026-12-21), else English */
{
#ifdef __MALVINA_OS
	const char *l = mv_lang();
	return l10n_cat && l && strcmp(l, "en") ? "ru" : "en";
#else
	const char *l = getenv("MCODE_LANG");   /* the host test */
	return l && !strcmp(l, "ru") ? "ru" : "en";
#endif
}
static const char *hint_text(void)
{
	return online ? T(26, "online: karabas.uk   /offline without the network   Ctrl+C to quit")
	     : local ? T(81, "local: my own model   /offline for the canned answers   Ctrl+C to quit")
	              : T(7, "? for help   Esc to clear   Ctrl+C to quit");
}

/* ---------------------------------------------------------------- text: columns, wrapping */
static int u8len(const char *s, size_t n)       /* the columns of n bytes */
{
	int c = 0;
	for (size_t i = 0; i < n; i++) if (((unsigned char)s[i] & 0xC0) != 0x80) c++;
	return c;
}
static size_t u8cut(const char *s, size_t n, int w)   /* the bytes of the first w columns */
{
	size_t i = 0;
	for (int c = 0; i < n; i++) {
		if (((unsigned char)s[i] & 0xC0) != 0x80) { if (c == w) break; c++; }
	}
	return i;
}
/* s wrapped to w columns: each row through row(); the first row after first, the others after more */
static void wrap(const char *s, int w, const char *first, const char *more, const char *col)
{
	const char *lead = first;
	if (w < 10) w = 10;
	while (*s == ' ') s++;
	do {
		size_t n = strlen(s), take = n, next = n;
		if (u8len(s, n) > w) {
			take = u8cut(s, n, w);
			size_t k = take;
			while (k > 0 && s[k] != ' ') k--;
			if (k > 0) take = k;
			next = take;
			while (s[next] == ' ') next++;
			while (take > 0 && s[take - 1] == ' ') take--;
		}
		outs(lead);
		outs(col);
		out(s, take);
		outs(C_OFF "\r\n");
		lead = more;
		s += next;
	} while (*s);
}

/* ---------------------------------------------------------------- the screen */
static void rule(int row)
{
	outf("\033[%d;1H" C_DIM, row);
	for (int i = 0; i < cols; i++) outs("\xE2\x94\x80");
	outs(C_OFF);
}
static void box(const char *hint)       /* the input box: rows-3 .. rows */
{
	rule(rows - 3);
	outf("\033[%d;1H\033[2K", rows - 2);
	rule(rows - 1);
	outf("\033[%d;1H\033[2K " C_DIM "%s" C_OFF, rows, hint);
}
static void hint(const char *h) { outf("\033[%d;1H\033[2K " C_DIM "%s" C_OFF, rows, h); }
static void talk(void) { outs("\033[u"); }      /* the talk's place (saved after each piece of it) */
static void talk_end(void) { outs("\033[s"); }

static void pad(int n) { while (n-- > 0) outc(' '); }
static void banner(void)
{
	static const char *bow[3] = { "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x84   \xE2\x96\x84\xE2\x96\x88\xE2\x96\x88",
		"\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88" C_KNOT "\xE2\x96\x88" C_BOW "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88",
		"\xE2\x96\x88\xE2\x96\x88\xE2\x96\x80   \xE2\x96\x80\xE2\x96\x88\xE2\x96\x88" };
	char l[5][200];
	snprintf(l[0], sizeof l[0], T(1, "v%s · AI on a 68000"), VERSION);
	snprintf(l[1], sizeof l[1], T(2, "Model:  %s (context 64 KB, brains 0)"), mc_model(M.model));
	char cwd[100];
	if (!getcwd(cwd, sizeof cwd)) strcpy(cwd, "?");
	snprintf(l[2], sizeof l[2], T(3, "Folder: %s"), cwd);
	snprintf(l[3], sizeof l[3], "%s", online ? T(25, "Asks karabas.uk. Sense still not guaranteed.") : local ?
	         T(80, "Thinks with its own model, right on the 68000.") : T(4, "Works without the Internet. And without sense."));
	snprintf(l[4], sizeof l[4], "%s", T(5, "/help for help, /exit or Ctrl+C to quit"));
	int w = 13 + u8len(l[0], strlen(l[0])), tw = cols - 12;
	for (int i = 1; i < 5; i++) { int c = u8len(l[i], strlen(l[i])); if (c > w) w = c; }
	if (w > tw) w = tw;
	for (int i = 0; i < 5; i++) l[i][u8cut(l[i], strlen(l[i]), i ? w : w - 13)] = 0;
	outs(C_DIM "\xE2\x94\x8C");
	for (int i = 0; i < w + 12; i++) outs("\xE2\x94\x80");
	outs("\xE2\x94\x90" C_OFF "\r\n");
	for (int r = 0; r < 5; r++) {
		outs(C_DIM "\xE2\x94\x82" C_OFF " ");
		if (r >= 1 && r <= 3) outf(C_BOW "%s" C_OFF, bow[r - 1]);
		else pad(9);
		outs(" ");
		int c;
		if (r == 0) { outf(C_USR "Malvina Code" C_OFF " " C_DIM "%s" C_OFF, l[0]); c = 13 + u8len(l[0], strlen(l[0])); }
		else { outf("%s%s" C_OFF, r == 4 ? C_DIM : "", l[r]); c = u8len(l[r], strlen(l[r])); }
		pad(w - c + 1);
		outs(C_DIM "\xE2\x94\x82" C_OFF "\r\n");
	}
	outs(C_DIM "\xE2\x94\x94");
	for (int i = 0; i < w + 12; i++) outs("\xE2\x94\x80");
	outs("\xE2\x94\x98" C_OFF "\r\n\r\n");
	wrap(T(6, "Tip: ask anything. There will be an answer. A right one: no promises."), cols - 2, " ", " ", C_DIM);
	outs("\r\n");
}
/* the region above the box; the cursor where the talk goes on */
static void layout(int clear)
{
	if (clear) outs("\033[r\033[H\033[2J");
	banner();
	outs("\r\n\r\n\r\n\r\n\033[4A\033[s");          /* BOX rows free below the talk */
	outf("\033[1;%dr", rows - BOX);
	outs("\033[u\033[s");
	box(hint_text());
	out_flush();
}

/* ---------------------------------------------------------------- the answers */
static void say(const char *s) { wrap(s, cols - 2, C_ACC "\xE2\x80\xA2 " C_OFF, "  ", ""); }
static void show(const struct mc_show *sh)
{
	for (int i = 0; i < sh->n; i++) {
		const struct mc_step *st = &sh->step[i];
		outf(C_TOOL "\xE2\x80\xA2 " C_USR "%s" C_OFF "(%s)\r\n", st->tool, st->arg);
		wrap(TT(st->res), cols - 4, "  \xE2\x94\x94 ", "    ", C_DIM);
		for (int k = 0; k < 3 && st->diff[k]; k++)
			outf("    " C_DIM "%4d " C_OFF "%s%s" C_OFF "\r\n", 41, st->diff[k][0] == '-' ? C_DEL : C_ADD, st->diff[k]);
		outs("\r\n");
	}
	say(TT(sh->ans));
	outs("  ");
	outs(T(12, "(no files were touched: I only pretend)"));
	outs("\r\n");
}
/* the server's reply (parsed and cleaned by mc_net_parse) */
static void reply(const struct mc_reply *r)
{
	int steps = 0, says = 0;
	for (int i = 0; i < r->n; i++) {
		const char *t = r->line[i].text;
		switch (r->line[i].kind) {
		case MC_TOOL: {
			const char *p = strchr(t, '(');
			if (steps) outs("\r\n");
			steps = 1;
			outs(C_TOOL "\xE2\x80\xA2 " C_USR);
			out(t, p ? (size_t)(p - t) : strlen(t));
			outs(C_OFF);
			if (p) outs(p);
			outs("\r\n");
			break;
		}
		case MC_RES: wrap(t, cols - 4, "  \xE2\x94\x94 ", "    ", C_DIM); break;
		case MC_DEL:
		case MC_ADD: {                  /* "  41 -   code": the line's number grey, as show() */
			size_t n = u8cut(t, strlen(t), cols - 5), k = 0;
			while (k < n && t[k] == ' ') k++;
			size_t d = k;
			while (k < n && t[k] >= '0' && t[k] <= '9') k++;
			if (k == d || k >= n || t[k] != ' ') k = 0;
			outs("    " C_DIM);
			out(t, k);
			outs(r->line[i].kind == MC_DEL ? C_DEL : C_ADD);
			out(t + k, n - k);
			outs(C_OFF "\r\n");
			break;
		}
		case MC_NOTE: wrap(t, cols - 4, "  ", "  ", C_DIM); break;
		default:
			if (steps && !says) outs("\r\n");
			if (says++) wrap(t, cols - 2, "  ", "  ", "");
			else say(t);
		}
	}
	if (steps) { outs("  "); outs(T(12, "(no files were touched: I only pretend)")); outs("\r\n"); }
}
/* asks the server and waits (no spinner: not a terminal); 1 a reply in r */
static int ask_plain(const char *q, struct mc_reply *r)
{
	if (mc_net_ask(server, lang(), M.model + 1, sid, q, net_ms)) return 0;
	long t0 = now_ms();
	int s;
	while (!(s = mc_net_state()) && now_ms() - t0 < net_ms) sleep_ms(50);
	int ok = 0;
	if (s == 1) {
		int n;
		const char *b = mc_net_body(&n);
		ok = !mc_net_parse(b, n, r);
	}
	mc_net_drop();
	return ok;
}
/* the local model's answer, made up whole (no spinner) into r; 0 no model */
static int local_plain(const char *q, struct mc_reply *r)
{
	if (mc_local_load(model)) return 0;
	mc_local_begin(q, mc_rand(&M), 205);
	while (!mc_local_step()) ;
	mc_local_reply(r);
	return 1;
}
static void answer_plain(const char *q)          /* not a terminal: no colours, no spinner */
{
	if (local) {
		static struct mc_reply r;
		if (local_plain(q, &r)) {
			for (int i = 0; i < r.n; i++) {
				const char *t = r.line[i].text;
				int k = r.line[i].kind;
				outf("%s%s\n", k == MC_TOOL ? "* " : k == MC_RES ? "  " : k == MC_DEL || k == MC_ADD ? "    " : "", t);
			}
			return;
		}
		outf(T(87, "(no model file %s: I answered myself)"), model);
		outs("\n");
	}
	if (online) {
		static struct mc_reply r;
		if (ask_plain(q, &r)) {
			for (int i = 0; i < r.n; i++) {
				const char *t = r.line[i].text;
				int k = r.line[i].kind;
				outf("%s%s\n", k == MC_TOOL ? "* " : k == MC_RES ? "  " : k == MC_DEL || k == MC_ADD ? "    " : "", t);
			}
			return;
		}
		outf("%s\n", T(29, "(the network is silent: I answered myself)"));
	}
	struct mc_ans a;
	mc_answer(&M, q, &a);
	if (a.text) { outs(a.text); outs("\n"); return; }
	for (int i = 0; i < a.show->n; i++) {
		const struct mc_step *st = &a.show->step[i];
		outf("* %s(%s)\n  %s\n", st->tool, st->arg, TT(st->res));
		for (int k = 0; k < 3 && st->diff[k]; k++) outf("    %s\n", st->diff[k]);
	}
	outf("%s\n%s\n", TT(a.show->ans), T(12, "(no files were touched: I only pretend)"));
}

/* a signal ended a wait (the window's new size): taken; 1 a Ctrl+C (MV_SIG_BREAK) */
static int sig_taken(void)
{
#ifdef __MALVINA_OS
	mv_signal_check(MV_SIG_WINCH);
	return mv_signal_check(MV_SIG_BREAK) != 0;
#else
	return 0;
#endif
}
static int key_wait(int ms)              /* a byte within ms, else -1 (a signal: -1, Ctrl+C: 3) */
{
	struct pollfd p = { kfd, POLLIN, 0 };
	unsigned char c;
	int r = poll(&p, 1, ms);
	if (r < 0 && errno == EINTR) return sig_taken() ? 3 : -1;
	if (r <= 0 || read(kfd, &c, 1) != 1) return -1;
	return c;
}
/* the spinner; 1: stopped by Esc / Ctrl+C. *fr: the frames it ran, *tok: the tokens */
static void echo(const char *q)
{
	talk();
	wrap(q, cols - 2, C_DIM "> ", "  ", C_DIM);
	outs("\r\n");
	talk_end();             /* the question stays: the spinner goes under it */
}
/* the window got a new size: the screen made again (as /clear), the question again when one is asked */
static void resized(const char *q)
{
	layout(1);
	if (q) { echo(q); outs("\033[?25l"); hint(T(8, "thinking… Esc to stop")); }
}
/* local: a row kept free under the spinner for the line the model is typing (scrolls the region when at its bottom) */
static void room(void) { talk(); outs("\r\n\033[A"); talk_end(); }
/* local: the line being typed (after the last tag or new line), its last columns, dim, on the row under the spinner */
static void typing(void)
{
	int n;
	const char *s = mc_local_text(&n), *b = s;
	for (int i = 0; i < n; i++) if ((s[i] >= 2 && s[i] <= 7) || s[i] == '\n') b = s + i + 1;
	size_t len = (size_t)(s + n - b);
	int w = cols - 6, c = u8len(b, len);
	outs("\r\n\033[2K  " C_DIM);
	if (c > w) { size_t k = u8cut(b, len, c - w + 1); outs("\xE2\x80\xA6"); b += k; len -= k; }
	out(b, len);
	outs(C_OFF);
}
/* the spinner; 1 stopped by Esc / Ctrl+C, 2 the server's reply came (online), 3 the local model's answer is made up,
 * 0 the time to answer myself (offline, or the server failed: *net -1, or no model: *net -2). *fr: the frames it ran
 * (offline) or its milliseconds (online, local), *tok: the tokens */
static int think(const char *q, int *fr, int *tok, int *net)
{
	int n = 10 + (int)(mc_rand(&M) % 16), t = 0;
	const char *verb = mc_verb(&M);
	long t0 = now_ms();
	*net = 0;
	if (local) {
		if (!mc_local_ready()) {        /* the first question: the model from the disk (a second or two) */
			talk();
			outs("\033[?25l\033[2K" C_BOW "* " C_OFF);
			outs(T(82, "Loading the brains…"));
			out_flush();
		}
		if (mc_local_load(model)) *net = -2;
		else {
			room();
			mc_local_begin(q, mc_rand(&M), 205);
			verb = T(83, "Thinking for real");
			n = 1 << 30;
			t0 = now_ms();
		}
	} else if (online) {
		*net = mc_net_ask(server, lang(), M.model + 1, sid, q, net_ms) ? -1 : 1;
		if (*net > 0) { verb = T(27, "Asking karabas.uk"); n = 1 << 30; }
	}
	static const char fs[] = FRAMES;
	static const int fo[6] = { 0, 2, 5, 6, 7, 8 }, fl[6] = { 2, 3, 1, 1, 1, 3 };
	outs("\033[?25l");
	hint(T(8, "thinking… Esc to stop"));
	for (int f = 0; f < n; f++) {
		if (*net > 0) {                 /* online: until the reply (a second at least), Esc, or the time out */
			int s = mc_net_state();
			long ms = now_ms() - t0;
			if ((s && f >= 5) || ms >= net_ms) {
				*fr = (int)ms;
				*tok = t;
				if (s == 1) return 2;
				*net = -1;
				return 0;
			}
		} else if (local && *net == 0) {        /* local: tokens for a frame's time, at least one */
			long f0 = now_ms();
			int end;
			while (!(end = mc_local_step()) && now_ms() - f0 < frame_ms) ;
			t = mc_local_tokens();
			if (end) { *fr = (int)(now_ms() - t0); *tok = t; return 3; }
		} else if (f && f % 10 == 0) verb = mc_verb(&M);
		if (size()) { resized(q); if (local && !*net) room(); }
		if (!local || *net) t += 7 + (int)(mc_rand(&M) % 23);
		talk();
		outs("\033[2K" C_BOW);
		out(fs + fo[f % 6], (size_t)fl[f % 6]);
		outf(" %s\xE2\x80\xA6" C_OFF " " C_DIM, verb);
		outf(T(9, "(%d s · ↓ %d %s · Esc to stop)"), local && !*net ? (int)((now_ms() - t0) / 1000) : f / 5, t, P(30, t, "token", "tokens"));
		outs(C_OFF);
		if (local && !*net && t) typing();
		out_flush();
		int c = key_wait(local && !*net ? 1 : frame_ms);
		if (c == 3) { *fr = f; *tok = t; return 1; }
		if (c == 27) {
			if (key_wait(30) < 0) { *fr = f; *tok = t; return 1; }
			while (key_wait(5) >= 0) ;      /* a key's sequence: dropped */
		}
	}
	*fr = n;
	*tok = t;
	return 0;
}
static void ask(const char *q)
{
	struct mc_ans a;
	int fr, tok, net;
	int stopped = think(q, &fr, &tok, &net);
	if (net) mc_net_drop();         /* after the reply is read below (the body stays until the next question) */
	talk();
	outs("\033[2K\r");
	if (local && net != -2) { outs("\n\033[2K"); talk(); }      /* the typing row too */
	M.tokens += tok;
	M.asked++;
	if (stopped == 2) {
		static struct mc_reply r;
		int n;
		const char *b = mc_net_body(&n);
		if (!mc_net_parse(b, n, &r)) {
			reply(&r);
			outs("\r\n  " C_DIM);
			outf(T(28, "(karabas.uk · %d.%d s)"), fr / 1000, fr % 1000 / 100);
			outs(C_OFF "\r\n\r\n");
			return;
		}
		net = -1;               /* not a reply: answered here */
	}
	if (stopped == 3) {
		static struct mc_reply r;
		mc_local_reply(&r);
		reply(&r);
		outs("\r\n  " C_DIM);
		outf(T(84, "(my own model · %d.%d s · %d %s)"), fr / 1000, fr % 1000 / 100, tok, P(30, tok, "token", "tokens"));
		outs(C_OFF "\r\n\r\n");
		return;
	}
	if (stopped == 1) {
		outs("  " C_DIM);
		outs(T(11, "(interrupted. I was not going to say anything clever anyway)"));
		outs(C_OFF "\r\n\r\n");
		return;
	}
	mc_answer(&M, q, &a);
	if (a.text) say(a.text);
	else show(a.show);
	outs("\r\n  " C_DIM);
	if (net == -2) outf(T(87, "(no model file %s: I answered myself)"), model);
	else if (net < 0) outs(T(29, "(the network is silent: I answered myself)"));
	else outf(T(10, "(made up in %d.%d s · %d %s · $0.00)"), fr / 5, fr % 5 * 2, tok, P(30, tok, "token", "tokens"));
	outs(C_OFF "\r\n\r\n");
}

/* ---------------------------------------------------------------- the commands; 0: quit */
static int command(const char *s)
{
	if (!strcmp(s, "?") || !strcmp(s, "/help")) {
		for (int i = 0; i < MC_HELP; i++) outf("  " C_ACC "%-9s" C_OFF "%s\r\n", mc_help[i].cmd, TT(mc_help[i].what));
		outs("\r\n");
	} else if (!strcmp(s, "/clear")) {
		layout(1);
		return 2;
	} else if (!strcmp(s, "/cost")) {
		char b[200];
		snprintf(b, sizeof b, T(13, "Total: $0.00. Tokens: %ld. Questions: %d. Gold coins: 5 (buried in the Field of Wonders)."), M.tokens, M.asked);
		say(b);
		outs("\r\n");
	} else if (!strncmp(s, "/model", 6) && (!s[6] || s[6] == ' ')) {
		const char *a = s + 6;
		while (*a == ' ') a++;
		if (!*a) {
			outf("  %s\r\n", T(14, "Models (/model N to pick one):"));
			for (int i = 0; i < MC_MODELS; i++)
				outf("  " C_ACC "%d" C_OFF " %s %s%s" C_OFF "\r\n", i + 1, mc_model(i), C_DIM, i == M.model ? T(15, "(now)") : "");
			outs("\r\n");
		} else if (a[0] >= '1' && a[0] < '1' + MC_MODELS && !a[1]) {
			char b[160];
			M.model = a[0] - '1';
			snprintf(b, sizeof b, T(16, "Model: %s. You will not notice the difference."), mc_model(M.model));
			say(b);
			outs("\r\n");
		} else {
			say(T(17, "No such model. There are three, and they are all the same."));
			outs("\r\n");
		}
	} else if (!strcmp(s, "/online")) {
		say(online ? T(23, "Already online.") : T(18, "Online: the questions go to karabas.uk (plain HTTP; the server keeps no questions). /offline to answer here again."));
		outs("\r\n");
		online = 1;
		local = 0;
	} else if (!strcmp(s, "/local")) {
		say(local ? T(86, "Already local.") : T(85, "Local: my own little language model answers now, right here on the 68000. Slowly, but honestly made up. /offline for the canned answers."));
		outs("\r\n");
		local = 1;
		online = 0;
	} else if (!strcmp(s, "/offline")) {
		say(online || local ? T(24, "Offline: I make the answers up myself again.") : T(19, "Already offline."));
		outs("\r\n");
		online = local = 0;
	} else if (!strcmp(s, "/about")) {
		say(T(20, "I am Malvina Code, a joke AI assistant of Malvina OS. No neural network was harmed: all the answers were made up in advance. My papa is a 68000, my mama is a Spartan-6."));
		outs("\r\n");
	} else if (!strcmp(s, "/exit") || !strcmp(s, "/quit")) {
		return 0;
	} else {
		char b[160];
		snprintf(b, sizeof b, T(21, "Unknown command %.40s. /help lists them."), s);
		say(b);
		outs("\r\n");
	}
	return 1;
}

/* a line typed: 1 got, 0 quit (Ctrl+C, Ctrl+D) */
static int line(void)
{
	if (size()) resized(0);
	outs("\033[?25h");
	box(hint_text());
	outf("\033[%d;1H", rows - 2);
	out_flush();
	ed_resize(&E, cols);
	ed_start(&E, "> ");
	for (;;) {
		out_flush();
		unsigned char c;
		ssize_t r = read(kfd, &c, 1);
		if (r < 0 && errno == EINTR) {          /* a new size (or a Ctrl+C sent as a signal) */
			if (sig_taken()) c = 3;
			else {
				if (size()) {
					resized(0);
					outs("\033[?25h");
					box(hint_text());
					outf("\033[%d;1H", rows - 2);
					ed_resize(&E, cols);
				}
				continue;
			}
		} else if (r <= 0) return 0;
		if (c == 27 && !E.esc) {
			int d = key_wait(30);
			if (d < 0) { ed_key(&E, 5); ed_key(&E, 21); continue; }   /* Esc alone: the line cleared */
			ed_key(&E, 27);
			c = (unsigned char)d;
		}
		if (c == 12) { strcpy(E.line, "/clear"); E.len = 6; outs("\033[2K\r"); return 1; }   /* Ctrl+L */
		int k = ed_key(&E, c);
		if (k == ED_DONE) return 1;
		if (k == ED_EOF || k == ED_INT) return 0;
	}
}

static void run(void)
{
	size();
	raw(1);
	ed_init(&E, cols);
	E.out = ed_out;
	layout(0);
	while (line()) {
		char *q = E.line;
		while (*q == ' ') q++;
		size_t n = strlen(q);
		while (n && q[n - 1] == ' ') q[--n] = 0;
		outf("\033[%d;1H\033[2K", rows - 2);
		if (!n) continue;
		ed_history_add(&E, q);
		echo(q);
		int r = 1;
		if (q[0] == '/' || !strcmp(q, "?")) r = command(q);
		else ask(q);
		if (!r) break;
		if (r == 1) talk_end();
	}
	outs("\033[?25h\033[r\033[u\033[J" C_DIM);
	outs(T(22, "Bye! Come back with more questions."));
	outs(C_OFF "\r\n");
	out_flush();
	raw(0);
	ed_free(&E);
}

#ifndef __MALVINA_OS
static void on_winch(int s) { (void)s; }
#endif

int main(int argc, char **argv)
{
	cmd_name = "code";
#ifdef __MALVINA_OS
	l10n_cat = mv_cat_open("mcode");
#endif
	unsigned char on[128];
	char *val[128];
	for (int k = 1; k < argc; k++) {        /* --online: -o, --local: -l (cmd_opts takes letters) */
		if (!strcmp(argv[k], "--online")) argv[k] = "-o";
		if (!strcmp(argv[k], "--local")) argv[k] = "-l";
		if (!strcmp(argv[k], "--")) break;
	}
	int i = cmd_opts(argc, argv, "olm:s:f:u:t:", USAGE, on, val);   /* hidden for the tests: -u the server, -t its time out, -m the model */
#ifdef __MALVINA_OS
	M.rng = (uint32_t)mv_time_us() ^ (uint32_t)time(0);
#else
	M.rng = (uint32_t)time(0) ^ (uint32_t)getpid() << 16;
#endif
	if (on['s']) M.rng = (uint32_t)strtoul(val['s'], 0, 10);
	if (on['f']) frame_ms = atoi(val['f']);
	if (frame_ms < 1) frame_ms = 1;
	if (on['u']) server = val['u'];
	if (on['t']) net_ms = atoi(val['t']);
	if (net_ms < 100) net_ms = 100;
	online = on['o'] > 0;
	local = on['l'] > 0 && !online;
	if (on['m']) model = val['m'];
	{
		uint32_t x = M.rng * 2654435761u ^ 0x5EED;
		for (int k = 0; k < 8; k++) { sid[k] = "0123456789abcdef"[x & 15]; x = x >> 4 | x << 28; x ^= x << 7; }
	}
	M.last = -1;
	tty = isatty(0) && isatty(1);
	if (i < argc) {                         /* code QUESTION...: one answer */
		size_t n = 0;
		for (int k = i; k < argc; k++) n += strlen(argv[k]) + 1;
		char *q = xmalloc(n + 1);
		q[0] = 0;
		for (int k = i; k < argc; k++) { strcat(q, argv[k]); if (k + 1 < argc) strcat(q, " "); }
		answer_plain(q);
		free(q);
		out_flush();
		return 0;
	}
	if (!tty) {                             /* questions from a pipe or a file */
		struct lines l;
		char *s;
		ssize_t n;
		int first = 1;
		lines_open(&l, 0);
		while ((n = lines_next(&l, &s)) > 0) {
			if (s[n - 1] == '\n') s[--n] = 0;
			if (!n) continue;
			if (!first) outs("\n");
			first = 0;
			answer_plain(s);
		}
		lines_close(&l);
		out_flush();
		return 0;
	}
#ifndef __MALVINA_OS
	struct sigaction sa;                    /* the host test: a new size breaks a read, as on Malvina */
	memset(&sa, 0, sizeof sa);
	sa.sa_handler = on_winch;
	sigaction(SIGWINCH, &sa, 0);
#endif
	run();
	return 0;
}
