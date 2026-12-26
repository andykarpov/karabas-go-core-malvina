/* Malvina OS: /disk/Programs/Burrow.mvx, «Норка» (О37, the approved sketch docs/sketches/o37-burrow.png): Gopher and Gemini.
 * One window: the toolbar (back, forward, reload / stop, the start page; the protocol's badge, the address, the star of a
 * bookmark), the page, the status line. The start page: the bookmarks. A Gopher menu and a text: monospaced; a Gemini page:
 * proportional, its links one a row with an arrow. Errors are pages in the window.
 *
 * A file (О48, the approved sketch o48-burrow-download.png) is not fetched by a click: a page with its name asks; confirmed, the
 * same task writes it to the card as "<name>.part" with its progress seen, whole it gets its name. Gopher: known by the
 * item's type before any request; Gemini: by the answer's header, there the task stops. Leaving the page then asks.
 *
 * The fetch: a task of its own (burrow net) does all that waits: the name, connect, the TLS handshake (Gemini; seconds:
 * the session of a host is kept and resumed), the request, the answer into memory. Gopher by a socket of the ESP8266 or,
 * without one, by the ZiFi32's mv_net_fetch; Gemini needs the ESP8266's socket (the ZiFi32 gives none).
 * Gemini's certificates: by the first visit (TOFU, OS-API 98: mv_tls_info's peer): host:port, its SHA-256, since when; a
 * changed one is a page asking. A system older than OS-API 98 gives none: the page opens unchecked, the status says so.
 * Parsing and the rows: burrowcore.c (built on the PC: tests/o37burrow). Settings: /sd2/malvina/Settings/burrow.cfg (the
 * bookmarks, the folder of the downloads) and burrow.known (the certificates); without SD2 /disk/System/Settings.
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
#include "webcore.h"
#include "tilecore.h"
#include "../../os/gfx/inflate.h"
#include "icons.h"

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
#define C_GATE TH(0xFF96551Eu, 0xFFE0A060u)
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
struct bm { char *url, *title; };        /* title 0: one given at the first start, its title in the system's language (bm_title) */
static struct bm bms[NBM];
static int nbm;
#define NKNOWN 96
struct known { char host[136]; uint8_t h[32]; int64_t since, until; };
static struct known kn[NKNOWN];
static int nkn;
static char cfg_dir[64];

static void dir_pick(void)
{
	snprintf(cfg_dir, sizeof cfg_dir, "/disk/System/Settings");     /* with SD2 the system itself keeps this folder there */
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
/* the bookmarks of the first start. Until 1.2.1 their titles were written down in the language of that day: a title out of
 * BM_OLD at such an address is taken for none (a user's own stays) */
static const char *const BM_URL[] = { "gopher://gopher.floodgap.com/", "gopher://gopher.floodgap.com/7/v2/vs", "gemini://geminiprotocol.net/", "gopher://sdf.org/",
	"gemini://bbs.geminispace.org/", "gemini://gemini.circumlunar.space/", "http://frogfind.com/", "http://wiby.me/" };
#define NDEF ((int)(sizeof BM_URL / sizeof BM_URL[0]))
static const struct { uint8_t k; const char *t; } BM_OLD[] = {
	{ 0, "Floodgap — the main Gopher server" }, { 0, "Floodgap — главный сервер Gopher" }, { 0, "Floodgap — головний сервер Gopher" },
	{ 0, "Floodgap — глафный сервак Gopher" }, { 0, "Floodgap — главний сервер Gopher" },
	{ 1, "Veronica-2 search" }, { 1, "Поиск Veronica-2" }, { 1, "Пошук Veronica-2" }, { 2, "Project Gemini" },
	{ 3, "SDF — a community since 1987" }, { 3, "SDF — сообщество с 1987 года" }, { 3, "SDF — спільнота з 1987 року" },
	{ 3, "SDF — тусофка с 1987 гада" }, { 3, "SDF — общество з 1987 года" },
	{ 4, "Geminispace BBS" }, { 4, "BBS Geminispace" },
	{ 5, "Circumlunar Space, the first Gemini server" }, { 5, "Circumlunar Space — первый сервер Gemini" }, { 5, "Circumlunar Space — перший сервер Gemini" },
	{ 5, "Circumlunar Space — первый сирвир Gemini" }, { 5, "Circumlunar Space — самый первый сервер Gemini, шоб вы знали" },
	{ 5, "Circumlunar outpost" }, { 5, "Застава Circumlunar" },
};
static int bm_def(const char *url) { for (int k = 0; k < NDEF; k++) if (!strcmp(BM_URL[k], url)) return k; return -1; }
static const char *bm_title(int i)
{
	if (bms[i].title) return bms[i].title;
	switch (bm_def(bms[i].url)) {
	case 0: return T(60, "Floodgap — the main Gopher server");
	case 1: return T(61, "Veronica-2 search");
	case 2: return "Project Gemini";
	case 3: return T(62, "SDF — a community since 1987");
	case 4: return T(63, "Geminispace BBS");
	case 5: return T(64, "Circumlunar Space, the first Gemini server");
	case 6: return T(144, "FrogFind — a search of the web for old computers");
	case 7: return T(145, "Wiby — a search among simple sites");
	}
	return bms[i].url;
}
static void bm_add(const char *url, const char *title)
{
	if (nbm == NBM) return;
	int d = bm_def(url);
	for (size_t k = 0; d >= 0 && title && k < sizeof BM_OLD / sizeof BM_OLD[0]; k++) if (BM_OLD[k].k == d && !strcmp(BM_OLD[k].t, title)) title = 0;
	bms[nbm].url = strdup(url);
	bms[nbm].title = title && *title ? strdup(title) : 0;
	if (bms[nbm].url) nbm++;
}
static void bm_defaults(void) { for (int k = 0; k < NDEF; k++) bm_add(BM_URL[k], 0); }
static char dl_dir[200];                /* the folder of the last download ("folder" in burrow.cfg) */
/* О59.2: the gateway: a program on a computer of the home network (tools/gate) that makes a site of scripts a plain page */
static int view_pic;                    /* every site at once as a picture: the last choice of the view ("view pictures" in burrow.cfg) */
static int zoom = 100;                  /* a page as a picture: per cent ("zoom" in burrow.cfg) */
static char gate[80];                   /* its address, "http://host:port" ("gateway" in burrow.cfg), "" none */
#define NGSITE 40
static char *gsite[NGSITE];             /* the sites always opened through it ("through"; as a picture: "pictures") */
static uint8_t gspic[NGSITE];
static int ngsite;
static int gsite_find(const char *host)
{
	for (int i = 0; i < ngsite; i++) if (!strcmp(gsite[i], host)) return i;
	return -1;
}
static void gsite_set(const char *host, int on)    /* on: 1 as text, 2 as a picture, 0 no more */
{
	int i = gsite_find(host);
	if (on && i < 0 && *host && ngsite < NGSITE && (gsite[ngsite] = strdup(host))) i = ngsite++;
	if (on && i >= 0) gspic[i] = on == 2;
	if (!on && i >= 0) { free(gsite[i]); gsite[i] = gsite[--ngsite]; gspic[i] = gspic[ngsite]; }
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
		if (!strncmp(ln, "folder ", 7)) snprintf(dl_dir, sizeof dl_dir, "%s", ln + 7);
		if (!strncmp(ln, "gateway ", 8)) {
			static struct bu_url g;
			char a[120];
			ln[strcspn(ln, "\r")] = 0;
			snprintf(a, sizeof a, "%s%s", strstr(ln + 8, "://") ? "" : "http://", ln + 8);  /* "192.168.1.5:8059" too */
			if (!bu_parse(a, &g) && g.scheme == BU_HTTP && strlen(g.host) < 64) snprintf(gate, sizeof gate, g.port == 80 ? "http://%s" : "http://%s:%d", g.host, g.port);
		}
		if (!strncmp(ln, "view pictures", 13)) view_pic = 1;
		if (!strncmp(ln, "zoom ", 5)) { int z = atoi(ln + 5); if (z >= 50 && z <= 200) zoom = z; }
		if (!strncmp(ln, "through ", 8)) { ln[strcspn(ln, "\r")] = 0; gsite_set(ln + 8, 1); }
		if (!strncmp(ln, "pictures ", 9)) { ln[strcspn(ln, "\r")] = 0; gsite_set(ln + 9, 2); }
		if (strncmp(ln, "bookmark ", 9)) continue;
		char *t = strchr(ln + 9, '\t');
		if (t) *t++ = 0;
		bm_add(ln + 9, t);
	}
	free(b);
}
static void cfg_write(void);
static void view_set(int pic) { if (view_pic != pic) { view_pic = pic; cfg_write(); } }
static void cfg_write(void)
{
	char p[96];
	mv_mkdir(cfg_dir, 0755);
	snprintf(p, sizeof p, "%s/burrow.cfg", cfg_dir);
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return;
	const char *h = "# «Норка»: bookmarks, one a line: bookmark <address><TAB><title>; folder: of the last download;\n"
		"# gateway http://<computer>:8059: for the sites of scripts (tools/gate); through <host>, pictures <host>: a site always opened by it\n";
	mv_write(fd, h, (uint32_t)strlen(h));
	if (dl_dir[0]) { mv_write(fd, "folder ", 7); mv_write(fd, dl_dir, (uint32_t)strlen(dl_dir)); mv_write(fd, "\n", 1); }
	if (view_pic) mv_write(fd, "view pictures\n", 14);
	if (zoom != 100) { char l[20]; int n = snprintf(l, sizeof l, "zoom %d\n", zoom); mv_write(fd, l, (uint32_t)n); }
	for (int i = -1; i < ngsite; i++) {
		char l[200];
		int n = i < 0 ? snprintf(l, sizeof l, "gateway %s\n", gate) : snprintf(l, sizeof l, "%s %s\n", gspic[i] ? "pictures" : "through", gsite[i]);
		if ((i >= 0 || gate[0]) && n > 0 && n < (int)sizeof l) mv_write(fd, l, (uint32_t)n);
	}
	for (int i = 0; i < nbm; i++) {
		char l[BU_URL + 300];
		int n = snprintf(l, sizeof l, "bookmark %s\t%s\n", bms[i].url, bms[i].title ? bms[i].title : "");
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
enum { FE_OK, FE_NAME, FE_CONNECT, FE_TLS, FE_CERT, FE_NONET, FE_NOGEM, FE_IO, FE_BIG, FE_BUSY, FE_NOMEM, FE_STOP, FE_FILE, FE_WRITE, FE_ANSWER, FE_EMPTY };
#define NSESS 8
static struct { char hp[136]; struct mv_tls_session s; } sess[NSESS];
static int sess_next;
static struct {
	volatile int stage;             /* 0 the name, 1 connect, 2 the handshake, 3 the answer, 4 ended */
	volatile int stop;
	int code;
	int32_t reason, bearssl;
	int gemini, by_fetch;
	int via;                        /* О59.2: the gateway asked, not the page's server */
	int pic;                        /* О59.3: tiles: read while they come, so buf is whole at once and stays where it is */
	int http, tls;                  /* О59: http, https; tls: Gemini, https */
	uint32_t whole;                 /* http: head + Content-Length, 0 not told */
	int save;                       /* О48: the body to this file (its descriptor + 1), n: how much of it came; 0: into buf */
	int st;                         /* save: the Gemini answer that is no file */
	char meta[200];
	volatile uint32_t total;        /* the size the server told; 0: it did not */
	char host[128], port[8], hp[136];
	char req[BU_URL + 800];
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

#define SAVEBUF 16384u                  /* a download is written by so much */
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
static struct bh_head HH;               /* the net task's, then (stage 4) the page's */
static int st_ok(void) { return N.http ? N.st / 100 == 2 : N.st / 10 == 2; }
static int head_of(uint32_t n)          /* the answer's head in N.buf: its length, 0 not whole, -1 wrong; N.st, N.meta */
{
	if (!N.http) return bu_gem_header(N.buf, n, &N.st, N.meta, sizeof N.meta);
	int hl = bh_http(N.buf, n, &HH);
	if (hl > 0) {
		N.st = HH.status;
		snprintf(N.meta, sizeof N.meta, "%s", HH.type);
		N.whole = HH.length && !HH.chunked ? (uint32_t)hl + HH.length : 0;
	}
	return hl;
}
static int file_meta(void)              /* neither a page nor a picture */
{
	if (!N.http) return bu_file_meta(N.meta);
	return N.meta[0] && strncmp(N.meta, "text/", 5) && strncmp(N.meta, "image/", 6) && strncmp(N.meta, "application/xhtml", 17);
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
		if (N.tls) {
			N.stage = 2;
			/* KEEP (OS-API 98): the session kept, a resumed one is the host whose certificate was checked here before */
			int32_t r = mv_tls_open(&t, fd, N.host, N.http ? MV_TLS_MONO : MV_TLS_NOVERIFY | MV_TLS_KEEP, N.sess);     /* https: checked by the roots */
			if (r == MV_EINVAL && !t && !N.http) r = mv_tls_open(&t, fd, N.host, MV_TLS_NOVERIFY, N.sess);   /* an older system */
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
	int head = N.gemini || (N.http && !N.by_fetch);                    /* the header not seen yet */
	uint32_t have = 0;                      /* save: what buf holds, not written yet (the header first) */
	uint64_t last = mv_time_us();
	if (N.save && grow(SAVEBUF)) { N.code = FE_NOMEM; goto out; }
	for (;;) {
		if (N.stop) { N.code = FE_STOP; break; }
		int ready = t && mv_tls_pending(t) > 0;
		if (!ready) {
			struct pollfd p = { fd, POLLIN, 0 };
			int r = poll(&p, 1, 200);
			if (r <= 0) {
				if (N.save && mv_time_us() - last > 60000000) { N.code = FE_IO; break; }       /* a dead link says nothing */
				continue;
			}
		}
		int32_t k = t ? mv_tls_read(t, b, sizeof b) : N.by_fetch ? mv_read(fd, b, sizeof b) : (int32_t)recv(fd, b, sizeof b, 0);
		if (k == 0) break;
		if (k < 0) {                    /* a Gemini server's close without close_notify: the end */
			struct mv_tls_info i;
			memset(&i, 0, sizeof i);
			i.size = sizeof i;
			if (t) mv_tls_info(t, &i);
			if (!(t && (N.save ? i.reason == MV_TLS_TRUNCATED : N.n > 0))) N.code = N.stop ? FE_STOP : FE_IO;
			break;
		}
		last = mv_time_us();
		if (N.save) {
			if (have + (uint32_t)k > N.cap) {
				if (mv_write(N.save - 1, N.buf, have) != (int32_t)have) { N.code = FE_WRITE; break; }
				have = 0;
			}
			memcpy(N.buf + have, b, (size_t)k);
			have += (uint32_t)k;
			if (head) {
				int hl = head_of(have);
				if (!hl) continue;
				if (hl < 0) N.st = 0;
				if (hl < 0 || !st_ok() || (N.http && HH.chunked)) { N.code = FE_ANSWER; break; }
				head = 0;
				N.total = N.http ? HH.length : bu_meta_size(N.meta);
				have -= (uint32_t)hl;
				memmove(N.buf, N.buf + hl, have);
				N.n = have;
			} else N.n += (uint32_t)k;
			if (N.http && N.total && N.n >= N.total) break;
			continue;
		}
		if (N.n + (uint32_t)k > (N.pic ? N.cap - 1 : MAXBODY)) { N.code = FE_BIG; break; }
		if (grow(N.n + (uint32_t)k + 1)) { N.code = FE_NOMEM; break; }
		memcpy(N.buf + N.n, b, (size_t)k);
		N.n += (uint32_t)k;
		if (head) {                     /* a file: no more of it, the page asks */
			int hl = head_of(N.n);
			if (hl) head = 0;
			if (hl > 0 && st_ok() && !N.pic && file_meta()) { N.total = N.http ? HH.length : bu_meta_size(N.meta); N.code = FE_FILE; break; }
		}
		if (N.whole && N.n >= N.whole) break;           /* http: a server may keep the connection */
	}
	if (N.save && N.code == FE_OK) {
		if (head) { N.st = 0; N.code = FE_ANSWER; }
		else if (have && mv_write(N.save - 1, N.buf, have) != (int32_t)have) N.code = FE_WRITE;
		else if (N.total && N.n != N.total) N.code = FE_IO;
		else if (!N.n) N.code = FE_EMPTY;
	}
out:
	if (t) mv_tls_close(t);
end:
	if (ai) freeaddrinfo(ai);
	if (fd >= 0) { if (N.by_fetch) mv_close(fd); else close(fd); }
	N.stage = 4;
	return 0;
}
static int img = -1;                    /* О59: the net task fetches this object's picture, the page shown */
static void pic_cancel(void);
static int checking;                    /* the net task asks a gateway if it is there (gate_check) */
static void net_stop(void)
{
	img = -1;
	checking = 0;
	pic_cancel();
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
enum { K_NONE, K_START, K_MENU, K_TEXT, K_GEM, K_IMAGE, K_ERR, K_FILE, K_WEB, K_HTML, K_PIC };
enum { B_NONE, B_RETRY, B_NOOPEN, B_TRUST, B_SAVE, B_DOWN, B_BACK, B_CANCEL, B_SHOW, B_AGAIN, B_ASIS, B_GTEXT, B_GPIC, B_GSET };
static struct {
	int kind;
	struct bu_page p;
	struct bh_doc d;                /* K_HTML; its text: htext (raw: the answer as it came) */
	char *htext;
	int cs;                         /* its charset: a form is sent in it */
	struct wimg *im;                /* the pictures, by object */
	char **own;                     /* a field's new text, by object (the doc's value points there) */
	int edsel, caret, selobj;       /* the field edited, the caret's byte in it; the list opened */
	int nim, imoff;                 /* pictures asked for; no more of them */
	char *raw;                      /* the answer (a file's, an image's bytes; the text parsed in place) */
	uint32_t nraw;
	mv_surface_t *img;
	int32_t img_w, img_h;
	char title[160];
	char status[200];
	/* K_ERR, K_FILE, K_WEB: a sign, a heading, the text, a dim line, buttons */
	int sign;                       /* 0 grey ×, 1 orange !, 2 a file, 3 done */
	char dim[320];
	int32_t bar_y;                  /* О48: the download's progress there (the page's y); 0: none */
	char head[160];
	char text[700];
	char mono[2][120];
	int via;                        /* О59.2: it came through the gateway: its links go there too */
	int pic;                        /* О59.3: as a picture (an error page: it was asked so) */
	int box, boxon;                 /* "Remember for this site" under the buttons */
	int but[3];
	int bsel;                       /* the button Enter presses (Tab moves) */
	int32_t but_y;                  /* where draw_msg put them (the page's y) */
	int32_t *rowy;                  /* the rows' tops (and one past) */
	int32_t total;
	int sel;                        /* the selected link (-1): the keys' (a click does not set it) */
	int hover, hbut;                /* О38: the link under the pointer (-1), the button under it (0) */
	char fname[96];
	char url[BU_URL + 300];          /* the address of the page shown (its links resolve against it) */
} P;
/* О48: the download. Its page is K_FILE without raw; the file belongs to the main task, the net task only writes it */
enum { DL_ASK, DL_RUN, DL_DONE, DL_FAIL };
static struct {
	int state;
	int32_t fd;                     /* open while DL_RUN */
	char path[300], part[308];
	uint32_t total, got;            /* the size told (0: not); DL_DONE, DL_FAIL: what came */
	uint32_t secs, n1;              /* n1: what came at t1 */
	uint64_t t1, t_line;            /* the first byte came; the line below the bar made */
	char line[160], why[300];
} D = { .fd = -1 };
static int32_t scroll;
static char cur[BU_URL + 300];          /* the address shown */
static int loading, redirects, load_pushed;     /* load_pushed: this load put its own entry in the history */
static char load_url[BU_URL + 300];
static int load_via;                    /* О59.2: this load goes through the gateway: the page's part, 0 no */
static int load_pic;                    /* О59.3: as a picture */
static int load_auto;                   /* and so only because all sites are */
/* О59.3: a page as a picture: the gateway's session. The tiles live as long as such pages are shown, one page to the next */
enum { V_NONE, V_OPEN, V_PRESS, V_MORE };
#define SHEETS 20                       /* 320 tiles at most: tiles.py has 400 slots, a question takes up to 64 */
#define CELLS 4                         /* a sheet: 4 x 4 tiles, 512 KB */
#define CELL_X(k) ((k) % CELLS * TC_T)
#define CELL_Y(k) ((k) % 16 / CELLS * TC_T)
#define PIC_BUF 300000u                 /* the gateway sends no more than ~230 KB at once (tiles.py, MOST) */
#define NPLACE 1500
static struct {
	uint32_t sid, asked;            /* the gateway's session, 0 none; our count of the questions */
	int ack;                        /* the last answer that came whole */
	int run, info;                  /* the question on its way: V_..., its first record is here */
	uint32_t at;                    /* what of the answer is read */
	int32_t w, h;                   /* the page's */
	int32_t row, rows;              /* the rows it told */
	int32_t askw, y;                /* what was asked */
	int zoom;                       /* and at what zoom */
	int same;                       /* times the same y was asked for in turn */
	int off;                        /* no more by itself: stopped, or no use */
	int lost;                       /* the gateway's page may be another one: opened again before anything else */
	int forget;                     /* our tiles are let go, the gateway is not told yet */
	int hold;                       /* the late answer to a look again: what is seen stays till all of it is here (next) */
	int peek;                       /* the screen once more a little after a page or a press: 1 to be asked, 2 asked (what came late: a window over the page) */
	uint64_t peek_t;
	int want;                       /* tiles are missing on the screen, or below it */
	int32_t seen;                   /* scroll at seen_t */
	uint64_t seen_t;
	mv_surface_t *sheet[SHEETS];    /* the tiles lie on a few big surfaces: the kernel has 256 blocks of video memory for the whole system, */
	uint16_t used[SHEETS];          /* and a tile a block left none for the menus and the Dock (1.6). Which places of a sheet are taken */
	uint16_t cell[TC_SLOTS];        /* a slot's place: sheet * 16 + place + 1, 0 none */
	uint8_t ok[TC_SLOTS];           /* its picture is the one meant */
	uint16_t fresh[TC_SLOTS];       /* those of the answer on its way */
	int nfresh;
	int held;                       /* how many tiles are kept */
	int ngone, sent;                /* tiles let go for want of room (gone), the gateway not told yet; how many of them this question tells */
	uint16_t gone[64];
	uint16_t map[TC_ROWS][TC_COLS];         /* the slot + 1, 0 not known */
	struct tc_place *pl;            /* what can be pressed, as it is read */
	int npl;
	struct inf z;
	uint32_t zat, zend;             /* the zlib stream in N.buf */
	uint8_t raw[TC_RAW + 1];
	uint16_t px[TC_T * TC_T];
} V;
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
static mv_font_t *web_font(int style)
{
	return style == BS_BOLD || style == BS_H3 ? b13 : style == BS_MONO ? m13 : style == BS_H1 ? b18 : style == BS_H2 ? b15 : r13;
}
static int32_t web_wf(void *ctx, int style, const char *s, int32_t n)
{
	(void)ctx;
	if (style == BS_MONO) return wf(0, S_MONO, s, n);
	mv_font_t *f = web_font(style);
	return f ? mv_text_width(f, s, n) : n * 7;
}
static int32_t page_w(void) { return ww - SB_W; }
static int32_t page_h(void) { return wh - TB_H - ST_H; }
struct wimg { mv_surface_t *s; uint8_t st, own; int16_t w, h; };       /* st: 0 not asked, 1 shown, 2 no picture, 3 big: by a click */
static void page_free(void)
{
	if (img >= 0) net_stop();
	for (int i = 0; P.im && i < P.d.nobj; i++) if (P.im[i].own) mv_surface_free(P.im[i].s);
	for (int i = 0; P.own && i < P.d.nobj; i++) free(P.own[i]);
	free(P.im);
	free(P.own);
	bh_free(&P.d);
	free(P.htext);
	free(P.p.row);
	free(P.p.it);
	free(P.p.gl);
	free(P.raw);
	free(P.rowy);
	if (P.img) mv_surface_free(P.img);
	memset(&P, 0, sizeof P);
	P.sel = P.hover = P.edsel = -1;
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
	} else if (P.kind == K_HTML) {
		if (bh_lay(&P.d, page_w() - 2 * PX, web_wf, 0)) P.d.cut = 1;
		P.total = P.d.height + 22;
	} else if (P.kind == K_START) P.total = 60 + nbm * 44 + 20;
	else if (P.kind == K_IMAGE) P.total = P.img_h + 20;
	else if (P.kind == K_PIC) P.total = V.h;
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
/* О40 (the approved sketch docs/sketches/o40-burrow-icons.png Б): the toolbar's icons are pictures (icons/<name>.svg -> icons.h by
 * tools/mkicons.py): an A4 strip painted in the theme's colours by mv_mask, the star of a bookmark in its own colours (ARGB4444) */
static mv_surface_t *icm, *icstar;
static void icons_make(void)
{
	if ((icm = mv_surface_new(BICON_SIZE * BICON_N, BICON_SIZE, MV_FMT_A4, MV_SURF_CLEAR)))
		mv_put(icm, 0, 0, bicon_a4, BICON_SIZE * BICON_N, BICON_SIZE, BICON_SIZE * BICON_N / 2, MV_FMT_A4);
	if ((icstar = mv_surface_new(BICON_SIZE, BICON_SIZE, MV_FMT_ARGB4444, MV_SURF_CLEAR)))
		mv_put(icstar, 0, 0, bicon_star_on, BICON_SIZE, BICON_SIZE, BICON_SIZE * 2, MV_FMT_ARGB4444);
}
static void icon(int32_t x, int k, uint32_t c)  /* into the box at x (28 x 26 at y 5) */
{
	if (icm) mv_mask(os, x + 5, 9, icm, &(mv_rect_t){ (int16_t)(k * BICON_SIZE), 0, BICON_SIZE, BICON_SIZE }, c);
}
static void strip_fill(void)                    /* О38: the loading strip at the toolbar's foot: a piece runs */
{
	int32_t y = TB_H - 3;
	int run = (loading && D.state != DL_RUN) || (V.run == V_MORE && V.want == 2);   /* a download has its own bar */
	fill(0, y, ww, 2, run ? C_TRACK : C_BAR);
	if (!run) return;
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
	icon(8, BICON_BACK, a);
	tool_box(40, 1, 0);                             /* forward */
	icon(40, BICON_FWD, f);
	tool_box(72, 1, 0);                             /* reload (two half arrows round) / stop */
	icon(72, loading ? BICON_STOP : BICON_RELOAD, C_TXT);
	tool_box(104, 1, 0);                            /* the start page: a house */
	icon(104, BICON_HOME, C_TXT);
	/* the badge */
	struct bu_url pu;
	const char *bt = T(30, "start");
	uint32_t bc = C_DIM;
	if (cur[0] && !bu_parse(cur, &pu)) {
		if (pu.scheme == BU_GOPHER) { bt = "gopher"; bc = C_GOPH; }
		else if (pu.scheme == BU_GEMINI) { bt = "gemini"; bc = C_GEM; }
		else if (pu.scheme != BU_START) {
			int via = loading ? load_via : P.via;
			int pic = loading ? load_pic : P.pic;
			bt = via && pic ? T(161, "gateway") : via ? T(149, "text") : "web";
			bc = via ? C_GATE : C_DIM;
		}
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
	if (on && icstar) mv_blend(os, sx + 5, 9, icstar, 0);
	else icon(sx, BICON_STAR, C_DIM);
	strip_fill();
}
static void show_tools(void)
{
	show(0, 0, 200, TB_H);
	show(ww - 42, 0, 42, TB_H);
	show(0, TB_H - 3, ww, 3);
}
static void web_base(char *b, size_t n)
{
	if (!P.d.base[0] || bu_resolve(P.url, P.d.base, b, n)) snprintf(b, n, "%s", P.url);
}
static int web_url(int l, char *b, size_t n)   /* О59: a link; from nlink on: the picture of an object (a click shows it) */
{
	const char *s = l < 0 ? 0 : l < P.d.nlink ? P.d.link[l] : l - P.d.nlink < P.d.nobj && P.d.obj[l - P.d.nlink].kind == BO_IMG ? P.d.obj[l - P.d.nlink].name : 0;
	char base[BU_URL + 300];
	if (!s) return 0;
	web_base(base, sizeof base);
	return !bu_resolve(base, s, b, n);
}
static int link_url(int l, char *b, size_t n)  /* a link's address: 1 */
{
	if (P.kind == K_START) { if (l < 0 || l >= nbm) return 0; snprintf(b, n, "%s", bms[l].url); return 1; }
	if (P.kind == K_HTML) return web_url(l, b, n);
	if (P.kind != K_MENU && P.kind != K_GEM) return 0;
	return !bu_link_url(&P.p, P.url, l, b, n);
}
static const char *proto(void) { return !strncmp(P.url, "gemini:", 7) ? "Gemini" : !strncmp(P.url, "http", 4) ? "HTTP" : "Gopher"; }
static void fsize(char *b, size_t n, uint32_t v);
static void draw_status(void)
{
	fill(0, wh - ST_H, ww, ST_H, C_BAR);
	fill(0, wh - ST_H, ww, 1, C_SEP);
	char b[240];
	if (loading) {
		uint32_t s = (uint32_t)((mv_time_us() - N.t0) / 1000000);
		if (N.stage == 0) snprintf(b, sizeof b, T(40, "Looking up %s…"), N.host);
		else if (N.stage == 1) snprintf(b, sizeof b, T(41, "Connecting to %s…"), N.host[0] ? N.host : "ZiFi32");
		else if (N.stage == 2) snprintf(b, sizeof b, T(42, "TLS handshake with %s (up to 30 s): %lu s"), N.host, (unsigned long)s);
		else if (D.state == DL_RUN) { char sz[32]; fsize(sz, sizeof sz, N.n); snprintf(b, sizeof b, T(135, "%s · downloading: %s"), proto(), sz); }
		else snprintf(b, sizeof b, T(43, "Receiving: %lu KB"), (unsigned long)((N.n + 1023) / 1024));
	} else if (P.hover >= 0 && link_url(P.hover, b, sizeof b)) {
	} else if (P.sel >= 0 && link_url(P.sel, b, sizeof b)) {
		size_t l = strlen(b);
		snprintf(b + l, sizeof b - l, " · %s", T(115, "↑ ↓ links · Enter opens · Backspace back"));
	} else snprintf(b, sizeof b, "%s", P.status);
	text(r11, 8, wh - 6, b, -1, C_DIM);
}
static const char *but_text(int b)
{
	switch (b) {
	case B_RETRY: case B_AGAIN: return T(50, "Try again");
	case B_NOOPEN: return T(51, "Do not open");
	case B_TRUST: return T(52, "Trust the new certificate");
	case B_DOWN: return T(116, "Download…");
	case B_BACK: return T(11, "Back");
	case B_CANCEL: return T(106, "Cancel");
	case B_SHOW: return T(117, "Show in Files");
	case B_ASIS: return T(148, "Show as it is");
	case B_GTEXT: return T(150, "As text");
	case B_GPIC: return T(162, "As a picture");
	case B_GSET: return T(171, "Set a gateway…");
	}
	return T(53, "Save as…");
}
static int32_t but_w(int b) { return (b13 ? mv_text_width(b13, but_text(b), -1) : 100) + 30; }
static void but_draw(int b, int32_t x, int32_t y, int main_, int focus)
{
	const char *t = but_text(b);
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
static int dl_here(void) { return P.kind == K_FILE && !P.raw; }        /* the page of a download (asked, running, ended) */
static void dl_bar(int32_t top)                 /* its progress: the size told, a part of it; else a piece runs there and back */
{
	int32_t x = PX + 64, y = top + P.bar_y, bw = page_w() - x - PX, a = 0, b;
	if (bw > 460) bw = 460;
	if (bw < 40) return;
	int32_t in = bw - 4;
	uint32_t n = N.n, tot = N.total;
	if (tot) b = n >= tot ? in : (int32_t)((uint64_t)n * (uint32_t)in / tot);
	else {
		int32_t seg = in / 4, span = in - seg, t = (int32_t)(mv_time_us() / 6000 % (uint32_t)(2 * span));
		a = t < span ? t : 2 * span - t;
		b = a + seg;
	}
	fill(x, y, page_w() - x, 40, C_PAGE);
	frame(x, y, bw, 14, C_BOX);
	if (b > a) fill(x + 2 + a, y + 2, b - a, 10, C_ACC);
	text(r13, x, y + 33, D.line, -1, C_TXT);
}
#define BOX_DY 44                       /* the box under the buttons' top */
static void draw_msg(int32_t top)
{
	int32_t x = PX + 64, y = top + 26;
	if (P.sign == 2) {                      /* a file, a link: blue, an arrow down */
		disc(PX + 30, top + 40, 20, 0xFF4A78C0u);
		fill(PX + 28, top + 28, 4, 16, 0xFFFFFFFFu);
		for (int32_t k = 0; k < 7; k++) fill(PX + 30 - 7 + k, top + 42 + k, 15 - 2 * k, 1, 0xFFFFFFFFu);
	} else if (P.sign == 3) {               /* done: green, a tick */
		disc(PX + 30, top + 40, 20, 0xFF4A965Au);
		for (int32_t k = 0; k < 4; k++) { line(PX + 21, top + 39 + k, PX + 27, top + 45 + k, 0xFFFFFFFFu); line(PX + 27, top + 45 + k, PX + 39, top + 33 + k, 0xFFFFFFFFu); }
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
	if (P.dim[0]) { text(r13, x, y, P.dim, -1, C_DIM); y += 19; }
	if (dl_here() && D.state == DL_RUN) { P.bar_y = y - 6 - top; dl_bar(top); y += 42; }
	P.but_y = y + 12 - top;
	for (int i = 0; i < 3; i++) if (P.but[i]) but_draw(P.but[i], but_x(i), y + 12, i == 0, P.bsel == i && P.but[1]);
	if (P.box) {
		y = top + P.but_y + BOX_DY;
		fill(x, y, 14, 14, C_PAGE);
		frame(x, y, 14, 14, C_BOX);
		if (P.boxon) for (int32_t k = 0; k < 2; k++) { line(x + 3, y + 6 + k, x + 5, y + 8 + k, C_ACC); line(x + 5, y + 8 + k, x + 10, y + 3 + k, C_ACC); }
		text(r13, x + 21, y + 12, T(151, "Remember for this site"), -1, C_TXT);
	}
}
static struct bh_obj *web_field(void)           /* the text field selected, 0 none; its caret at the end at first */
{
	int k = P.sel - P.d.nlink;
	if (P.kind != K_HTML || P.sel < 0 || k < 0 || k >= P.d.nobj) return 0;
	struct bh_obj *o = &P.d.obj[k];
	if (o->kind != BO_FIELD && o->kind != BO_PASS && o->kind != BO_AREA) return 0;
	if (P.edsel != P.sel) { P.edsel = P.sel; P.caret = (int)strlen(o->value); }
	return o;
}
static int u8next(const char *s) { int k = 1; while (((unsigned char)s[k] & 0xC0) == 0x80) k++; return k; }
static void web_text(const struct bh_obj *o, int32_t x, int32_t y, int32_t room, int ed)        /* a field's text, the caret always seen */
{
	const char *v = o->value;
	char stars[2 * 64 + 1];
	int32_t c = ed ? P.caret : 0, st = 0;
	if (o->kind == BO_PASS) {
		int n = 0, at = 0;
		for (const char *s = v; *s && n < 128; s += u8next(s)) { if (s - v < c) at = n + 1; stars[n++] = '*'; }
		stars[n] = 0;
		v = stars;
		c = at;
	}
	if (o->kind == BO_AREA) for (int32_t k = 0; k < c; k++) if (v[k] == '\n') st = k + 1;
	while (st < c && mv_text_width(r13, v + st, c - st) > room - 2) st += u8next(v + st);
	text(r13, x, y, v + st, mv_text_fit(r13, v + st, (int32_t)strcspn(v + st, "\n"), room), C_TXT);
	if (ed) fill(x + mv_text_width(r13, v + st, c - st), y - 12, 1, 16, C_TXT);
}
static void web_obj(const struct bh_obj *o, int32_t x, int32_t y, int link)
{
	const struct wimg *im = o->kind == BO_IMG && P.im ? &P.im[o - P.d.obj] : 0;
	if (im && im->s) {
		mv_rect_t from = { 0, 0, im->w < o->dw ? im->w : o->dw, im->h < o->dh ? im->h : o->dh };
		mv_copy(os, x, y, im->s, &from);
		return;
	}
	int32_t bw = o->dw, bh = o->dh, room = bw - 14;
	const char *t = o->value;
	uint32_t c = C_TXT;
	mv_font_t *f = r13;
	if (o->kind == BO_CHECK || o->kind == BO_RADIO) {
		frame(x, y, 14, 14, C_BOX);
		if (o->on) fill(x + 3, y + 3, 8, 8, C_ACC);
		return;
	}
	if (o->kind == BO_IMG) { f = r11; c = link >= 0 ? C_LINK : C_DIM; if (!t[0]) { t = strrchr(o->name, '/'); t = t && t[1] ? t + 1 : o->name; } }
	else if (o->kind == BO_SUBMIT) { if (!t[0]) t = "OK"; }
	else if (o->kind == BO_SELECT) {
		t = "";
		if (o->nopt) { t = o->opts; for (int k = 0; k < 2 * o->opt + 1; k++) t += strlen(t) + 1; }
		for (int32_t k = 0; k < 4; k++) fill(x + bw - 16 + k, y + 10 + k, 8 - 2 * k, 1, C_DIM);
		room -= 16;
	} else if (o->kind == BO_PASS) t = "";
	fill(x + 1, y + 1, bw - 2, bh - 2, o->kind == BO_SUBMIT ? C_BAR : C_PAGE);
	if (o->kind == BO_SELECT) for (int32_t k = 0; k < 4; k++) fill(x + bw - 16 + k, y + 10 + k, 8 - 2 * k, 1, C_DIM);
	frame(x, y, bw, bh, C_BOX);
	if (bh < 14 || room < 8 || !f) return;
	if (o->kind == BO_FIELD || o->kind == BO_PASS || o->kind == BO_AREA) {
		web_text(o, x + 7, o->kind == BO_AREA ? y + 16 : y + bh / 2 + 5, room, o == web_field());
		return;
	}
	int32_t n = (int32_t)strcspn(t, "\n"), k = mv_text_fit(f, t, n, room);
	text(f, o->kind == BO_SUBMIT ? x + 15 : x + 7, o->kind == BO_IMG || o->kind == BO_AREA ? y + 16 : y + bh / 2 + 5, t, k < n && o->kind == BO_SUBMIT ? n : k, c);
}
static int web_tgt(const struct bh_seg *g)      /* what the keys and a click meet there: a link, an object of a form (nlink + it); -1 */
{
	return g->link >= 0 ? g->link : g->obj >= 0 && P.d.obj[g->obj].kind != BO_IMG ? P.d.nlink + g->obj : -1;
}
static int web_next(int s, int d)               /* the next one after s in the page's order (s < 0: the first, the last), -1 none */
{
	int32_t k = d > 0 ? -1 : P.d.nseg;
	if (s >= 0) for (int32_t i = 0; i < P.d.nseg; i++) if (web_tgt(&P.d.seg[i]) == s) { k = i; if (d < 0) break; }
	for (k += d; k >= 0 && k < P.d.nseg; k += d) if (web_tgt(&P.d.seg[k]) >= 0 && web_tgt(&P.d.seg[k]) != s) return web_tgt(&P.d.seg[k]);
	return -1;
}
static void draw_web(int32_t top, int32_t pw, int32_t ph)
{
	const struct bh_doc *d = &P.d;
	int32_t i = bh_row_at(d, scroll - 10);
	for (i = i < 0 ? 0 : i; i < d->nrow; i++) {
		const struct bh_row *r = &d->row[i];
		int32_t y = top - scroll + 10 + r->y, h = r->h, x0 = PX + r->indent;
		if (y >= top + ph) break;
		if (r->kind == BB_RULE) { fill(PX, y + 6, pw - 2 * PX, 1, C_BOX); continue; }
		for (int q = 0; q < r->quote; q++) fill(x0 - 12 - 14 * q, y, 3, h, C_QUOTE);
		if (r->kind == BB_PRE) fill(x0 - 4, y, pw - PX - x0 + 4, h, C_PRE);
		int32_t base = y + h - (r->kind == BB_H1 ? 8 : r->kind == BB_H2 ? 7 : r->kind == BB_H3 ? 6 : r->kind == BB_PRE ? 4 : 5);
		for (int32_t k = r->seg; k < r->seg + r->nseg; k++) if (d->seg[k].obj >= 0 && d->obj[d->seg[k].obj].kind != BO_IMG && d->obj[d->seg[k].obj].dh == 24) { base = y + h - 10; break; }     /* as a field's own text */
		if (r->num == 0) disc(x0 - 11, base - 5, 2, C_TXT);
		else if (r->num > 0 && r13) { char b[12]; snprintf(b, sizeof b, "%d.", r->num); text(r13, x0 - 5 - mv_text_width(r13, b, -1), base, b, -1, C_TXT); }
		for (int32_t k = r->seg; k < r->seg + r->nseg; k++) {
			const struct bh_seg *g = &d->seg[k];
			int32_t x = PX + g->x;
			if (web_tgt(g) >= 0 && web_tgt(g) == P.sel) { fill(x - 2, y, g->w + 4, h, C_SEL); frame(x - 2, y, g->w + 4, h, C_SELB); }
			if (g->obj >= 0) { web_obj(&d->obj[g->obj], x, y + 3 + (h - 6 - d->obj[g->obj].dh) , g->link); continue; }
			text(web_font(g->style), x, base, g->s, g->len, g->link >= 0 ? C_LINK : r->quote ? C_DIM : C_TXT);
			if (g->link >= 0) fill(x, base + 2, g->w, g->link == P.hover ? 2 : 1, C_LINK);
		}
	}
}
static int32_t pic_w(void) { return page_w() < TC_T * TC_COLS ? page_w() : TC_T * TC_COLS; }
static int32_t pic_x(void) { int32_t d = page_w() - V.w; return d > 0 ? d / 2 : 0; }
static int cell_ok(int r, int c) { return r < TC_ROWS && c < TC_COLS && V.map[r][c] && V.ok[V.map[r][c] - 1]; }
static mv_rect_t cell_draw(int r, int c, int32_t top)
{
	int32_t cw = V.w - c * TC_T, ch = V.h - r * TC_T;
	mv_rect_t at = { pic_x() + c * TC_T, top - scroll + r * TC_T, cw < TC_T ? cw : TC_T, ch < TC_T ? ch : TC_T }, from = { 0, 0, at.w, at.h };
	if (cell_ok(r, c)) {
		int k = V.cell[V.map[r][c] - 1] - 1;
		from.x = CELL_X(k);
		from.y = CELL_Y(k);
		mv_copy(os, at.x, at.y, V.sheet[k / 16], &from);
	}
	else fill(at.x, at.y, at.w, at.h, C_BAR);
	return at;
}
static void pic_sel(int32_t top)
{
	if (P.sel < 0 || P.sel >= V.npl) return;
	const struct tc_place *p = &V.pl[P.sel];
	int32_t x = pic_x() + p->x, y = top - scroll + (int32_t)p->y;
	frame(x - 2, y - 2, p->w + 4, p->h + 4, C_SELB);
	frame(x - 3, y - 3, p->w + 6, p->h + 6, 0xFFFFFFFFu);
	frame(x - 1, y - 1, p->w + 2, p->h + 2, C_SELB);
}
static void draw_pic(int32_t top, int32_t ph)
{
	for (int r = scroll / TC_T; r * TC_T < scroll + ph && r * TC_T < V.h; r++) for (int c = 0; c * TC_T < V.w; c++) cell_draw(r, c, top);
	pic_sel(top);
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
			int g = !bu_parse(bms[i].url, &bu) && bu.scheme == BU_GEMINI, web = bu.scheme == BU_HTTP || bu.scheme == BU_HTTPS;
			const char *bt = g ? "gemini" : web ? "http" : "gopher";
			int32_t bw = r11 ? mv_text_width(r11, bt, -1) + 10 : 50;
			frame(PX + 10, y + 8, bw, 15, g ? C_GEM : C_GOPH);
			text(r11, PX + 15, y + 19, bt, -1, g ? C_GEM : C_GOPH);
			text(b13, PX + 80, y + 18, bm_title(i), -1, C_LINK);
			if (P.hover == i && b13) fill(PX + 80, y + 20, mv_text_width(b13, bm_title(i), -1), 1, C_LINK);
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
	} else if (P.kind == K_HTML) draw_web(top, pw, ph);
	else if (P.kind == K_PIC) draw_pic(top, ph);
	else if (P.kind == K_IMAGE && P.img) {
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
static int pic_ask(const char *open, const char *press, const char *typed);
static void pic_open(const struct bu_url *bu, const char *url);
static void pic_type(int32_t x, int32_t y, int secret);
static void go_on(const char *to);

static int need_esp8266(void)
{
	struct mv_net_status st = { .size = sizeof st };
	mv_net_status(&st);
	return st.modules;
}
static int joined(int m) { struct mv_net_status st = { .size = sizeof st }; mv_net_status(&st); return st.joined >> m & 1; }
static int zifi_only(void) { int m = need_esp8266(); return !(m & 1 << MV_NET_ESP8266) && (m & 1 << MV_NET_ESP32); }
static int zifi_can(const struct bu_url *bu)   /* the ZiFi32 can ask it: no search, no spaces, a selector of 255 bytes at most */
{
	if (bu->type == '7' || bu->query[0] || strlen(bu->path) > 250) return 0;
	for (const char *s = bu->path; *s; s++) if ((unsigned char)*s <= ' ') return 0;
	return 1;
}
static int quietly;                     /* О59: a picture for the page shown: nothing of the window changes */
static int by_uart;                     /* О59: this https page by the ESP8266: the ZiFi32 did not get it */
static int gate_url(char *o, size_t n, const char *url, int part)       /* О59.2: what the gateway is asked; 0, -1 too long */
{
	size_t k = (size_t)snprintf(o, n, "%s/t?l=%s&p=%d&u=", gate, T(152, "en"), part);
	for (const unsigned char *s = (const unsigned char *)url; *s; s++) {
		if (k + 4 > n) return -1;
		if (*s <= ' ' || *s >= 127 || strchr("%&#+\"<>", *s)) k += (size_t)snprintf(o + k, n - k, "%%%02X", *s);
		else o[k++] = (char)*s;
	}
	o[k] = 0;
	return 0;
}
static int gate_link(const char *url, char *o, size_t n)        /* its own link to a page's next part: the part, the page's address; 0 not one */
{
	size_t g = strlen(gate);
	const char *q;
	if (!g || strncmp(url, gate, g) || strncmp(url + g, "/t?", 3) || !(q = strstr(url + g, "u="))) return 0;
	const char *p = strstr(url + g, "&p=");
	size_t k = 0;
	for (q += 2; *q && *q != '&' && k + 1 < n; q++) {
		char h[3] = { q[0] == '%' ? q[1] : 0, q[0] == '%' && q[1] ? q[2] : 0, 0 };
		if (h[0] && h[1]) { o[k++] = (char)strtol(h, 0, 16); q += 2; } else o[k++] = *q;
	}
	o[k] = 0;
	int part = p ? atoi(p + 3) : 1;
	return part > 0 ? part : 1;
}
static char pic_req[1024];              /* О59.3: this fetch is a question for tiles; "" it is not */
static void fetch(const struct bu_url *bu, const char *url)
{
	static struct bu_url gu;
	static char gs[1024];                   /* mv_net_fetch takes 1023 */
	net_stop();
	memset(&N, 0, sizeof N);
	snprintf(load_url, sizeof load_url, "%s", url);
	if (load_via && !pic_req[0] && !quietly && D.state != DL_RUN && !gate_url(gs, sizeof gs, url, load_via) && !bu_parse(gs, &gu)) { N.via = 1; bu = &gu; url = gs; }
	if (pic_req[0] && !bu_parse(pic_req, &gu)) {
		N.via = N.pic = 1;
		bu = &gu;
		url = pic_req;
		if ((N.buf = malloc(PIC_BUF))) N.cap = PIC_BUF;
	}
	snprintf(N.host, sizeof N.host, "%s", bu->host);
	snprintf(N.port, sizeof N.port, "%d", bu->port);
	snprintf(N.hp, sizeof N.hp, "%s:%d", bu->host, bu->port);
	N.gemini = bu->scheme == BU_GEMINI;
	N.save = D.state == DL_RUN ? D.fd + 1 : 0;
	N.http = bu->scheme == BU_HTTP || bu->scheme == BU_HTTPS;
	N.tls = N.gemini || bu->scheme == BU_HTTPS;
	if (N.http) {
		char pt[12] = "";
		if (bu->port != (N.tls ? 443 : 80)) snprintf(pt, sizeof pt, ":%d", bu->port);
		snprintf(N.req, sizeof N.req, "GET %s%s%s HTTP/1.0\r\nHost: %s%s\r\nUser-Agent: Mozilla/1.0 (Malvina OS; Burrow)\r\nAccept: text/html, text/*, image/png, image/jpeg, */*\r\nConnection: close\r\n\r\n",
		         bu->path, bu->query[0] ? "?" : "", bu->query, bu->host, pt);
		/* https: the ESP32's own TLS is many times quicker; a download needs the head, which it does not give */
		if (zifi_only() || (N.tls && joined(MV_NET_ESP32) && !by_uart && !N.save)) { N.by_fetch = 1; snprintf(N.furl, sizeof N.furl, "%s", url); }
	} else bu_request(bu, N.req, sizeof N.req);
	by_uart = 0;
	if (!N.gemini && !N.http && zifi_only()) {         /* Gopher by the ZiFi32: its firmware skips a leading "<type>/", sends the rest as it is */
		N.by_fetch = 1;
		int skip = bu->type && strchr("0123456789+gIihs", bu->type);
		snprintf(N.furl, sizeof N.furl, "gopher://%s:%d/%s%s%s", bu->host, bu->port, skip ? (char[]){ bu->type, 0 } : "", skip ? "/" : "", bu->path);
	}
	if (N.tls && !N.by_fetch) {
		int k = 0;
		for (; k < NSESS; k++) if (!strcmp(sess[k].hp, N.hp)) break;
		if (k == NSESS) { k = sess_next; sess_next = (sess_next + 1) % NSESS; memset(&sess[k], 0, sizeof sess[k]); snprintf(sess[k].hp, sizeof sess[k].hp, "%s", N.hp); }
		sess[k].s.size = sizeof sess[k].s;
		N.sess = &sess[k].s;
		struct known *kk = N.gemini ? known_find(N.hp) : 0;
		if (kk) { N.have_want = 1; memcpy(N.want, kk->h, 32); }
	}
	N.t0 = mv_time_us();
	struct mv_spawn sp = { sizeof sp, net_task, 0, 8192, MV_PRI_NORMAL, { 0 }, "burrow net" };
	N.tid = N.pic && !N.buf ? MV_ENOMEM : mv_task_spawn(&sp);
	if (N.tid <= 0) { free(N.buf); N.buf = 0; }
	if (quietly) { if (N.tid < 0) N.tid = 0; return; }
	if (N.tid <= 0) { N.tid = 0; msg_page(K_ERR, 0, T(70, "The page did not open: no memory"), "", B_RETRY, 0); redraw(); return; }
	loading = 1;
	redraw();
}
static void search_ask(const char *url, const char *prompt, int secret);
static void menu_set(void);
/* ---------------------------------------------------------------- О48: a file asked about, downloaded */
static void why_text(char *t, size_t n, const struct bu_url *bu)       /* N.code in words */
{
	if (N.via && (N.code == FE_NAME || N.code == FE_CONNECT)) {
		snprintf(t, n, T(154, "The gateway %s does not answer. Is its program (gate.py) running on that computer? «View → Through the gateway» opens the page without it."), gate + 7);
		return;
	}
	switch (N.code) {
	case FE_NAME: snprintf(t, n, T(78, "No such server: %s."), bu->host); break;
	case FE_CONNECT:
		if (N.http && N.by_fetch) { snprintf(t, n, "%s", T(141, "The ZiFi32 did not get the page and does not tell why: a redirect, no such page or no such server.")); break; }
		snprintf(t, n, T(79, "%s does not answer on port %d."), bu->host, bu->port); break;
	case FE_NONET: snprintf(t, n, "%s", T(84, "The network is not connected: check the module and the network in «Settings».")); break;
	case FE_BUSY: snprintf(t, n, "%s", T(85, "The ZiFi32 is busy with another program's download: try again a little later.")); break;
	case FE_TLS: snprintf(t, n, T(86, "The TLS handshake failed (%ld, BearSSL %ld)."), (long)N.reason, (long)N.bearssl); break;
	case FE_NOMEM: snprintf(t, n, "%s", T(87, "Not enough memory for the page.")); break;
	case FE_WRITE: snprintf(t, n, "%s", T(129, "The file is not written: no room on the card, or it does not let write.")); break;
	case FE_EMPTY: snprintf(t, n, "%s", T(130, "The server sent nothing.")); break;
	case FE_ANSWER:
		if (N.st) snprintf(t, n, T(94, "The server answered %d: %s"), N.st, N.meta);
		else snprintf(t, n, "%s", T(89, "The server's answer is not Gemini."));
		break;
	default: snprintf(t, n, "%s", T(88, "The connection broke.")); break;
	}
}
static void dl_page(void)                       /* the page by D.state; its address, its file's name stay */
{
	static char url[sizeof P.url];
	char fname[sizeof P.fname], h[160], t[700] = "", sz[32];
	snprintf(url, sizeof url, "%s", P.url);
	snprintf(fname, sizeof fname, "%s", P.fname);
	struct bu_url bu;
	if (bu_parse(url, &bu)) bu.host[0] = 0;
	int b0 = B_BACK, b1 = hpos > 0 ? B_BACK : 0;
	snprintf(h, sizeof h, "%s", fname);
	switch (D.state) {
	case DL_ASK: {
		int l = snprintf(t, sizeof t, T(118, "A file from %s. It is not a page: it can be downloaded to a card and opened with a program of the machine."), bu.host);
		if (l > 0 && l + 1 < (int)sizeof t) t[l++] = ' ';
		fsize(sz, sizeof sz, D.total);
		if (D.total) snprintf(t + l, sizeof t - (size_t)l, T(120, "Its size: %s."), sz);
		else snprintf(t + l, sizeof t - (size_t)l, "%s", T(119, "The server does not tell its size."));
		b0 = B_DOWN;
		break; }
	case DL_RUN: snprintf(h, sizeof h, T(121, "Downloading %s"), fname); b0 = B_CANCEL; b1 = 0; break;
	case DL_DONE:
		snprintf(h, sizeof h, T(125, "%s is downloaded"), fname);
		fsize(sz, sizeof sz, D.got);
		snprintf(t, sizeof t, T(126, "%s in %lu:%02lu"), sz, (unsigned long)(D.secs / 60), (unsigned long)(D.secs % 60));
		b0 = B_SHOW;
		break;
	default:
		snprintf(h, sizeof h, T(127, "%s is not downloaded"), fname);
		fsize(sz, sizeof sz, D.got);
		snprintf(t, sizeof t, D.got ? T(128, "%s Received: %s. The unfinished file is deleted.") : "%s", D.why, sz);
		b0 = B_AGAIN;
	}
	msg_page(K_FILE, D.state == DL_DONE ? 3 : D.state == DL_FAIL ? 1 : 2, h, t, b0, b1);
	snprintf(P.url, sizeof P.url, "%s", url);
	snprintf(P.fname, sizeof P.fname, "%s", fname);
	snprintf(P.title, sizeof P.title, "%s", fname);
	if (D.state == DL_RUN) {
		const char *s = strrchr(D.path, '/');
		char dir[300];
		snprintf(dir, sizeof dir, "%.*s", (int)(s ? s - D.path : 0), D.path);
		snprintf(P.dim, sizeof P.dim, T(122, "To the folder %s"), dir);
	} else if (D.state == DL_DONE) snprintf(P.dim, sizeof P.dim, "%s", D.path);
	if (D.state == DL_DONE) snprintf(P.status, sizeof P.status, T(136, "%s · saved: %s"), proto(), D.path);
	else snprintf(P.status, sizeof P.status, D.state == DL_FAIL ? T(137, "%s · the download failed") : T(134, "%s · a file, not downloaded yet"), proto());
}
static void dl_show(void)                       /* the page made anew, seen */
{
	dl_page();
	lay();
	scroll = want_scroll = 0;
	scroll_set();
	title_set();
	menu_set();
	redraw();
}
static void file_card(const char *url, const struct bu_url *bu, uint32_t total)        /* a file met: nothing of it asked for */
{
	page_free();
	snprintf(P.url, sizeof P.url, "%s", url);
	bu_file_name(bu, P.fname, sizeof P.fname);
	D.state = DL_ASK;
	D.total = total;
	want_scroll = 0;
	dl_page();
}
static int dl_close(int keep)                   /* the file closed: under its name, or gone. 0, -1 */
{
	if (D.fd < 0) return -1;
	int bad = mv_close(D.fd) < 0;
	D.fd = -1;
	if (keep && !bad && mv_rename(D.part, D.path) == 0) return 0;
	mv_unlink(D.part);
	return -1;
}
static void dl_start(const char *path)
{
	static char url[sizeof P.url];
	struct bu_url bu;
	snprintf(url, sizeof url, "%s", P.url);
	if (bu_parse(url, &bu)) return;
	net_stop();
	if (path != D.path) snprintf(D.path, sizeof D.path, "%s", path);
	snprintf(D.part, sizeof D.part, "%s.part", D.path);
	D.got = D.secs = 0;
	D.t1 = D.t_line = 0;
	D.line[0] = 0;
	D.fd = mv_open(D.part, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (D.fd < 0) {
		N.code = FE_WRITE;
		why_text(D.why, sizeof D.why, &bu);
		D.state = DL_FAIL;
		dl_show();
		return;
	}
	D.state = DL_RUN;
	load_pushed = 0;
	dl_show();
	fetch(&bu, url);
	if (N.tid <= 0) { dl_close(0); D.state = DL_ASK; }      /* no task: fetch's page says it */
}
static void dl_cancel(void)
{
	net_stop();
	loading = 0;
	dl_close(0);
	D.state = DL_ASK;
}
static void dl_end(const struct bu_url *bu)     /* the task ended by itself */
{
	free(N.buf);
	N.buf = 0;
	D.got = N.n;
	D.secs = D.t1 ? (uint32_t)((mv_time_us() - D.t1) / 1000000) : 0;
	if (dl_close(N.code == FE_OK) && N.code == FE_OK) N.code = FE_WRITE;
	D.state = N.code == FE_OK ? DL_DONE : DL_FAIL;
	if (N.code != FE_OK) why_text(D.why, sizeof D.why, bu);
	want_scroll = 0;
	dl_page();
}
static void dl_tick(void)                       /* the bar, twice a second the line under it */
{
	uint64_t now = mv_time_us();
	uint32_t n = N.n, tot = N.total;
	if (n && !D.t1) { D.t1 = now; D.n1 = n; }
	if (n && (!D.t_line || now - D.t_line >= 500000)) {
		char got[32], all[32], sp[32];
		uint64_t us = now - D.t1;
		uint32_t s = (uint32_t)(us / 1000000), rate = us > 200000 ? (uint32_t)((uint64_t)(n > D.n1 ? n - D.n1 : n) * 1000000u / us) : 0;
		D.t_line = now;
		fsize(got, sizeof got, n);
		fsize(all, sizeof all, tot);
		fsize(sp, sizeof sp, rate);
		if (tot && rate) {
			s = n < tot ? (tot - n) / rate : 0;
			snprintf(D.line, sizeof D.line, T(124, "Received %s of %s   ·   %d %%   ·   %s/s   ·   %lu:%02lu left"), got, all,
			         n < tot ? (int)((uint64_t)n * 100 / tot) : 100, sp, (unsigned long)(s / 60), (unsigned long)(s % 60));
		} else snprintf(D.line, sizeof D.line, T(123, "Received %s   ·   %s/s   ·   %lu:%02lu"), got, sp, (unsigned long)(s / 60), (unsigned long)(s % 60));
	}
	mv_rect_t clip = { 0, TB_H, page_w(), page_h() };
	int32_t y = TB_H - scroll + P.bar_y;
	mv_clip(os, &clip);
	dl_bar(TB_H - scroll);
	mv_clip(os, 0);
	if (y >= TB_H && y + 40 <= TB_H + page_h()) show(PX + 64, y, page_w() - PX - 64, 40);
	else show_page();
}

static mv_surface_t *pic_load(char *b, uint32_t n, uint32_t maxw, uint32_t maxh, int inline_, int *big)       /* a picture's bytes; inline_: one of a page, not over 320 x 240 */
{
	mv_surface_t *s = 0;
	if (n > 13 && !memcmp(b, "GIF8", 4)) {  /* the system reads no GIF: the first picture of it (webcore.c) */
		uint32_t c = C_PAGE;
		int gw, gh;
		uint16_t *px;
		if (inline_ && ((unsigned char)b[6] | (unsigned char)b[7] << 8) * ((unsigned char)b[8] | (unsigned char)b[9] << 8) > 320 * 240) { *big = 1; return 0; }
		if (bh_gif((const uint8_t *)b, n, (uint16_t)((c >> 8 & 0xF800) | (c >> 5 & 0x7E0) | (c >> 3 & 0x1F)), &gw, &gh, &px)) return 0;
		int tw = gw, th = gh;
		if ((uint32_t)tw > maxw) { th = th * (int)maxw / tw; tw = (int)maxw; }
		if ((uint32_t)th > maxh) { tw = tw * (int)maxh / th; th = (int)maxh; }
		if (tw < 1) tw = 1;
		if (th < 1) th = 1;
		if (tw != gw || th != gh)       /* smaller, in place: a row out is never below the row in */
			for (int y = 0; y < th; y++) for (int x = 0; x < tw; x++) px[y * tw + x] = px[y * gh / th * gw + x * gw / tw];
		if ((s = mv_surface_new((uint32_t)tw, (uint32_t)th, MV_FMT_RGB565, 0))) mv_put(s, 0, 0, px, (uint32_t)tw, (uint32_t)th, (uint32_t)tw * 2, MV_FMT_RGB565);
		free(px);
		return s;
	}
	mv_mkdir("/ram", 0755);
	int32_t fd = mv_open("/ram/burrow.img", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return 0;
	mv_write(fd, b, n);
	mv_close(fd);
	struct mv_image_info ii = { .size = sizeof ii };
	if (inline_ && (mv_image_info("/ram/burrow.img", &ii), ii.w * ii.h > 320 * 240)) *big = 1;     /* a JPEG of 1024 x 640 is read for 14 s */
	else {
		struct mv_image_load how = { sizeof how, "/ram/burrow.img", MV_FMT_RGB565, maxw, maxh, 0, 0 };
		s = mv_image_load_ex(&how);
	}
	mv_unlink("/ram/burrow.img");
	return s;
}
static void got_body(const struct bu_url *bu, char *body, uint32_t n, int kind)   /* kind: K_MENU, K_TEXT, K_GEM, K_IMAGE, K_FILE (a picture that did not open) */
{
	if (kind == K_IMAGE && N.code == FE_BIG) { free(body); file_card(load_url, bu, 0); return; }   /* too big to show: only a part of it is here */
	char sz[32];
	fsize(sz, sizeof sz, n);
	const char *pro = bu->scheme == BU_GEMINI ? "Gemini" : bu->scheme == BU_GOPHER ? "Gopher" : "HTTP";
	if (kind == K_IMAGE) {
		mv_surface_t *s = pic_load(body, n, (uint32_t)(page_w() - 2 * PX), 2047, 0, 0);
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
			snprintf(P.status, sizeof P.status, T(34, "%s · picture %ld x %ld · %s"), pro, (long)P.img_w, (long)P.img_h, sz);
			bu_file_name(bu, P.fname, sizeof P.fname);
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
		bu_file_name(bu, P.fname, sizeof P.fname);
		snprintf(P.title, sizeof P.title, "%s", P.fname);
		snprintf(P.status, sizeof P.status, "%s · %s · %s", pro, T(36, "A file"), sz);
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
		snprintf(P.status, sizeof P.status, T(38, "%s · text, %d rows · %s"), pro, lines, sz);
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
static void scripts_ask(void)                   /* the question about a site of scripts: by a gateway, or how to have one */
{
	P.but[2] = P.box = P.bsel = 0;
	if (gate[0]) {
		snprintf(P.text, sizeof P.text, "%s", T(160, "Scripts build this page. The gateway can open it: it loads the site itself and sends the text or a picture.\nThe gateway sees the addresses and all that you type on such pages, passwords too."));
		P.but[0] = B_GTEXT;
		P.but[1] = B_GPIC;
		P.but[2] = B_ASIS;
		P.box = 1;
		return;
	}
	snprintf(P.text, sizeof P.text, "%s\n%s", T(147, "Scripts build this page, and Burrow runs none. Without them it is almost empty."), T(172, "Such sites are opened by a gateway: a program on your computer."));
	P.but[0] = B_GSET;
	P.but[1] = B_ASIS;
}
static void web_got(const struct bu_url *bu, char *body, uint32_t n)   /* О59: an answer of http / https (body[n] = 0) */
{
	const char *type = "", *cs = "";
	int st = 200;
	if (!N.by_fetch) {
		int hl = bh_http(body, n, &HH);
		if (hl <= 0) { free(body); redirects = 0; msg_page(K_ERR, 0, T(77, "The page did not open"), T(139, "The server's answer is not HTTP."), B_RETRY, 0); return; }
		st = HH.status;
		if (st / 100 == 3 && HH.location[0]) {
			char to[BU_URL + 300];
			free(body);
			if (++redirects > 5 || bu_resolve(load_url, HH.location, to, sizeof to)) {
				msg_page(K_ERR, 0, T(77, "The page did not open"), T(90, "Too many redirects."), B_RETRY, 0);
				redirects = 0;
				return;
			}
			go(to, 2);
			return;
		}
		type = HH.type;
		cs = HH.charset;
		n -= (uint32_t)hl;
		memmove(body, body + hl, n);
		if (HH.chunked) { int32_t m = bh_unchunk(body, n); if (m >= 0) n = (uint32_t)m; }
		body[n] = 0;
	}
	redirects = 0;
	if (N.pic && st == 200 && (n < 6 || memcmp(body, "GATE ", 5))) {   /* the gateway of 1.5 has only texts */
		free(body);
		msg_page(K_ERR, 0, T(77, "The page did not open"), T(170, "The gateway's program is too old for pictures: update it (tools/gate). F6: as text."), B_RETRY, 0);
		P.via = P.pic = 1;
		snprintf(P.title, sizeof P.title, "%s", bu->host);
		return;
	}
	if (N.via && st == 200 && n >= 6 && !memcmp(body, "GATE ", 5)) {        /* О59.2: no page: why */
		char t[400], to[BU_URL + 320];
		const char *w = body + 5;
		body[strcspn(body, "\r\n")] = 0;
		if (!strncmp(w, "direct http", 11)) { snprintf(to, sizeof to, "own:%s", w + 7); free(body); go(to, 1); return; }      /* О59.3: a press on the picture gave a file */
		if (!strcmp(w, "direct") || (load_auto && !strcmp(w, "private"))) { free(body); snprintf(to, sizeof to, "own:%s", load_url); go(to, 2); return; }        /* a file, a picture */
		if (!strcmp(w, "host")) snprintf(t, sizeof t, T(78, "No such server: %s."), bu->host);
		else if (!strcmp(w, "connect")) snprintf(t, sizeof t, T(79, "%s does not answer on port %d."), bu->host, bu->port);
		else if (!strcmp(w, "time")) snprintf(t, sizeof t, T(155, "%s did not give the page to the gateway in time."), bu->host);
		else if (!strcmp(w, "private")) snprintf(t, sizeof t, "%s", T(156, "The gateway does not open addresses of the home network. «View → Through the gateway» opens the page without it."));
		else if (!strcmp(w, "big")) snprintf(t, sizeof t, "%s", T(157, "The page is too big for the gateway."));
		else if (!strncmp(w, "status ", 7)) { int s = atoi(w + 7); snprintf(t, sizeof t, T(94, "The server answered %d: %s"), s, s == 404 || s == 410 ? T(95, "the page is not there") : T(96, "try again later")); }
		else if (!strcmp(w, "nochrome")) snprintf(t, sizeof t, "%s", T(163, "There is no Chrome on the gateway's computer: it gives pages as text only. F6: as text."));
		else snprintf(t, sizeof t, "%s", N.pic ? T(164, "The gateway could not draw this page. F6: as text.") : T(158, "The gateway found no text on this page."));
		free(body);
		msg_page(K_ERR, 0, T(77, "The page did not open"), t, B_RETRY, 0);
		snprintf(P.title, sizeof P.title, "%s", bu->host);
		P.via = 1;
		P.pic = N.pic;
		return;
	}
	int k;
	if (!type[0]) {                         /* not told (the ZiFi32): by the bytes */
		uint32_t i = 0, z = 0;
		for (uint32_t q = 0; q < n && q < 1024; q++) z += !body[q];
		while (i < n && (unsigned char)body[i] <= ' ') i++;
		if (n > 8 && (!memcmp(body, "\x89PNG", 4) || !memcmp(body, "\xFF\xD8\xFF", 3) || !memcmp(body, "BM", 2) || !memcmp(body, "GIF8", 4))) k = K_IMAGE;
		else k = z ? K_FILE : i < n && (body[i] == '<' || (unsigned char)body[i] == 0xEF) ? K_HTML : K_TEXT;
	} else k = !strncmp(type, "image/", 6) ? K_IMAGE : !strcmp(type, "text/html") || !strncmp(type, "application/xhtml", 17) ? K_HTML : !strncmp(type, "text/", 5) || st != 200 ? K_TEXT : K_FILE;
	if (st / 100 != 2 && (k != K_HTML || n < 40)) {
		char t[300];
		free(body);
		snprintf(t, sizeof t, T(94, "The server answered %d: %s"), st, st == 404 || st == 410 ? T(95, "the page is not there") : T(96, "try again later"));
		msg_page(K_ERR, 0, T(77, "The page did not open"), t, st / 100 == 5 ? B_RETRY : 0, 0);
		snprintf(P.title, sizeof P.title, "%s", bu->host);
		return;
	}
	if (k == K_IMAGE || k == K_FILE) { got_body(bu, body, n, k); return; }
	uint32_t m = 0;
	int set = bh_sniff(cs, body, n);
	char *u8 = bh_utf8(body, n, set, &m);
	if (!u8) { free(body); msg_page(K_ERR, 0, T(77, "The page did not open"), T(87, "Not enough memory for the page."), B_RETRY, 0); return; }
	if (k == K_TEXT) { free(body); got_body(bu, u8, m, K_TEXT); return; }
	char sz[32];
	fsize(sz, sizeof sz, n);
	page_free();
	P.kind = K_HTML;
	P.via = N.via;
	P.raw = body;
	P.nraw = n;
	P.htext = u8;
	P.cs = set;
	if (bh_parse(&P.d, u8, m)) P.d.cut = 1;
	P.im = P.d.nobj ? calloc((size_t)P.d.nobj, sizeof *P.im) : 0;
	snprintf(P.title, sizeof P.title, "%s", P.d.title && P.d.title[0] ? P.d.title : bu->host);
	int l = st == 200 ? snprintf(P.status, sizeof P.status, "%s · %s", bu->scheme == BU_HTTPS ? "HTTPS" : "HTTP", sz) : snprintf(P.status, sizeof P.status, "HTTP %d · %s", st, sz);
	if (P.via) l = snprintf(P.status, sizeof P.status, T(159, "Gateway, as text · %s · F6: as a picture"), sz);
	if (P.d.cut) snprintf(P.status + l, sizeof P.status - (size_t)l, " · %s", T(87, "Not enough memory for the page."));
	else if (!P.via && bh_needs_scripts(&P.d)) {      /* the approved sketch o59-web.png, 2: asked; the gateway's buttons come with the gateway */
		snprintf(P.status + l, sizeof P.status - (size_t)l, " · %s", T(140, "scripts build this page: Burrow shows only what is there without them"));
		P.kind = K_ERR;
		P.sign = 1;
		snprintf(P.head, sizeof P.head, "%s", T(146, "Burrow cannot show this site by itself"));
		scripts_ask();
	}
}
#define IMG_MAX 24                      /* pictures of a page fetched by themselves */
#define IMG_BYTES 65536
static void img_next(void)                      /* the page is shown: its next small picture, in the background */
{
	if (P.kind != K_HTML || !P.im || P.imoff || P.nim >= IMG_MAX) return;
	for (int i = 0; i < P.d.nobj; i++) {
		struct bh_obj *o = &P.d.obj[i];
		if (o->kind != BO_IMG || P.im[i].st) continue;
		char to[BU_URL + 300];
		struct bu_url bu;
		if ((int32_t)o->w * o->h > 320 * 240) { P.im[i].st = 3; continue; }
		if (!web_url(P.d.nlink + i, to, sizeof to) || bu_parse(to, &bu) || (bu.scheme != BU_HTTP && bu.scheme != BU_HTTPS)) { P.im[i].st = 2; continue; }
		if (bu.scheme == BU_HTTPS && !joined(MV_NET_ESP32)) { P.im[i].st = 3; continue; }     /* a handshake of the 68000: 8 - 20 s each */
		static char keep[sizeof load_url];
		snprintf(keep, sizeof keep, "%s", load_url);
		quietly = 1;
		fetch(&bu, to);
		quietly = 0;
		snprintf(load_url, sizeof load_url, "%s", keep);
		if (!N.tid) { P.imoff = 1; return; }
		img = i;
		P.nim++;
		return;
	}
	P.imoff = 1;                            /* all asked */
}
static void img_look(void)                      /* the picture on its way: too long, or here */
{
	int i = img;
	if (N.stage != 4) { if (N.n > IMG_BYTES) { net_stop(); P.im[i].st = 3; } return; }
	int32_t code;
	mv_task_wait(N.tid, &code, 1000000);
	N.tid = 0;
	img = -1;
	char *b = N.buf;
	uint32_t n = N.n;
	N.buf = 0;
	P.im[i].st = 2;
	if (N.code == FE_OK && b && !N.by_fetch) {
		int hl = bh_http(b, n, &HH);
		if (hl <= 0 || HH.status / 100 != 2) n = 0;
		else {
			n -= (uint32_t)hl;
			memmove(b, b + hl, n);
			if (HH.chunked) { int32_t m = bh_unchunk(b, n); n = m > 0 ? (uint32_t)m : 0; }
		}
	}
	struct bh_obj *o = &P.d.obj[i];
	int big = 0;
	mv_surface_t *s = N.code == FE_OK && b && n ? pic_load(b, n, (uint32_t)(o->w ? o->dw : page_w() - 2 * PX), (uint32_t)(o->h ? o->dh : 2047), 1, &big) : 0;
	free(b);
	if (big) P.im[i].st = 3;
	if (!s) return;
	struct mv_surface_info si = { .size = sizeof si };
	mv_surface_info(s, &si);
	int32_t was = P.total, ry = 0;
	int fits = o->w && o->h;
	for (int k = i; k < P.d.nobj; k++) {    /* the same picture elsewhere on the page (a list's points) */
		struct bh_obj *q = &P.d.obj[k];
		if (k != i && (q->kind != BO_IMG || P.im[k].st || strcmp(q->name, o->name) || q->w != o->w || q->h != o->h)) continue;
		P.im[k] = (struct wimg){ s, 1, k == i, (int16_t)si.w, (int16_t)si.h };
		if (k != i && !fits) { q->w = (int16_t)si.w; q->h = (int16_t)si.h; }
	}
	if (!fits) {                            /* its size was not told: the rows again, what is on the screen stays */
		for (int32_t r = 0; r < P.d.nrow; r++) for (int32_t g = P.d.row[r].seg; g < P.d.row[r].seg + P.d.row[r].nseg; g++) if (P.d.seg[g].obj == i) ry = P.d.row[r].y;
		o->w = (int16_t)si.w;
		o->h = (int16_t)si.h;
		int32_t sc = scroll;
		lay();
		scroll = ry + 10 < sc ? sc + P.total - was : sc;
		scroll_set();
	}
	draw_page();
	show_page();
}
static void fetched(void)                       /* the task ended: its answer to a page */
{
	int32_t code;
	mv_task_wait(N.tid, &code, 1000000);
	N.tid = 0;
	loading = 0;
	if (N.save) {                           /* a download; a changed certificate asks as for a page */
		struct bu_url fu;
		if (bu_parse(load_url, &fu)) fu.host[0] = 0;
		if (N.code != FE_CERT) { dl_end(&fu); return; }
		dl_close(0);
		D.state = DL_ASK;
	}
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
	if (N.code == FE_FILE) {                /* Gemini: its header says so */
		char cs[160];
		free(body);
		if (N.gemini) cert_status(cs, sizeof cs);       /* the first visit remembered */
		redirects = 0;
		file_card(load_url, &bu, N.total);
		return;
	}
	if (N.code == FE_CONNECT && N.http && N.by_fetch && !N.via) {      /* the ZiFi32 tells neither a redirect nor why */
		if (N.tls ? joined(MV_NET_ESP8266) : zifi_only()) {
			char to[BU_URL + 300];
			free(body);
			if (N.tls) { by_uart = 1; fetch(&bu, load_url); return; }
			snprintf(to, sizeof to, "https%s", load_url + 4);      /* the most common redirect */
			go(to, 2);
			return;
		}
	}
	if (N.code != FE_OK && !(N.code == FE_BIG && n)) {
		free(body);
		redirects = 0;
		const char *h = T(77, "The page did not open");
		why_text(t, sizeof t, &bu);
		int via = N.via, pic = N.pic;
		msg_page(K_ERR, 0, h, t, B_RETRY, 0);
		P.via = via;
		P.pic = pic;
		snprintf(P.title, sizeof P.title, "%s", bu.host);
		return;
	}
	if (!body) { body = malloc(1); n = 0; if (!body) return; }
	char *nb = realloc(body, n + 1);
	if (nb) body = nb;
	body[n] = 0;
	if (N.http) { web_got(&bu, body, n); return; }
	if (bu.scheme == BU_GOPHER) {
		char ty = bu.type;
		int k = ty == '1' || ty == '7' ? K_MENU : ty == 'I' || ty == 'g' || ty == 'p' ? K_IMAGE : K_TEXT;   /* files: go() */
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
enum { LV_GO, LV_BACK, LV_FWD, LV_QUIT };
static int leaving(int what, const char *url);
static void go(const char *url, int push)
{
	struct bu_url bu;
	if (push == 1 && leaving(LV_GO, url)) return;
	char norm[BU_URL + 300];
	static char of[BU_URL + 300], kept[BU_URL + 320];
	/* О59.2: "text:" or "text:<part>:" before an address: through the gateway; "own:": not, though the site is remembered */
	int via = 0, own = 0, pic = 0, all = 0;
	if (!strncmp(url, "own:", 4)) { own = 1; url += 4; }
	else if (!strncmp(url, "pic:", 4)) { via = pic = 1; url += 4; }      /* О59.3 */
	else if (!strncmp(url, "text:", 5)) {
		char *e;
		url += 5;
		long v = strtol(url, &e, 10);
		via = 1;
		if (e != url && *e == ':' && v > 0 && v < 100) { via = (int)v; url = e + 1; }
	} else if ((via = gate_link(url, of, sizeof of))) url = of;
	net_stop();
	loading = 0;
	page_focus = 1;
	if (bu_parse(url, &bu)) {
		msg_page(K_ERR, 0, T(77, "The page did not open"), T(97, "That is not an address: http://…, gopher://…, gemini://… or a server's name."), 0, 0);
		lay(); scroll = 0; scroll_set();
		redraw();
		return;
	}
	if (!pic && (bu.scheme == BU_HTTP || bu.scheme == BU_HTTPS)) {    /* the place on the page: not the server's matter */
		bu.path[strcspn(bu.path, "#")] = 0;
		bu.query[strcspn(bu.query, "#")] = 0;
	}
	bu_format(&bu, norm, sizeof norm);
	if (!gate[0] || (bu.scheme != BU_HTTP && bu.scheme != BU_HTTPS)) via = own = pic = 0;
	else if (!via && !own && gsite_find(bu.host) >= 0) { via = 1; pic = gspic[gsite_find(bu.host)]; }
	else if (!via && !own && view_pic) via = pic = all = 1;
	if (via && (pic ? pic_ask(norm, 0, 0) : gate_url(kept, 1024, norm, via))) via = pic = 0;            /* too long for it */
	load_via = via;
	load_pic = pic;
	load_auto = all;
	pic_req[0] = 0;
	if (via > 1) snprintf(kept, sizeof kept, "text:%d:%s", via, norm);
	else snprintf(kept, sizeof kept, "%s%s", pic ? "pic:" : via ? "text:" : own ? "own:" : "", norm);
	if (bu.scheme == BU_GOPHER && zifi_only() && !zifi_can(&bu)) {
		if (push == 1) hist_push(norm);
		addr_set(norm);
		msg_page(K_ERR, 0, T(113, "The ZiFi32 cannot ask this"), T(114, "Its firmware sends a Gopher selector without spaces and without a search's words. A search and such pages need the ESP8266 module."), 0, 0);
		snprintf(P.url, sizeof P.url, "%s", norm);
		lay(); scroll = 0; scroll_set(); title_set(); redraw();
		return;
	}
	if (bu.scheme == BU_GOPHER && bu.type == '7' && !bu.query[0]) { search_ask(norm, 0, 0); return; }   /* the question first: no page yet */
	if (push == 1) hist_push(bu.scheme == BU_START ? "" : kept);
	else if (push == 2 && hpos >= 0) { free(hist[hpos].url); hist[hpos].url = strdup(kept); }
	if (push != 2) load_pushed = push == 1;
	addr_set(norm);
	want_scroll = push == 0 && hpos >= 0 ? hist[hpos].scroll : 0;   /* О38: the page shown keeps its place until the new one comes */
	if (bu.scheme == BU_START) { start_page(); P.url[0] = 0; lay(); scroll = want_scroll; scroll_set(); title_set(); redraw(); return; }
	if (bu.scheme == BU_OTHER) {
		char t[BU_URL + 200];
		snprintf(t, sizeof t, T(98, "Burrow does not open such addresses: %s. The address is in the field above: Ctrl+C copies it."), url);
		msg_page(K_WEB, 0, T(99, "Another kind of link"), t, 0, 0);
		P.sign = 2;
		snprintf(P.url, sizeof P.url, "%s", norm);
		lay(); scroll = want_scroll; scroll_set(); title_set(); redraw();
		return;
	}
	if (bu.scheme == BU_GOPHER && bu_file_type(bu.type)) {
		file_card(norm, &bu, 0);
		lay(); scroll = 0; scroll_set(); title_set(); redraw();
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
	if (pic) { pic_open(&bu, norm); return; }
	fetch(&bu, norm);
}

/* ---------------------------------------------------------------- О59.3: a page as a picture, in tiles (tools/gate/tiles.py) */
static int pic_put(size_t *k, const char *s)    /* onto pic_req, percent-encoded: 0, -1 too long */
{
	for (const unsigned char *q = (const unsigned char *)s; *q; q++) {
		if (*k + 4 > sizeof pic_req) return -1;
		if (*q <= ' ' || *q >= 127 || strchr("%&#+\"<>", *q)) *k += (size_t)snprintf(pic_req + *k, sizeof pic_req - *k, "%%%02X", *q);
		else pic_req[(*k)++] = (char)*q;
	}
	pic_req[*k] = 0;
	return 0;
}
static int pic_ask(const char *open, const char *press, const char *typed)      /* the question for the tiles at V.y: 0, -1 too long */
{
	V.askw = pic_w();
	size_t k = (size_t)snprintf(pic_req, sizeof pic_req, "%s/p?l=%s&k=%lu&s=%lu&a=%d&w=%ld&h=%ld&y=%ld%s", gate, T(152, "en"), (unsigned long)++V.asked, (unsigned long)V.sid,
	                            V.ack, (long)V.askw, (long)page_h(), (long)V.y, V.forget ? "&r=1" : "");
	V.sent = 0;
	if (!open && V.ngone && !V.forget) {    /* told with the next page's address: not (its length); the gateway hears it later */
		static const char d[] = "0123456789abcdefghijklmnopqrstuvwxyz";
		k += (size_t)snprintf(pic_req + k, sizeof pic_req - k, "&x=");
		for (; V.sent < V.ngone; V.sent++) { pic_req[k++] = d[V.gone[V.sent] / 36]; pic_req[k++] = d[V.gone[V.sent] % 36]; }
		pic_req[k] = 0;
	}
	V.zoom = zoom;
	if (zoom != 100) k += (size_t)snprintf(pic_req + k, sizeof pic_req - k, "&z=%d", zoom);
	if (press) k += (size_t)snprintf(pic_req + k, sizeof pic_req - k, "&c=%s", press);
	if (typed) k += (size_t)snprintf(pic_req + k, sizeof pic_req - k, "&t=");
	if (typed && pic_put(&k, typed)) return -1;
	if (open) k += (size_t)snprintf(pic_req + k, sizeof pic_req - k, "&u=");
	return open ? pic_put(&k, open) : 0;
}
static void pic_send(int kind, const struct bu_url *bu, const char *url)
{
	static char keep[sizeof load_url];
	snprintf(keep, sizeof keep, "%s", load_url);
	quietly = kind == V_MORE;
	fetch(bu, url);
	if (quietly) snprintf(load_url, sizeof load_url, "%s", keep);
	quietly = 0;
	pic_req[0] = 0;
	if (N.tid <= 0) { V.off = 1; return; }
	V.run = kind;
	V.info = V.nfresh = 0;
	V.at = 0;
}
static void pic_open(const struct bu_url *bu, const char *url)
{
	V.y = want_scroll;
	V.same = V.off = V.lost = V.peek = 0;
	pic_ask(url, 0, 0);
	pic_send(V_OPEN, bu, url);
}
static void pic_again(void)                     /* the page shown opened anew, at its place */
{
	static char t[BU_URL + 320];
	snprintf(t, sizeof t, "pic:%s", P.url);
	if (hpos >= 0) hist[hpos].scroll = scroll;
	go(t, 0);
}
static void pic_press(int32_t x, int32_t y, const char *typed)
{
	static char u0[sizeof P.url];
	char c[24];
	struct bu_url bu;
	if ((loading && !V.info) || bu_parse(P.url, &bu)) return;
	net_stop();
	loading = 0;
	if (V.lost) { pic_again(); return; }
	V.y = scroll;
	V.same = V.off = V.peek = 0;
	snprintf(c, sizeof c, "%ld,%ld", (long)x, (long)y);
	if (pic_ask(0, c, typed)) {
		pic_req[0] = 0;
		snprintf(P.status, sizeof P.status, "%s", T(143, "The form is too long for an address"));
		redraw();
		return;
	}
	load_via = load_pic = 1;
	load_pushed = 0;
	snprintf(u0, sizeof u0, "%s", P.url);
	pic_send(V_PRESS, &bu, u0);
}
static void pic_blank(void)                     /* no tile of the page is known */
{
	memset(V.map, 0, sizeof V.map);
	V.npl = 0;
}
static void pic_forget(void)                    /* the tiles let go: their video memory */
{
	for (int i = 0; i < SHEETS; i++) if (V.sheet[i]) { mv_surface_free(V.sheet[i]); V.sheet[i] = 0; }
	memset(V.used, 0, sizeof V.used);
	memset(V.cell, 0, sizeof V.cell);
	memset(V.ok, 0, sizeof V.ok);
	V.held = V.ngone = V.sent = 0;
	memset(V.map, 0, sizeof V.map);
	V.forget = V.sid != 0;
}
static void pic_cancel(void)                    /* net_stop: an answer cut: the gateway takes its tiles as not sent, and so do we */
{
	if (!V.run) return;
	if (V.hold) V.hold = 0;                 /* the old ones are still there */
	else if (V.info) memset(V.map[V.row], 0, sizeof V.map[0] * (size_t)V.rows);
	else if (V.run != V_MORE) V.lost = 1;
	for (int i = 0; i < V.nfresh; i++) if (V.ok[V.fresh[i]]) { V.ok[V.fresh[i]] = 0; V.held--; }
	V.nfresh = V.run = 0;
}
static size_t pic_key(const char *u)            /* an address without its place on the page ("#/..." and "#!..." are pages) */
{
	size_t k = strcspn(u, "#");
	return u[k] && (u[k + 1] == '/' || u[k + 1] == '!') ? strlen(u) : k;
}
static int32_t pic_in(void *arg, uint8_t *d, uint32_t n)
{
	(void)arg;
	if (n > V.zend - V.zat) n = V.zend - V.zat;
	memcpy(d, N.buf + V.zat, n);
	V.zat += n;
	return (int32_t)n;
}
static int pic_unpack(uint32_t at, uint32_t zn, uint32_t raw)
{
	if (!V.z.win && !(V.z.win = malloc(INF_WIN))) return -1;
	V.z.in = pic_in;
	V.zat = at;
	V.zend = at + zn;
	return inf_start(&V.z) || inf_read(&V.z, V.raw, raw) ? -1 : 0;
}
static uint16_t next[TC_ROWS][TC_COLS];
static int pic_info(uint32_t n)                 /* the first record: the page */
{
	static struct tc_info i;
	static char url[sizeof P.url], kept[sizeof P.url + 8];
	if (tc_info(V.raw, n, &i)) return -1;
	if (!V.pl && !(V.pl = malloc(sizeof *V.pl * NPLACE))) return -1;
	snprintf(url, sizeof url, "%.*s", (int)i.nurl, (const char *)i.url);
	snprintf(kept, sizeof kept, "pic:%s", url);
	if (i.sid != V.sid) { V.sid = i.sid; V.ack = 0; }
	if (i.flags & TC_FORGET) pic_forget();
	V.forget = 0;
	size_t k = pic_key(url);
	int other = V.run == V_OPEN || (i.flags & TC_NEW) || (V.run == V_PRESS && (k != pic_key(P.url) || memcmp(url, P.url, k)));
	if (!other && strcmp(url, P.url)) {     /* the same page changed its address, as some do while they are scrolled */
		if (page_focus && !strcmp(cur, P.url)) addr_set(url);
		snprintf(P.url, sizeof P.url, "%s", url);
		if (hpos >= 0) { free(hist[hpos].url); hist[hpos].url = strdup(kept); }
	}
	int late = 0;
	if (V.peek == 2) for (int r = 0; r < i.rows; r++) for (int c = 0; c < i.cols; c++) late |= V.map[i.row + r][c] != tc_slot(&i, r * i.cols + c);
	V.hold = late && !other && !(i.flags & TC_FORGET);
	if (V.hold) memset(next, 0, sizeof next);
	else if (V.run != V_MORE || other || late) memset(V.map, 0, sizeof V.map);
	if (other) {                            /* another page */
		if (V.run == V_PRESS) { hist_push(kept); want_scroll = i.flags & TC_NEW ? 0 : scroll; }
		else {
			if (V.run == V_MORE) want_scroll = scroll;
			if (hpos >= 0) { free(hist[hpos].url); hist[hpos].url = strdup(kept); }
		}
		page_free();
		P.kind = K_PIC;
		P.via = P.pic = 1;
		V.npl = 0;
		snprintf(P.url, sizeof P.url, "%s", url);
		if (strcmp(cur, url)) addr_set(url);
	} else want_scroll = scroll;
	if (i.flags & TC_AT) want_scroll = (int32_t)i.y;
	load_pushed = 0;
	V.info = 1;
	V.w = i.w;
	V.h = (int32_t)i.h;
	V.row = i.row;
	V.rows = i.rows;
	V.askw = i.seq;                         /* told as "a" when all of it is here */
	for (int r = 0; r < i.rows; r++) for (int c = 0; c < TC_COLS; c++) {
		if (V.hold) { next[i.row + r][c] = c < i.cols ? (uint16_t)tc_slot(&i, r * i.cols + c) : 0; continue; }
		if (V.run == V_MORE && V.peek != 2 && cell_ok(i.row + r, c)) continue;      /* what is seen stays: a page that moves would get a seam */
		V.map[i.row + r][c] = c < i.cols ? (uint16_t)tc_slot(&i, r * i.cols + c) : 0;
	}
	P.sel = tc_merge(V.pl, &V.npl, NPLACE, &i, P.sel);
	P.hover = -1;
	snprintf(P.title, sizeof P.title, "%.*s", (int)i.ntitle, (const char *)i.title);
	if (!P.title[0]) snprintf(P.title, sizeof P.title, "%.*s", (int)sizeof P.title - 1, url);
	size_t sl = (size_t)snprintf(P.status, sizeof P.status, "%s", T(165, "Gateway, as a picture · F6: as text"));
	if (zoom != 100) snprintf(P.status + sl, sizeof P.status - sl, " · %d %%", zoom);
	int32_t was = P.total, sc = scroll;
	lay();
	scroll = want_scroll;
	scroll_set();
	if (V.run == V_MORE && !other && was == P.total && sc == scroll) { draw_page(); show_page(); return 0; }
	title_set();
	menu_set();
	redraw();
	return 0;
}
#define LEAVE (4u << 20)                /* video memory left to the others, once there are tiles for this screen and the next */
static int pic_cell(int s)                      /* a free place for the slot s; -1 none */
{
	for (int i = 0; i < SHEETS; i++) {
		if (!V.sheet[i]) {
			struct mv_mem_info m = { .size = sizeof m };
			mv_mem_info(&m);
			if (i >= 4 && m.vram_free < LEAVE + CELLS * CELLS * TC_T * TC_T * 2) return -1;
			if (!(V.sheet[i] = mv_surface_new(CELLS * TC_T, CELLS * TC_T, MV_FMT_RGB565, 0))) return -1;
		}
		for (int k = 0; k < CELLS * CELLS; k++) if (!(V.used[i] >> k & 1)) {
			V.used[i] |= (uint16_t)(1 << k);
			V.cell[s] = (uint16_t)(i * 16 + k + 1);
			return 0;
		}
	}
	return -1;
}
static int pic_room(int s)                      /* a place for the slot s: a free one, else the farthest tile's; -1 none */
{
	static uint16_t far[TC_SLOTS];          /* a slot's rows to the screen; 255: on no page */
	int top = scroll / TC_T, e = -1;
	if (V.cell[s] || !pic_cell(s)) return 0;
	for (int i = 0; i < TC_SLOTS; i++) far[i] = 255;
	for (int r = 0; r * TC_T < V.h && r < TC_ROWS; r++) for (int c = 0; c < TC_COLS; c++) {
		int d = r < top ? top - r : r - top, m = V.map[r][c], x = V.hold ? next[r][c] : 0;
		if (m && far[m - 1] > d) far[m - 1] = (uint16_t)d;
		if (x) far[x - 1] = 0;
	}
	for (int i = 0; i < TC_SLOTS; i++) if (V.cell[i] && (!V.ok[i] || (far[i] > 12 && V.ngone < 64)) && (e < 0 || !V.ok[i] || (V.ok[e] && far[i] > far[e]))) e = i;
	if (e < 0) return -1;
	if (V.ok[e]) {
		V.ok[e] = 0;
		V.held--;
		V.gone[V.ngone++] = (uint16_t)e;
		for (int r = 0; r < TC_ROWS; r++) for (int c = 0; c < TC_COLS; c++) if (V.map[r][c] == e + 1) V.map[r][c] = 0;
	}
	V.cell[s] = V.cell[e];
	V.cell[e] = 0;
	return 0;
}
static int pic_tile(uint32_t n)                 /* the next record: a tile, seen at once */
{
	int s, tw, th;
	if (tc_tile(V.raw, n, &s, &tw, &th, V.px)) return -1;
	if (pic_room(s)) return -2;
	int k = V.cell[s] - 1;
	mv_put(V.sheet[k / 16], CELL_X(k), CELL_Y(k), V.px, (uint32_t)tw, (uint32_t)th, (uint32_t)tw * 2, MV_FMT_RGB565);
	if (!V.ok[s]) V.held++;
	V.ok[s] = 1;
	if (V.nfresh < TC_SLOTS) V.fresh[V.nfresh++] = (uint16_t)s;
	mv_rect_t clip = { 0, TB_H, page_w(), page_h() };
	mv_clip(os, &clip);
	for (int r = scroll / TC_T; r * TC_T < scroll + page_h() && r < TC_ROWS; r++) for (int c = 0; c < TC_COLS; c++) if (V.map[r][c] == s + 1) {
		mv_rect_t at = cell_draw(r, c, TB_H);
		pic_sel(TB_H);
		int32_t y0 = at.y < TB_H ? TB_H : at.y, y1 = at.y + at.h > TB_H + page_h() ? TB_H + page_h() : at.y + at.h;
		if (y1 > y0) show(at.x, y0, at.w, y1 - y0);
	}
	mv_clip(os, 0);
	return 0;
}
static int pic_look(void)                       /* the answer on its way: one record of it; 1: more of them wait */
{
	int ended = N.stage == 4, done = 0, bad = 0, kind = V.run;     /* ended first, then n */
	uint32_t n = N.n, zn, raw;
	const uint8_t *q = (const uint8_t *)N.buf;
	if (!V.at) {
		uint32_t k = 0;
		if (n > 5 && !memcmp(q, "HTTP/", 5)) {
			for (k = 4; k < n && memcmp(q + k - 4, "\r\n\r\n", 4); k++) { }
			if (k == n && memcmp(q + k - 4, "\r\n\r\n", 4)) k = 0;
		}
		if (n >= k + 4 && !memcmp(q + k, "MVT1", 4)) V.at = k + 4;
	}
	if (V.at) {
		int32_t l = tc_record(q + V.at, n - V.at, &zn, &raw);
		if (l < 0) bad = 1;
		else if (l && !zn) done = 1;
		else if (l) {
			int e = pic_unpack(V.at + (uint32_t)l - zn, zn, raw);
			if (!e) e = V.info ? pic_tile(raw) : pic_info(raw);
			if (e == -2 && V.held >= 48) {  /* no video memory (it is shared): the tiles let go, the screen asked for again */
				net_stop();
				loading = 0;
				pic_forget();
				V.peek = 0;
				draw_page();
				redraw();
				return 0;
			}
			if (e) bad = 1;
			else { V.at += (uint32_t)l; return 1; }
		}
	}
	if (!bad && !ended) return 0;
	if (done && V.info) {                   /* whole */
		int32_t code;
		mv_task_wait(N.tid, &code, 1000000);
		N.tid = 0;
		free(N.buf);
		N.buf = 0;
		V.run = V.nfresh = 0;
		V.ack = V.askw;
		V.ngone -= V.sent;                      /* the gateway knows of these */
		memmove(V.gone, V.gone + V.sent, sizeof V.gone[0] * (size_t)V.ngone);
		V.sent = 0;
		if (V.hold) {
			V.hold = 0;
			memcpy(V.map, next, sizeof V.map);
			draw_page();
			show_page();
		}
		loading = 0;
		if (kind != V_MORE) { menu_set(); V.peek = 1; V.peek_t = mv_time_us(); } else if (V.peek == 2) V.peek = 0;
		draw_tools();
		draw_status();
		show_tools();
		show(0, wh - ST_H, ww, ST_H);
		return 0;
	}
	int none = 0;
	for (uint32_t k = 0; !V.info && k + 12 <= n && k < 1024; k++) if (!memcmp(q + k, "GATE session", 12)) none = 1;
	if (none) {                             /* the gateway was started again, or forgot us */
		net_stop();
		loading = 0;
		V.lost = 1;
		if (kind != V_MORE) pic_again();
		return 0;
	}
	if (kind != V_MORE && !V.info && !bad) { V.run = 0; V.lost = 1; return 0; }     /* no tiles: fetched() says why */
	char t[200];
	struct bu_url bu;
	if (bu_parse(P.url, &bu)) bu.host[0] = 0;
	if (N.code == FE_OK) snprintf(t, sizeof t, "%s", T(88, "The connection broke."));
	else why_text(t, sizeof t, &bu);
	net_stop();
	loading = 0;
	V.off = 1;
	snprintf(P.status, sizeof P.status, "%s", t);
	draw_page();
	redraw();
	return 0;
}
static int pic_missing(int32_t y0, int32_t y1)
{
	for (int r = y0 / TC_T; r * TC_T < y1 && r * TC_T < V.h; r++) for (int c = 0; c * TC_T < V.w; c++) if (!cell_ok(r, c)) return 1;
	return 0;
}
static struct bu_url none;
static void pic_next(void)                      /* nothing runs: the tiles missing on the screen, then those of the next one */
{
	if (V.run) { if (V.run == V_MORE && P.kind == K_PIC) V.want = pic_missing(scroll, scroll + page_h()) ? 2 : 1; return; }
	V.want = 0;
	if (P.kind != K_PIC || loading || checking) return;
	uint64_t t = mv_time_us();
	int32_t ph = page_h(), y = scroll;
	if (scroll != V.seen) { V.seen = scroll; V.seen_t = t; V.off = V.same = 0; }
	if (V.w != pic_w() || V.zoom != zoom) { /* the window's width, the zoom: another page to Chrome */
		pic_blank();
		V.zoom = zoom;
		V.w = pic_w();
		P.sel = P.hover = -1;
		V.off = V.same = 0;
		V.seen_t = t;
		draw_page();
		show_page();
	}
	if (V.off) return;
	int m = pic_missing(y, y + ph);
	if (V.peek == 2) V.peek = 0;            /* it was cut */
	if (V.peek && !m && !V.lost) {
		if (t - V.peek_t > 2500000 && t - V.seen_t > 300000) {
			V.peek = 2;
			V.y = y;
			pic_ask(0, 0, 0);
			pic_send(V_MORE, &none, "");
			return;
		}
		V.want = 1;
		return;                         /* the next screen after it: what comes late often moves the page */
	}
	if (!m && (V.lost || !pic_missing(y + ph, y + 2 * ph))) return;
	if (!m) y += ph;
	if (y > V.h - ph) y = V.h > ph ? V.h - ph : 0;
	V.want = m ? 2 : 1;
	if (t - V.seen_t < 300000) return;      /* the page is being scrolled */
	if (V.lost) { pic_again(); return; }
	if (y != V.y) V.same = 0;
	else if (++V.same > 2) { V.off = 1; V.want = 0; return; }       /* asked and not given */
	V.y = y;
	pic_ask(0, 0, 0);
	pic_send(V_MORE, &none, "");
}
static int pic_at(int32_t x, int32_t y)         /* the smallest place there, -1 */
{
	int k = -1;
	for (int i = 0; i < V.npl; i++) {
		const struct tc_place *p = &V.pl[i];
		if (x < p->x || x >= p->x + p->w || y < (int32_t)p->y || y >= (int32_t)p->y + p->h) continue;
		if (k < 0 || (uint32_t)p->w * p->h < (uint32_t)V.pl[k].w * V.pl[k].h) k = i;
	}
	return k;
}
static void pic_do(int k, int32_t x, int32_t y)         /* a place pressed there; k -1: where there is none */
{
	int kind = k >= 0 && k < V.npl ? V.pl[k].kind : TC_PRESS;
	if (kind == TC_PASS && !bu_home(gate)) { snprintf(P.status, sizeof P.status, "%s", T(166, "A password is typed only through a gateway of the home network")); draw_status(); show(0, wh - ST_H, ww, ST_H); return; }
	if (kind == TC_TEXT || kind == TC_PASS) pic_type(x, y, kind == TC_PASS);
	else pic_press(x, y, 0);
}
static void reload(void) { if (hpos >= 0 && D.state != DL_RUN) go(hist[hpos].url[0] ? hist[hpos].url : "about:start", 0); }
static void back(int d)
{
	if (hpos + d < 0 || hpos + d >= nhist || leaving(d < 0 ? LV_BACK : LV_FWD, 0)) return;
	hist[hpos].scroll = scroll;
	hpos += d;
	go(hist[hpos].url[0] ? hist[hpos].url : "about:start", 0);
}

/* ---------------------------------------------------------------- the question (Gopher search, Gemini input) */
static mv_win_t *dw;
static mv_ui_t *du;
static int32_t d_field, d_ok, d_cancel;
static int d_gate;                      /* the window is the gateway's */
static int d_pic;                       /* О59.3: the text is for the field of the picture at d_x, d_y */
static int32_t d_x, d_y;
static char d_url[BU_URL + 300];
static void dlg_close(void)
{
	if (du) mv_ui_free(du);
	if (dw) mv_win_close(dw);
	du = 0;
	dw = 0;
	d_pic = d_gate = 0;
}
static void search_ask(const char *url, const char *prompt, int secret)
{
	int pic = d_pic;
	dlg_close();
	d_pic = pic;
	snprintf(d_url, sizeof d_url, "%s", url);
	struct bu_url bu;
	bu_parse(url, &bu);
	char tt[200];
	snprintf(tt, sizeof tt, "%s — %s", d_pic ? T(168, "A field of the page") : T(103, "Search"), bu.host);
	const int32_t aw = 420, ah = 150;
	struct mv_win_new n = { sizeof n, tt, MV_WIN_CENTER, MV_WIN_CENTER, aw, ah, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	if (!(dw = mv_win_open(&n))) return;
	if (!(du = mv_ui_new(dw))) { dlg_close(); return; }
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = MV_UI_LABEL; it.x = 14; it.y = 14; it.w = aw - 28; it.text = prompt ? prompt : T(104, "What to look for:");
	mv_ui_add(du, &it);
	it.kind = MV_UI_FIELD; it.y = 38; it.text = ""; it.max = 250; it.flags = secret ? MV_UI_SECRET : 0;
	d_field = mv_ui_add(du, &it);
	it.kind = MV_UI_BUTTON; it.y = ah - 38; it.x = aw - 14 - 100; it.w = 100; it.flags = MV_UI_DEFAULT; it.text = d_pic ? "OK" : T(105, "Find"); it.max = 0;
	d_ok = mv_ui_add(du, &it);
	it.x = aw - 14 - 100 - 10 - 100; it.flags = MV_UI_CANCEL; it.text = T(106, "Cancel");
	d_cancel = mv_ui_add(du, &it);
	mv_ui_focus(du, d_field);
	mv_ui_draw(du);
}
static void pic_type(int32_t x, int32_t y, int secret)
{
	d_x = x;
	d_y = y;
	d_pic = 1;
	search_ask(P.url, secret ? T(173, "The password for this field:") : T(167, "The text for this field:"), secret);
	if (!dw) d_pic = 0;
}
static void gate_ok(void);
static void dlg_ok(void)
{
	if (d_gate) { gate_ok(); return; }
	char q[256], enc[800], to[BU_URL + 1200];
	mv_ui_text_get(du, d_field, q, sizeof q);
	int pic = d_pic;
	dlg_close();
	if (pic) { if (P.kind == K_PIC) pic_press(d_x, d_y, q); memset(q, 0, sizeof q); return; }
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

/* ---------------------------------------------------------------- the gateway's address (the approved sketch o59-gateway.png) */
enum { GC_NONE, GC_RUN, GC_YES, GC_TEXT, GC_OLD, GC_NOT, GC_NO, GC_BAD, GC_BUSY };
#define GW 460
#define GH 210
static int32_t d_check;
static int d_said;                              /* GC_... */
static void gate_said(int k)
{
	static const uint32_t col[] = { 0, 0, 0xFF4A965Au, 0xFF4A965Au, 0xFFE08A1Eu, 0xFFBE3C32u, 0xFFBE3C32u, 0xFFBE3C32u, 0xFFE08A1Eu };
	const char *a = "", *z = "";
	mv_surface_t *s = d_gate && dw ? mv_win_surface(dw) : 0;
	d_said = k;
	if (!s) return;
	switch (k) {
	case GC_NONE: a = T(174, "The gateway is the program gate.py on your computer: it opens"); z = T(175, "modern sites and sends them as text or as a picture."); break;
	case GC_RUN: a = T(176, "Asking the gateway…"); break;
	case GC_YES: a = T(177, "The gateway answers"); z = T(178, "Pages as text and as a picture: Chrome is there."); break;
	case GC_TEXT: a = T(177, "The gateway answers"); z = T(179, "Pages as text only: there is no Chrome."); break;
	case GC_OLD: a = T(177, "The gateway answers"); z = T(180, "Pages as text only: its program is old, update it."); break;
	case GC_NOT: a = T(181, "This is not the gateway"); z = T(182, "Another program answers at this address."); break;
	case GC_NO: a = T(183, "The gateway does not answer"); z = T(184, "Is gate.py running? Is the address right?"); break;
	case GC_BAD: a = T(185, "This is not an address"); z = T(186, "It looks like this: 192.168.1.5:8059"); break;
	case GC_BUSY: a = T(187, "A page or a file is being loaded"); z = T(188, "Check when it is here."); break;
	}
	mv_rect_t r = { 14, 70, GW - 28, 42 };
	mv_fill(s, &r, C_BAR);
	int32_t x = 14;
	if (col[k]) { for (int32_t i = -4; i <= 4; i++) { int32_t h = i == -4 || i == 4 ? 2 : i == -3 || i == 3 ? 3 : 4; mv_rect_t d = { 19 + i, 80 - h, 1, 2 * h + 1 }; mv_fill(s, &d, col[k]); } x = 32; }
	mv_text(s, col[k] ? b13 : r13, x, 84, a, -1, col[k] ? col[k] : C_DIM);
	mv_text(s, r13, x, 103, z, -1, col[k] ? C_TXT : C_DIM);
	mv_win_update(dw, &r);
}
static void gate_ask(void)                      /* «View → Gateway…» */
{
	dlg_close();
	struct mv_win_new n = { sizeof n, T(189, "Gateway"), MV_WIN_CENTER, MV_WIN_CENTER, GW, GH, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	if (!(dw = mv_win_open(&n))) return;
	if (!(du = mv_ui_new(dw))) { dlg_close(); return; }
	d_gate = 1;
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = MV_UI_LABEL; it.x = 14; it.y = 14; it.w = GW - 28; it.text = T(190, "The gateway's address in the home network:");
	mv_ui_add(du, &it);
	it.kind = MV_UI_OWN; it.y = 70; it.h = 42; it.text = 0;
	mv_ui_add(du, &it);
	it.kind = MV_UI_LABEL; it.y = 128; it.h = 0; it.text = T(191, "An empty field: no gateway."); it.flags = MV_UI_OFF;
	mv_ui_add(du, &it);
	it.kind = MV_UI_FIELD; it.y = 36; it.w = 316; it.text = gate[0] ? gate + 7 : ""; it.hint = "192.168.1.5:8059"; it.max = 80; it.flags = 0;
	d_field = mv_ui_add(du, &it);
	it.kind = MV_UI_BUTTON; it.x = 340; it.w = GW - 14 - 340; it.text = T(192, "Check"); it.hint = 0; it.max = 0;
	d_check = mv_ui_add(du, &it);
	it.y = GH - 38; it.x = GW - 14 - 100; it.w = 100; it.flags = MV_UI_DEFAULT; it.text = "OK";
	d_ok = mv_ui_add(du, &it);
	it.x = GW - 14 - 210; it.flags = MV_UI_CANCEL; it.text = T(106, "Cancel");
	d_cancel = mv_ui_add(du, &it);
	mv_ui_focus(du, d_field);
	mv_ui_draw(du);
	gate_said(GC_NONE);
}
static int gate_typed(char *o, size_t n)
{
	char t[100];
	mv_ui_text_get(du, d_field, t, sizeof t);
	return bu_gate(t, o, n);
}
static void gate_check(void)                    /* "/v" of the address typed; the page shown is not touched */
{
	static char keep[sizeof load_url], u[100];
	struct bu_url g;
	if (loading || D.state == DL_RUN) { gate_said(GC_BUSY); return; }
	if (gate_typed(u, sizeof u - 4) || !u[0]) { gate_said(GC_BAD); return; }
	strcat(u, "/v");
	if (bu_parse(u, &g)) { gate_said(GC_BAD); return; }
	snprintf(keep, sizeof keep, "%s", load_url);
	quietly = 1;
	fetch(&g, u);
	quietly = 0;
	snprintf(load_url, sizeof load_url, "%s", keep);
	if (!N.tid) { gate_said(GC_NO); return; }
	checking = 1;
	gate_said(GC_RUN);
}
static void gate_look(void)                     /* the check's answer, or 15 s without one */
{
	int k = GC_NO;
	if (N.stage != 4) {
		if (mv_time_us() - N.t0 < 15000000) return;
	} else if (N.code == FE_OK && N.buf) {
		uint32_t n = N.n;
		const char *t = N.buf;
		k = GC_NOT;
		for (uint32_t i = 0; i < n && i < 2000; i++) {
			if (i + 14 <= n && !memcmp(t + i, "GATE 2 pictures", 14)) { k = GC_YES; break; }
			if (i + 10 <= n && !memcmp(t + i, "GATE 2 text", 10)) { k = GC_TEXT; break; }
			if (i + 11 <= n && !memcmp(t + i, "<title>gate", 11)) { k = GC_OLD; break; }
		}
	}
	net_stop();
	gate_said(k);
}
static void gate_ok(void)
{
	char t[100];
	if (gate_typed(t, sizeof t)) { gate_said(GC_BAD); return; }
	if (checking) net_stop();
	dlg_close();
	if (strcmp(t, gate)) { pic_forget(); V.sid = 0; V.forget = 0; if (P.kind == K_PIC) V.lost = 1; }        /* another gateway knows nothing of us */
	snprintf(gate, sizeof gate, "%s", t);
	cfg_write();
	if (P.kind == K_ERR && (P.but[0] == B_GSET || P.but[0] == B_GTEXT)) scripts_ask();
	menu_set();
	redraw();
}

/* ---------------------------------------------------------------- the actions */
enum { A_OPEN = 1, A_SAVE, A_QUIT, A_CUT, A_COPY, A_PASTE, A_ALL, A_RELOAD, A_STOP, A_HOME, A_BACK, A_FWD, A_MARK, A_ABOUT, A_KEYS, A_GATE, A_FLIP, A_GSET, A_BIG, A_SMALL, A_FULL, A_BM0 = 100, A_OPT0 = 2000 };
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
	item(T(22, "Save as…"), A_SAVE, (P.raw && (P.kind == K_FILE || P.kind == K_IMAGE)) || (dl_here() && D.state != DL_RUN) ? 0 : MV_MENU_OFF, 1, 0x16, MV_MOD_CTRL);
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
	{ struct bu_url v; int web = gate[0] && !loading && P.url[0] && !bu_parse(P.url, &v) && (v.scheme == BU_HTTP || v.scheme == BU_HTTPS);
	  item(T(153, "Through the gateway"), A_GATE, !web ? MV_MENU_OFF : P.via ? MV_MENU_CHECKED : 0, 1, 0x3F, MV_MOD_SHIFT);     /* Shift+F6 */
	  item(T(169, "As text / as a picture"), A_FLIP, !web ? MV_MENU_OFF : 0, 1, 0x3F, 0); }        /* F6 */
	item(T(193, "Gateway…"), A_GSET, 0, 1, 0, 0);
	{ uint32_t off = P.kind == K_PIC && !loading ? 0 : MV_MENU_OFF;
	  item("", 907, MV_MENU_SEP, 1, 0, 0);
	  item(T(194, "Bigger"), A_BIG, off, 1, 0x2E, MV_MOD_CTRL);                      /* Ctrl+= */
	  item(T(195, "Smaller"), A_SMALL, off, 1, 0x2D, MV_MOD_CTRL);                   /* Ctrl+- */
	  item(T(196, "Actual size"), A_FULL, off || zoom == 100 ? MV_MENU_OFF : 0, 1, 0x27, MV_MOD_CTRL);     /* Ctrl+0 */
	  item("", 908, MV_MENU_SEP, 1, 0, 0); }
	item(T(14, "Stop"), A_STOP, loading ? 0 : MV_MENU_OFF, 1, 0, 0);
	item(T(15, "Start page"), A_HOME, 0, 1, 0x4A, MV_MOD_ALT);                      /* Alt+Home */
	item(T(31, "Bookmarks"), 904, 0, 0, 0, 0);
	item(T(16, "Add / remove this page"), A_MARK, P.url[0] && !loading ? 0 : MV_MENU_OFF, 1, 0x07, MV_MOD_CTRL);   /* Ctrl+D */
	item(T(15, "Start page"), A_HOME, 0, 1, 0, 0);
	if (nbm) item("", 905, MV_MENU_SEP, 1, 0, 0);
	for (int i = 0; i < nbm && i < 20; i++) item(bm_title(i), A_BM0 + (uint32_t)i, 0, 1, 0, 0);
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
static int32_t file_id = -1, leave_id = -1;     /* the questions open: the file dialog, «break the download off?» */
static int made_dir;
static const char *def_dir = "";        /* the folder offered was not the user's choice: not written down (SD2 may come back) */
static void dl_ask(void)                        /* where to: the folder of the last time, else Downloads on SD2 (/disk has little room) */
{
	char p[300];
	struct mv_stat st = { .size = sizeof st };
	made_dir = 0;
	def_dir = "";
	if (!dl_dir[0] || mv_stat(dl_dir, &st) < 0) {
		int32_t r = mv_mkdir("/sd2/Downloads", 0755);
		made_dir = r == 0;
		def_dir = r == 0 || r == MV_EEXIST ? "/sd2/Downloads" : "/disk/Documents";
	}
	snprintf(p, sizeof p, "%s/%s", def_dir[0] ? def_dir : dl_dir, P.fname);
	struct mv_ui_file f = { sizeof f, MV_UI_FILE_SAVE, 0, p, 0 };
	file_id = mv_ui_file(u, &f);
}
static void save_as(void)
{
	if (dl_here()) { if (D.state != DL_RUN) dl_ask(); return; }
	if (!P.raw) return;
	char p[200];
	snprintf(p, sizeof p, "/disk/Documents/%s", P.fname[0] ? P.fname : "picture");
	struct mv_ui_file f = { sizeof f, MV_UI_FILE_SAVE, 0, p, 0 };
	file_id = mv_ui_file(u, &f);
}
static void save_done(int ok)                   /* the file dialog answered */
{
	char p[300];
	if (!ok || mv_ui_file_path(u, p, sizeof p) <= 0) {
		if (made_dir) mv_rmdir("/sd2/Downloads");       /* made for the question only */
		made_dir = 0;
		return;
	}
	made_dir = 0;
	if (dl_here() && D.state != DL_RUN) {
		char *s = strrchr(p, '/');
		char d[sizeof dl_dir];
		if (s && s > p && (size_t)(s - p) < sizeof d) {
			snprintf(d, sizeof d, "%.*s", (int)(s - p), p);
			if (strcmp(d, def_dir) && strcmp(d, dl_dir)) { snprintf(dl_dir, sizeof dl_dir, "%s", d); cfg_write(); }
		}
		dl_start(p);
		return;
	}
	if (!P.raw) return;
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	ok = fd >= 0 && mv_write(fd, P.raw, P.nraw) == (int32_t)P.nraw;
	if (fd >= 0) mv_close(fd);
	snprintf(P.status, sizeof P.status, ok ? T(107, "Saved: %s") : T(108, "Not saved: %s"), p);
	redraw();
}
static int leave_what;
static char leave_url[BU_URL + 300];
static int leaving(int what, const char *url)   /* a download runs: 1, asked first (then left_ok) */
{
	if (D.state != DL_RUN) return 0;
	leave_what = what;
	snprintf(leave_url, sizeof leave_url, "%s", url ? url : "");
	const char *b[] = { T(133, "Stay"), T(132, "Break off") };       /* Enter: stay; Esc and × too (the main loop) */
	if (leave_id < 0) leave_id = mv_ui_alert(u, P.fname, T(131, "The file is still being downloaded. Break it off and leave the page?"), b, 2);
	return 1;
}
static void left_ok(void)
{
	if (D.state == DL_RUN) dl_cancel();
	switch (leave_what) {
	case LV_GO: go(leave_url, 1); break;
	case LV_BACK: back(-1); break;
	case LV_FWD: back(1); break;
	default: quit = 1;
	}
	menu_set();
}
static void files_show(void)                    /* Files started with the file: its folder, the file selected; Files running: it would open the file, so the folder only */
{
	static const char files[] = "/disk/Programs/Files.mvx";
	uint32_t t[64];
	char p[300];
	int32_t n = mv_task_list(t, 64);
	int run = 0;
	for (int32_t k = 0; k < n && k < 64; k++) if (mv_proc_path((mv_tid_t)t[k], p, sizeof p) >= 0 && !strcmp(p, files)) run = 1;
	snprintf(p, sizeof p, "%s", D.path);
	char *s = strrchr(p, '/');
	if (run && s && s > p) *s = 0;
	int32_t r = mv_app_open(files, p);
	if (r < 0) { snprintf(P.status, sizeof P.status, T(138, "Files did not start: %ld"), (long)r); redraw(); }
}
static void keys_help(void)
{
	const char *b[] = { T(106, "Cancel") };
	(void)b;
	const char *ok[] = { "OK" };
	mv_ui_alert(u, T(18, "Keys"), T(109, "Alt+← / Alt+→ or Backspace: back, forward. F5: again. Esc: stop. Ctrl+L: the address. Ctrl+D: a bookmark. Tab / Shift+Tab: the next link, Enter opens it. ↑ ↓ PgUp PgDn Home End: the page. Ctrl + − 0: the size of a page as a picture."), ok, 1);
}
static void about(void)
{
	const char *const what[] = { T(110, "The web, Gopher and Gemini: pages, menus, texts, pictures"), 0 };
	mv_about_show(&(struct mv_about){ .title = T(19, "About"), .name = T(0, "Burrow"), .version = T(111, "Version %s"), .what = what });
}
static void web_show(void) { draw_page(); show_page(); draw_status(); show(0, wh - ST_H, ww, ST_H); }
static void web_send(int form, int submit)      /* О59: a form: its answers in the address (GET) */
{
	static char to[BU_URL + 300], q[BU_URL];
	if (form < 0 || form >= P.d.nform) return;
	int r = P.d.form[form].post ? 0 : bh_query(&P.d, form, submit, P.cs, q, sizeof q);
	if (P.d.form[form].post) snprintf(P.status, sizeof P.status, "%s", T(142, "This form is sent by POST: Burrow sends only GET for now"));
	else if (r < 0) snprintf(P.status, sizeof P.status, "%s", T(143, "The form is too long for an address"));
	else {
		web_base(to, sizeof to);
		if (P.d.form[form].action[0]) {
			static char a[BU_URL + 300];
			if (bu_resolve(to, P.d.form[form].action, a, sizeof a)) return;
			snprintf(to, sizeof to, "%s", a);
		} else snprintf(to, sizeof to, "%s", P.url);
		to[strcspn(to, "?#")] = 0;
		size_t l = strlen(to);
		if (l + (size_t)r + 2 < BU_URL) { snprintf(to + l, sizeof to - l, "?%s", q); go_on(to); return; }
		snprintf(P.status, sizeof P.status, "%s", T(143, "The form is too long for an address"));
	}
	P.sel = -1;
	web_show();
}
static void web_do(int k)                       /* a click, Enter or a space on an object of a form */
{
	struct bh_obj *o = &P.d.obj[k];
	P.sel = P.d.nlink + k;
	if (o->kind == BO_CHECK) o->on = !o->on;
	else if (o->kind == BO_RADIO) { for (int i = 0; i < P.d.nobj; i++) if (P.d.obj[i].kind == BO_RADIO && P.d.obj[i].form == o->form && !strcmp(P.d.obj[i].name, o->name)) P.d.obj[i].on = i == k; }
	else if (o->kind == BO_SUBMIT) { web_send(o->form, k); return; }
	else if (o->kind == BO_SELECT) {
		static struct mv_menu_item m[MV_MENU_ITEMS];
		int n = 0, from = o->nopt > MV_MENU_ITEMS && o->opt > MV_MENU_ITEMS / 2 ? o->opt - MV_MENU_ITEMS / 2 : 0;
		if (from + MV_MENU_ITEMS > o->nopt && from) from = o->nopt - MV_MENU_ITEMS;
		memset(m, 0, sizeof m);
		for (int i = from; i < o->nopt && n < MV_MENU_ITEMS; i++, n++) {
			m[n].text = bh_option(o, i, 0);
			if (!m[n].text[0]) m[n].text = " ";
			m[n].id = A_OPT0 + (uint32_t)i;
			m[n].level = 1;
			m[n].flags = i == o->opt ? MV_MENU_CHECKED : 0;
		}
		P.selobj = k;
		for (int32_t r = 0; r < P.d.nrow && n; r++) for (int32_t g = P.d.row[r].seg; g < P.d.row[r].seg + P.d.row[r].nseg; g++)
			if (P.d.seg[g].obj == k) mv_menu_popup(w, m, (uint32_t)n, PX + P.d.seg[g].x, TB_H - scroll + 10 + P.d.row[r].y + P.d.row[r].h - 3);
	}
	web_show();
}
static void web_put(struct bh_obj *o, int at, int cut, const char *ins)        /* the field's text: cut bytes at at out, ins in */
{
	int k = (int)(o - P.d.obj), n = (int)strlen(o->value), l = (int)strlen(ins);
	if (!P.own && !(P.own = calloc((size_t)P.d.nobj, sizeof *P.own))) return;
	char *t = n - cut + l < BU_URL ? malloc((size_t)(n - cut + l + 1)) : 0;
	if (!t) return;
	memcpy(t, o->value, (size_t)at);
	memcpy(t + at, ins, (size_t)l);
	memcpy(t + at + l, o->value + at + cut, (size_t)(n - at - cut + 1));
	free(P.own[k]);
	P.own[k] = o->value = t;
	P.caret = at + l;
}
static int web_key(struct bh_obj *o, uint32_t k)       /* a key in a field: 1 taken (the letters come as MV_EV_CHAR) */
{
	const char *v = o->value;
	int c = P.caret, n = (int)strlen(v), b = c;
	if (b > 0) do b--; while (b > 0 && ((unsigned char)v[b] & 0xC0) == 0x80);
	switch (k) {
	case 0x50: P.caret = b; break;
	case 0x4F: if (c < n) P.caret = c + u8next(v + c); break;
	case 0x4A: P.caret = 0; break;
	case 0x4D: P.caret = n; break;
	case 0x2A: if (c > b) web_put(o, b, c - b, ""); break;
	case 0x4C: if (c < n) web_put(o, c, u8next(v + c), ""); break;
	case 0x28: if (o->kind == BO_AREA) { web_put(o, c, 0, "\n"); break; }
		{ int s = -1; for (int i = P.d.nobj; i--;) if (P.d.obj[i].kind == BO_SUBMIT && P.d.obj[i].form == o->form) s = i;
		  web_send(o->form, s); return 1; }     /* as the first button */
	case 0x2C: return 1;                    /* a space comes as a letter */
	case 0x29: P.sel = -1; break;
	default: return 0;
	}
	web_show();
	return 1;
}
static void web_char(uint32_t c)
{
	struct bh_obj *o = web_field();
	char t[5] = "";
	if (!o || c < 32 || c == 127) return;
	if (c < 0x80) t[0] = (char)c;
	else if (c < 0x800) { t[0] = (char)(0xC0 | c >> 6); t[1] = (char)(0x80 | (c & 63)); }
	else if (c < 0x10000) { t[0] = (char)(0xE0 | c >> 12); t[1] = (char)(0x80 | (c >> 6 & 63)); t[2] = (char)(0x80 | (c & 63)); }
	else { t[0] = (char)(0xF0 | c >> 18); t[1] = (char)(0x80 | (c >> 12 & 63)); t[2] = (char)(0x80 | (c >> 6 & 63)); t[3] = (char)(0x80 | (c & 63)); }
	web_put(o, P.caret, 0, t);
	web_show();
}
static void web_paste(struct bh_obj *o)
{
	static char t[BU_URL];
	int32_t n = mv_clip_get("text/plain;charset=utf-8", t, sizeof t - 1);
	if (n <= 0) return;
	if (n > (int32_t)sizeof t - 1) for (n = sizeof t - 1; n > 0 && ((unsigned char)t[n] & 0xC0) == 0x80;) n--;       /* cut at a whole letter */
	t[n] = 0;
	for (char *s = t; *s; s++) if ((unsigned char)*s < 32 && !(*s == '\n' && o->kind == BO_AREA)) *s = ' ';
	web_put(o, P.caret, 0, t);
	web_show();
}
static void go_on(const char *to)               /* a link, a form of the page shown: from a page of the gateway through it again */
{
	static char t[BU_URL + 320];
	int web = !strncmp(to, "http://", 7) || !strncmp(to, "https://", 8);
	snprintf(t, sizeof t, "%s%s", P.via && web && strncmp(to, gate, strlen(gate)) ? "text:" : "", to);
	go(t, 1);
}
static void pic_flip(void)                      /* F6: the page through the gateway, text or picture by turns; a remembered site: so from now on */
{
	static char t[BU_URL + 320];
	struct bu_url bu;
	if (!gate[0] || loading || D.state == DL_RUN || bu_parse(P.url, &bu) || (bu.scheme != BU_HTTP && bu.scheme != BU_HTTPS)) return;
	int pic = P.via && !P.pic, i = gsite_find(bu.host);
	if (i >= 0 && gspic[i] != pic) { gsite_set(bu.host, pic ? 2 : 1); cfg_write(); }
	view_set(pic);
	snprintf(t, sizeof t, "%s%s", pic ? "pic:" : "text:", P.url);
	go(t, 2);
}
static void pic_zoom(int d)                      /* Ctrl + - 0: a step smaller, bigger, 0 as it is; the same place stays at the top */
{
	static const uint8_t step[] = { 50, 60, 75, 90, 100, 125, 150, 200 };
	int z = 100, was = zoom;
	if (P.kind != K_PIC || loading) return;
	if (d < 0) { z = step[0]; for (int i = 0; i < 8; i++) if (step[i] < was) z = step[i]; }
	if (d > 0) { z = step[7]; for (int i = 7; i >= 0; i--) if (step[i] > was) z = step[i]; }
	if (z == was) return;
	net_stop();                             /* tiles of the old size */
	zoom = z;
	cfg_write();
	scroll = scroll * z / was;
	P.total = V.h = V.h * z / was;
	scroll_set();
	redraw();
}
static void gate_flip(void)                     /* the page through the gateway, or by itself again */
{
	static char t[BU_URL + 320];
	struct bu_url bu;
	if (!gate[0] || loading || D.state == DL_RUN || bu_parse(P.url, &bu) || (bu.scheme != BU_HTTP && bu.scheme != BU_HTTPS)) return;
	if (P.via && gsite_find(bu.host) >= 0) { gsite_set(bu.host, 0); cfg_write(); }      /* its "remember" is taken back */
	view_set(0);
	snprintf(t, sizeof t, "%s%s", P.via ? "own:" : "text:", P.url);
	go(t, 2);
}
static void open_link(int link)
{
	char to[BU_URL + 300];
	if (P.kind == K_PIC) {
		if (link < V.npl) pic_do(link, V.pl[link].x + V.pl[link].w / 2, (int32_t)V.pl[link].y + V.pl[link].h / 2);
		return;
	}
	if (P.kind == K_START) { if (link >= 0 && link < nbm) go(bms[link].url, 1); return; }
	if (P.kind == K_HTML && link >= P.d.nlink && P.d.obj[link - P.d.nlink].kind != BO_IMG) { web_do(link - P.d.nlink); return; }
	if (P.kind == K_HTML ? !web_url(link, to, sizeof to) : bu_link_url(&P.p, P.url, link, to, sizeof to)) return;
	go_on(to);
}
static int link_span(int s, int32_t *y0, int32_t *y1);
static void sel_visible(void)                   /* the selected link scrolled into the page */
{
	int32_t y0 = -1, y1 = -1;
	if (P.kind == K_START && P.sel >= 0) { y0 = 56 + P.sel * 44; y1 = y0 + 44; }
	else if (P.kind == K_HTML || P.kind == K_PIC) link_span(P.sel, &y0, &y1);
	else if (P.rowy) for (int i = 0; i < P.p.nrow; i++) if (P.p.row[i].link == P.sel) { if (y0 < 0) y0 = P.rowy[i]; y1 = P.rowy[i + 1]; }
	if (y0 < 0) return;
	if (y0 < scroll) scroll = y0 - 8;
	else if (y1 > scroll + page_h()) scroll = y1 - page_h() + 8;
	scroll_set();
}
static int link_n(void) { return P.kind == K_START ? nbm : P.kind == K_PIC ? V.npl : P.kind == K_HTML ? P.d.nlink : P.kind == K_MENU || P.kind == K_GEM ? P.p.nitem : 0; }
static int link_is(int s)
{
	return P.kind == K_START ? s < nbm : P.kind == K_PIC ? s < V.npl : P.kind == K_HTML ? s < P.d.nlink : P.kind == K_MENU ? P.p.it[s].type != 'i' && P.p.it[s].type != '3' : P.kind == K_GEM && P.p.gl[s].kind == G_LINK;
}
static int link_span(int s, int32_t *y0, int32_t *y1)   /* the page rows of link s: 1 */
{
	*y0 = *y1 = -1;
	if (P.kind == K_START) { *y0 = 56 + s * 44; *y1 = *y0 + 44; return 1; }
	if (P.kind == K_PIC) { *y0 = (int32_t)V.pl[s].y; *y1 = *y0 + V.pl[s].h; return 1; }
	if (P.kind == K_HTML) for (int32_t i = 0; i < P.d.nrow; i++) for (int32_t k = P.d.row[i].seg; k < P.d.row[i].seg + P.d.row[i].nseg; k++)
		if (web_tgt(&P.d.seg[k]) == s) { if (*y0 < 0) *y0 = P.d.row[i].y + 10; *y1 = P.d.row[i].y + P.d.row[i].h + 10; }
	if (P.rowy) for (int i = 0; i < P.p.nrow; i++) if (P.p.row[i].link == s) { if (*y0 < 0) *y0 = P.rowy[i]; *y1 = P.rowy[i + 1]; }
	return *y0 >= 0;
}
static int lynx(int d)                          /* О38, ↑ ↓ as in Lynx: the next link on the screen selected; 0: none there */
{
	int n = P.kind == K_HTML ? P.d.nlink + P.d.nobj : link_n(), web = P.kind == K_HTML;
	int32_t top = scroll, bot = scroll + page_h();
	for (int s = web ? web_next(P.sel, d) : P.sel < 0 ? (d > 0 ? 0 : n - 1) : P.sel + d; s >= 0 && s < n; s = web ? web_next(s, d) : s + d) {
		int32_t y0, y1;
		if ((!web && !link_is(s)) || !link_span(s, &y0, &y1)) continue;
		if (y0 >= top && y1 <= bot) { P.sel = s; return 1; }
		if (d > 0 ? y0 >= bot : y1 <= top) return 0;   /* beyond the screen */
	}
	return 0;
}
static void next_link(int d)
{
	int n = link_n();
	if (P.kind == K_HTML) {
		int s = web_next(P.sel, d);
		if (s < 0) s = web_next(-1, d);
		if (s >= 0) { P.sel = s; sel_visible(); draw_page(); show_page(); }
		return;
	}
	if (P.kind == K_PIC && d > 0 && P.sel == n - 1 && scroll + page_h() < V.h) {    /* the places below are not known yet */
		scroll += page_h() - 40;
		scroll_set();
		draw_page();
		show_page();
		return;
	}
	for (int k = 0, s = P.sel; k < n; k++) {
		s += d;
		if (s < 0) s = n - 1;
		if (s >= n) s = 0;
		if (link_is(s)) { P.sel = s; sel_visible(); draw_page(); show_page(); return; }
	}
}
static int link_at(int32_t x, int32_t y)        /* the link under the mouse, -1 */
{
	if (y < TB_H || y >= wh - ST_H || x >= page_w()) return -1;
	int32_t py = y - TB_H + scroll;
	if (P.kind == K_START) { int i = (py - 56) / 44; return py >= 56 && i < nbm ? i : -1; }
	if (P.kind == K_HTML) {
		const struct bh_seg *g = bh_seg_at(&P.d, x - PX, py - 10);
		return !g ? -1 : g->link >= 0 ? g->link : g->obj >= 0 ? P.d.nlink + g->obj : -1;
	}
	if (P.kind == K_PIC) return pic_at(x - pic_x(), py);
	if (!P.rowy) return -1;
	for (int i = 0; i < P.p.nrow; i++) if (py >= P.rowy[i] && py < P.rowy[i + 1]) {
		struct bu_row *r = &P.p.row[i];
		if (r->link < 0) return -1;
		int32_t tx = PX + r->indent + wf(0, r->style, r->s, r->len);
		return x < tx + 8 ? r->link : -1;
	}
	return -1;
}
static int box_at(int32_t x, int32_t y)         /* "Remember for this site" */
{
	int32_t by = TB_H - scroll + P.but_y + BOX_DY;
	return P.kind == K_ERR && P.box && y >= by - 3 && y < by + 17 && x >= PX + 64 && x < PX + 64 + 21 + (r13 ? mv_text_width(r13, T(151, "Remember for this site"), -1) : 150);
}
static void box_flip(void) { P.boxon = !P.boxon; draw_page(); show_page(); }
static int but_at(int32_t x, int32_t y)
{
	if (P.kind != K_ERR && P.kind != K_FILE && P.kind != K_WEB) return 0;
	int32_t by = TB_H - scroll + P.but_y;
	for (int i = 0; i < 3; i++) if (P.but[i] && y >= by && y < by + 26 && x >= but_x(i) && x < but_x(i) + but_w(P.but[i])) return P.but[i];
	return 0;
}
static void act(uint32_t id);
static void press(int b)
{
	if (b == B_RETRY) reload();
	else if (b == B_NOOPEN) back(-1);
	else if (b == B_SAVE || b == B_DOWN) save_as();
	else if (b == B_BACK) back(-1);
	else if (b == B_CANCEL) act(A_STOP);
	else if (b == B_AGAIN) dl_start(D.path);
	else if (b == B_SHOW) files_show();
	else if (b == B_GSET) gate_ask();
	else if (b == B_GTEXT || b == B_GPIC) {
		static char t[BU_URL + 320];
		struct bu_url bu;
		if (P.boxon && !bu_parse(P.url, &bu)) { gsite_set(bu.host, b == B_GPIC ? 2 : 1); cfg_write(); }
		view_set(b == B_GPIC);
		snprintf(t, sizeof t, "%s%s", b == B_GPIC ? "pic:" : "text:", P.url);
		go(t, 2);
	}
	else if (b == B_ASIS) {                 /* О59: the page is behind the question */
		P.kind = K_HTML;
		P.sign = P.but[0] = P.but[1] = P.but[2] = P.box = 0;
		lay();
		scroll = 0;
		scroll_set();
		redraw();
	}
	else if (b == B_TRUST) {
		struct known *k = known_find(N.hp);
		if (k) { memcpy(k->h, N.peer, 32); k->since = since_now(); k->until = N.until; known_write(); }
		reload();
	}
}
static void act(uint32_t id)
{
	if (id >= A_BM0 && id < A_BM0 + (uint32_t)nbm) { go(bms[id - A_BM0].url, 1); return; }
	if (id >= A_OPT0) {                     /* О59: a row of a form's list */
		if (P.kind == K_HTML && P.selobj < P.d.nobj && (int)(id - A_OPT0) < P.d.obj[P.selobj].nopt) { P.d.obj[P.selobj].opt = (int16_t)(id - A_OPT0); web_show(); }
		return;
	}
	if (page_focus && web_field() && (id == A_PASTE || id == A_COPY)) {
		if (id == A_PASTE) web_paste(web_field());
		else if (web_field()->kind != BO_PASS) mv_clip_put("text/plain;charset=utf-8", web_field()->value, (uint32_t)strlen(web_field()->value));
		return;
	}
	switch (id) {
	case A_OPEN: mv_ui_focus(u, e_addr); mv_ui_edit(u, MV_UI_ALL); page_focus = 0; break;
	case A_SAVE: save_as(); break;
	case A_QUIT: if (!leaving(LV_QUIT, 0)) quit = 1; break;
	case A_CUT: mv_ui_edit(u, MV_UI_CUT); break;
	case A_COPY: mv_ui_edit(u, MV_UI_COPY); break;
	case A_PASTE: mv_ui_edit(u, MV_UI_PASTE); break;
	case A_ALL: mv_ui_edit(u, MV_UI_ALL); break;
	case A_RELOAD: reload(); break;
	case A_GATE: gate_flip(); break;
	case A_FLIP: pic_flip(); break;
	case A_GSET: gate_ask(); break;
	case A_BIG: pic_zoom(1); break;
	case A_SMALL: pic_zoom(-1); break;
	case A_FULL: pic_zoom(0); break;
	case A_STOP:                                    /* the page shown stays: its address, its place in the history */
		if (!loading) break;
		if (D.state == DL_RUN) { dl_cancel(); dl_show(); break; }
		net_stop();
		loading = 0;
		V.off = 1;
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
	it.flags = MV_UI_WIDE; it.max = BU_URL; it.text = ""; it.hint = T(112, "http://…, gopher://… or gemini://…");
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
static int more;                        /* О59.3: a tile that came is not unpacked yet */
static uint32_t due(void)
{
	uint32_t t = u ? mv_ui_timeout(u) : MV_FOREVER, d = more ? 0 : loading || img >= 0 || V.run || V.want || checking ? 80000 : MV_FOREVER;   /* the strip runs */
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
	if (web_field() && web_key(web_field(), k)) return;
	if (k == 0x2C && P.kind == K_ERR && P.box) { box_flip(); return; }
	if (k == 0x2C && P.kind == K_HTML && P.sel >= P.d.nlink) k = 0x28;      /* a space on a box, a button */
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
		if (P.but[1]) { P.bsel = P.bsel < 2 && P.but[P.bsel + 1] ? P.bsel + 1 : 0; draw_page(); show_page(); return; }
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
	uint32_t s = P.hover >= 0 || P.hbut ? MV_CURSOR_HAND : loading && D.state != DL_RUN ? MV_CURSOR_BUSY : MV_CURSOR_ARROW;
	if (s == MV_CURSOR_BUSY && !busy_ok) s = MV_CURSOR_WAIT;
	if (s == cur_shape) return;
	cur_shape = s;
	if (mv_win_cursor(w, s) && s == MV_CURSOR_BUSY) { busy_ok = 0; cur_shape = MV_CURSOR_WAIT; mv_win_cursor(w, MV_CURSOR_WAIT); }   /* older than OS-API 99 */
}
static void hover_at(int32_t x, int32_t y)
{
	int l = link_at(x, y), b = l < 0 ? but_at(x, y) : 0;
	if (l < 0 && !b && box_at(x, y)) b = -1;       /* the hand over the box too */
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
	icons_make();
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
		if (checking) gate_look();
		if (img >= 0) img_look();
		if (img < 0 && !loading && !checking) img_next();
		more = V.run && pic_look();
		pic_next();
		if (P.kind != K_PIC && !loading && V.sid && !V.forget) pic_forget();
		int got = mv_event(&ev, due()) == 1;
		if (th_new()) { fonts(); relay(); draw_all(); }
		if (loading && N.stage == 4 && !V.run) {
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
		if (loading && D.state == DL_RUN) dl_tick();
		else if (loading || (V.run && V.want == 2)) { strip_fill(); show(0, TB_H - 3, ww, 2); }
		cursor_set();
		if (!got) {
			if (mv_ui_event(u, 0, &a) == 1 && a.id == e_scroll) scroll_to(a.value);
			continue;
		}
		if (dw && ev.win == dw) {
			if (ev.type == MV_EV_CLOSE) { if (checking) net_stop(); dlg_close(); continue; }
			if (mv_ui_event(du, &ev, &a) == 1) {
				if (a.what == MV_UI_PRESS && a.id == d_ok) dlg_ok();
				else if (a.what == MV_UI_PRESS && a.id == d_cancel) { if (checking) net_stop(); dlg_close(); }
				else if (d_gate && a.what == MV_UI_PRESS && a.id == d_check) gate_check();
				else if (d_gate && a.what == MV_UI_EDIT && d_said != GC_NONE) { if (checking) net_stop(); gate_said(GC_NONE); }
				else if (a.what == MV_UI_ENTER) dlg_ok();
			}
			continue;
		}
		if (ev.win != w) {                      /* its alert, the file dialog */
			int esc = ev.type == MV_EV_CLOSE || (ev.type == MV_EV_KEY_DOWN && ev.key == 0x29);     /* ui answers them with the last button */
			if (mv_ui_event(u, &ev, &a) == 1 && a.what == MV_UI_ANSWER) {
				if (a.id == file_id) { file_id = -1; save_done(a.value == 0); }
				else if (a.id == leave_id) { leave_id = -1; if (a.value == 1 && !esc) left_ok(); }
			}
			continue;
		}
		switch (ev.type) {
		case MV_EV_CLOSE: if (!leaving(LV_QUIT, 0)) quit = 1; break;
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
			if (k == 0x29 && V.run) { net_stop(); V.off = 1; redraw(); break; }
			if (k == 0x29 && img >= 0) { net_stop(); P.imoff = 1; break; }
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
		case MV_EV_CHAR:
			if (page_focus) { if (!(ev.mods & (MV_MOD_CTRL | MV_MOD_GUI))) web_char(ev.ch); }
			else mv_ui_event(u, &ev, &a);
			break;
		case MV_EV_MOUSE_MOVE:
			hover_at(ev.x, ev.y);
			cursor_set();
			if (mv_ui_event(u, &ev, &a) == 1 && a.id == e_scroll) scroll_to(a.value);
			break;
		case MV_EV_WHEEL:
			if ((ev.mods & MV_MOD_CTRL) && P.kind == K_PIC) { pic_zoom(ev.dy > 0 ? 1 : -1); menu_set(); break; }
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
				if (box_at(ev.x, ev.y)) { box_flip(); break; }
				if (b) { press(b); menu_set(); break; }
				int l = link_at(ev.x, ev.y);
				if (P.kind == K_PIC) { pic_do(l, ev.x - pic_x(), ev.y - TB_H + scroll); menu_set(); break; }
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
	dl_close(0);
	page_free();
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
