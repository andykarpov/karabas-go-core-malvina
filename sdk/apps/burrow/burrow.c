/* Malvina OS: /disk/Programs/Burrow.mvx, «Норка» (О37, the approved sketch docs/sketches/o37-burrow.png): Gopher and Gemini.
 * One window: the toolbar (back, forward, reload / stop, the start page; the protocol's badge, the address, the star of a
 * bookmark), the page, the status line. The start page: the bookmarks. A Gopher menu and a text: monospaced; a Gemini page:
 * proportional, its links one a row with an arrow. Errors are pages in the window.
 *
 * The fetch: a task of its own (burrow net) does all that waits: the name, connect, the TLS handshake (Gemini; seconds:
 * the session of a host is kept and resumed), the request, the answer into memory. Gopher by a socket of the ESP8266 or,
 * without one, by the ZiFi32's mv_net_fetch; Gemini needs the ESP8266's socket (the ZiFi32 gives none).
 * Gemini's certificates: by the first visit (TOFU, OS-API 98: mv_tls_info's peer): host:port, its SHA-256, since when; a
 * changed one is a page asking. A system older than OS-API 98 gives none: the page opens unchecked, the status says so.
 * Parsing and the rows: burrowcore.c (built on the PC: tests/o37burrow). Settings: /sd2/malvina/Settings/burrow.cfg (the
 * bookmarks) and burrow.known (the certificates); without SD2 /disk/System/Settings.
 * The texts: English, the catalog "burrow" (apps/burrow/ru.cat ...). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "net.h"
#include "theme.h"
#include "locale.h"
#include "tls.h"
#include "l10n.h"
#include "about.h"
#include "burrowcore.h"

static mv_catalog_t *l10n_cat;

#define CW 740                          /* the content (the sketch's window 740 x 540) */
#define CH 510
#define TB_H 36                         /* the toolbar */
#define ST_H 20                         /* the status line */
#define SB_W 14                         /* the scroll bar */
#define PX 16                           /* the page's margin */
#define MAXBODY (1024u * 1024u)        /* programs share 2.75 MB: an answer and its doubling realloc */
#define C_PAGE TH(0xFFFFFFFFu, TD_FIELD)
#define C_BAR TH(0xFFF3F4F6u, TD_PAGE)
#define C_SEP TH(0xFFD2D6DCu, TD_SEP)
#define C_BOX TH(0xFFB8BEC8u, TD_LINE)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF606874u, TD_DIM)
#define C_OFF TH(0xFFA0A6B0u, TD_OFF)
#define C_LINK TH(0xFF2850A0u, 0xFF8CB0F0u)
#define C_SEL TH(0xFFDCE6F6u, TD_SEL)
#define C_SELB TH(0xFF78A0D7u, 0xFF5A82C8u)     /* О38: the selected link's band, its edge */
#define C_TRACK TH(0xFFE1E8F2u, TD_SEP)         /* О38: the loading strip */
#define C_RUN TH(0xFF3C78D2u, 0xFF5A8CDCu)
#define C_PRE TH(0xFFF1F2F4u, 0xFF182031u)
#define C_QUOTE TH(0xFFB8BEC8u, TD_LINE)
#define C_ACC 0xFF3C5A8Cu
#define C_GOPH TH(0xFF5A6E96u, 0xFF9AB0DCu)
#define C_GEM TH(0xFF3C8250u, 0xFF78C890u)
#define C_WARN 0xFFE08A1Eu
#define C_STAR 0xFFE6A814u

static mv_win_t *w;
static mv_ui_t *u;
static mv_surface_t *os;                /* own drawing, composed here, copied to the window */
static mv_font_t *r11, *r13, *b13, *b15, *b18, *m13;
static int32_t ww = CW, wh = CH, mono_adv = 8;
static int quit, page_focus;
static int32_t e_addr, e_scroll;

/* ---------------------------------------------------------------- settings: bookmarks, certificates */
#define NBM 64
struct bm { char *url, *title; };
static struct bm bms[NBM];
static int nbm;
#define NKNOWN 96
struct known { char host[136]; uint8_t h[32]; int64_t since, until; };
static struct known kn[NKNOWN];
static int nkn;
static char cfg_dir[64];

static void dir_pick(void)
{
	struct mv_stat st;
	if (mv_stat("/sd2/malvina", &st) == 0) snprintf(cfg_dir, sizeof cfg_dir, "/sd2/malvina/Settings");
	else snprintf(cfg_dir, sizeof cfg_dir, "/disk/System/Settings");
}
static char *slurp(const char *path, int32_t *len)
{
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) return 0;
	uint32_t cap = 4096, n = 0;
	char *b = malloc(cap + 1);
	for (;;) {
		if (!b) break;
		if (n == cap) { char *nb = realloc(b, cap * 2 + 1); if (!nb) { free(b); b = 0; break; } b = nb; cap *= 2; }
		int32_t k = mv_read(fd, b + n, cap - n);
		if (k <= 0) break;
		n += (uint32_t)k;
	}
	mv_close(fd);
	if (b) b[n] = 0;
	if (len) *len = (int32_t)n;
	return b;
}
static void bm_add(const char *url, const char *title)
{
	if (nbm == NBM) return;
	bms[nbm].url = strdup(url);
	bms[nbm].title = strdup(title && *title ? title : url);
	if (bms[nbm].url && bms[nbm].title) nbm++;
}
static void bm_defaults(void)
{
	bm_add("gopher://gopher.floodgap.com/", T(60, "Floodgap — the main Gopher server"));
	bm_add("gopher://gopher.floodgap.com/7/v2/vs", T(61, "Veronica-2 search"));
	bm_add("gemini://geminiprotocol.net/", "Project Gemini");
	bm_add("gopher://sdf.org/", T(62, "SDF — a community since 1987"));
	bm_add("gemini://bbs.geminispace.org/", T(63, "Geminispace BBS"));
	bm_add("gemini://gemini.circumlunar.space/", T(64, "Circumlunar Space, the first Gemini server"));
}
static void cfg_read(void)
{
	char p[96];
	snprintf(p, sizeof p, "%s/burrow.cfg", cfg_dir);
	char *b = slurp(p, 0);
	if (!b) { bm_defaults(); return; }
	for (char *ln = b, *nl; ln && *ln; ln = nl) {
		nl = strchr(ln, '\n');
		if (nl) *nl++ = 0;
		if (strncmp(ln, "bookmark ", 9)) continue;
		char *t = strchr(ln + 9, '\t');
		if (t) *t++ = 0;
		bm_add(ln + 9, t);
	}
	free(b);
}
static void cfg_write(void)
{
	char p[96];
	mv_mkdir(cfg_dir, 0755);
	snprintf(p, sizeof p, "%s/burrow.cfg", cfg_dir);
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return;
	const char *h = "# «Норка»: bookmarks, one a line: bookmark <address><TAB><title>\n";
	mv_write(fd, h, (uint32_t)strlen(h));
	for (int i = 0; i < nbm; i++) {
		char l[BU_URL + 300];
		int n = snprintf(l, sizeof l, "bookmark %s\t%s\n", bms[i].url, bms[i].title);
		if (n > 0 && n < (int)sizeof l) mv_write(fd, l, (uint32_t)n);
	}
	mv_close(fd);
}
static int64_t since_now(void)                     /* BURROW_NOW=<seconds> (the test's frames): the clock fixed */
{
	const char *e = mv_getenv("BURROW_NOW");
	return e && atol(e) > 0 ? (int64_t)atol(e) : mv_clock();
}
static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
static void known_read(void)
{
	char p[96];
	snprintf(p, sizeof p, "%s/burrow.known", cfg_dir);
	char *b = slurp(p, 0);
	if (!b) return;
	for (char *ln = b, *nl; ln && *ln && nkn < NKNOWN; ln = nl) {
		nl = strchr(ln, '\n');
		if (nl) *nl++ = 0;
		char host[136], hx[80];
		long long s, e;
		if (ln[0] == '#' || sscanf(ln, "%135s %79s %lld %lld", host, hx, &s, &e) != 4 || strlen(hx) != 64) continue;
		struct known *k = &kn[nkn];
		int ok = 1;
		for (int i = 0; i < 32 && ok; i++) { int a = hexv(hx[2 * i]), c = hexv(hx[2 * i + 1]); if (a < 0 || c < 0) ok = 0; else k->h[i] = (uint8_t)(a * 16 + c); }
		if (!ok) continue;
		snprintf(k->host, sizeof k->host, "%s", host);
		k->since = s;
		k->until = e;
		nkn++;
	}
	free(b);
}
static void known_write(void)
{
	char p[96];
	mv_mkdir(cfg_dir, 0755);
	snprintf(p, sizeof p, "%s/burrow.known", cfg_dir);
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return;
	const char *h = "# «Норка»: Gemini servers' certificates as first seen: host:port SHA-256 since until (seconds)\n";
	mv_write(fd, h, (uint32_t)strlen(h));
	for (int i = 0; i < nkn; i++) {
		char l[300], hx[65];
		for (int k = 0; k < 32; k++) snprintf(hx + 2 * k, 3, "%02x", kn[i].h[k]);
		int n = snprintf(l, sizeof l, "%s %s %lld %lld\n", kn[i].host, hx, (long long)kn[i].since, (long long)kn[i].until);
		mv_write(fd, l, (uint32_t)n);
	}
	mv_close(fd);
}
static struct known *known_find(const char *hp)
{
	for (int i = 0; i < nkn; i++) if (!strcmp(kn[i].host, hp)) return &kn[i];
	return 0;
}

/* ---------------------------------------------------------------- the fetch (its own task) */
enum { FE_OK, FE_NAME, FE_CONNECT, FE_TLS, FE_CERT, FE_NONET, FE_NOGEM, FE_IO, FE_BIG, FE_BUSY, FE_NOMEM, FE_STOP };
#define NSESS 8
static struct { char hp[136]; struct mv_tls_session s; } sess[NSESS];
static int sess_next;
static struct {
	volatile int stage;             /* 0 the name, 1 connect, 2 the handshake, 3 the answer, 4 ended */
	volatile int stop;
	int code;
	int32_t reason, bearssl;
	int gemini, by_fetch;
	char host[128], port[8], hp[136];
	char req[BU_URL + 400];
	char furl[BU_URL + 400];
	struct mv_tls_session *sess;
	int have_want;
	uint8_t want[32];
	int has_peer, resumed;          /* has_peer: the system gives it (OS-API 98) */
	uint8_t peer[32];
	int64_t until;
	char *buf;
	volatile uint32_t n;
	uint32_t cap;
	int32_t tid;
	uint64_t t0;
} N;

static int grow(uint32_t need)
{
	if (need <= N.cap) return 0;
	uint32_t c = N.cap ? N.cap : 16384;
	while (c < need) c *= 2;
	if (c > MAXBODY + 1) c = MAXBODY + 1;
	if (c < need) return -1;
	char *b = realloc(N.buf, c);
	if (!b) return -1;
	N.buf = b;
	N.cap = c;
	return 0;
}
static int32_t net_task(void *arg)
{
	(void)arg;
	int fd = -1;
	mv_tls_t *t = 0;
	struct addrinfo h = { 0 }, *ai = 0;
	static char b[1024];
	if (N.by_fetch) {
		N.stage = 1;
		fd = mv_net_fetch(N.furl, 0);
		if (fd < 0) { N.code = fd == MV_EBUSY ? FE_BUSY : fd == MV_ENODEV || fd == MV_ENETDOWN ? FE_NONET : FE_CONNECT; fd = -1; goto end; }
	} else {
		h.ai_family = AF_INET;
		h.ai_socktype = SOCK_STREAM;
		N.stage = 0;
		if (getaddrinfo(N.host, N.port, &h, &ai)) { N.code = FE_NAME; goto end; }
		if (N.stop) goto end;
		N.stage = 1;
		fd = socket(AF_INET, SOCK_STREAM, 0);
		if (fd < 0 || connect(fd, ai->ai_addr, ai->ai_addrlen) < 0) { N.code = FE_CONNECT; goto end; }
		if (N.stop) goto end;
		if (N.gemini) {
			N.stage = 2;
			/* KEEP (OS-API 98): the session kept, a resumed one is the host whose certificate was checked here before */
			int32_t r = mv_tls_open(&t, fd, N.host, MV_TLS_NOVERIFY | MV_TLS_KEEP, N.sess);
			if (r == MV_EINVAL && !t) r = mv_tls_open(&t, fd, N.host, MV_TLS_NOVERIFY, N.sess);   /* an older system */
			struct mv_tls_info i;
			memset(&i, 0, sizeof i);
			i.size = sizeof i;
			if (t) mv_tls_info(t, &i);
			if (r < 0) { N.code = N.stop ? FE_STOP : FE_TLS; N.reason = (int32_t)i.reason; N.bearssl = i.bearssl; goto out; }
			N.has_peer = i.size >= offsetof(struct mv_tls_info, peer_until) + sizeof i.peer_until;
			N.resumed = (int)i.resumed;
			if (N.has_peer) { memcpy(N.peer, i.peer, 32); N.until = i.peer_until; }
			int any = 0;
			for (int k = 0; k < 32; k++) any |= N.peer[k];
			if (N.has_peer && any && N.have_want && memcmp(N.peer, N.want, 32)) {
				memset(N.sess, 0, sizeof *N.sess);     /* not resumed later past the question */
				N.sess->size = sizeof *N.sess;
				N.code = FE_CERT;
				goto out;
			}
		}
		const char *q = N.req;
		uint32_t len = (uint32_t)strlen(q);
		for (uint32_t at = 0; at < len;) {
			int32_t m = t ? mv_tls_write(t, q + at, len - at) : (int32_t)send(fd, q + at, len - at, 0);
			if (m <= 0) { N.code = FE_IO; goto out; }
			at += (uint32_t)m;
		}
	}
	N.stage = 3;
	for (;;) {
		if (N.stop) { N.code = FE_STOP; break; }
		int ready = t && mv_tls_pending(t) > 0;
		if (!ready) {
			struct pollfd p = { fd, POLLIN, 0 };
			int r = poll(&p, 1, 200);
			if (r <= 0) continue;
		}
		int32_t k = t ? mv_tls_read(t, b, sizeof b) : N.by_fetch ? mv_read(fd, b, sizeof b) : (int32_t)recv(fd, b, sizeof b, 0);
		if (k == 0) break;
		if (k < 0) { if (!(t && N.n > 0)) N.code = N.stop ? FE_STOP : FE_IO; break; }   /* a Gemini server's close without close_notify: the end */
		if (N.n + (uint32_t)k > MAXBODY) { N.code = FE_BIG; break; }
		if (grow(N.n + (uint32_t)k + 1)) { N.code = FE_NOMEM; break; }
		memcpy(N.buf + N.n, b, (size_t)k);
		N.n += (uint32_t)k;
	}
out:
	if (t) mv_tls_close(t);
end:
	if (ai) freeaddrinfo(ai);
	if (fd >= 0) { if (N.by_fetch) mv_close(fd); else close(fd); }
	N.stage = 4;
	return 0;
}
static void net_stop(void)
{
	if (N.tid <= 0) return;
	N.stop = 1;
	mv_signal(N.tid, MV_SIG_BREAK);
	int32_t code;
	if (mv_task_wait(N.tid, &code, 30000000) != 0) mv_task_kill(N.tid);   /* stuck: stopped before its buffer goes */
	N.tid = 0;
	free(N.buf);
	N.buf = 0;
	N.n = N.cap = 0;
}

/* ---------------------------------------------------------------- the page */
enum { K_NONE, K_START, K_MENU, K_TEXT, K_GEM, K_IMAGE, K_ERR, K_FILE, K_WEB };
enum { B_NONE, B_RETRY, B_NOOPEN, B_TRUST, B_SAVE };
static struct {
	int kind;
	struct bu_page p;
	char *raw;                      /* the answer (a file's, an image's bytes; the text parsed in place) */
	uint32_t nraw;
	mv_surface_t *img;
	int32_t img_w, img_h;
	char title[160];
	char status[200];
	/* K_ERR, K_FILE, K_WEB: a sign, a heading, the text, buttons */
	int sign;                       /* 0 grey ×, 1 orange ! */
	char head[160];
	char text[700];
	char mono[2][120];
	int but[2];
	int bsel;                       /* the button Enter presses (Tab moves) */
	int32_t but_y;                  /* where draw_msg put them (the page's y) */
	int32_t *rowy;                  /* the rows' tops (and one past) */
	int32_t total;
	int sel;                        /* the selected link (-1): the keys' (a click does not set it) */
	int hover, hbut;                /* О38: the link under the pointer (-1), the button under it (0) */
	char fname[96];
	char url[BU_URL + 300];          /* the address of the page shown (its links resolve against it) */
} P;
static int32_t scroll;
static char cur[BU_URL + 300];          /* the address shown */
static int loading, redirects, load_pushed;     /* load_pushed: this load put its own entry in the history */
static char load_url[BU_URL + 300];
/* the history */
#define NHIST 64
static struct { char *url; int32_t scroll; } hist[NHIST];
static int nhist, hpos = -1;

static mv_font_t *font_of(int style)
{
	switch (style) {
	case S_MONO: case S_INFO: case S_MLINK: return m13;
	case S_H1: return b18;
	case S_H2: return b15;
	case S_H3: return b13;
	default: return r13;
	}
}
static int32_t row_h(int style)
{
	switch (style) {
	case S_MONO: case S_INFO: case S_MLINK: return 17;
	case S_H1: return 34;
	case S_H2: return 28;
	case S_H3: return 24;
	default: return 19;
	}
}
static int32_t wf(void *ctx, int style, const char *s, int32_t n)
{
	(void)ctx;
	mv_font_t *f = font_of(style);
	if (f == m13) { int32_t c = 0; for (int32_t i = 0; i < n; i++) c += ((unsigned char)s[i] & 0xC0) != 0x80; return c * mono_adv; }
	return f ? mv_text_width(f, s, n) : n * 7;
}
static int32_t page_w(void) { return ww - SB_W; }
static int32_t page_h(void) { return wh - TB_H - ST_H; }
static void page_free(void)
{
	free(P.p.row);
	free(P.p.it);
	free(P.p.gl);
	free(P.raw);
	free(P.rowy);
	if (P.img) mv_surface_free(P.img);
	memset(&P, 0, sizeof P);
	P.sel = P.hover = -1;
}
static void lay(void)
{
	P.total = 0;
	if (P.kind == K_MENU || P.kind == K_TEXT || P.kind == K_GEM) {
		if (bu_lay(&P.p, page_w() - 2 * PX, wf, 0)) P.p.nrow = 0;
		free(P.rowy);
		P.rowy = malloc(sizeof *P.rowy * (size_t)(P.p.nrow + 1));
		int32_t y = 10;
		for (int i = 0; i < P.p.nrow; i++) {
			if (P.rowy) P.rowy[i] = y;
			y += row_h(P.p.row[i].style);
		}
		if (P.rowy) P.rowy[P.p.nrow] = y;
		P.total = y + 12;
	} else if (P.kind == K_START) P.total = 60 + nbm * 44 + 20;
	else if (P.kind == K_IMAGE) P.total = P.img_h + 20;
	else P.total = 260;
}
static void scroll_set(void)
{
	int32_t max = P.total - page_h();
	if (max < 0) max = 0;
	if (scroll > max) scroll = max;
	if (scroll < 0) scroll = 0;
	mv_ui_set(u, e_scroll, max ? (int32_t)((int64_t)scroll * 1000 / max) : 0);      /* the bar: 0..1000 of the page */
	mv_ui_enable(u, e_scroll, max > 0);
}

/* ---------------------------------------------------------------- drawing */
static void fill(int32_t x, int32_t y, int32_t cw, int32_t ch, uint32_t c) { mv_rect_t r = { x, y, cw, ch }; mv_fill(os, &r, c); }
static void frame(int32_t x, int32_t y, int32_t cw, int32_t ch, uint32_t c) { mv_rect_t r = { x, y, cw, ch }; mv_frame(os, &r, c); }
static void show(int32_t x, int32_t y, int32_t cw, int32_t ch)
{
	mv_surface_t *s = mv_win_surface(w);
	mv_rect_t r = { x, y, cw, ch };
	if (s) mv_copy(s, x, y, os, &r);
	mv_win_update(w, &r);
}
static int32_t text(mv_font_t *f, int32_t x, int32_t y, const char *s, int32_t n, uint32_t c) { return f ? mv_text(os, f, x, y, s, n, c) : 0; }
static void line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t c) { mv_line(os, x0, y0, x1, y1, c); }
static void disc(int32_t cx, int32_t cy, int32_t r, uint32_t c)
{
	for (int32_t dy = -r; dy <= r; dy++) {
		int32_t dx = 0;
		while ((dx + 1) * (dx + 1) + dy * dy <= r * r) dx++;
		fill(cx - dx, cy + dy, 2 * dx + 1, 1, c);
	}
}
/* the signs of the types (14 x 12 at x, y) */
static void ico(int32_t x, int32_t y, char t)
{
	uint32_t ink = C_DIM;
	switch (t) {
	case '1':                                       /* a folder */
		fill(x, y + 1, 6, 2, 0xFFE0A830u); fill(x, y + 3, 14, 9, 0xFFF0C048u); frame(x, y + 3, 14, 9, 0xFFC08820u); break;
	case '7':                                       /* a magnifier */
		disc(x + 5, y + 5, 5, ink); disc(x + 5, y + 5, 3, C_PAGE); line(x + 9, y + 9, x + 13, y + 13, ink); line(x + 9, y + 10, x + 12, y + 13, ink); break;
	case 'I': case 'g': case 'p':                   /* a picture */
		frame(x, y, 14, 12, ink); fill(x + 1, y + 1, 12, 10, 0xFFBFDCF4u);
		line(x + 2, y + 9, x + 6, y + 5, 0xFF3C8250u); line(x + 6, y + 5, x + 9, y + 8, 0xFF3C8250u); line(x + 9, y + 8, x + 11, y + 6, 0xFF3C8250u); break;
	case '9': case '5': case 's': case ';': case 'd': case '4': case '6':   /* a file to save */
		line(x + 7, y, x + 7, y + 8, ink); line(x + 3, y + 5, x + 7, y + 9, ink); line(x + 11, y + 5, x + 7, y + 9, ink); fill(x + 1, y + 11, 13, 2, ink); break;
	case 'h': case '8': case 'T':                   /* the web, telnet */
		disc(x + 7, y + 6, 6, ink); disc(x + 7, y + 6, 5, C_PAGE); line(x + 1, y + 6, x + 13, y + 6, ink); line(x + 7, y, x + 7, y + 12, ink);
		line(x + 4, y + 2, x + 4, y + 10, ink); line(x + 10, y + 2, x + 10, y + 10, ink); break;
	case '>':                                       /* a Gemini link */
		fill(x + 1, y + 5, 9, 2, C_LINK); line(x + 7, y + 2, x + 11, y + 6, C_LINK); line(x + 7, y + 3, x + 10, y + 6, C_LINK);
		line(x + 7, y + 10, x + 11, y + 6, C_LINK); line(x + 7, y + 9, x + 10, y + 6, C_LINK); break;
	default:                                        /* a text */
		frame(x + 1, y, 11, 12, ink); fill(x + 3, y + 3, 7, 1, ink); fill(x + 3, y + 6, 7, 1, ink); fill(x + 3, y + 9, 5, 1, ink);
	}
}
static const int8_t cs10[36][2] = {             /* cos, sin * 64 by 10 degrees (y down: clockwise) */
	{ 64, 0 }, { 63, 11 }, { 60, 22 }, { 55, 32 }, { 49, 41 }, { 41, 49 }, { 32, 55 }, { 22, 60 }, { 11, 63 }, { 0, 64 }, { -11, 63 }, { -22, 60 },
	{ -32, 55 }, { -41, 49 }, { -49, 41 }, { -55, 32 }, { -60, 22 }, { -63, 11 }, { -64, 0 }, { -63, -11 }, { -60, -22 }, { -55, -32 }, { -49, -41 }, { -41, -49 },
	{ -32, -55 }, { -22, -60 }, { -11, -63 }, { 0, -64 }, { 11, -63 }, { 22, -60 }, { 32, -55 }, { 41, -49 }, { 49, -41 }, { 55, -32 }, { 60, -22 }, { 63, -11 } };
static void arrow_arc(int32_t cx, int32_t cy, int a0, int a1)   /* an arc of radius 7 from a0 to a1 (tens of degrees), its head at a1 */
{
	for (int a = a0; a < a1; a++)
		for (int32_t r = 6; r <= 7; r++) {
			const int8_t *p = cs10[a % 36], *q = cs10[(a + 1) % 36];
			line(cx + (p[0] * r + 32) / 64, cy + (p[1] * r + 32) / 64, cx + (q[0] * r + 32) / 64, cy + (q[1] * r + 32) / 64, C_TXT);
		}
	const int8_t *e = cs10[a1 % 36];
	int32_t ex = cx * 64 + e[0] * 13 / 2, ey = cy * 64 + e[1] * 13 / 2;      /* on the arc's middle */
	int32_t tx = -e[1], ty = e[0];                  /* the way it goes */
	int32_t px = ex + tx * 4, py = ey + ty * 4;     /* the tip */
	for (int k = -4; k <= 4; k++) {                 /* the head: lines from the tip to its base */
		int32_t bx = ex + e[0] * k * 3 / 4 - tx, by = ey + e[1] * k * 3 / 4 - ty;
		line((px + 32) / 64, (py + 32) / 64, (bx + 32) / 64, (by + 32) / 64, C_TXT);
	}
}
static void strip_fill(void)                    /* О38: the loading strip at the toolbar's foot: a piece runs */
{
	int32_t y = TB_H - 3;
	fill(0, y, ww, 2, loading ? C_TRACK : C_BAR);
	if (!loading) return;
	int32_t seg = 160, x = (int32_t)((uint32_t)(mv_time_us() / 1000) % 1600u * (uint32_t)(ww + seg) / 1600u) - seg;
	int32_t x0 = x < 0 ? 0 : x, x1 = x + seg > ww ? ww : x + seg;
	if (x1 > x0) fill(x0, y, x1 - x0, 2, C_RUN);
}
static void tool_box(int32_t x, int32_t on, int pressed)
{
	fill(x, 5, 28, 26, pressed ? C_SEL : C_PAGE);
	frame(x, 5, 28, 26, C_BOX);
	(void)on;
}
static void draw_tools(void)
{
	fill(0, 0, ww, TB_H, C_BAR);
	fill(0, TB_H - 1, ww, 1, C_SEP);
	uint32_t a = hpos > 0 ? C_TXT : C_OFF, f = hpos + 1 < nhist ? C_TXT : C_OFF;
	tool_box(8, 1, 0);                              /* back */
	fill(14, 17, 16, 2, a); line(14, 18, 20, 12, a); line(15, 18, 21, 12, a); line(14, 18, 20, 24, a); line(15, 18, 21, 24, a);
	tool_box(40, 1, 0);                             /* forward */
	fill(46, 17, 16, 2, f); line(61, 18, 55, 12, f); line(60, 18, 54, 12, f); line(61, 18, 55, 24, f); line(60, 18, 54, 24, f);
	tool_box(72, 1, 0);
	if (loading) {                                  /* stop */
		line(79, 11, 93, 25, C_TXT); line(80, 11, 94, 25, C_TXT); line(93, 11, 79, 25, C_TXT); line(94, 11, 80, 25, C_TXT);
	} else {                                        /* reload (sketch o37-burrow2 Б): two half arrows round */
		arrow_arc(86, 18, 20, 33);
		arrow_arc(86, 18, 2, 15);
	}
	tool_box(104, 1, 0);                            /* the start page: a house */
	line(110, 18, 118, 10, C_TXT); line(118, 10, 126, 18, C_TXT); line(110, 19, 118, 11, C_TXT); line(118, 11, 126, 19, C_TXT);
	frame(112, 18, 13, 8, C_TXT); fill(117, 21, 3, 5, C_TXT);
	/* the badge */
	struct bu_url pu;
	const char *bt = T(30, "start");
	uint32_t bc = C_DIM;
	if (cur[0] && !bu_parse(cur, &pu)) {
		if (pu.scheme == BU_GOPHER) { bt = "gopher"; bc = C_GOPH; }
		else if (pu.scheme == BU_GEMINI) { bt = "gemini"; bc = C_GEM; }
		else if (pu.scheme != BU_START) { bt = "web"; bc = C_DIM; }
	}
	int32_t bw = r11 ? mv_text_width(r11, bt, -1) + 10 : 50;
	fill(140, 10, 56, 16, C_BAR);
	frame(140 + (56 - bw) / 2, 10, bw, 16, bc);
	text(r11, 140 + (56 - bw) / 2 + 5, 22, bt, -1, bc);
	/* the star */
	int on = 0;
	for (int i = 0; i < nbm && P.url[0]; i++) if (!strcmp(bms[i].url, P.url)) on = 1;
	int32_t sx = ww - 36;
	tool_box(sx, 1, 0);
	static const int8_t st[10][2] = { { 0, -8 }, { 2, -3 }, { 8, -3 }, { 3, 1 }, { 5, 7 }, { 0, 3 }, { -5, 7 }, { -3, 1 }, { -8, -3 }, { -2, -3 } };
	int32_t cx = sx + 14, cy = 18;
	if (on) for (int32_t y = -8; y <= 7; y++) {                     /* filled: rows between the outline's crossings */
		int32_t xs[10], nx = 0;
		for (int k = 0; k < 10; k++) {
			int32_t x0 = st[k][0], y0 = st[k][1], x1 = st[(k + 1) % 10][0], y1 = st[(k + 1) % 10][1];
			if ((y0 <= y && y1 > y) || (y1 <= y && y0 > y)) xs[nx++] = x0 + (y - y0) * (x1 - x0) / (y1 - y0);
		}
		for (int a1 = 0; a1 + 1 < nx; a1 += 2) { int32_t l = xs[a1] < xs[a1 + 1] ? xs[a1] : xs[a1 + 1], r = xs[a1] ^ xs[a1 + 1] ^ l; fill(cx + l, cy + y, r - l + 1, 1, C_STAR); }
	}
	for (int k = 0; k < 10; k++) line(cx + st[k][0], cy + st[k][1], cx + st[(k + 1) % 10][0], cy + st[(k + 1) % 10][1], on ? 0xFFB88000u : C_DIM);
	strip_fill();
}
static void show_tools(void)
{
	show(0, 0, 200, TB_H);
	show(ww - 42, 0, 42, TB_H);
	show(0, TB_H - 3, ww, 3);
}
static int link_url(int l, char *b, size_t n)  /* a link's address: 1 */
{
	if (P.kind == K_START) { if (l < 0 || l >= nbm) return 0; snprintf(b, n, "%s", bms[l].url); return 1; }
	if (P.kind != K_MENU && P.kind != K_GEM) return 0;
	return !bu_link_url(&P.p, P.url, l, b, n);
}
static void draw_status(void)
{
	fill(0, wh - ST_H, ww, ST_H, C_BAR);
	fill(0, wh - ST_H, ww, 1, C_SEP);
	char b[240];
	if (loading) {
		static const char *const what[4] = { 0, 0, 0, 0 };
		(void)what;
		uint32_t s = (uint32_t)((mv_time_us() - N.t0) / 1000000);
		if (N.stage == 0) snprintf(b, sizeof b, T(40, "Looking up %s…"), N.host);
		else if (N.stage == 1) snprintf(b, sizeof b, T(41, "Connecting to %s…"), N.host[0] ? N.host : "ZiFi32");
		else if (N.stage == 2) snprintf(b, sizeof b, T(42, "TLS handshake with %s (up to 30 s): %lu s"), N.host, (unsigned long)s);
		else snprintf(b, sizeof b, T(43, "Receiving: %lu KB"), (unsigned long)((N.n + 1023) / 1024));
	} else if (P.hover >= 0 && link_url(P.hover, b, sizeof b)) {
	} else if (P.sel >= 0 && link_url(P.sel, b, sizeof b)) {
		size_t l = strlen(b);
		snprintf(b + l, sizeof b - l, " · %s", T(115, "↑ ↓ links · Enter opens · Backspace back"));
	} else snprintf(b, sizeof b, "%s", P.status);
	text(r11, 8, wh - 6, b, -1, C_DIM);
}
static int32_t but_w(int b)
{
	const char *t = b == B_RETRY ? T(50, "Try again") : b == B_NOOPEN ? T(51, "Do not open") : b == B_TRUST ? T(52, "Trust the new certificate") : T(53, "Save as…");
	return (b13 ? mv_text_width(b13, t, -1) : 100) + 30;
}
static void but_draw(int b, int32_t x, int32_t y, int main_, int focus)
{
	const char *t = b == B_RETRY ? T(50, "Try again") : b == B_NOOPEN ? T(51, "Do not open") : b == B_TRUST ? T(52, "Trust the new certificate") : T(53, "Save as…");
	int32_t bw = but_w(b);
	fill(x, y, bw, 26, main_ ? C_ACC : C_PAGE);
	frame(x, y, bw, 26, main_ ? 0xFF2C4470u : C_BOX);
	text(main_ ? b13 : r13, x + 15, y + 18, t, -1, main_ ? 0xFFFFFFFFu : C_TXT);
	if (focus) frame(x - 3, y - 3, bw + 6, 32, C_ACC);
}
static int32_t but_x(int k)                     /* the error page's buttons: x of the k-th */
{
	int32_t x = PX + 64;
	for (int i = 0; i < k; i++) x += but_w(P.but[i]) + 10;
	return x;
}
static void draw_msg(int32_t top)
{
	int32_t x = PX + 64, y = top + 26;
	if (P.sign == 2) {                      /* a file, a link: blue, an arrow down */
		disc(PX + 30, top + 40, 20, 0xFF4A78C0u);
		fill(PX + 28, top + 28, 4, 16, 0xFFFFFFFFu);
		for (int32_t k = 0; k < 7; k++) fill(PX + 30 - 7 + k, top + 42 + k, 15 - 2 * k, 1, 0xFFFFFFFFu);
	} else if (P.sign) { disc(PX + 30, top + 40, 20, C_WARN); fill(PX + 28, top + 28, 4, 15, 0xFFFFFFFFu); fill(PX + 28, top + 47, 4, 4, 0xFFFFFFFFu); }
	else { disc(PX + 30, top + 40, 20, 0xFFA0A6B0u); line(PX + 23, top + 33, PX + 37, top + 47, 0xFFFFFFFFu); line(PX + 24, top + 33, PX + 38, top + 47, 0xFFFFFFFFu);
	       line(PX + 37, top + 33, PX + 23, top + 47, 0xFFFFFFFFu); line(PX + 38, top + 33, PX + 24, top + 47, 0xFFFFFFFFu); }
	text(b15, x, y + 14, P.head, -1, C_TXT);
	y += 38;
	const char *s = P.text;                 /* the text wrapped by words */
	int32_t width = page_w() - x - PX;
	while (*s && y < top + 400) {
		int32_t n = (int32_t)strcspn(s, "\n");
		int32_t k = r13 ? mv_text_fit(r13, s, n, width) : n;
		if (k < n) { int32_t j = k; while (j > 0 && s[j] != ' ') j--; if (j > 0) k = j; }
		if (k <= 0) k = n;
		text(r13, x, y, s, k, C_TXT);
		y += 19;
		s += k;
		while (*s == ' ') s++;
		if (*s == '\n') s++;
	}
	for (int i = 0; i < 2; i++) if (P.mono[i][0]) { text(m13, x, y + 8, P.mono[i], -1, C_TXT); y += 19; }
	P.but_y = y + 12 - top;
	for (int i = 0; i < 2; i++) if (P.but[i]) but_draw(P.but[i], but_x(i), y + 12, i == 0, P.bsel == i && P.but[1]);
}
static void draw_page(void)
{
	int32_t pw = page_w(), top = TB_H, ph = page_h();
	mv_rect_t clip = { 0, top, pw, ph };
	fill(0, top, pw, ph, C_PAGE);
	mv_clip(os, &clip);
	int32_t oy = top - scroll;
	if (P.kind == K_START) {
		text(b18, PX + 10, oy + 36, T(31, "Bookmarks"), -1, C_TXT);
		for (int i = 0; i < nbm; i++) {
			int32_t y = oy + 56 + i * 44;
			if (y + 44 < top || y > top + ph) continue;
			if (P.sel == i) { fill(PX, y, pw - 2 * PX, 42, C_SEL); frame(PX, y, pw - 2 * PX, 42, C_SELB); }
			struct bu_url bu;
			int g = !bu_parse(bms[i].url, &bu) && bu.scheme == BU_GEMINI;
			const char *bt = g ? "gemini" : "gopher";
			int32_t bw = r11 ? mv_text_width(r11, bt, -1) + 10 : 50;
			frame(PX + 10, y + 8, bw, 15, g ? C_GEM : C_GOPH);
			text(r11, PX + 15, y + 19, bt, -1, g ? C_GEM : C_GOPH);
			text(b13, PX + 80, y + 18, bms[i].title, -1, C_LINK);
			if (P.hover == i && b13) fill(PX + 80, y + 20, mv_text_width(b13, bms[i].title, -1), 1, C_LINK);
			const char *sh = bms[i].url + (strncmp(bms[i].url, "gopher://", 9) && strncmp(bms[i].url, "gemini://", 9) ? 0 : 9);
			text(r11, PX + 80, y + 34, sh, -1, C_DIM);
		}
		if (!nbm) text(r13, PX + 10, oy + 76, T(32, "No bookmarks yet: the star at the address adds the page."), -1, C_DIM);
	} else if (P.kind == K_MENU || P.kind == K_TEXT || P.kind == K_GEM) {
		int i0 = 0, lo = 0, hi = P.p.nrow;            /* the first row seen */
		while (P.rowy && lo < hi) { int m = (lo + hi) / 2; if (P.rowy[m + 1] <= scroll) lo = m + 1; else hi = m; }
		i0 = lo;
		for (int i = i0; i < P.p.nrow && P.rowy && oy + P.rowy[i] < top + ph; i++) {
			struct bu_row *r = &P.p.row[i];
			int32_t y = oy + P.rowy[i], h = row_h(r->style);
			int32_t x = PX + r->indent;
			if (r->style == S_MONO && P.kind == K_GEM) fill(PX, y, pw - 2 * PX, h, C_PRE);
			if (r->link >= 0 && r->link == P.sel) { fill(PX, y, pw - 2 * PX, h, C_SEL); frame(PX, y, pw - 2 * PX, h, C_SELB); }
			if (r->style == S_QUOTE) fill(PX + 2, y + 1, 3, h - 2, C_QUOTE);
			if (r->icon == '*') disc(PX + 9, y + h / 2, 2, C_TXT);
			else if (r->icon) ico(PX + 2 + (r->icon == '>' ? 2 : 0), y + (h - 12) / 2, r->icon);
			uint32_t c = r->link >= 0 ? C_LINK : r->style == S_QUOTE ? C_DIM : C_TXT;
			int32_t base = r->style == S_H1 ? 26 : r->style == S_H2 ? 21 : r->style == S_H3 ? 18 : r->style == S_MONO || r->style == S_INFO || r->style == S_MLINK ? 13 : 14;
			text(font_of(r->style), x, y + base, r->s, r->len, c);
			if (r->link >= 0 && r->link == P.hover) fill(x, y + base + 2, wf(0, r->style, r->s, r->len), 1, C_LINK);
		}
	} else if (P.kind == K_IMAGE && P.img) {
		mv_rect_t from = { 0, 0, P.img_w, P.img_h };
		mv_copy(os, (pw - P.img_w) / 2, oy + 10, P.img, &from);
	} else if (P.kind == K_ERR || P.kind == K_FILE || P.kind == K_WEB) draw_msg(oy);
	mv_clip(os, 0);
}
static void show_page(void) { show(0, TB_H, page_w(), page_h()); }
static void title_set(void)
{
	char b[200];
	if (P.title[0]) snprintf(b, sizeof b, "%s — %s", T(0, "Burrow"), P.title);
	else snprintf(b, sizeof b, "%s", T(0, "Burrow"));
	mv_win_title(w, b);
}
static void draw_all(void)
{
	mv_ui_draw(u);
	fill(0, 0, ww, wh, C_BAR);
	draw_tools();
	draw_page();
	draw_status();
	show_tools();
	show_page();
	show(0, wh - ST_H, ww, ST_H);
}
static void redraw(void)                        /* the page, the tools and the status (not the field) */
{
	draw_tools();
	draw_page();
	draw_status();
	show_tools();
	show_page();
	show(0, wh - ST_H, ww, ST_H);
}

/* ---------------------------------------------------------------- the pages */
static void fsize(char *b, size_t n, uint32_t v)
{
	if (v < 1024) snprintf(b, n, T(44, "%lu bytes"), (unsigned long)v);
	else if (v < 1024 * 1024) snprintf(b, n, T(45, "%lu.%lu KB"), (unsigned long)(v / 1024), (unsigned long)(v % 1024 * 10 / 1024));
	else snprintf(b, n, T(46, "%lu.%lu MB"), (unsigned long)(v >> 20), (unsigned long)((v & 0xFFFFF) * 10 >> 20));
}
static void date_of(int64_t t, char *b, size_t n)              /* dd.mm.yyyy (UTC) */
{
	int64_t d = t / 86400 + 719468;
	int64_t era = (d >= 0 ? d : d - 146096) / 146097;
	int64_t doe = d - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, y = yoe + era * 400;
	int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153, dd = doy - (153 * mp + 2) / 5 + 1, mm = mp < 10 ? mp + 3 : mp - 9;
	if (mm <= 2) y++;
	snprintf(b, n, "%02d.%02d.%04d", (int)dd, (int)mm, (int)y);
}
static void msg_page(int kind, int sign, const char *head, const char *textv, int b0, int b1)
{
	page_free();
	P.kind = kind;
	P.sign = sign;
	snprintf(P.head, sizeof P.head, "%s", head);
	snprintf(P.text, sizeof P.text, "%s", textv);
	P.but[0] = b0;
	P.but[1] = b1;
	snprintf(P.status, sizeof P.status, "%s", head);
}
static void start_page(void)
{
	page_free();
	P.kind = K_START;
	snprintf(P.status, sizeof P.status, T(33, "Start · %d bookmarks"), nbm);
}
static const char *gem_title(void)
{
	for (int i = 0; i < P.p.nitem; i++) if (P.p.gl[i].kind == G_H1) return P.p.gl[i].text;
	return 0;
}
static void hist_push(const char *url)
{
	if (hpos >= 0 && hpos < nhist) hist[hpos].scroll = scroll;
	for (int i = hpos + 1; i < nhist; i++) free(hist[i].url);
	nhist = hpos + 1;
	if (nhist == NHIST) { free(hist[0].url); memmove(hist, hist + 1, sizeof hist[0] * (NHIST - 1)); nhist--; }
	hist[nhist].url = strdup(url);
	hist[nhist].scroll = 0;
	nhist++;
	hpos = nhist - 1;
}
static void addr_set(const char *s)
{
	snprintf(cur, sizeof cur, "%s", s);
	mv_ui_text(u, e_addr, s);
}
static int32_t want_scroll;
static void go(const char *url, int push);

static int need_esp8266(void)
{
	struct mv_net_status st = { .size = sizeof st };
	mv_net_status(&st);
	return st.modules;
}
static int zifi_only(void) { int m = need_esp8266(); return !(m & 1 << MV_NET_ESP8266) && (m & 1 << MV_NET_ESP32); }
static int zifi_can(const struct bu_url *bu)   /* the ZiFi32 can ask it: no search, no spaces, a selector of 255 bytes at most */
{
	if (bu->type == '7' || bu->query[0] || strlen(bu->path) > 250) return 0;
	for (const char *s = bu->path; *s; s++) if ((unsigned char)*s <= ' ') return 0;
	return 1;
}
static void fetch(const struct bu_url *bu, const char *url)
{
	net_stop();
	memset(&N, 0, sizeof N);
	snprintf(load_url, sizeof load_url, "%s", url);
	snprintf(N.host, sizeof N.host, "%s", bu->host);
	snprintf(N.port, sizeof N.port, "%d", bu->port);
	snprintf(N.hp, sizeof N.hp, "%s:%d", bu->host, bu->port);
	N.gemini = bu->scheme == BU_GEMINI;
	bu_request(bu, N.req, sizeof N.req);
	if (!N.gemini && zifi_only()) {         /* Gopher by the ZiFi32: its firmware skips a leading "<type>/", sends the rest as it is */
		N.by_fetch = 1;
		int skip = bu->type && strchr("0123456789+gIihs", bu->type);
		snprintf(N.furl, sizeof N.furl, "gopher://%s:%d/%s%s%s", bu->host, bu->port, skip ? (char[]){ bu->type, 0 } : "", skip ? "/" : "", bu->path);
	}
	if (N.gemini) {
		int k = 0;
		for (; k < NSESS; k++) if (!strcmp(sess[k].hp, N.hp)) break;
		if (k == NSESS) { k = sess_next; sess_next = (sess_next + 1) % NSESS; memset(&sess[k], 0, sizeof sess[k]); snprintf(sess[k].hp, sizeof sess[k].hp, "%s", N.hp); }
		sess[k].s.size = sizeof sess[k].s;
		N.sess = &sess[k].s;
		struct known *kk = known_find(N.hp);
		if (kk) { N.have_want = 1; memcpy(N.want, kk->h, 32); }
	}
	N.t0 = mv_time_us();
	struct mv_spawn sp = { sizeof sp, net_task, 0, 8192, MV_PRI_NORMAL, { 0 }, "burrow net" };
	N.tid = mv_task_spawn(&sp);
	if (N.tid <= 0) { N.tid = 0; msg_page(K_ERR, 0, T(70, "The page did not open: no memory"), "", B_RETRY, 0); redraw(); return; }
	loading = 1;
	redraw();
}
static void search_ask(const char *url, const char *prompt, int secret);
static void got_body(const struct bu_url *bu, char *body, uint32_t n, int kind)   /* kind: K_MENU, K_TEXT, K_GEM, K_IMAGE, K_FILE */
{
	char sz[32];
	fsize(sz, sizeof sz, n);
	const char *proto = bu->scheme == BU_GEMINI ? "Gemini" : "Gopher";
	if (kind == K_IMAGE) {
		mv_mkdir("/ram", 0755);
		int32_t fd = mv_open("/ram/burrow.img", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
		if (fd >= 0) { mv_write(fd, body, n); mv_close(fd); }
		struct mv_image_load how = { sizeof how, "/ram/burrow.img", MV_FMT_RGB565, (uint32_t)(page_w() - 2 * PX), 2047, 0, 0 };
		mv_surface_t *s = fd >= 0 ? mv_image_load_ex(&how) : 0;
		mv_unlink("/ram/burrow.img");
		if (s) {
			page_free();
			P.kind = K_IMAGE;
			P.img = s;
			struct mv_surface_info si = { .size = sizeof si };
			mv_surface_info(s, &si);
			P.img_w = (int32_t)si.w;
			P.img_h = (int32_t)si.h;
			P.raw = body;
			P.nraw = n;
			snprintf(P.status, sizeof P.status, T(34, "%s · picture %ld x %ld · %s"), proto, (long)P.img_w, (long)P.img_h, sz);
			const char *nm = strrchr(bu->path, '/');
			snprintf(P.title, sizeof P.title, "%s", nm && nm[1] ? nm + 1 : bu->host);
			return;
		}
		kind = K_FILE;
	}
	if (kind == K_FILE) {
		const char *nm = strrchr(bu->path, '/');
		nm = nm ? nm + 1 : bu->path;
		char t[300];
		snprintf(t, sizeof t, T(35, "%s, %s. It is not a page: save it and open it with a program of the machine."), *nm ? nm : bu->host, sz);
		msg_page(K_FILE, 0, T(36, "A file"), t, B_SAVE, 0);
		P.sign = 2;
		P.raw = body;
		P.nraw = n;
		snprintf(P.fname, sizeof P.fname, "%s", *nm ? nm : "file");
		snprintf(P.title, sizeof P.title, "%s", P.fname);
		snprintf(P.status, sizeof P.status, "%s · %s · %s", proto, T(36, "A file"), sz);
		return;
	}
	page_free();
	P.kind = kind;
	P.raw = body;
	P.nraw = n;
	body[n] = 0;
	P.p.text = body;
	if (kind == K_MENU) {
		int lines = 1;
		for (uint32_t i = 0; i < n; i++) lines += body[i] == '\n';
		P.p.kind = BU_P_MENU;
		P.p.it = malloc(sizeof *P.p.it * (size_t)lines);
		P.p.nitem = P.p.it ? bu_menu(body, n, P.p.it, lines) : 0;
		snprintf(P.status, sizeof P.status, T(37, "Gopher · menu, %d rows · %s"), P.p.nitem, sz);
		snprintf(P.title, sizeof P.title, "%s", bu->host);
	} else if (kind == K_TEXT) {
		P.p.kind = BU_P_TEXT;
		int lines = 1;
		for (uint32_t i = 0; i < n; i++) lines += body[i] == '\n';
		snprintf(P.status, sizeof P.status, T(38, "%s · text, %d rows · %s"), proto, lines, sz);
		const char *nm = strrchr(bu->path, '/');
		snprintf(P.title, sizeof P.title, "%s", nm && nm[1] ? nm + 1 : bu->host);
	} else {
		int lines = 1;
		for (uint32_t i = 0; i < n; i++) lines += body[i] == '\n';
		P.p.kind = BU_P_GEMTEXT;
		P.p.gl = malloc(sizeof *P.p.gl * (size_t)lines);
		P.p.nitem = P.p.gl ? bu_gemtext(body, n, P.p.gl, lines) : 0;
		const char *t = gem_title();
		snprintf(P.title, sizeof P.title, "%s", t ? t : bu->host);
	}
}
static void cert_status(char *b, size_t n)
{
	if (!N.has_peer) { snprintf(b, n, "%s", T(80, "the certificate not checked (the system is too old for it)")); return; }
	struct known *k = known_find(N.hp);
	int any = 0;
	for (int i = 0; i < 32; i++) any |= N.peer[i];
	if (!any && k) { char d[16]; date_of(k->since, d, sizeof d); snprintf(b, n, T(81, "the certificate known since %s"), d); return; }
	if (!any) { snprintf(b, n, "%s", T(82, "the session resumed")); return; }
	if (!k) {                               /* the first visit: remembered */
		if (nkn == NKNOWN) { memmove(kn, kn + 1, sizeof kn[0] * (NKNOWN - 1)); nkn--; }
		k = &kn[nkn++];
		snprintf(k->host, sizeof k->host, "%s", N.hp);
		memcpy(k->h, N.peer, 32);
		k->since = since_now();
		k->until = N.until;
		known_write();
		snprintf(b, n, "%s", T(83, "the certificate remembered (the first visit)"));
		return;
	}
	char d[16];
	date_of(k->since, d, sizeof d);
	snprintf(b, n, T(81, "the certificate known since %s"), d);
}
static int uchars(const char *s) { int c = 0; for (; *s; s++) c += ((unsigned char)*s & 0xC0) != 0x80; return c; }
static void fp_text(char *b, size_t n, const uint8_t *h)       /* 3F:A2:91:0C:…:7E */
{
	snprintf(b, n, "%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:…:%02X:%02X", h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7], h[30], h[31]);
}
static void fetched(void)                       /* the task ended: its answer to a page */
{
	int32_t code;
	mv_task_wait(N.tid, &code, 1000000);
	N.tid = 0;
	loading = 0;
	char *body = N.buf;
	uint32_t n = N.n;
	N.buf = 0;
	struct bu_url bu;
	if (bu_parse(load_url, &bu)) { free(body); return; }
	char t[400];
	if (N.code == FE_STOP) { free(body); snprintf(P.status, sizeof P.status, "%s", T(71, "Stopped")); return; }
	if (N.code == FE_CERT) {
		free(body);
		struct known *k = known_find(N.hp);
		char d[16] = "", u2[16] = "";
		if (k) { date_of(k->since, d, sizeof d); if (k->until) date_of(k->until, u2, sizeof u2); }
		snprintf(t, sizeof t, T(72, "%s showed another certificate before (known since %s, valid until %s). It happens when the server changed it itself — but a forgery on the way looks just the same."),
		         bu.host, d, u2[0] ? u2 : "?");
		msg_page(K_ERR, 1, T(73, "The server's certificate has changed"), t, B_NOOPEN, B_TRUST);
		char fp[64];
		fp_text(fp, sizeof fp, k ? k->h : N.want);
		const char *lw = T(74, "Was:"), *ln = T(75, "Now:");
		int cw = uchars(lw) > uchars(ln) ? uchars(lw) : uchars(ln);
		snprintf(P.mono[0], sizeof P.mono[0], "%s%*s%s", lw, cw - uchars(lw) + 2, "", fp);
		fp_text(fp, sizeof fp, N.peer);
		snprintf(P.mono[1], sizeof P.mono[1], "%s%*s%s", ln, cw - uchars(ln) + 2, "", fp);
		snprintf(P.status, sizeof P.status, "Gemini · %s", T(76, "the certificate does not match"));
		snprintf(P.title, sizeof P.title, "%s", bu.host);
		return;
	}
	if (N.code != FE_OK && !(N.code == FE_BIG && n)) {
		free(body);
		const char *h = T(77, "The page did not open");
		switch (N.code) {
		case FE_NAME: snprintf(t, sizeof t, T(78, "No such server: %s."), bu.host); break;
		case FE_CONNECT: snprintf(t, sizeof t, T(79, "%s does not answer on port %d."), bu.host, bu.port); break;
		case FE_NONET: snprintf(t, sizeof t, "%s", T(84, "The network is not connected: check the module and the network in «Settings».")); break;
		case FE_BUSY: snprintf(t, sizeof t, "%s", T(85, "The ZiFi32 is busy with another program's download: try again a little later.")); break;
		case FE_TLS: snprintf(t, sizeof t, T(86, "The TLS handshake failed (%ld, BearSSL %ld)."), (long)N.reason, (long)N.bearssl); break;
		case FE_NOMEM: snprintf(t, sizeof t, "%s", T(87, "Not enough memory for the page.")); break;
		default: snprintf(t, sizeof t, "%s", T(88, "The connection broke.")); break;
		}
		msg_page(K_ERR, 0, h, t, B_RETRY, 0);
		snprintf(P.title, sizeof P.title, "%s", bu.host);
		return;
	}
	if (!body) { body = malloc(1); n = 0; if (!body) return; }
	char *nb = realloc(body, n + 1);
	if (nb) body = nb;
	body[n] = 0;
	if (bu.scheme == BU_GOPHER) {
		char ty = bu.type;
		int k = ty == '1' || ty == '7' ? K_MENU : ty == 'I' || ty == 'g' || ty == 'p' ? K_IMAGE
		      : ty == '9' || ty == '5' || ty == 's' || ty == ';' || ty == 'd' || ty == '4' || ty == '6' ? K_FILE : K_TEXT;
		got_body(&bu, body, n, k);
		return;
	}
	/* Gemini: the header */
	int st;
	char meta[1100];
	int hl = bu_gem_header(body, n, &st, meta, sizeof meta);
	if (hl <= 0) { free(body); msg_page(K_ERR, 0, T(77, "The page did not open"), T(89, "The server's answer is not Gemini."), B_RETRY, 0); return; }
	char cs[160];
	cert_status(cs, sizeof cs);
	if (st / 10 == 2) {
		uint32_t bn = n - (uint32_t)hl;
		memmove(body, body + hl, bn + 1);
		int k = !meta[0] || !strncmp(meta, "text/gemini", 11) ? K_GEM : !strncmp(meta, "text/", 5) ? K_TEXT : !strncmp(meta, "image/", 6) ? K_IMAGE : K_FILE;
		got_body(&bu, body, bn, k);
		if (k == K_GEM || k == K_TEXT) {
			char sz[32];
			fsize(sz, sizeof sz, bn);
			snprintf(P.status, sizeof P.status, "Gemini · TLS, %s · %s", cs, sz);
		}
		redirects = 0;
		return;
	}
	free(body);
	if (st / 10 == 3) {
		char to[BU_URL + 300];
		if (++redirects > 5 || bu_resolve(load_url, meta, to, sizeof to)) {
			msg_page(K_ERR, 0, T(77, "The page did not open"), T(90, "Too many redirects."), B_RETRY, 0);
			redirects = 0;
			return;
		}
		go(to, 2);
		return;
	}
	redirects = 0;
	if (st / 10 == 1) {                     /* a question: the page is its answer, the asking address not kept */
		if (hpos > 0 && hist[hpos].url && !strcmp(hist[hpos].url, load_url) && hpos == nhist - 1) {
			free(hist[hpos].url);
			nhist--;
			hpos--;
			addr_set(hist[hpos].url);
		}
		search_ask(load_url, meta[0] ? meta : T(91, "The server asks:"), st == 11);
		return;
	}
	if (st / 10 == 6) { msg_page(K_ERR, 0, T(92, "The server wants a client certificate"), T(93, "Burrow cannot give one yet."), 0, 0); return; }
	snprintf(t, sizeof t, T(94, "The server answered %d: %s"), st, meta[0] ? meta : (st / 10 == 5 ? T(95, "the page is not there") : T(96, "try again later")));
	msg_page(K_ERR, 0, T(77, "The page did not open"), t, st / 10 == 4 ? B_RETRY : 0, 0);
}

/* push: 1 a new page in the history, 0 the same entry (back, forward, reload), 2 a redirect (the entry replaced) */
static void go(const char *url, int push)
{
	struct bu_url bu;
	char norm[BU_URL + 300];
	net_stop();
	loading = 0;
	page_focus = 1;
	if (bu_parse(url, &bu)) {
		msg_page(K_ERR, 0, T(77, "The page did not open"), T(97, "That is not an address: gopher://…, gemini://… or a server's name."), 0, 0);
		lay(); scroll = 0; scroll_set();
		redraw();
		return;
	}
	bu_format(&bu, norm, sizeof norm);
	if (bu.scheme == BU_GOPHER && zifi_only() && !zifi_can(&bu)) {
		if (push == 1) hist_push(norm);
		addr_set(norm);
		msg_page(K_ERR, 0, T(113, "The ZiFi32 cannot ask this"), T(114, "Its firmware sends a Gopher selector without spaces and without a search's words. A search and such pages need the ESP8266 module."), 0, 0);
		snprintf(P.url, sizeof P.url, "%s", norm);
		lay(); scroll = 0; scroll_set(); title_set(); redraw();
		return;
	}
	if (bu.scheme == BU_GOPHER && bu.type == '7' && !bu.query[0]) { search_ask(norm, 0, 0); return; }   /* the question first: no page yet */
	if (push == 1) hist_push(bu.scheme == BU_START ? "" : norm);
	else if (push == 2 && hpos >= 0) { free(hist[hpos].url); hist[hpos].url = strdup(norm); }
	if (push != 2) load_pushed = push == 1;
	addr_set(norm);
	want_scroll = push == 0 && hpos >= 0 ? hist[hpos].scroll : 0;   /* О38: the page shown keeps its place until the new one comes */
	if (bu.scheme == BU_START) { start_page(); P.url[0] = 0; lay(); scroll = want_scroll; scroll_set(); title_set(); redraw(); return; }
	if (bu.scheme == BU_HTTP || bu.scheme == BU_HTTPS || bu.scheme == BU_OTHER) {
		char t[BU_URL + 200];
		snprintf(t, sizeof t, T(98, "%s is a page of the web: it will open in a future HTTP browser. The address is in the field above: Ctrl+C copies it."), url);
		msg_page(K_WEB, 0, T(99, "A link to the web"), t, 0, 0);
		P.sign = 2;
		snprintf(P.url, sizeof P.url, "%s", norm);
		lay(); scroll = want_scroll; scroll_set(); title_set(); redraw();
		return;
	}
	if (bu.scheme == BU_GOPHER && (bu.type == '8' || bu.type == 'T')) {
		msg_page(K_WEB, 0, T(100, "A telnet link"), T(101, "Burrow does not open telnet sessions."), 0, 0);
		snprintf(P.url, sizeof P.url, "%s", norm);
		lay(); scroll = want_scroll; scroll_set(); title_set(); redraw();
		return;
	}
	if (bu.scheme == BU_GEMINI) {
		if (!(need_esp8266() & 1 << MV_NET_ESP8266)) {
			msg_page(K_ERR, 0, T(77, "The page did not open"), T(102, "Gemini needs the ESP8266 module: the ZiFi32 gives no connections of a program's own."), B_RETRY, 0);
			snprintf(P.url, sizeof P.url, "%s", norm);
			lay(); scroll = want_scroll; scroll_set(); title_set(); redraw();
			return;
		}
	}
	fetch(&bu, norm);
}
static void reload(void) { if (hpos >= 0) go(hist[hpos].url[0] ? hist[hpos].url : "about:start", 0); }
static void back(int d)
{
	if (hpos + d < 0 || hpos + d >= nhist) return;
	hist[hpos].scroll = scroll;
	hpos += d;
	go(hist[hpos].url[0] ? hist[hpos].url : "about:start", 0);
}

/* ---------------------------------------------------------------- the question (Gopher search, Gemini input) */
static mv_win_t *dw;
static mv_ui_t *du;
static int32_t d_field, d_ok, d_cancel;
static char d_url[BU_URL + 300];
static void dlg_close(void)
{
	if (du) mv_ui_free(du);
	if (dw) mv_win_close(dw);
	du = 0;
	dw = 0;
}
static void search_ask(const char *url, const char *prompt, int secret)
{
	dlg_close();
	snprintf(d_url, sizeof d_url, "%s", url);
	struct bu_url bu;
	bu_parse(url, &bu);
	char tt[200];
	snprintf(tt, sizeof tt, "%s — %s", T(103, "Search"), bu.host);
	const int32_t aw = 420, ah = 150;
	struct mv_win_new n = { sizeof n, tt, MV_WIN_CENTER, MV_WIN_CENTER, aw, ah, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	if (!(dw = mv_win_open(&n))) return;
	if (!(du = mv_ui_new(dw))) { dlg_close(); return; }
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = MV_UI_LABEL; it.x = 14; it.y = 14; it.w = aw - 28; it.text = prompt ? prompt : T(104, "What to look for:");
	mv_ui_add(du, &it);
	it.kind = MV_UI_FIELD; it.y = 38; it.text = ""; it.max = 250; it.flags = secret ? MV_UI_SECRET : 0;
	d_field = mv_ui_add(du, &it);
	it.kind = MV_UI_BUTTON; it.y = ah - 38; it.x = aw - 14 - 100; it.w = 100; it.flags = MV_UI_DEFAULT; it.text = T(105, "Find"); it.max = 0;
	d_ok = mv_ui_add(du, &it);
	it.x = aw - 14 - 100 - 10 - 100; it.flags = MV_UI_CANCEL; it.text = T(106, "Cancel");
	d_cancel = mv_ui_add(du, &it);
	mv_ui_focus(du, d_field);
	mv_ui_draw(du);
}
static void dlg_ok(void)
{
	char q[256], enc[800], to[BU_URL + 1200];
	mv_ui_text_get(du, d_field, q, sizeof q);
	dlg_close();
	struct bu_url bu;
	if (bu_parse(d_url, &bu)) return;
	if (bu.scheme == BU_GOPHER) {
		snprintf(bu.query, sizeof bu.query, "%s", q);
		bu_format(&bu, to, sizeof to);
	} else {                                /* Gemini: the URL's query, percent-encoded */
		size_t o = 0;
		for (const unsigned char *s = (const unsigned char *)q; *s && o + 4 < sizeof enc; s++) {
			if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || strchr("-._~", *s)) enc[o++] = (char)*s;
			else o += (size_t)snprintf(enc + o, sizeof enc - o, "%%%02X", *s);
		}
		enc[o] = 0;
		bu.query[0] = 0;
		bu_format(&bu, to, sizeof to);
		size_t L = strlen(to);
		snprintf(to + L, sizeof to - L, "?%s", enc);
	}
	go(to, 1);
}

/* ---------------------------------------------------------------- the actions */
enum { A_OPEN = 1, A_SAVE, A_QUIT, A_CUT, A_COPY, A_PASTE, A_ALL, A_RELOAD, A_STOP, A_HOME, A_BACK, A_FWD, A_MARK, A_ABOUT, A_KEYS, A_BM0 = 100 };
static struct mv_menu_item menu[48];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t key, uint32_t mods)
{
	if (nmenu == (int)(sizeof menu / sizeof menu[0])) return;
	struct mv_menu_item m = { t, id, fl, lv, 0, key, mods, 0, 0 };
	menu[nmenu++] = m;
}
static void menu_set(void)
{
	nmenu = 0;
	item(T(20, "File"), 900, 0, 0, 0, 0);
	item(T(21, "Open address"), A_OPEN, 0, 1, 0x0F, MV_MOD_CTRL);                  /* Ctrl+L */
	item(T(22, "Save as…"), A_SAVE, P.raw && (P.kind == K_FILE || P.kind == K_IMAGE) ? 0 : MV_MENU_OFF, 1, 0x16, MV_MOD_CTRL);
	item("", 901, MV_MENU_SEP, 1, 0, 0);
	item(T(23, "Close"), A_QUIT, 0, 1, 0x14, MV_MOD_CTRL);
	item(T(24, "Edit"), 902, 0, 0, 0, 0);
	item(T(25, "Cut"), A_CUT, 0, 1, 0x1B, MV_MOD_CTRL);
	item(T(26, "Copy"), A_COPY, 0, 1, 0x06, MV_MOD_CTRL);
	item(T(27, "Paste"), A_PASTE, 0, 1, 0x19, MV_MOD_CTRL);
	item(T(28, "Select all"), A_ALL, 0, 1, 0x04, MV_MOD_CTRL);
	item(T(10, "View"), 903, 0, 0, 0, 0);
	item(T(11, "Back"), A_BACK, hpos > 0 ? 0 : MV_MENU_OFF, 1, 0x50, MV_MOD_ALT);
	item(T(12, "Forward"), A_FWD, hpos + 1 < nhist ? 0 : MV_MENU_OFF, 1, 0x4F, MV_MOD_ALT);
	item(T(13, "Reload"), A_RELOAD, 0, 1, 0x3E, 0);                                 /* F5 */
	item(T(14, "Stop"), A_STOP, loading ? 0 : MV_MENU_OFF, 1, 0, 0);
	item(T(15, "Start page"), A_HOME, 0, 1, 0x4A, MV_MOD_ALT);                      /* Alt+Home */
	item(T(31, "Bookmarks"), 904, 0, 0, 0, 0);
	item(T(16, "Add / remove this page"), A_MARK, P.url[0] && !loading ? 0 : MV_MENU_OFF, 1, 0x07, MV_MOD_CTRL);   /* Ctrl+D */
	item(T(15, "Start page"), A_HOME, 0, 1, 0, 0);
	if (nbm) item("", 905, MV_MENU_SEP, 1, 0, 0);
	for (int i = 0; i < nbm && i < 20; i++) item(bms[i].title, A_BM0 + (uint32_t)i, 0, 1, 0, 0);
	item(T(17, "Help"), 906, 0, 0, 0, 0);
	item(T(18, "Keys"), A_KEYS, 0, 1, 0x3A, 0);                                    /* F1 */
	item(T(19, "About"), A_ABOUT, 0, 1, 0, 0);
	if (w) mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void mark(void)                          /* the page shown, not one still loading */
{
	if (!P.url[0] || loading) return;
	for (int i = 0; i < nbm; i++) if (!strcmp(bms[i].url, P.url)) {
		free(bms[i].url); free(bms[i].title);
		memmove(bms + i, bms + i + 1, sizeof bms[0] * (size_t)(nbm - i - 1));
		nbm--;
		cfg_write();
		menu_set();
		redraw();
		return;
	}
	bm_add(P.url, P.title[0] ? P.title : P.url);
	cfg_write();
	menu_set();
	redraw();
}
static void save_as(void)
{
	if (!P.raw) return;
	char p[200];
	snprintf(p, sizeof p, "/disk/Documents/%s", P.fname[0] ? P.fname : "picture");
	struct mv_ui_file f = { sizeof f, MV_UI_FILE_SAVE, 0, p, 0 };
	mv_ui_file(u, &f);
}
static int32_t file_dlg_id = -1;
static void save_done(void)
{
	char p[300];
	if (mv_ui_file_path(u, p, sizeof p) <= 0 || !P.raw) return;
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	int ok = fd >= 0 && mv_write(fd, P.raw, P.nraw) == (int32_t)P.nraw;
	if (fd >= 0) mv_close(fd);
	snprintf(P.status, sizeof P.status, ok ? T(107, "Saved: %s") : T(108, "Not saved: %s"), p);
	redraw();
}
static void keys_help(void)
{
	const char *b[] = { T(106, "Cancel") };
	(void)b;
	const char *ok[] = { "OK" };
	mv_ui_alert(u, T(18, "Keys"), T(109, "Alt+← / Alt+→ or Backspace: back, forward. F5: again. Esc: stop. Ctrl+L: the address. Ctrl+D: a bookmark. Tab / Shift+Tab: the next link, Enter opens it. ↑ ↓ PgUp PgDn Home End: the page."), ok, 1);
}
static void about(void)
{
	const char *const what[] = { T(110, "Gopher and Gemini: menus, texts, pages, pictures"), 0 };
	mv_about_show(&(struct mv_about){ .title = T(19, "About"), .name = T(0, "Burrow"), .version = T(111, "Version %s"), .what = what });
}
static void open_link(int link)
{
	char to[BU_URL + 300];
	if (P.kind == K_START) { if (link >= 0 && link < nbm) go(bms[link].url, 1); return; }
	if (bu_link_url(&P.p, P.url, link, to, sizeof to)) return;
	go(to, 1);
}
static void sel_visible(void)                   /* the selected link scrolled into the page */
{
	int32_t y0 = -1, y1 = -1;
	if (P.kind == K_START && P.sel >= 0) { y0 = 56 + P.sel * 44; y1 = y0 + 44; }
	else if (P.rowy) for (int i = 0; i < P.p.nrow; i++) if (P.p.row[i].link == P.sel) { if (y0 < 0) y0 = P.rowy[i]; y1 = P.rowy[i + 1]; }
	if (y0 < 0) return;
	if (y0 < scroll) scroll = y0 - 8;
	else if (y1 > scroll + page_h()) scroll = y1 - page_h() + 8;
	scroll_set();
}
static int link_n(void) { return P.kind == K_START ? nbm : P.kind == K_MENU || P.kind == K_GEM ? P.p.nitem : 0; }
static int link_is(int s)
{
	return P.kind == K_START ? s < nbm : P.kind == K_MENU ? P.p.it[s].type != 'i' && P.p.it[s].type != '3' : P.kind == K_GEM && P.p.gl[s].kind == G_LINK;
}
static int link_span(int s, int32_t *y0, int32_t *y1)   /* the page rows of link s: 1 */
{
	*y0 = *y1 = -1;
	if (P.kind == K_START) { *y0 = 56 + s * 44; *y1 = *y0 + 44; return 1; }
	if (P.rowy) for (int i = 0; i < P.p.nrow; i++) if (P.p.row[i].link == s) { if (*y0 < 0) *y0 = P.rowy[i]; *y1 = P.rowy[i + 1]; }
	return *y0 >= 0;
}
static int lynx(int d)                          /* О38, ↑ ↓ as in Lynx: the next link on the screen selected; 0: none there */
{
	int n = link_n();
	int32_t top = scroll, bot = scroll + page_h();
	for (int s = P.sel < 0 ? (d > 0 ? 0 : n - 1) : P.sel + d; s >= 0 && s < n; s += d) {
		int32_t y0, y1;
		if (!link_is(s) || !link_span(s, &y0, &y1)) continue;
		if (y0 >= top && y1 <= bot) { P.sel = s; return 1; }
		if (d > 0 ? y0 >= bot : y1 <= top) return 0;   /* beyond the screen */
	}
	return 0;
}
static void next_link(int d)
{
	int n = P.kind == K_START ? nbm : P.p.nitem;
	if (P.kind != K_START && P.kind != K_MENU && P.kind != K_GEM) return;
	for (int k = 0, s = P.sel; k < n; k++) {
		s += d;
		if (s < 0) s = n - 1;
		if (s >= n) s = 0;
		int is = P.kind == K_START ? 1 : P.kind == K_MENU ? P.p.it[s].type != 'i' && P.p.it[s].type != '3' : P.p.gl[s].kind == G_LINK;
		if (is) { P.sel = s; sel_visible(); draw_page(); show_page(); return; }
	}
}
static int link_at(int32_t x, int32_t y)        /* the link under the mouse, -1 */
{
	if (y < TB_H || y >= wh - ST_H || x >= page_w()) return -1;
	int32_t py = y - TB_H + scroll;
	if (P.kind == K_START) { int i = (py - 56) / 44; return py >= 56 && i < nbm ? i : -1; }
	if (!P.rowy) return -1;
	for (int i = 0; i < P.p.nrow; i++) if (py >= P.rowy[i] && py < P.rowy[i + 1]) {
		struct bu_row *r = &P.p.row[i];
		if (r->link < 0) return -1;
		int32_t tx = PX + r->indent + wf(0, r->style, r->s, r->len);
		return x < tx + 8 ? r->link : -1;
	}
	return -1;
}
static int but_at(int32_t x, int32_t y)
{
	if (P.kind != K_ERR && P.kind != K_FILE && P.kind != K_WEB) return 0;
	int32_t by = TB_H - scroll + P.but_y;
	for (int i = 0; i < 2; i++) if (P.but[i] && y >= by && y < by + 26 && x >= but_x(i) && x < but_x(i) + but_w(P.but[i])) return P.but[i];
	return 0;
}
static void press(int b)
{
	if (b == B_RETRY) reload();
	else if (b == B_NOOPEN) back(-1);
	else if (b == B_SAVE) save_as();
	else if (b == B_TRUST) {
		struct known *k = known_find(N.hp);
		if (k) { memcpy(k->h, N.peer, 32); k->since = since_now(); k->until = N.until; known_write(); }
		reload();
	}
}
static void act(uint32_t id)
{
	if (id >= A_BM0 && id < A_BM0 + (uint32_t)nbm) { go(bms[id - A_BM0].url, 1); return; }
	switch (id) {
	case A_OPEN: mv_ui_focus(u, e_addr); mv_ui_edit(u, MV_UI_ALL); page_focus = 0; break;
	case A_SAVE: save_as(); break;
	case A_QUIT: quit = 1; break;
	case A_CUT: mv_ui_edit(u, MV_UI_CUT); break;
	case A_COPY: mv_ui_edit(u, MV_UI_COPY); break;
	case A_PASTE: mv_ui_edit(u, MV_UI_PASTE); break;
	case A_ALL: mv_ui_edit(u, MV_UI_ALL); break;
	case A_RELOAD: reload(); break;
	case A_STOP:                                    /* the page shown stays: its address, its place in the history */
		if (!loading) break;
		net_stop();
		loading = 0;
		if (load_pushed && hpos > 0 && hpos == nhist - 1) { free(hist[hpos].url); nhist--; hpos--; }
		load_pushed = 0;
		addr_set(P.url);
		snprintf(P.status, sizeof P.status, "%s", T(71, "Stopped"));
		redraw();
		break;
	case A_HOME: go("about:start", 1); break;
	case A_BACK: back(-1); break;
	case A_FWD: back(1); break;
	case A_MARK: mark(); break;
	case A_KEYS: keys_help(); break;
	case A_ABOUT: about(); break;
	}
}

/* ---------------------------------------------------------------- the window */
static void build(void)
{
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = MV_UI_FIELD; it.x = 202; it.y = 5; it.w = CW - 202 - 44; it.h = 26;
	it.flags = MV_UI_WIDE; it.max = BU_URL; it.text = ""; it.hint = T(112, "gopher://… or gemini://…");
	e_addr = mv_ui_add(u, &it);
	it.kind = MV_UI_SCROLL; it.x = CW - SB_W; it.y = TB_H; it.w = SB_W; it.h = CH - TB_H - ST_H; it.flags = MV_UI_RIGHT | MV_UI_TALL;
	it.text = 0; it.hint = 0; it.max = 1000; it.page_size = 150; it.value = 0;   /* no call changes a bar's range: 0..1000 of any page */
	e_scroll = mv_ui_add(u, &it);
}
static void scroll_to(int32_t v)                /* the bar's value (0..1000) to the page */
{
	int32_t max = P.total - page_h();
	scroll = max > 0 ? (int32_t)((int64_t)v * max / 1000) : 0;
	draw_page();
	show_page();
}
static void resize(int32_t nw, int32_t nh)
{
	if (os) mv_surface_free(os);
	ww = nw;
	wh = nh;
	os = mv_surface_new((uint32_t)ww, (uint32_t)wh, MV_FMT_RGB565, 0);
}
static uint32_t due(void)
{
	uint32_t t = u ? mv_ui_timeout(u) : MV_FOREVER, d = loading ? 80000 : MV_FOREVER;   /* the strip runs */
	return t < d ? t : d;
}
static void fonts(void)
{
	th_font(&r11, 0, 11, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b15, 0, 15, MV_FONT_BOLD);
	th_font(&b18, 0, 18, MV_FONT_BOLD);
	th_font(&m13, "Malvina Mono", 13, 0);
	if (m13) mono_adv = mv_text_width(m13, "0", 1);
}
static void relay(void) { int32_t s = scroll; lay(); scroll = s; scroll_set(); }
static void page_key(uint32_t k, uint32_t m)
{
	int32_t ph = page_h();
	switch (k) {
	case 0x51: if (!lynx(1)) scroll += 20; break;  /* ↓: the next link on the screen, else a line on */
	case 0x52: if (!lynx(-1)) scroll -= 20; break; /* ↑ */
	case 0x4F: if (P.sel >= 0) open_link(P.sel); return;   /* →: opens */
	case 0x50: back(-1); return;                    /* ←: back */
	case 0x4E: case 0x2C: scroll += ph - 40; break; /* PgDn, Space */
	case 0x4B: scroll -= ph - 40; break;            /* PgUp */
	case 0x4A: scroll = 0; break;                   /* Home */
	case 0x4D: scroll = P.total; break;             /* End */
	case 0x2B:                                      /* Tab: the next link; on a message, the next button */
		if (P.but[1]) { P.bsel = !P.bsel; draw_page(); show_page(); return; }
		next_link(m & MV_MOD_SHIFT ? -1 : 1);
		return;
	case 0x28: if (P.sel >= 0) open_link(P.sel); else if (P.but[P.bsel]) press(P.but[P.bsel]); return;   /* Enter */
	case 0x2A: back(-1); return;                    /* Backspace */
	default: return;
	}
	scroll_set();
	draw_page();
	show_page();
	draw_status();
	show(0, wh - ST_H, ww, ST_H);
}
static uint32_t cur_shape = 0xFFFFFFFFu;
static int busy_ok = 1;
static void cursor_set(void)                    /* О38: a hand over a link, the arrow with an hourglass while loading */
{
	uint32_t s = P.hover >= 0 || P.hbut ? MV_CURSOR_HAND : loading ? MV_CURSOR_BUSY : MV_CURSOR_ARROW;
	if (s == MV_CURSOR_BUSY && !busy_ok) s = MV_CURSOR_WAIT;
	if (s == cur_shape) return;
	cur_shape = s;
	if (mv_win_cursor(w, s) && s == MV_CURSOR_BUSY) { busy_ok = 0; cur_shape = MV_CURSOR_WAIT; mv_win_cursor(w, MV_CURSOR_WAIT); }   /* older than OS-API 99 */
}
static void hover_at(int32_t x, int32_t y)
{
	int l = link_at(x, y), b = l < 0 ? but_at(x, y) : 0;
	if (l == P.hover && b == P.hbut) return;
	P.hover = l;
	P.hbut = b;
	draw_page();
	show_page();
	draw_status();
	show(0, wh - ST_H, ww, ST_H);
}
int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("burrow");
	dir_pick();
	cfg_read();
	known_read();
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Burrow"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 520, 320 };
	if (!(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	resize(CW, CH);
	build();
	P.sel = -1;
	go(argc > 1 ? argv[1] : "about:start", 1);
	menu_set();
	draw_all();
	if (argc <= 1) { mv_ui_focus(u, e_addr); page_focus = 0; }
	struct mv_event ev = { .size = sizeof ev };
	struct mv_ui_act a = { .size = sizeof a };
	int shown_stage = -1;
	uint32_t shown_n = 0;
	while (!quit) {
		int got = mv_event(&ev, due()) == 1;
		if (th_new()) { fonts(); relay(); draw_all(); }
		if (loading && N.stage == 4) {
			fetched();
			if (!loading && !dw) snprintf(P.url, sizeof P.url, "%s", load_url);   /* a new page came (not a redirect, not a question) */
			else if (!loading) addr_set(P.url[0] ? P.url : "");
			lay();
			scroll = want_scroll;
			scroll_set();
			title_set();
			menu_set();
			redraw();
		} else if (loading && (N.stage != shown_stage || N.n != shown_n || N.stage == 2)) {
			shown_stage = N.stage;
			shown_n = N.n;
			draw_status();
			show(0, wh - ST_H, ww, ST_H);
		}
		if (loading) { strip_fill(); show(0, TB_H - 3, ww, 2); }
		cursor_set();
		if (!got) {
			if (mv_ui_event(u, 0, &a) == 1 && a.id == e_scroll) scroll_to(a.value);
			continue;
		}
		if (dw && ev.win == dw) {
			if (ev.type == MV_EV_CLOSE) { dlg_close(); continue; }
			if (mv_ui_event(du, &ev, &a) == 1) {
				if (a.what == MV_UI_PRESS && a.id == d_ok) dlg_ok();
				else if (a.what == MV_UI_PRESS && a.id == d_cancel) dlg_close();
				else if (a.what == MV_UI_ENTER) dlg_ok();
			}
			continue;
		}
		if (ev.win != w) {                      /* its alert, the file dialog */
			if (mv_ui_event(u, &ev, &a) == 1 && a.what == MV_UI_ANSWER && a.id == file_dlg_id && a.value == 0) save_done();
			else if (a.what == MV_UI_ANSWER && a.value == 0 && P.raw && (P.kind == K_FILE || P.kind == K_IMAGE)) save_done();
			continue;
		}
		switch (ev.type) {
		case MV_EV_CLOSE: quit = 1; break;
		case MV_EV_MENU: act(ev.key); menu_set(); break;
		case MV_EV_RESIZE:
			resize(ev.w, ev.h);
			mv_ui_event(u, &ev, &a);
			relay();
			draw_all();
			break;
		case MV_EV_KEY_DOWN: {
			uint32_t k = ev.key, m = ev.mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI | MV_MOD_SHIFT);
			if (m == MV_MOD_ALT && (k == 0x50 || k == 0x4F)) { back(k == 0x50 ? -1 : 1); menu_set(); break; }
			if (k == 0x29 && loading) { act(A_STOP); break; }
			if (k == 0x29 && !page_focus) { page_focus = 1; mv_ui_focus(u, 0); addr_set(cur); break; }
			if (page_focus && !(m & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI))) { page_key(k, m); menu_set(); break; }
			if (mv_ui_event(u, &ev, &a) == 1 && a.id == e_addr && a.what == MV_UI_ENTER) {
				char b[BU_URL + 1];
				mv_ui_text_get(u, e_addr, b, sizeof b);
				go(b, 1);
				menu_set();
			}
			break;
		}
		case MV_EV_MOUSE_MOVE:
			hover_at(ev.x, ev.y);
			cursor_set();
			if (mv_ui_event(u, &ev, &a) == 1 && a.id == e_scroll) scroll_to(a.value);
			break;
		case MV_EV_WHEEL:
			scroll += ev.dy > 0 ? -48 : 48;
			scroll_set();
			draw_page();
			show_page();
			break;
		case MV_EV_BUTTON_DOWN:
			if (ev.button == 1 && ev.y < TB_H && (ev.x < 132 || ev.x >= ww - 40)) {
				if (ev.x >= 8 && ev.x < 36) back(-1);
				else if (ev.x >= 40 && ev.x < 68) back(1);
				else if (ev.x >= 72 && ev.x < 100) act(loading ? A_STOP : A_RELOAD);
				else if (ev.x >= 104 && ev.x < 132) go("about:start", 1);
				else if (ev.x >= ww - 36 && ev.x < ww - 8) mark();
				menu_set();
				break;
			}
			if (ev.button == 1 && ev.y >= TB_H && ev.y < wh - ST_H && ev.x < page_w()) {
				page_focus = 1;
				mv_ui_focus(u, 0);
				int b = but_at(ev.x, ev.y);
				if (b) { press(b); menu_set(); break; }
				int l = link_at(ev.x, ev.y);
				if (l >= 0) { open_link(l); menu_set(); }   /* О38: the selection is the keys' */
				break;
			}
			if (mv_ui_event(u, &ev, &a) == 1) { if (a.id == e_scroll) scroll_to(a.value); }
			if (ev.y < TB_H && ev.x >= 202 && ev.x < ww - 42) page_focus = 0;
			break;
		default:
			if (mv_ui_event(u, &ev, &a) == 1 && a.id == e_scroll) scroll_to(a.value);
		}
	}
	dlg_close();
	net_stop();
	page_free();
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
