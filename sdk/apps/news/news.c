/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: /disk/Programs/News.mvx, «Новости» (О65, the approved sketch docs/sketches/o65-news.png): the news of the FujiNet
 * project's FujiNews server. The topics at the left, their headlines; an article opens in the headlines' place.
 * The server's answers: newscore.c (built on the PC too: tests/o65news); the network: the FujiNet layer (sdk/ext/fujinet), in a
 * task of its own. The last list of each topic is kept in the settings' folder (news-<topic>.txt) and shown without the network;
 * one younger than FRESH is not asked for again by itself. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "about.h"
#include "net.h"
#include "os/tls_types.h"
#include "fujinet-network.h"
#include "newscore.h"

#define SERVER "https://fujinet.online/8bitnews/news.php"
#define FRESH 900                       /* seconds */
#define CW 678
#define CH 464
#define SIDE 130                        /* the topics */
#define FOOT 24
#define SB 14                           /* a scroll bar */
#define ROW 44                          /* a headline */
#define TROW 24                         /* a topic */
#define STRIP 40                        /* "no connection" over the list */
#define HEAD 47                         /* the buttons over an article */
#define ANSWER 65536                    /* the longest answer taken */

static mv_catalog_t *l10n_cat;
static mv_win_t *w;
static mv_ui_t *u;
static mv_surface_t *os;                /* the window's picture: drawn here, then copied */
static mv_font_t *r11, *r12, *r13, *b13, *b15, *b18, *r16, *b16;
static int32_t ww = CW, wh = CH;
static int quit;

enum { V_LIST, V_ART, V_WAIT };
static int view;
static int topic, big;                  /* the settings */
static int side;                        /* the arrows go along the topics */
static struct nw_marks marks;
static struct nw_list L;
static int sel;
static int32_t ltop;                    /* the list's scroll, pixels */
static struct nw_art A;
static struct nw_page pg;
static int32_t atop;                    /* the article's */
static char warn[200];                  /* over the list: why the last loading failed; "": no strip */
static char dir[40];                    /* the settings' folder */
static const char *server = SERVER;     /* NEWS_SERVER (the test) */
static int64_t fixed_now;               /* NEWS_NOW: seconds since 1970 (the test's frames) */

#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_FIELD TH(0xFFFFFFFFu, TD_FIELD)
#define C_SIDE TH(0xFFEDF0F5u, TD_SIDE)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF606874u, TD_DIM)
#define C_OLD TH(0xFF80868Fu, TD_OFF)
#define C_SEP TH(0xFFC8CCD4u, TD_SEP)
#define C_ROW TH(0xFFE8EBF0u, 0xFF1C2638u)      /* between headlines */
#define C_ACC 0xFF3C5A8Cu
#define C_PALE TH(0xFFD5DEEDu, TD_SEL)          /* what is chosen, the keys elsewhere */
#define C_WARN TH(0xFFFDF3DEu, 0xFF3A3018u)
#define C_WLINE TH(0xFFE6C88Cu, 0xFF6A5828u)

static const char *topic_name(int k)
{
	switch (k) {
	case 0: return T(1, "Top stories");
	case 1: return T(2, "World");
	case 2: return T(3, "Business");
	case 3: return T(4, "Science");
	case 4: return T(5, "Technology");
	case 5: return T(6, "Health");
	case 6: return T(7, "Culture");
	case 7: return T(8, "Politics");
	default: return T(9, "Sports");
	}
}

/* ---------------------------------------------------------------- the network's task */
static struct {
	char url[256];
	char *buf;
	uint32_t n;
	int art;                        /* an article's (its row: at); else the list of the topic */
	int at;
	volatile int done;
	int code, tls;                  /* why not: NETWORK_ERROR_*, MV_TLS_*; code 0: buf */
	mv_tid_t tid;
	uint64_t t0;
} N;
static int32_t net_task(void *arg)
{
	(void)arg;
	int16_t k = 0;
	N.code = 0;
	if (network_init() != FN_ERR_OK || network_open(N.url, OPEN_MODE_READ, OPEN_TRANS_NONE) != FN_ERR_OK) N.code = fn_network_error;
	else {
		if (!(N.buf = malloc(ANSWER + 1))) N.code = NETWORK_ERROR_COULD_NOT_ALLOCATE_BUFFERS;
		else while (N.n < ANSWER && (k = network_read_nb("N:", N.buf + N.n, (uint16_t)(ANSWER - N.n > 4096 ? 4096 : ANSWER - N.n))) > 0) N.n += (uint32_t)k;
		if (k < 0) N.code = fn_network_error;
		if (N.buf) N.buf[N.n] = 0;
	}
	network_close("N:");
	N.tls = fn_malvina_tls;
	N.done = 1;
	return 0;
}
static void net_stop(void)              /* the task gone, its answer too */
{
	int32_t code;
	if (N.tid > 0) {
		fn_malvina_break(1);
		if (!N.done) mv_signal(N.tid, MV_SIG_BREAK);
		if (mv_task_wait(N.tid, &code, 30000000) != 0) mv_task_kill(N.tid);
		fn_malvina_break(0);
	}
	N.tid = 0;
	free(N.buf);
	N.buf = 0;
}
static int net_start(void)
{
	N.n = 0;
	N.done = 0;
	N.t0 = mv_time_us();
	struct mv_spawn sp = { sizeof sp, net_task, 0, 16384, MV_PRI_NORMAL, { 0 }, "news net" };
	N.tid = mv_task_spawn(&sp);
	if (N.tid > 0) return 1;
	N.tid = 0;
	return 0;
}
static const char *host(void)
{
	static char b[80];
	const char *s = strstr(server, "://");
	s = s ? s + 3 : server;
	snprintf(b, sizeof b, "%.*s", (int)strcspn(s, ":/"), s);
	return b;
}
static void net_why(char *b, size_t n)  /* why the loading failed, a line */
{
	const char *f;
	switch (N.code) {
	case NETWORK_ERROR_NETWORK_DOWN: snprintf(b, n, "%s", T(30, "There is no network: Settings, Network.")); return;
	case NETWORK_ERROR_COULD_NOT_ALLOCATE_BUFFERS: snprintf(b, n, "%s", T(31, "Not enough memory.")); return;
	case NETWORK_ERROR_SERVICE_NOT_AVAILABLE: f = T(32, "The server %s was not found."); break;
	case NETWORK_ERROR_CONNECTION_REFUSED: case NETWORK_ERROR_GENERAL_TIMEOUT: f = T(33, "The server %s did not answer."); break;
	case NETWORK_ERROR_CONNECTION_RESET: f = T(34, "The connection to %s was lost."); break;
	case NETWORK_ERROR_ACCESS_DENIED:
		switch (N.tls) {
		case 0: f = T(35, "The server %s answered with an error."); break;
		case MV_TLS_CLOCK: snprintf(b, n, "%s", T(36, "The clock is not set: the server's certificate cannot be checked.")); return;
		case MV_TLS_UNTRUSTED: case MV_TLS_NAME: case MV_TLS_EXPIRED: case MV_TLS_ROOTS: f = T(37, "The certificate of %s is not trusted."); break;
		case MV_TLS_IO: case MV_TLS_TRUNCATED: f = T(34, "The connection to %s was lost."); break;
		default: f = T(38, "No secure connection to %s.");
		}
		break;
	default: f = T(35, "The server %s answered with an error.");
	}
	snprintf(b, n, f, host());
}

/* ---------------------------------------------------------------- the files */
static int64_t now(void) { return fixed_now ? fixed_now : mv_clock(); }
static char *file_read(const char *name, int32_t max)   /* zero-ended, malloc; 0 none */
{
	char p[80];
	snprintf(p, sizeof p, "%s/%s", dir, name);
	struct mv_stat st = { .size = sizeof st };
	if (mv_stat(p, &st) < 0 || st.bytes == 0 || st.bytes > (uint32_t)max) return 0;
	int32_t fd = mv_open(p, MV_O_RDONLY, 0);
	if (fd < 0) return 0;
	char *b = malloc((size_t)st.bytes + 1);
	int32_t n = b ? mv_read(fd, b, (uint32_t)st.bytes) : -1;
	mv_close(fd);
	if (n <= 0) { free(b); return 0; }
	b[n] = 0;
	return b;
}
static int32_t file_open(const char *name)
{
	char p[80];
	mv_mkdir(dir, 0755);
	snprintf(p, sizeof p, "%s/%s", dir, name);
	return mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
}
static void cfg_read(void)
{
	struct mv_stat st = { .size = sizeof st };
	snprintf(dir, sizeof dir, "%s", mv_stat("/sd2/malvina", &st) == 0 ? "/sd2/malvina/Settings" : "/disk/System/Settings");
	char *b = file_read("news.cfg", 16384);
	for (char *s = b, *e; s && *s; s = e) {
		if ((e = strchr(s, '\n'))) *e++ = 0;
		if (!strncmp(s, "topic ", 6)) { for (int i = 0; i < NW_TOPICS; i++) if (!strcmp(s + 6, nw_topic[i])) topic = i; }
		else if (!strncmp(s, "big ", 4)) big = s[4] == '1';
		else if (!strncmp(s, "read ", 5)) for (char *q = s + 5, *z; ; q = z) {
			uint32_t v = (uint32_t)strtoul(q, &z, 10);
			if (z == q) break;
			nw_mark(&marks, v);
		}
	}
	free(b);
}
static void cfg_write(void)
{
	size_t cap = 64 + (size_t)marks.n * 11, n;
	char *b = malloc(cap);
	if (!b) return;
	n = (size_t)snprintf(b, cap, "topic %s\nbig %d\nread", nw_topic[topic], big);
	for (int i = 0; i < marks.n; i++) n += (size_t)snprintf(b + n, cap - n, " %lu", (unsigned long)marks.id[i]);
	n += (size_t)snprintf(b + n, cap - n, "\n");
	int32_t fd = file_open("news.cfg");
	if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
	free(b);
}
static const char *list_name(void)
{
	static char b[32];
	snprintf(b, sizeof b, "news-%s.txt", nw_topic[topic]);
	return b;
}
static void list_keep(const char *text, uint32_t n)
{
	char t[24];
	int32_t fd = file_open(list_name());
	if (fd < 0) return;
	mv_write(fd, t, (uint32_t)snprintf(t, sizeof t, "@%lld\n", (long long)now()));
	mv_write(fd, text, n);
	mv_close(fd);
}
static void list_kept(void)             /* the kept list of the topic into L (none: empty) */
{
	nw_list_free(&L);
	char *b = file_read(list_name(), ANSWER + 32);
	if (b && nw_list_read(&L, b) != NW_OK) nw_list_free(&L);
	sel = 0;
	ltop = 0;
}

/* ---------------------------------------------------------------- the times as texts */
static const char *day(const int d[5])  /* "26 Dec" */
{
	static char b[32];
	const char *m;
	switch (d[1]) {
	case 1: m = T(70, "Jan"); break;
	case 2: m = T(71, "Feb"); break;
	case 3: m = T(72, "Mar"); break;
	case 4: m = T(73, "Apr"); break;
	case 5: m = T(74, "May"); break;
	case 6: m = T(75, "Jun"); break;
	case 7: m = T(76, "Jul"); break;
	case 8: m = T(77, "Aug"); break;
	case 9: m = T(78, "Sep"); break;
	case 10: m = T(79, "Oct"); break;
	case 11: m = T(80, "Nov"); break;
	default: m = T(81, "Dec");
	}
	snprintf(b, sizeof b, "%d %s", d[2], m);
	return b;
}
static const char *when(int64_t t, int always)  /* a moment here: "18:52", another day's "26 Dec, 18:52" */
{
	static char b[48];
	char h[16];
	int64_t s = t + mv_tz_offset(t), n = now();
	n += mv_tz_offset(n);
	int32_t m = (int32_t)(s % 86400 / 60);
	snprintf(h, sizeof h, "%02ld:%02ld", (long)(m / 60), (long)(m % 60));
	if (!always && s / 86400 == n / 86400) snprintf(b, sizeof b, "%s", h);
	else {
		int32_t z = (int32_t)(s / 86400) + 719468, era = z / 146097, doe = z % 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
		int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
		int d[5] = { (int)(yoe + era * 400), (int)(mp < 10 ? mp + 3 : mp - 9), (int)(doy - (153 * mp + 2) / 5 + 1), 0, 0 };
		snprintf(b, sizeof b, "%s, %s", day(d), h);
	}
	return b;
}
static const char *art_when(void)       /* the source, the date: as the server tells it (it names no zone) */
{
	static char b[160];
	int d[5];
	if (!nw_date(A.date, d)) return A.source;
	snprintf(b, sizeof b, "%s · %s %d, %02d:%02d", A.source, day(d), d[0], d[3], d[4]);
	return b;
}

/* ---------------------------------------------------------------- the picture */
static void fill(int32_t x, int32_t y, int32_t rw, int32_t rh, uint32_t c)
{
	mv_rect_t r = { x, y, rw, rh };
	mv_fill(os, &r, c);
}
static void show(int32_t x, int32_t y, int32_t rw, int32_t rh)
{
	mv_surface_t *s = mv_win_surface(w);
	mv_rect_t r = { x, y, rw, rh };
	if (s) mv_copy(s, x, y, os, &r);
	mv_win_update(w, &r);
}
static int32_t mw(void) { return ww - SIDE - SB; }      /* the headlines, the text */
static int32_t top(void) { return view == V_ART ? HEAD : view == V_LIST && warn[0] ? STRIP : 0; }
static int32_t mh(void) { return wh - FOOT - top(); }
static int32_t width(void *ctx, int kind, const char *s, int32_t n)
{
	(void)ctx;
	return mv_text_width(kind == NW_TITLE ? b18 : kind == NW_HEAD ? (big ? b16 : b13) : big ? r16 : r13, s, n);
}
static int32_t head_width(void *ctx, int kind, const char *s, int32_t n) { (void)kind; return mv_text_width(ctx, s, n); }

static void draw_side(void)
{
	fill(0, 0, SIDE - 1, wh - FOOT, C_SIDE);
	fill(SIDE - 1, 0, 1, wh - FOOT, C_SEP);
	for (int k = 0; k < NW_TOPICS; k++) {
		int32_t y = 8 + k * TROW;
		if (k == topic) fill(4, y, SIDE - 9, TROW - 2, C_ACC);
		mv_text(os, k == topic ? b13 : r13, 14, y + 16, topic_name(k), -1, k == topic ? 0xFFFFFFFFu : C_TXT);
		if (k == topic && side) { mv_rect_t r = { 6, y + 2, SIDE - 13, TROW - 6 }; mv_frame(os, &r, 0xFFB8C8E4u); }
	}
}
static void draw_foot(void)
{
	char a[160] = "", b[160] = "";
	fill(0, wh - FOOT, ww, FOOT, C_PAGE);
	fill(0, wh - FOOT, ww, 1, C_SEP);
	if (view == V_WAIT) {
		const char *f = fn_malvina_stage == FN_NAME ? T(40, "Looking for %s…") : fn_malvina_stage == FN_TLS ? T(41, "A secure connection to %s…")
		              : fn_malvina_stage == FN_ANSWER ? T(42, "%s answers…") : T(43, "Connecting to %s…");
		snprintf(a, sizeof a, fixed_now ? T(43, "Connecting to %s…") : f, host());
		snprintf(b, sizeof b, T(44, "%d s"), fixed_now ? 9 : (int)((mv_time_us() - N.t0) / 1000000));
	} else if (view == V_ART) {
		snprintf(a, sizeof a, "%s", art_when());
		snprintf(b, sizeof b, T(45, "%d of %d    Esc — the list    ← → — the next ones"), sel + 1, L.n);
	} else {
		if (warn[0] && L.n) snprintf(a, sizeof a, T(46, "The list of %s is shown"), when(L.got, 1));
		else if (L.n) snprintf(a, sizeof a, T(47, "Updated: %s"), when(L.got, 0));
		snprintf(b, sizeof b, "%s", warn[0] || !L.n ? T(48, "F5 — again") : side ? T(49, "↑ ↓ — a topic    Tab — the headlines") : T(50, "Enter — read    F5 — update    Tab — topics"));
	}
	mv_text(os, r11, 8, wh - 8, a, -1, C_DIM);
	int32_t bw = mv_text_width(r11, b, -1);
	if (8 + mv_text_width(r11, a, -1) + 12 + bw < ww) mv_text(os, r11, ww - 8 - bw, wh - 8, b, -1, C_DIM);
}
static void draw_row(int k)
{
	int32_t x = SIDE, y = top() + k * ROW - ltop, rw = mw();
	const struct nw_item *i = &L.it[k];
	int on = k == sel, old = nw_marked(&marks, i->id), d[5];
	uint32_t c = on && !side ? 0xFFFFFFFFu : old ? C_OLD : C_TXT, dim = on && !side ? 0xFFFFFFFFu : C_DIM;
	char t[16];
	if (y >= wh - FOOT || y + ROW <= top()) return;
	if (on) fill(x, y, rw, ROW, side ? C_PALE : C_ACC);
	if (nw_date(i->date, d)) {
		snprintf(t, sizeof t, "%02d:%02d", d[3], d[4]);
		mv_text(os, r11, x + 10, y + 17, day(d), -1, dim);
		mv_text(os, r11, x + 10, y + 33, t, -1, dim);
	}
	mv_font_t *f = old ? r13 : b13;
	struct nw_row r[2];
	int n = nw_wrap(i->title, rw - 72, head_width, f, 0, r, 2);
	for (int j = 0; j < n; j++) {
		int32_t ty = y + (n == 1 ? 27 : 18 + 17 * j), m = j ? mv_text_fit(f, r[j].s, r[j].n, rw - 72) : r[j].n;
		if (m < r[j].n) {               /* cut, with the dots */
			m = mv_text_fit(f, r[j].s, r[j].n, rw - 72 - mv_text_width(f, "…", -1));
			mv_text(os, f, x + 62 + mv_text(os, f, x + 62, ty, r[j].s, m, c), ty, "…", -1, c);
		} else mv_text(os, f, x + 62, ty, r[j].s, m, c);
	}
	fill(x, y + ROW - 1, rw, 1, C_ROW);
}
static void middle(mv_font_t *f, int32_t y, const char *s, uint32_t c)
{
	mv_text(os, f, SIDE + (ww - SIDE - mv_text_width(f, s, -1)) / 2, y, s, -1, c);
}
static void draw_bar(void)              /* the waiting: a piece runs */
{
	int32_t x = SIDE + (ww - SIDE) / 2 - 130, y = 180, at = fixed_now ? 90 : (int32_t)((mv_time_us() - N.t0) / 8000 % 330) - 70;
	int32_t a = at < 0 ? 0 : at, b = at + 70 > 260 ? 260 : at + 70;
	fill(x, y, 260, 10, C_ROW);
	if (b > a) fill(x + a, y, b - a, 10, C_ACC);
}
static int by_esp8266(void)             /* the TLS is made here, not by the ESP32 */
{
	struct mv_net_status s = { .size = sizeof s };
	return mv_net_status(&s) == 0 && !(s.joined >> MV_NET_ESP32 & 1) && (s.joined >> MV_NET_ESP8266 & 1);
}
static void draw_main(void)             /* without the buttons' places */
{
	mv_rect_t r = { SIDE, top(), view == V_WAIT ? ww - SIDE : mw(), mh() };
	mv_clip(os, &r);
	mv_fill(os, &r, C_FIELD);
	if (view == V_LIST) {
		for (int k = ltop / ROW; k < L.n && k * ROW - ltop < r.h; k++) draw_row(k);
		if (!L.n) middle(r13, top() + 60, T(51, "No headlines here yet"), C_DIM);
	} else if (view == V_ART) {
		for (int k = 0; k < pg.n; k++) {
			const struct nw_line *l = &pg.l[k];
			int32_t x = SIDE + 14, y = HEAD + l->y - atop;
			if (y < HEAD - 8 || y > wh - FOOT + 26) continue;
			if (l->kind == NW_FROM) { mv_text(os, r11, x, y, art_when(), -1, C_DIM); continue; }
			mv_font_t *f = l->kind == NW_TITLE ? b18 : l->kind == NW_HEAD ? (big ? b16 : b13) : big ? r16 : r13;
			if (l->kind == NW_BULLET) { if (l->first) mv_text(os, f, x + 2, y, "•", -1, C_TXT); x += 14; }
			mv_text(os, f, x, y, l->s, l->n, C_TXT);
		}
		if (!A.n) mv_text(os, r13, SIDE + 14, HEAD + pg.h + 10, T(52, "The server gives no text for this one."), -1, C_DIM);
	} else {
		char t[80];
		snprintf(t, sizeof t, N.art ? "%s" : T(53, "Loading “%s”…"), N.art ? T(54, "Loading the article…") : topic_name(topic));
		middle(b15, 160, t, C_TXT);
		draw_bar();
		if (by_esp8266()) {
			middle(r12, 216, T(55, "The first connection by the ESP8266 takes about half a minute,"), C_DIM);
			middle(r12, 233, T(56, "the next ones are quicker."), C_DIM);
		}
	}
	mv_clip(os, 0);
}
static void draw_top(void)              /* over the headlines, over the article */
{
	if (view == V_LIST && warn[0]) {
		fill(SIDE, 0, ww - SIDE, STRIP, C_WARN);
		fill(SIDE, STRIP - 1, ww - SIDE, 1, C_WLINE);
		mv_text(os, r13, SIDE + 12, 25, warn, mv_text_fit(r13, warn, -1, ww - SIDE - 150), C_TXT);
	} else if (view == V_ART) {
		fill(SIDE, 0, ww - SIDE, HEAD, C_FIELD);
		fill(SIDE, HEAD - 1, ww - SIDE, 1, C_ROW);
	}
}
static void bar_ends(void)              /* ui wipes a little round the scroll bar: the lines over and under it again */
{
	if (view == V_WAIT) return;
	show(ww - SB - 4, wh - FOOT, SB + 4, 4);
	if (top()) show(ww - SB - 4, top() - 4, SB + 4, 4);
}
static void draw_all(void)
{
	if (!os) return;
	fill(0, 0, ww, wh, C_FIELD);
	draw_side();
	draw_top();
	draw_main();
	draw_foot();
	mv_surface_t *s = mv_win_surface(w);
	if (s) mv_copy(s, 0, 0, os, 0);
	mv_ui_draw(u);
	bar_ends();
	if (view != V_WAIT) show(SIDE, top(), mw(), mh());
	mv_win_update(w, 0);
}

/* ---------------------------------------------------------------- the elements: anew for each view */
enum { A_SAVE = 1, A_QUIT, A_COPY, A_AGAIN, A_BACK, A_BIG, A_KEYS, A_ABOUT };
static int32_t e_scroll, e_back, e_prev, e_next, e_cancel, e_again, d_save;
static int32_t whole(void) { return view == V_ART ? pg.h : L.n * ROW; }
static int32_t *scroll(void) { return view == V_ART ? &atop : &ltop; }
static void clamp(void)
{
	int32_t *s = scroll(), max = whole() - mh();
	if (*s > max) *s = max;
	if (*s < 0) *s = 0;
}
static void menu_set(void)
{
	static struct mv_menu_item m[16];
	int n = 0, art = view == V_ART ? 0 : MV_MENU_OFF;
	#define ITEM(t_, id_, fl_, lv_, key_, mods_) m[n++] = (struct mv_menu_item){ t_, id_, (uint16_t)(fl_), lv_, 0, key_, mods_, 0, 0 }
	ITEM(T(20, "File"), 90, 0, 0, 0, 0);
	ITEM(T(21, "Save the article…"), A_SAVE, art, 1, 0x16, MV_MOD_CTRL);
	ITEM("", 91, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(22, "Close"), A_QUIT, 0, 1, 0x14, MV_MOD_CTRL);
	ITEM(T(23, "Edit"), 92, 0, 0, 0, 0);
	ITEM(T(24, "Copy the article"), A_COPY, art, 1, 0x06, MV_MOD_CTRL);
	ITEM(T(25, "View"), 93, 0, 0, 0, 0);
	ITEM(T(26, "Update the list"), A_AGAIN, view == V_LIST ? 0 : MV_MENU_OFF, 1, 0x3E, 0);
	ITEM(T(27, "To the list"), A_BACK, art, 1, 0, 0);
	ITEM("", 94, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(28, "Large type"), A_BIG, big ? MV_MENU_CHECKED : 0, 1, 0, 0);
	ITEM(T(29, "Help"), 95, 0, 0, 0, 0);
	ITEM(T(60, "Keys"), A_KEYS, 0, 1, 0x3A, 0);
	ITEM(T(61, "About"), A_ABOUT, 0, 1, 0, 0);
	#undef ITEM
	mv_win_menu(w, m, (uint32_t)n);
}
static void page(void)                  /* the view as it is now: its elements, its picture */
{
	struct mv_ui_item it = { .size = sizeof it };
	char b[100];
	if (u) mv_ui_free(u);
	e_scroll = e_back = e_prev = e_next = e_cancel = e_again = d_save = 0;
	if (!(u = mv_ui_new(w))) { quit = 1; return; }
	clamp();
	it.kind = MV_UI_OWN; it.w = (int16_t)ww; it.h = (int16_t)wh;
	mv_ui_add(u, &it);
	it.kind = MV_UI_BUTTON;
	it.h = 26;
	if (view == V_ART) {
		it.x = SIDE + 12; it.y = 10; it.w = 100; it.value = MV_UI_MARK_LEFT; it.text = T(57, "To the list");
		e_back = mv_ui_add(u, &it);
		it.text = ""; it.w = 34; it.x = (int16_t)(ww - 26 - 74); it.flags = sel > 0 ? 0 : MV_UI_OFF;
		e_prev = mv_ui_add(u, &it);
		it.x = (int16_t)(ww - 26 - 34); it.value = MV_UI_MARK_RIGHT; it.flags = sel + 1 < L.n ? 0 : MV_UI_OFF;
		e_next = mv_ui_add(u, &it);
	} else if (view == V_WAIT) {
		it.x = (int16_t)(SIDE + (ww - SIDE) / 2 - 50); it.y = 254; it.w = 100; it.text = T(58, "Cancel");
		e_cancel = mv_ui_add(u, &it);
	} else if (warn[0]) {
		it.x = (int16_t)(ww - 126); it.y = 7; it.w = 112; it.text = T(59, "Again");
		e_again = mv_ui_add(u, &it);
	}
	if (view != V_WAIT) {
		int32_t max = whole() - mh();
		it.kind = MV_UI_SCROLL; it.x = (int16_t)(ww - SB); it.y = (int16_t)top(); it.w = SB; it.h = (int16_t)mh(); it.text = 0;
		it.max = max > 0 ? max : 0; it.page_size = mh(); it.value = *scroll(); it.flags = max > 0 ? 0 : MV_UI_OFF;
		e_scroll = mv_ui_add(u, &it);
	}
	mv_ui_focus(u, 0);
	menu_set();
	snprintf(b, sizeof b, "%s — %s", T(0, "News"), topic_name(topic));
	mv_win_title(w, b);
	draw_all();
}
static void scrolled(void)              /* the list or the article at another place */
{
	clamp();
	mv_ui_set(u, e_scroll, *scroll());
	bar_ends();
	draw_main();
	show(SIDE, top(), mw(), mh());
}
static void lay(void)
{
	struct nw_look k = { mw() - 28, 24, big ? 22 : 18, 14, width, 0 };
	nw_page_free(&pg);
	if (nw_lay(&pg, &A, &k) != NW_OK) nw_page_free(&pg);
}

/* ---------------------------------------------------------------- what the user does */
static void to_list(void)
{
	view = V_LIST;
	if (sel * ROW < ltop) ltop = sel * ROW;
	else if ((sel + 1) * ROW > ltop + mh()) ltop = (sel + 1) * ROW - mh();
	nw_page_free(&pg);
	nw_art_free(&A);
	page();
}
static void load(int art)               /* the list of the topic, the article of the row sel */
{
	net_stop();
	N.art = art;
	N.at = sel;
	warn[0] = 0;
	if (art) snprintf(N.url, sizeof N.url, "N:%s?t=lf&ps=9000x300&p=1&a=%lu", server, (unsigned long)L.it[sel].id);
	else snprintf(N.url, sizeof N.url, "N:%s?t=lf&l=60&p=1&c=%s", server, nw_topic[topic]);
	view = V_WAIT;
	if (!net_start()) { snprintf(warn, sizeof warn, "%s", T(31, "Not enough memory.")); to_list(); return; }
	page();
}
static void topic_open(int k)
{
	net_stop();
	topic = k;
	warn[0] = 0;
	list_kept();
	cfg_write();
	int64_t age = now() - L.got;
	if (L.n && age >= 0 && age < FRESH) to_list();
	else load(0);
}
static void loaded(void)                /* the task is done */
{
	int r;
	char *b = N.buf;
	uint32_t n = N.n;
	if (N.code) {
		net_why(warn, sizeof warn);
		net_stop();
		to_list();
		return;
	}
	N.buf = 0;
	net_stop();
	if (N.art) {
		nw_art_free(&A);
		r = nw_art_read(&A, b);
		if (r == NW_OK) {
			nw_mark(&marks, L.it[sel].id);
			cfg_write();
			view = V_ART;
			atop = 0;
			lay();
			page();
			return;
		}
	} else {
		struct nw_list l;
		char *copy = malloc(n + 1);     /* read in its place: kept before */
		if (copy) memcpy(copy, b, n + 1);
		r = nw_list_read(&l, b);
		if (r == NW_OK && l.n) {
			if (copy) list_keep(copy, n);
			nw_list_free(&L);
			L = l;
			L.got = now();
			sel = 0;
			ltop = 0;
		} else nw_list_free(&l);
		free(copy);
	}
	if (r != NW_OK) snprintf(warn, sizeof warn, T(35, "The server %s answered with an error."), host());
	to_list();
}
static void neighbour(int d)
{
	if (sel + d < 0 || sel + d >= L.n) return;
	sel += d;
	load(1);
}
static char *art_text(int *n)           /* malloc; 0 */
{
	*n = nw_art_text(&A, 0, 0);
	char *b = malloc((size_t)*n + 1);
	if (b) nw_art_text(&A, b, *n + 1);
	return b;
}
static void copy(void)
{
	int n;
	char *b = art_text(&n);
	if (b) mv_clip_put("text/plain;charset=utf-8", b, (uint32_t)(n > 65536 ? 65536 : n));
	free(b);
}
static void save_ask(void)
{
	char t[48], p[80];
	nw_name(A.title, t, sizeof t);
	snprintf(p, sizeof p, "/disk/Documents/%s.txt", t);
	struct mv_ui_file f = { sizeof f, MV_UI_FILE_SAVE, 0, p, T(62, "Text\ttxt") };
	int32_t d = mv_ui_file(u, &f);
	if (d > 0) d_save = d;
}
static void save_to(const char *p)
{
	static const char *const ok[] = { "OK" };
	int n = 0;
	char *b = art_text(&n);
	int32_t fd = b ? mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644) : -1;
	int good = fd >= 0 && mv_write(fd, b, (uint32_t)n) == n;
	if (fd >= 0 && mv_close(fd) < 0) good = 0;
	free(b);
	if (!good) mv_ui_alert(u, T(0, "News"), T(63, "The article was not saved"), ok, 1);
}
static void act(uint32_t id)
{
	static const char *const ok[] = { "OK" };
	switch (id) {
	case A_SAVE: if (view == V_ART) save_ask(); break;
	case A_QUIT: quit = 1; break;
	case A_COPY: if (view == V_ART) copy(); break;
	case A_AGAIN: if (view == V_LIST) load(0); break;
	case A_BACK: if (view == V_ART) to_list(); break;
	case A_BIG:
		big = !big;
		cfg_write();
		if (view == V_ART) { lay(); page(); } else menu_set();
		break;
	case A_KEYS:
		mv_ui_alert(u, T(60, "Keys"), T(64, "↑ ↓ PgUp PgDn Home End: the headlines, the text. Enter: read. Esc: back to the list; stops the loading. ← →: the article before, after. Tab: to the topics and back. F5: the list again. Ctrl+S: save the article, Ctrl+C: copy it."), ok, 1);
		break;
	case A_ABOUT: {
		const char *const what[] = { T(65, "The news from the FujiNews server"), T(66, "of the FujiNet project, in English"), 0 };
		const char *const more[] = { T(67, "The texts belong to their publishers"), 0 };
		mv_about_show(&(struct mv_about){ .title = T(61, "About"), .name = T(0, "News"), .version = T(68, "Version %s"), .what = what, .more = more });
		break;
	}
	}
}
static void cancel(void)
{
	net_stop();
	to_list();
}
static void choose(int k)               /* the headline k chosen, seen */
{
	if (!L.n) return;
	sel = k < 0 ? 0 : k >= L.n ? L.n - 1 : k;
	if (sel * ROW < ltop) ltop = sel * ROW;
	if ((sel + 1) * ROW > ltop + mh()) ltop = (sel + 1) * ROW - mh();
	scrolled();
}
static void side_set(int on)
{
	side = on;
	draw_side();
	draw_main();
	draw_foot();
	show(0, 0, SIDE, wh);
	if (view != V_WAIT) show(SIDE, top(), mw(), mh());
	show(0, wh - FOOT, ww, FOOT);
}
static void key(uint32_t k, uint32_t m)
{
	int32_t *s = scroll(), step = mh() - 30;
	if (m & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) return;
	if (view == V_WAIT) { if (k == 0x29) { cancel(); return; } if (!side) return; }
	if (view != V_ART && k == 0x2B) { side_set(!side); return; }
	if (view != V_ART && side) switch (k) {
		case 0x51: if (topic + 1 < NW_TOPICS) topic_open(topic + 1); return;
		case 0x52: if (topic > 0) topic_open(topic - 1); return;
		case 0x28: case 0x4F: case 0x29: side_set(0); return;
		default: return;
	}
	if (view == V_LIST) switch (k) {
		case 0x51: choose(sel + 1); break;
		case 0x52: choose(sel - 1); break;
		case 0x4E: choose(sel + (int)(mh() / ROW)); break;
		case 0x4B: choose(sel - (int)(mh() / ROW)); break;
		case 0x4A: choose(0); break;
		case 0x4D: choose(L.n - 1); break;
		case 0x50: side_set(1); break;
		case 0x28: case 0x58: if (L.n) load(1); break;
	} else switch (k) {
		case 0x51: *s += 36; scrolled(); break;
		case 0x52: *s -= 36; scrolled(); break;
		case 0x2C: case 0x4E: *s += step; scrolled(); break;
		case 0x4B: *s -= step; scrolled(); break;
		case 0x4A: *s = 0; scrolled(); break;
		case 0x4D: *s = whole(); scrolled(); break;
		case 0x4F: neighbour(1); break;
		case 0x50: neighbour(-1); break;
		case 0x29: case 0x2A: to_list(); break;
	}
}
static int topic_at(int32_t x, int32_t y) { return x < SIDE && y >= 8 && y < 8 + NW_TOPICS * TROW ? (y - 8) / TROW : -1; }
static int row_at(int32_t x, int32_t y)
{
	int k = view == V_LIST && x >= SIDE && x < SIDE + mw() && y >= top() && y < wh - FOOT ? (int)((y - top() + ltop) / ROW) : -1;
	return k < L.n ? k : -1;
}
static void action(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_ANSWER) {
		char p[260];
		if (a->id != d_save) return;
		d_save = 0;
		if (a->value == 0 && mv_ui_file_path(u, p, sizeof p) > 0) save_to(p);
	} else if (a->id == e_scroll && a->what == MV_UI_CHANGE) { *scroll() = a->value; scrolled(); }
	else if (a->what != MV_UI_PRESS) return;
	else if (a->id == e_back) to_list();
	else if (a->id == e_prev) neighbour(-1);
	else if (a->id == e_next) neighbour(1);
	else if (a->id == e_cancel) cancel();
	else if (a->id == e_again) load(N.art);
}
static void event(const struct mv_event *e)     /* the window's own */
{
	struct mv_ui_act a = { .size = sizeof a };
	static uint32_t shape;
	switch (e->type) {
	case MV_EV_CLOSE: quit = 1; return;
	case MV_EV_MENU: act(e->key); return;
	case MV_EV_RESIZE:
		ww = e->w;
		wh = e->h;
		mv_surface_free(os);
		if (!(os = mv_surface_new((uint32_t)ww, (uint32_t)wh, MV_FMT_RGB565, 0))) { quit = 1; return; }
		if (view == V_ART) lay();
		page();
		return;
	case MV_EV_KEY_DOWN: key(e->key, e->mods); return;
	case MV_EV_WHEEL: if (view != V_WAIT) { *scroll() += e->dy > 0 ? -ROW : ROW; scrolled(); } return;
	case MV_EV_MOUSE_MOVE: {
		uint32_t c = topic_at(e->x, e->y) >= 0 || row_at(e->x, e->y) >= 0 ? MV_CURSOR_HAND : MV_CURSOR_ARROW;
		if (c != shape) mv_win_cursor(w, shape = c);
		break;
	}
	case MV_EV_BUTTON_DOWN:
		if (e->button != 1) break;
		if (topic_at(e->x, e->y) >= 0) { side = 0; topic_open(topic_at(e->x, e->y)); return; }
		if (row_at(e->x, e->y) >= 0) { side = 0; sel = row_at(e->x, e->y); load(1); return; }
	}
	if (mv_ui_event(u, e, &a) == 1) action(&a);
}
static void fonts(void)
{
	th_font(&r11, 0, 11, 0);
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b15, 0, 16, MV_FONT_BOLD);
	th_font(&r16, 0, 16, 0);
	th_font(&b16, 0, 16, MV_FONT_BOLD);
	th_font(&b18, 0, 18, MV_FONT_BOLD);
}
int main(void)
{
	l10n_cat = mv_cat_open("news");
	if (mv_getenv("NEWS_SERVER")) server = mv_getenv("NEWS_SERVER");
	if (mv_getenv("NEWS_NOW")) fixed_now = strtoll(mv_getenv("NEWS_NOW"), 0, 10);
	cfg_read();
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "News"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 520, 330 };
	if (!(os = mv_surface_new(CW, CH, MV_FMT_RGB565, 0)) || !(w = mv_win_open(&n))) return 1;
	topic_open(topic);
	struct mv_event ev = { .size = sizeof ev };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		uint32_t t = mv_ui_timeout(u);
		if (N.tid > 0 && t > 200000) t = 200000;
		int got = mv_event(&ev, t) == 1;
		if (th_new()) { fonts(); if (view == V_ART) lay(); draw_all(); }
		if (N.tid > 0) {
			if (N.done) loaded();
			else if (view == V_WAIT && !fixed_now) {
				static uint32_t said;           /* the handshake needs the CPU: the line only when it is another one */
				uint32_t k = (uint32_t)((mv_time_us() - N.t0) / 1000000) << 3 | (uint32_t)fn_malvina_stage;
				draw_bar();
				show(SIDE + (ww - SIDE) / 2 - 130, 180, 260, 10);
				if (k != said) { said = k; draw_foot(); show(0, wh - FOOT, ww, FOOT); }
			}
		}
		if (!got) { if (mv_ui_event(u, 0, &a) == 1) action(&a); }
		else if (ev.win == w) event(&ev);
		else if (mv_ui_event(u, &ev, &a) == 1) action(&a);
	}
	net_stop();
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
