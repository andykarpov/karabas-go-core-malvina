/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: /disk/Programs/Telega.mvx, «Телега» (О72, the approved sketch docs/sketches/o72-telegram.png): the chats of Telegram through
 * the gateway (tools/gate) on a computer of the home network: an unofficial client. At the left the chats, at the right the talk. What the
 * gateway says is kept by telegacore.c (built on the PC too: tests/o72telega).
 * One question at a time, asked by a task of its own through the FujiNet layer (http; the ZiFi32 has one fetch for the whole system): what
 * is typed goes first, then the chat opened, then what is new. A message carries a number of its own (nonce): asked again, it is sent once.
 * telega.cfg: the gateway, the key it gave for the code, the chat shown last. The texts: English, the catalog "telega". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "about.h"
#include "fujinet-network.h"
#include "telegacore.h"

static mv_catalog_t *l10n_cat;

#define CW 766                          /* the content (the sketch's window 768 x 516) */
#define CH 490
#define SIDE_W 214
#define FOOT 24                         /* the status line */
#define ROW 44
#define LIST_Y 40
#define HEAD 40
#define LINE_W 44                       /* the field's strip */
#define BAR 36                          /* what is answered, over it */
#define WHITE 0xFFFFFFFFu
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_SIDE TH(0xFFE8EBF0u, TD_SIDE)
#define C_SEP TH(0xFFD2D6DCu, TD_SEP)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_PAPER TH(0xFFE9EDF3u, 0xFF161D2Bu)
#define C_THEIR TH(0xFFFFFFFFu, TD_PAGE)
#define C_THEIR_L TH(0xFFD6DAE0u, TD_SEP)
#define C_MINE TH(0xFFD6E6FAu, 0xFF2B4266u)
#define C_MINE_L TH(0xFFBED0E8u, 0xFF3E5A88u)
#define C_TICK TH(0xFF346EBEu, 0xFF78B0F4u)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF606874u, TD_DIM)
#define C_OFF TH(0xFF868E9Au, TD_DIM)
#define C_GOOD TH(0xFF288250u, 0xFF6CC88Au)
#define C_WARN TH(0xFFB47814u, 0xFFE6B45Au)
#define C_BAD TH(0xFFB4342Cu, 0xFFF08078u)
#define C_ACC 0xFF384E88u
#define C_BADGE 0xFFD65A28u
#define C_QUIET 0xFF868E9Au             /* the badge of a chat without a sound */
static const uint32_t TINT[6] = { 0xFFC45C46u, 0xFF408260u, 0xFF466CB0u, 0xFFA06828u, 0xFF8054A0u, 0xFF32828Cu };
static const uint32_t TINT_D[6] = { 0xFFF0907Cu, 0xFF74C49Au, 0xFF88ACF0u, 0xFFDCA45Cu, 0xFFC096E0u, 0xFF6CC4D0u };

static mv_win_t *w;
static mv_ui_t *u;
static mv_surface_t *os;                /* the window's picture: drawn here, then copied */
static mv_font_t *r11, *b11, *r12, *b12, *r13, *b13, *b14, *b15;
static int32_t ww = CW, wh = CH;
static int quit, seen = 1, focused = 1;
static struct tl M;
static char gate[90], key[40], last[TL_ID];     /* telega.cfg */
static int pairing;                     /* the page «Подключите шлюз» */
static char pair_note[200];
static int pair_run;                    /* the code: 1 to be asked, 2 being asked */
static char pair_url[200];
static char typed_gate[90], typed_code[20];
static char draft[TL_TEXT + 1], find[80];
static uint32_t reply;                  /* the message answered */
static int32_t scroll;                  /* the talk: pixels up from its end */
static int32_t top;                     /* the list: its first row */
static int need_last, need_info, need_old, to_new;
static uint32_t new_from;               /* «новые сообщения» stands before it */
static uint32_t read_id;                /* told as read */
static char talk_note[160];             /* why the talk is not here */
static char ikind;                      /* who it is: of the chat shown */
static uint32_t inum, info_at;
static int32_t e_find, e_field, e_send, e_gate, e_code, e_pair, e_back, a_quit;

static uint32_t ms(void) { return (uint32_t)(mv_time_us() / 1000); }
static uint32_t now_at;                 /* ms() of M.now */
static uint32_t now(void) { return M.now ? M.now + (ms() - now_at) / 1000 : 0; }

/* what is typed and not told by the gateway yet */
#define OUTS 8
struct out { char chat[TL_ID], nonce[17]; uint32_t reply, time, id; char *text; int part, fails, bad; uint32_t wait;    /* bad: TL_E_..., why it did not go; id: it went */
	char *path, info[TL_NAME + 16]; uint32_t size; int tried, absent; };       /* a file: "SIZE NAME"; tried: a POST began; absent: the gateway has not got it, it said */
#define E_DISK 100                      /* bad: the file cannot be read */
#define E_ESP 101                       /* bad: no ESP8266 */
#define MOST_UP (50u << 20)             /* the gateway takes no more */
static struct out outs[OUTS];
static int nouts;
static char asked_nonce[17];            /* of the message asked now */

/* the pictures of the talk: the last ones drawn; a file taken to SD2 */
#define PICS 12
#define PIC_W 200
#define PIC_H 160
enum { P_WANT, P_OK, P_BAD };
static struct pic { char chat[TL_ID]; uint32_t id, used; int state, tries; mv_surface_t *s; } pics[PICS];
static uint32_t drawn = 1;              /* + 1 at every drawing of the talk */
#define DOWNS 24
#define SAVE "/sd2/Downloads"
#define PART "/sd2/Downloads/telega.part"
#define OPENED "/ram/telega"
enum { D_NONE, D_WANT, D_OK, D_BAD };
static struct down { char chat[TL_ID], path[sizeof SAVE + TL_NAME + 8]; uint32_t id; int state, why; } downs[DOWNS];
static int ndowns;
static char big_chat[TL_ID];            /* the photo to be opened in the Viewer */
static uint32_t big_id, opened[16];
static int nopened;
static char said[200];                  /* at the bottom for a while */
static uint32_t said_at;
static int32_t e_plus, a_file;

/* ---------------------------------------------------------------- telega.cfg */
static char dir[40], cfg[60];
static char *slurp(const char *p, char *b, uint32_t n)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), k = fd < 0 ? fd : mv_read(fd, b, n - 1);
	if (fd >= 0) mv_close(fd);
	b[k > 0 ? k : 0] = 0;
	return b;
}
static void cfg_word(const char *b, const char *name, char *o, size_t n)        /* the line "name VALUE" */
{
	size_t l = strlen(name);
	for (const char *p = b; p && *p; p = (p = strchr(p, '\n')) ? p + 1 : 0)
		if (!strncmp(p, name, l) && p[l] == ' ') { snprintf(o, n, "%.*s", (int)strcspn(p + l + 1, "\r\n"), p + l + 1); return; }
}
static void cfg_read(void)
{
	static char b[4096];
	char a[90] = "", p[70];
	struct mv_stat st = { .size = sizeof st };
	snprintf(dir, sizeof dir, "%s", mv_stat("/sd2/malvina", &st) == 0 ? "/sd2/malvina/Settings" : "/disk/System/Settings");
	snprintf(cfg, sizeof cfg, "%s/telega.cfg", dir);
	slurp(cfg, b, sizeof b);
	cfg_word(b, "gateway", a, sizeof a);
	if (a[0] && tl_gate(a, gate, sizeof gate)) gate[0] = 0;
	cfg_word(b, "key", key, sizeof key);
	if (strspn(key, "0123456789abcdef") != strlen(key) || !gate[0]) key[0] = 0;
	cfg_word(b, "chat", last, sizeof last);
	if (!gate[0]) {                         /* the one of «Норка» */
		snprintf(p, sizeof p, "%s/burrow.cfg", dir);
		slurp(p, b, sizeof b);
		a[0] = 0;
		cfg_word(b, "gateway", a, sizeof a);
		if (a[0] && tl_gate(a, gate, sizeof gate)) gate[0] = 0;
	}
	pairing = !key[0];
}
static void cfg_write(void)
{
	static char b[400];
	int n = snprintf(b, sizeof b, "# «Телега»: the gateway on the computer, the key it gave for the code (as a password: it opens the chats), the chat shown last\ngateway %s\nkey %s\nchat %s\n", gate, key, M.cur[0] ? M.cur : last);
	mv_mkdir(dir, 0755);
	int32_t fd = mv_open(cfg, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0600);
	if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
}

/* ---------------------------------------------------------------- the network's task */
enum { Q_NONE, Q_PAIR, Q_SINCE, Q_LAST, Q_OLDER, Q_INFO, Q_READ, Q_SEND, Q_UP, Q_PIC, Q_BIG, Q_FILE };
#define ANSWER 24000
static struct {
	char url[1100];                 /* "N:http://..." */
	char b[ANSWER + 1];
	uint32_t n;
	int code;                       /* 0 or NETWORK_ERROR_* */
	volatile int go, done, stop, ended;
	volatile uint32_t mask;
	mv_tid_t tid;
	int kind;                       /* of the question asked now, Q_NONE: none */
	char chat[TL_ID];
	uint32_t id;                    /* of the message asked about */
	char sink[40];                  /* the data goes to this file, "": there is none */
	int data, disk;                 /* it came whole; MV_E* of the card */
	volatile uint32_t got, size;
	mv_surface_t *pic;              /* Q_PIC: read from the sink */
	char path[300];                 /* Q_UP: the file */
	int cut;                        /* given up by net_cut */
} N;
static int32_t up_fd = -1;
static int32_t up_more(char *b, uint32_t n)
{
	int32_t k = mv_read(up_fd, b, n);
	if (k <= 0) { N.disk = k ? k : MV_EIO; return -1; }     /* shorter than it was */
	N.got += (uint32_t)k;
	return k;
}
static void sink(uint32_t at)           /* what follows the line "TG data N": into the file */
{
	int16_t k = 0;
	int32_t fd = mv_open(N.sink, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644), r = fd;
	uint32_t n = N.n - at;
	memmove(N.b, N.b + at, n);
	while (r >= 0) {
		if (n) {
			if ((r = mv_write(fd, N.b, n)) != (int32_t)n) { if (r >= 0) r = MV_ENOSPC; break; }
			N.got += n;
		}
		if (N.got >= N.size || (k = network_read_nb("N:", N.b, 8192)) <= 0) break;
		n = (uint32_t)k;
	}
	if (fd >= 0) { int32_t c = mv_close(fd); if (r >= 0 && c < 0) r = c; }
	if (r < 0) N.disk = r;
	else if (N.got != N.size) N.code = k < 0 && fn_network_error ? fn_network_error : NETWORK_ERROR_CONNECTION_RESET;
	else N.data = 1;
	if (N.data && N.kind == Q_PIC) {
		struct mv_image_load how = { sizeof how, N.sink, MV_FMT_RGB565, PIC_W, PIC_H, 0, 0 };
		N.pic = mv_image_load_ex(&how);
	}
	if ((!N.data || N.kind == Q_PIC) && fd >= 0) mv_unlink(N.sink);
	N.n = 0;
}
static int32_t net_task(void *arg)
{
	(void)arg;
	int32_t bit = mv_signal_alloc();
	N.mask = bit >= 0 ? 1u << bit : 0;
	while (!N.stop) {
		if (!N.go) { mv_wait(N.mask, bit >= 0 ? 500000 : 20000); continue; }
		int16_t k = 0;
		N.go = N.code = 0;
		mv_signal_check(MV_SIG_BREAK);          /* of the one before */
		N.n = N.got = N.size = 0;
		N.data = N.disk = 0;
		int up = N.kind == Q_UP;
		if (up) {
			struct mv_stat st = { .size = sizeof st };
			up_fd = mv_stat(N.path, &st) ? -1 : mv_open(N.path, MV_O_RDONLY, 0);
			if (up_fd < 0) { N.disk = MV_ENOENT; N.b[0] = 0; N.done = 1; continue; }
			N.size = (uint32_t)st.bytes;
		}
		if (network_init() != FN_ERR_OK || (up ? fn_malvina_post(N.url, N.size, up_more) : network_open(N.url, OPEN_MODE_READ, OPEN_TRANS_NONE)) != FN_ERR_OK) N.code = fn_network_error ? fn_network_error : NETWORK_ERROR_GENERAL;
		else {
			while (N.n < ANSWER && (k = network_read_nb("N:", N.b + N.n, (uint16_t)(ANSWER - N.n > 4096 ? 4096 : ANSWER - N.n))) > 0) {
				N.n += (uint32_t)k;
				uint32_t z;
				int at = N.sink[0] ? tl_data(N.b, N.n, &z) : 0;
				if (at) { N.size = z; sink((uint32_t)at); k = 0; break; }
			}
			if (k < 0) N.code = fn_network_error ? fn_network_error : NETWORK_ERROR_GENERAL;
		}
		N.b[N.n] = 0;
		network_close("N:");
		if (up) { mv_close(up_fd); up_fd = -1; }
		N.done = 1;
	}
	N.ended = 1;
	return 0;
}
static int net_start(void)
{
	struct mv_spawn sp = { sizeof sp, net_task, 0, 16384, MV_PRI_NORMAL, { 0 }, "telega net" };
	N.tid = mv_task_spawn(&sp);
	return N.tid > 0;
}
static void net_end(void)
{
	int32_t code;
	if (N.tid <= 0) return;
	N.stop = 1;
	fn_malvina_break(1);
	mv_signal(N.tid, N.mask | MV_SIG_BREAK);
	if (mv_task_wait(N.tid, &code, 3000000) != 0) mv_task_kill(N.tid);
}
static void ask(int kind)               /* N.url is ready */
{
	N.kind = kind;
	strcpy(N.chat, M.cur);
	N.done = N.cut = 0;
	snprintf(N.sink, sizeof N.sink, "%s", kind == Q_PIC ? "/ram/telega.pic" : kind == Q_BIG ? "/ram/telega.big" : kind == Q_FILE ? PART : "");
	N.go = 1;
	mv_signal(N.tid, N.mask);
}
static void net_cut(void)               /* what is being asked: given up */
{
	if (N.kind == Q_NONE || N.done) return;
	N.cut = 1;
	fn_malvina_break(1);
	mv_signal(N.tid, MV_SIG_BREAK);
}
#define URL (N.url + 2)
#define URL_N (sizeof N.url - 2)

/* ---------------------------------------------------------------- the texts */
static const char *chat_name(const struct tl_chat *c) { return c->title[0] ? c->title : c->kind == 's' ? T(1, "Saved messages") : T(2, "No name"); }
static uint32_t tint_of(const char *s) { uint32_t h = 0; while (*s) h = h * 33 + (uint8_t)*s++; return (h ^ h >> 7) % 6; }
static void clock_of(uint32_t t, char *b, size_t n) { snprintf(b, n, "%02u:%02u", (unsigned)(t / 3600 % 24), (unsigned)(t / 60 % 60)); }
static void day_of(uint32_t t, char *b, size_t n)
{
	int y, m, d, y1, m1, d1;
	uint32_t days = now() / 86400 - t / 86400;
	if (days == 0) { snprintf(b, n, "%s", T(3, "today")); return; }
	if (days == 1) { snprintf(b, n, "%s", T(4, "yesterday")); return; }
	tl_date(t, &y, &m, &d);
	tl_date(now(), &y1, &m1, &d1);
	if (y == y1) snprintf(b, n, "%02d.%02d", d, m);
	else snprintf(b, n, "%02d.%02d.%d", d, m, y);
}
static void size_of(uint32_t v, char *b, size_t n)
{
	if (v < 1024) snprintf(b, n, T(5, "%u B"), (unsigned)v);
	else if (v < 1048576) snprintf(b, n, T(6, "%u KB"), (unsigned)(v / 1024));
	else snprintf(b, n, T(7, "%u.%u MB"), (unsigned)(v / 1048576), (unsigned)(v % 1048576 / 104858));
}
/* what a message is besides its text */
static void words(const char *what, const char *info, char *b, size_t n)
{
	static const struct { const char *w; struct mv_tstr t; int kind; } as[] = {     /* kind: 0 the words, 1 + a length, 2 + a text */
		{ "photo", TS(10, "Photo"), 0 }, { "sticker", TS(11, "Sticker"), 0 }, { "voice", TS(12, "Voice message"), 1 }, { "audio", TS(13, "Sound"), 1 }, { "video", TS(14, "Video"), 1 },
		{ "round", TS(15, "Video message"), 1 }, { "gif", TS(16, "GIF"), 0 }, { "poll", TS(17, "Poll"), 2 }, { "place", TS(18, "A place on the map"), 0 }, { "contact", TS(19, "Contact"), 2 },
		{ "call", TS(20, "Call"), 1 }, { "pin", TS(21, "a message is pinned"), 0 }, { "joined", TS(22, "is in the group now"), 0 }, { "left", TS(23, "is not in the group any more"), 0 },
		{ "added", TS(24, "added to the group"), 2 }, { "removed", TS(25, "taken out of the group"), 2 }, { "title", TS(26, "a new name"), 2 }, { "created", TS(27, "the group is made"), 2 },
		{ "newphoto", TS(28, "a new picture of the chat"), 0 } };
	uint32_t v;
	const char *rest = tl_info(info, &v);
	b[0] = 0;
	if (!what[0]) return;
	if (!strcmp(what, "file")) { snprintf(b, n, "%s", rest[0] ? rest : T(29, "File")); return; }
	for (size_t i = 0; i < sizeof as / sizeof *as; i++) {
		if (strcmp(what, as[i].w)) continue;
		if (as[i].kind == 1 && v) snprintf(b, n, "%s, %u:%02u", TT(as[i].t), (unsigned)(v / 60), (unsigned)(v % 60));
		else if (as[i].kind == 2 && info[0]) snprintf(b, n, "%s: %s", TT(as[i].t), info);
		else snprintf(b, n, "%s", TT(as[i].t));
		return;
	}
	snprintf(b, n, "%s", T(30, "A message of a kind not shown here"));
}
static const char *why_not(int e, uint32_t wait)
{
	static char b[80];
	switch (e) {
	case TL_E_WAIT: snprintf(b, sizeof b, T(31, "Telegram asks to wait %u s"), (unsigned)wait); return b;
	case TL_E_NO: return T(32, "not allowed here");
	case TL_E_GONE: return T(33, "no such chat any more");
	case TL_E_BIG: return T(34, "too long");
	case TL_E_LOGIN: case TL_E_OFF: return T(35, "the gateway is not signed in");
	case TL_E_NET: return T(36, "no connection, it may have gone: look at the chat first");
	case TL_E_TOKEN: return T(37, "no gateway");
	case E_DISK: return T(140, "the file cannot be read");
	case E_ESP: return T(141, "files go only through the ESP8266");
	}
	return T(38, "the gateway does not answer");
}
static void sub_line(char *b, size_t n)         /* under the name */
{
	struct tl_chat *c = tl_find_chat(&M, M.cur);
	uint32_t s = now() - inum;
	b[0] = 0;
	if (!c) return;
	if (c->kind == 's') { snprintf(b, n, "%s", T(40, "only you see it")); return; }
	if (!ikind) { snprintf(b, n, "%s", c->kind == 'g' ? T(41, "group") : c->kind == 'c' ? T(42, "channel") : ""); return; }
	if (ikind == 'g') snprintf(b, n, T(43, "group, members: %u"), (unsigned)inum);
	else if (ikind == 'c') snprintf(b, n, T(44, "channel, readers: %u"), (unsigned)inum);
	else if (inum == TL_ONLINE) snprintf(b, n, "%s", T(45, "online"));
	else if (!inum) snprintf(b, n, "%s", T(46, "was here recently"));
	else if (s >= 0x80000000u || s < 60) snprintf(b, n, "%s", T(47, "was here just now"));
	else if (s < 3600) snprintf(b, n, T(48, "was here %u min ago"), (unsigned)(s / 60));
	else {
		char d[24], t[8];
		day_of(inum, d, sizeof d);
		clock_of(inum, t, sizeof t);
		snprintf(b, n, T(49, "was here %s at %s"), d, t);
	}
}

/* ---------------------------------------------------------------- drawing */
static void fill(int32_t x, int32_t y, int32_t cw, int32_t ch, uint32_t c) { mv_rect_t r = { x, y, cw, ch }; if (cw > 0 && ch > 0) mv_fill(os, &r, c); }
/* a text with the emoji's pictures in it (tl_plain): a place of EM pixels each */
#define EM 18
extern const uint8_t emoji_bin[];
#define CELLS 64
static mv_surface_t *cells;             /* the last ones drawn, ARGB4444 */
static int16_t cell_of[CELLS];
static void emoji(int32_t x, int32_t y, int no)
{
	static int next;
	int k = 0;
	if (!cells) {
		memset(cell_of, -1, sizeof cell_of);
		if (!(cells = mv_surface_new(16, 16 * CELLS, MV_FMT_ARGB4444, MV_SURF_CLEAR))) return;
	}
	while (k < CELLS && cell_of[k] != no) k++;
	if (k == CELLS) {
		uint16_t px[256];
		const uint8_t *p = emoji_bin + 2 + 2 * (emoji_bin[0] << 8 | emoji_bin[1]) + 160 * no;
		for (int i = 0; i < 256; i++) { int c = p[32 + i / 2] >> (i & 1 ? 0 : 4) & 15; px[i] = (uint16_t)(p[2 * c] << 8 | p[2 * c + 1]); }
		k = next;
		next = (next + 1) % CELLS;
		mv_sync();                      /* the one that was here may be being copied yet */
		mv_put(cells, 0, 16 * k, px, 16, 16, 32, MV_FMT_ARGB4444);
		cell_of[k] = (int16_t)no;
	}
	mv_rect_t r = { 0, 16 * k, 16, 16 };
	mv_blend(os, x, y, cells, &r);
}
static int32_t run(const char *s, int32_t n)    /* bytes before the next picture */
{
	int32_t i = 0;
	while (i < n && !((uint8_t)s[i] >= 0xEE && tl_emoji_no(s + i) >= 0)) i++;
	return i;
}
static int32_t tx_width(mv_font_t *f, const char *s, int32_t n)
{
	int32_t x = 0;
	if (n < 0) n = (int32_t)strlen(s);
	while (n > 0) {
		int32_t k = run(s, n);
		if (k) x += mv_text_width(f, s, k);
		else { x += EM; k = 3; }
		s += k;
		n -= k;
	}
	return x;
}
static int32_t tx_fit(mv_font_t *f, const char *s, int32_t n, int32_t width)
{
	int32_t at = 0;
	if (n < 0) n = (int32_t)strlen(s);
	while (at < n) {
		int32_t k = run(s + at, n - at);
		if (!k) { if (width < EM) break; width -= EM; at += 3; continue; }
		int32_t l = mv_text_fit(f, s + at, k, width);
		at += l;
		if (l < k) break;
		width -= mv_text_width(f, s + at - k, k);
	}
	return at;
}
static int32_t tx(mv_surface_t *to, mv_font_t *f, int32_t x, int32_t y, const char *s, int32_t n, uint32_t c)
{
	int32_t x0 = x;
	if (n < 0) n = (int32_t)strlen(s);
	while (n > 0) {
		int32_t k = run(s, n);
		if (k) x += mv_text(to, f, x, y, s, k, c);
		else { emoji(x + 1, y - 13, tl_emoji_no(s)); x += EM; k = 3; }
		s += k;
		n -= k;
	}
	return x - x0;
}
static int32_t text(mv_font_t *f, int32_t x, int32_t y, const char *s, int32_t maxw, uint32_t c)        /* cut with "…"; its width */
{
	int32_t tw = tx_width(f, s, -1);
	if (tw <= maxw) { tx(os, f, x, y, s, -1, c); return tw; }
	int32_t e = tx_width(f, "…", -1), n = maxw > e ? tx_fit(f, s, -1, maxw - e) : 0;
	while (n > 0 && s[n - 1] == ' ') n--;
	tw = tx(os, f, x, y, s, n, c);
	tx(os, f, x + tw, y, "…", -1, c);
	return tw + e;
}
static int batch;                       /* draw_all: the window at once at its end */
static void show(int32_t x, int32_t y, int32_t cw, int32_t ch)
{
	if (batch || cw <= 0 || ch <= 0) return;
	mv_surface_t *s = mv_win_surface(w);
	mv_rect_t r = { x, y, cw, ch };
	if (s) mv_copy(s, x, y, os, &r);
	mv_win_update(w, &r);
}
static int list[TL_CHATS], nlist;       /* the rows: M.chat[]'s, those with what is looked for */
static void list_make(void)
{
	nlist = 0;
	for (int i = 0; i < M.nchats; i++) if (tl_like(chat_name(M.chat[i]), find)) list[nlist++] = i;
	int32_t fits = (wh - FOOT - LIST_Y) / ROW;
	if (top > nlist - fits) top = nlist - fits;
	if (top < 0) top = 0;
}
static void draw_list(void)
{
	int32_t h = wh - FOOT;
	list_make();
	mv_rect_t clip = { 0, LIST_Y, SIDE_W, h - LIST_Y };
	mv_clip(os, &clip);
	fill(0, LIST_Y, SIDE_W - 1, h - LIST_Y, C_SIDE);
	fill(SIDE_W - 1, LIST_Y, 1, h - LIST_Y, C_SEP);
	if (!nlist) text(r12, 14, LIST_Y + 20, pairing || !M.nchats ? T(50, "The chats will be here") : T(51, "No such chat"), SIDE_W - 24, C_OFF);
	for (int k = top; k < nlist && !pairing; k++) {
		const struct tl_chat *c = M.chat[list[k]];
		int32_t y = LIST_Y + (k - top) * ROW, bw = 0;
		int on = !strcmp(c->id, M.cur);
		const char *name = chat_name(c);
		char t[24] = "", b[200], what[160], n1[5] = "", badge[8];
		if (y >= h) break;
		if (on) fill(4, y, SIDE_W - 9, 42, C_ACC);
		fill(10, y + 6, 30, 30, TINT[tint_of(c->id)]);
		int l = (uint8_t)name[0] < 0xC0 ? 1 : (uint8_t)name[0] < 0xE0 ? 2 : 3;
		memcpy(n1, name, (size_t)l);
		tx(os, b15, 25 - tx_width(b15, n1, -1) / 2, y + 26, n1, -1, WHITE);
		if (c->time && now() / 86400 == c->time / 86400) clock_of(c->time, t, sizeof t);
		else if (c->time) day_of(c->time, t, sizeof t);
		int32_t tw = tx_width(r11, t, -1);
		tx(os, r11, SIDE_W - 12 - tw, y + 16, t, -1, on ? WHITE : C_OFF);
		text(b13, 48, y + 17, name, SIDE_W - 68 - tw, on ? WHITE : C_TXT);
		if (c->unread > 0) {
			snprintf(badge, sizeof badge, c->unread > 999 ? "999+" : "%d", (int)c->unread);
			bw = tx_width(b11, badge, -1) + 10;
			fill(SIDE_W - 12 - bw, y + 22, bw, 15, c->flags & TL_MUTED ? C_QUIET : C_BADGE);
			tx(os, b11, SIDE_W - 7 - bw, y + 34, badge, -1, WHITE);
		}
		words(c->what, c->info, what, sizeof what);
		int you = !c->who[0] && c->kind != 's' && c->kind != 'c' && c->time;
		snprintf(b, sizeof b, "%s%s%s", you ? T(52, "You") : c->kind == 'g' ? c->who : "", you || (c->kind == 'g' && c->who[0]) ? ": " : "", c->text[0] ? c->text : what);
		text(r12, 48, y + 34, b, SIDE_W - 66 - bw, on ? WHITE : C_DIM);
	}
	mv_clip(os, 0);
	show(0, LIST_Y, SIDE_W, h - LIST_Y);
}
enum { L_NEW, L_OK, L_DOWN, L_LOGIN, L_OFF, L_TG, L_WAIT, L_OLD };
static int link;
static void draw_foot(void)
{
	char b[200], r[60] = "";
	int32_t y = wh - FOOT, un = 0;
	uint32_t dot = link == L_OK ? C_GOOD : link == L_NEW || link == L_WAIT || link == L_TG ? C_WARN : C_BAD;
	const char *host = gate[0] ? gate + 7 : "";
	char h[80];
	snprintf(h, sizeof h, "%s", host);
	char *p = strstr(h, ":8059");
	if (p && !p[5]) *p = 0;
	fill(0, y, ww, FOOT, C_PAGE);
	fill(0, y, ww, 1, C_SEP);
	if (said[0] && ms() - said_at > 8000) said[0] = 0;
	if (pairing) { dot = C_BAD; snprintf(b, sizeof b, "%s", T(60, "No gateway")); }
	else if (big_id) snprintf(b, sizeof b, "%s", T(142, "Opening the photo…"));
	else if (said[0]) snprintf(b, sizeof b, "%s", said);
	else if (link == L_OK) snprintf(b, sizeof b, T(61, "Gateway %s: connected"), h);
	else if (link == L_NEW) snprintf(b, sizeof b, T(62, "Gateway %s: connecting…"), h);
	else if (link == L_LOGIN) snprintf(b, sizeof b, T(63, "Gateway %s: sign in to Telegram on its page"), h);
	else if (link == L_OFF) snprintf(b, sizeof b, T(64, "Gateway %s: it has no part for Telegram"), h);
	else if (link == L_TG) snprintf(b, sizeof b, T(65, "Gateway %s: no connection to Telegram"), h);
	else if (link == L_WAIT) snprintf(b, sizeof b, T(66, "Gateway %s: Telegram asks to wait"), h);
	else if (link == L_OLD) snprintf(b, sizeof b, T(67, "%s: not the gateway, or an old one"), h);
	else snprintf(b, sizeof b, T(68, "Gateway %s: no answer. Is it running?"), h);
	for (int i = 0; i < M.nchats; i++) if (!(M.chat[i]->flags & TL_MUTED)) un += M.chat[i]->unread;
	if (!pairing && un) snprintf(r, sizeof r, T(69, "not read: %d"), (int)un);
	int32_t rw = tx_width(r12, r, -1);
	fill(12, y + 9, 7, 7, dot);
	text(r12, 26, y + 17, b, ww - 26 - 24 - rw, C_DIM);
	tx(os, r12, ww - 12 - rw, y + 17, r, -1, C_DIM);
	show(0, y, ww, FOOT);
}
static void say(const char *s) { snprintf(said, sizeof said, "%s", s); said_at = ms(); draw_foot(); }
static void draw_head(void)
{
	char b[100];
	struct tl_chat *c = tl_find_chat(&M, M.cur);
	int32_t x = SIDE_W, cw = ww - SIDE_W;
	fill(x, 0, cw, HEAD, C_WHITE);
	fill(x, HEAD, cw, 1, C_SEP);
	sub_line(b, sizeof b);
	if (c) { text(b14, x + 14, 18, chat_name(c), cw - 28, C_TXT); text(r11, x + 14, 33, b, cw - 28, C_DIM); }
	show(x, 0, cw, HEAD + 1);
}

/* a message as it is laid out: one that came or one that goes */
struct view { uint32_t flags, time; const char *who, *what, *info, *rwho, *rwhat, *rtext, *text; int answers, state; const struct out *o; uint32_t id; };
#define LMAX 300
static struct {
	int n, one, file, name;         /* rows; the time stands in the last one */
	int pw, ph;                     /* the picture's place, 0 none */
	char sub[120];                  /* under a file's name */
	uint32_t sc;
	int32_t bw, h, foot;
	struct { const char *s; int32_t len; } ln[LMAX];
	char what[300], time[100], reply[200];
	uint32_t tc;
} L;
static int32_t talk_h(void) { return wh - FOOT - LINE_W - (reply ? BAR : 0) - HEAD - 1; }
static void of_msg(const struct tl_msg *m, struct view *v)
{
	*v = (struct view){ m->flags, m->time, m->who, m->what, m->info, m->rwho, m->rwhat, m->rtext, m->text, m->reply != 0, 0, 0, m->id };
}
static void of_out(const struct out *o, struct view *v)
{
	struct tl_msg *m = o->reply ? tl_find_msg(&M, o->reply) : 0;
	*v = (struct view){ TL_MINE, o->time, "", "", "", m ? m->who : "", m ? m->what : "", m ? m->text : "", o->text, o->reply != 0, 1, o, 0 };
	if (o->path) { v->what = "file"; v->info = o->info; }
}
static void rows(mv_font_t *f, const char *s, int32_t width, int32_t *tw)
{
	while (L.n < LMAX) {
		int32_t end = (int32_t)strcspn(s, "\n"), n = tx_fit(f, s, end, width);
		if (n < end) {                          /* at a space if there is one in the row */
			int32_t sp = n;
			while (sp > 0 && s[sp] != ' ') sp--;
			if (sp > 0) n = sp;
			else if (n <= 0) { n = 1; while (n < end && ((uint8_t)s[n] & 0xC0) == 0x80) n++; }
		}
		int32_t x = tx_width(f, s, n);
		L.ln[L.n].s = s;
		L.ln[L.n++].len = n;
		if (x > *tw) *tw = x;
		s += n;
		if (*s == ' ') s++;
		if (!*s) break;
		if (*s == '\n' && n == end) s++;
	}
}
static struct down *down_of(uint32_t id)
{
	for (int i = 0; id && i < ndowns; i++) if (downs[i].id == id && !strcmp(downs[i].chat, M.cur)) return &downs[i];
	return 0;
}
static unsigned percent(void) { return N.size ? (unsigned)((uint64_t)N.got * 100 / N.size) : 0; }
static int going(int kind, uint32_t id) { return N.kind == kind && N.id == id && !strcmp(N.chat, M.cur); }
static void sub_of(const struct view *v)        /* the line under a file's name */
{
	uint32_t size;
	char b[40];
	struct down *d = down_of(v->id);
	tl_info(v->info, &size);
	size_of(size, b, sizeof b);
	L.sc = C_DIM;
	if (v->state) snprintf(L.sub, sizeof L.sub, "%s", b);
	else if (!d || d->state == D_NONE) snprintf(L.sub, sizeof L.sub, T(143, "%s, take to SD2"), b);
	else if (d->state == D_OK) snprintf(L.sub, sizeof L.sub, T(144, "%s, on SD2"), b);
	else if (d->state == D_BAD) { snprintf(L.sub, sizeof L.sub, T(145, "not taken: %s"), d->why == MV_ENOSPC ? T(146, "no room on the card") : d->why < 0 ? T(147, "the card cannot be written") : d->why == TL_E_GONE ? T(148, "it is not there any more") : T(149, "no connection")); L.sc = C_BAD; }
	else if (going(Q_FILE, v->id)) { snprintf(L.sub, sizeof L.sub, T(150, "%u%%, a click stops it"), percent()); L.sc = C_WARN; }
	else { snprintf(L.sub, sizeof L.sub, "%s", T(151, "waiting, a click stops it")); L.sc = C_WARN; }
}
static void layout(const struct view *v)
{
	int32_t cw = ww - SIDE_W, width = cw - 120 < 330 ? cw - 120 : 330, tw = 0;
	struct tl_chat *c = tl_find_chat(&M, M.cur);
	char t[8];
	L.n = L.pw = L.ph = 0;
	L.tc = C_OFF;
	words(v->what, v->info, L.what, sizeof L.what);
	if (v->flags & TL_SYSTEM) { L.h = 22; return; }
	L.file = !strcmp(v->what, "file");
	L.name = c && c->kind == 'g' && !(v->flags & TL_MINE) && v->who[0];
	if (!strcmp(v->what, "photo") && tl_box(v->info, PIC_W, PIC_H, &L.pw, &L.ph)) { if (tw < L.pw) tw = L.pw; }
	else if (!L.file && L.what[0]) {
		uint32_t a;
		if (!strcmp(v->what, "photo")) { const char *b = tl_info(v->info, &a); size_t k = strlen(L.what); if (a) snprintf(L.what + k, sizeof L.what - k, " %u × %s", (unsigned)a, b); }
		rows(r13, L.what, width, &tw);
	}
	if (v->text[0]) rows(r13, v->text, width, &tw);
	if (L.file) { sub_of(v); if (tw < 210) tw = 210; }
	clock_of(v->time, t, sizeof t);
	if (!v->state) snprintf(L.time, sizeof L.time, "%s%s%s", v->flags & TL_EDITED ? T(70, "edited") : "", v->flags & TL_EDITED ? " " : "", t);
	else if (!v->o->bad) { L.tc = C_WARN; if (v->o->path && N.kind == Q_UP && N.got && !strcmp(v->o->nonce, asked_nonce)) snprintf(L.time, sizeof L.time, T(152, "sending %u%%"), percent()); else snprintf(L.time, sizeof L.time, "%s", T(71, "sending…")); }
	else { L.tc = C_BAD; snprintf(L.time, sizeof L.time, T(72, "not sent: %s"), why_not(v->o->bad, v->o->wait)); }
	int32_t tk = v->flags & TL_MINE && !v->state ? 16 : 0;
	L.foot = tx_width(r11, L.time, -1) + tk + 10;
	if (L.name) { int32_t x = tx_width(b12, v->who, -1); if (x > width) x = width; if (x > tw) tw = x; }
	if (v->answers) {
		char q[80];
		words(v->rwhat, "", q, sizeof q);
		snprintf(L.reply, sizeof L.reply, "%s", v->rtext[0] ? v->rtext : q[0] ? q : "…");
		L.reply[strcspn(L.reply, "\n")] = 0;
		int32_t x = 12 + tx_width(r12, L.reply, -1), y = 12 + tx_width(b12, v->rwho[0] ? v->rwho : T(52, "You"), -1);
		if (y > x) x = y;
		if (x > width) x = width;
		if (x > tw) tw = x;
	}
	int32_t sw = L.file ? 34 + tx_width(r11, L.sub, -1) : 0;
	if (sw > width) sw = width;
	if (sw > tw) tw = sw;
	L.one = L.pw ? 0 : L.file ? L.n == 0 && sw + L.foot <= width : L.n == 1 && L.foot < 150;
	if (L.one) { int32_t x = (L.file ? sw : tx_width(r13, L.ln[0].s, L.ln[0].len)) + L.foot; if (x > tw) tw = x; }
	else if (L.foot - 10 > tw) tw = L.foot - 10;
	L.bw = tw + 20;
	L.h = 10 + (L.name ? 16 : 0) + (v->answers ? 32 : 0) + (L.file ? 34 : 0) + (L.ph ? L.ph + 4 : 0) + 17 * L.n + (L.one ? 0 : 13) + 6;
}
static void ticks(int32_t x, int32_t y, int two)
{
	uint32_t c = C_TICK;
	for (int o = 0; o <= (two ? 4 : 0); o += 4) {
		for (int k = 0; k < 3; k++) fill(x + o + k, y - 3 + k, 1, 2, c);
		for (int k = 0; k < 5; k++) fill(x + o + 3 + k, y - 2 - k, 1, 2, c);
	}
}
static void middle(int32_t y, const char *s, uint32_t c)        /* a day, «новые сообщения», who came */
{
	int32_t cw = ww - SIDE_W, tw = tx_width(r11, s, -1), m = cw - 40;
	text(r11, SIDE_W + (cw - (tw < m ? tw : m)) / 2, y + 12, s, m, c);
}
static int32_t bub_x(const struct view *v) { return v->flags & TL_MINE ? ww - 12 - L.bw : SIDE_W + 12; }
static struct pic *pic_of(const char *chat, uint32_t id)
{
	for (int i = 0; i < PICS; i++) if (pics[i].id == id && !strcmp(pics[i].chat, chat)) return &pics[i];
	return 0;
}
static void picture(uint32_t id, int32_t x, int32_t y)  /* the photo in its place; not here: asked for (ask_next) */
{
	struct pic *p = pic_of(M.cur, id);
	if (!p) {
		p = pics;
		for (int i = 1; i < PICS; i++) if (pics[i].used < p->used) p = &pics[i];
		if (p->used != drawn) {         /* else: all of them are on the screen */
			if (p->s) mv_surface_free(p->s);
			memset(p, 0, sizeof *p);
			strcpy(p->chat, M.cur);
			p->id = id;
		} else p = 0;
	}
	if (p) p->used = drawn;
	fill(x, y, L.pw, L.ph, C_SEP);
	if (p && p->state == P_OK) {
		struct mv_surface_info si = { .size = sizeof si };
		mv_surface_info(p->s, &si);
		mv_rect_t r = { 0, 0, (int32_t)si.w < L.pw ? (int32_t)si.w : L.pw, (int32_t)si.h < L.ph ? (int32_t)si.h : L.ph };
		mv_copy(os, x + (L.pw - r.w) / 2, y + (L.ph - r.h) / 2, p->s, &r);
		return;
	}
	const char *s = p && p->state == P_BAD ? T(153, "Photo: did not come") : T(154, "Photo…");
	int32_t w1 = tx_width(r11, s, -1);
	text(r11, x + (L.pw - w1 > 8 ? (L.pw - w1) / 2 : 4), y + L.ph / 2 + 4, s, L.pw - 8, C_DIM);
}
static void bubble(const struct view *v, int32_t y)
{
	int32_t mine = v->flags & TL_MINE;
	char b[300];
	if (v->flags & TL_SYSTEM) {
		snprintf(b, sizeof b, "%s: %s%s%s", v->who[0] ? v->who : T(52, "You"), L.what, L.what[0] && v->text[0] ? " " : "", v->text);
		middle(y, b, C_DIM);
		return;
	}
	int32_t bh = L.h - 6, bx = bub_x(v), yy = y + 5, in = L.bw - 20;
	fill(bx, y, L.bw, bh, mine ? C_MINE : C_THEIR);
	mv_rect_t r = { bx, y, L.bw, bh };
	mv_frame(os, &r, mine ? C_MINE_L : C_THEIR_L);
	if (L.name) { uint32_t k = tint_of(v->who); text(b12, bx + 10, yy + 12, v->who, in, TH(TINT[k], TINT_D[k])); yy += 16; }
	if (v->answers) {
		fill(bx + 10, yy + 2, 2, 27, C_TICK);
		text(b12, bx + 18, yy + 13, v->rwho[0] ? v->rwho : T(52, "You"), in - 8, C_TICK);
		text(r12, bx + 18, yy + 27, L.reply, in - 8, C_DIM);
		yy += 32;
	}
	if (L.file) {
		uint32_t size;
		const char *name = tl_info(v->info, &size), *dot = strrchr(name, '.');
		char e[5] = "";
		int i = 0;
		if (dot) for (dot++; i < 4 && dot[i] > ' ' && (uint8_t)dot[i] < 0x80; i++) e[i] = (char)(dot[i] >= 'a' && dot[i] <= 'z' ? dot[i] - 32 : dot[i]);
		if (dot && dot[i]) e[0] = 0;
		fill(bx + 10, yy + 3, 26, 28, TINT[2]);
		tx(os, i > 3 ? r11 : b11, bx + 23 - tx_width(i > 3 ? r11 : b11, e, -1) / 2, yy + 21, e, -1, WHITE);
		text(b12, bx + 44, yy + 14, name[0] ? name : T(29, "File"), in - 34, C_TXT);
		text(r11, bx + 44, yy + 29, L.sub, in - 34, L.sc);
		yy += 34;
	}
	if (L.ph) { picture(v->id, bx + 10, yy + 2); yy += L.ph + 4; }
	for (int i = 0; i < L.n; i++) {
		int own = L.ln[i].s >= L.what && L.ln[i].s < L.what + sizeof L.what;
		tx(os, r13, bx + 10, yy + 13, L.ln[i].s, L.ln[i].len, own ? C_DIM : C_TXT);
		yy += 17;
	}
	int32_t tk = mine && !v->state ? 16 : 0;
	tx(os, r11, bx + L.bw - 10 - tk - tx_width(r11, L.time, -1), y + bh - 6, L.time, -1, L.tc);
	if (tk) ticks(bx + L.bw - 21, y + bh - 8, v->flags & TL_READ);
}
/* the talk from its top: its height; draw: drawn, its first row at y; at: what is there (a message's number, an out's: -1 - its place) */
static int32_t new_y;
static int32_t walk(int32_t y, int draw, int32_t at, long *hit)
{
	int32_t y0 = y, lo = HEAD + 1, hi = lo + talk_h();
	uint32_t day = 0;
	struct view v;
	char b[40];
	y += 8;
	if (!M.whole || M.full) {
		if (draw && y + 22 > lo && y < hi) middle(y, M.full ? T(73, "earlier ones do not fit here") : T(74, "loading the earlier ones…"), C_OFF);
		y += 22;
	}
	for (int i = 0; i < M.nmsgs; i++) {
		struct tl_msg *m = M.msg[i];
		if (m->time / 86400 != day) {
			day = m->time / 86400;
			if (draw && y + 22 > lo && y < hi) { day_of(m->time, b, sizeof b); middle(y, b, C_DIM); }
			y += 22;
		}
		if (m->id == new_from) {
			new_y = y - y0;
			if (draw && y + 22 > lo && y < hi) middle(y, T(75, "new messages"), C_TICK);
			y += 22;
		}
		int on = draw && y < hi && (!m->h || y + m->h > lo);
		if (!m->h || on) { of_msg(m, &v); layout(&v); m->h = (int16_t)L.h; }
		if (on) bubble(&v, y);
		if (hit && at >= y && at < y + m->h) *hit = (long)m->id;
		y += m->h;
	}
	for (int i = 0; i < nouts; i++) {
		if (strcmp(outs[i].chat, M.cur)) continue;
		of_out(&outs[i], &v);
		layout(&v);
		if (draw && y < hi && y + L.h > lo) bubble(&v, y);
		if (hit && at >= y && at < y + L.h) *hit = -1 - i;
		y += L.h;
	}
	return y + 4 - y0;
}
static int32_t talk_y(int32_t all) { int32_t h = talk_h(); return HEAD + 1 + (all <= h ? 0 : h - all + scroll); }
static void draw_talk(void)
{
	int32_t x = SIDE_W, cw = ww - SIDE_W, h = talk_h(), y = HEAD + 1;
	mv_rect_t clip = { x, y, cw, h };
	if (pairing) return;
	drawn++;
	mv_clip(os, &clip);
	fill(x, y, cw, h, C_PAPER);
	if (!M.cur[0]) middle(y + h / 2 - 10, M.nchats ? T(76, "Choose a chat at the left") : link == L_NEW ? T(77, "Loading the chats…") : "", C_DIM);
	else if (talk_note[0]) middle(y + h / 2 - 10, talk_note, C_BAD);
	else if (need_last || (N.kind == Q_LAST && !M.nmsgs)) middle(y + h / 2 - 10, T(78, "Loading the messages…"), C_DIM);
	else {
		int32_t all = walk(0, 0, 0, 0), most = all > h ? all - h : 0;
		if (to_new) { scroll = new_from ? most - new_y + 6 : 0; to_new = 0; }
		if (scroll > most) scroll = most;
		if (scroll < 0) scroll = 0;
		walk(talk_y(all), 1, 0, 0);
		if (most - scroll < 160 && !M.whole && !M.full) need_old = 1;
		if (most) {                             /* where we are */
			int32_t th = h * h / all < 24 ? 24 : h * h / all;
			fill(x + cw - 5, y + 2 + (h - 4 - th) * (most - scroll) / most, 3, th, C_SEP);
		}
		if (scroll > 40) {
			const char *s = T(79, "To the last ones (Ctrl+End)");
			int32_t sw = tx_width(r11, s, -1) + 16;
			fill(x + cw - sw - 12, y + h - 24, sw, 18, C_ACC);
			tx(os, r11, x + cw - sw - 4, y + h - 11, s, -1, WHITE);
		}
	}
	mv_clip(os, 0);
	show(x, y, cw, h);
}
static void draw_bar(void)              /* whom the answer is to */
{
	struct tl_msg *m = reply ? tl_find_msg(&M, reply) : 0;
	int32_t x = SIDE_W, y = wh - FOOT - LINE_W - BAR, cw = ww - SIDE_W;
	char b[200];
	if (!m) return;
	fill(x, y, cw, BAR, C_PAGE);
	fill(x, y, cw, 1, C_SEP);
	fill(x + 12, y + 5, 2, 28, C_TICK);
	words(m->what, m->info, b, sizeof b);
	text(b12, x + 22, y + 16, m->who[0] ? m->who : T(52, "You"), cw - 60, C_TICK);
	if (m->text[0]) { snprintf(b, sizeof b, "%s", m->text); for (char *p = b; *p; p++) if (*p == '\n') *p = ' '; }
	text(r12, x + 22, y + 30, b, cw - 60, C_DIM);
	for (int i = 0; i < 9; i++) { fill(x + cw - 24 + i, y + 14 + i, 2, 1, C_DIM); fill(x + cw - 16 - i, y + 14 + i, 2, 1, C_DIM); }
}
static void draw_pair(void)
{
	int32_t x = SIDE_W + 40, m = ww - SIDE_W - 60;
	fill(SIDE_W, 0, ww - SIDE_W, wh - FOOT, C_PAGE);
	text(b15, x, 70, T(80, "Connect the gateway"), m, C_TXT);
	text(r13, x, 102, T(81, "1.  Start the gateway of Burrow on your computer and open its page."), m, C_TXT);
	text(r13, x, 126, T(82, "2.  Sign in to Telegram there: the number, the code, the password."), m, C_TXT);
	text(r13, x, 150, T(83, "3.  The gateway shows a code for Malvina. Type it here, once."), m, C_TXT);
	text(r12, x, 326, T(84, "The phone number and the password are never typed on Malvina and do not come here."), m, C_DIM);
	text(r12, x, 346, T(85, "The messages come from the gateway unencrypted: only in your home network."), m, C_DIM);
	text(r12, x, 366, T(86, "An unofficial client: it uses the Telegram API."), m, C_DIM);
	fill(x, 284, ww - x, 18, C_PAGE);
	text(r12, x, 296, pair_run ? T(87, "Asking the gateway…") : pair_note, m, pair_run ? C_DIM : C_BAD);
	show(SIDE_W, 280, ww - SIDE_W, 24);
}
static void draw_all(void)
{
	if (!os) return;
	batch = 1;
	fill(0, 0, SIDE_W - 1, LIST_Y, C_SIDE);
	fill(SIDE_W - 1, 0, 1, LIST_Y, C_SEP);
	draw_list();
	if (pairing) draw_pair();
	else {
		draw_head();
		draw_talk();
		fill(SIDE_W, wh - FOOT - LINE_W, ww - SIDE_W, LINE_W, C_PAGE);
		draw_bar();
		struct tl_chat *c = tl_find_chat(&M, M.cur);
		if (c && c->flags & TL_CLOSED) text(r12, SIDE_W + 14, wh - FOOT - 17, T(88, "Only reading: you may not write here"), ww - SIDE_W - 28, C_DIM);
	}
	draw_foot();
	batch = 0;
	mv_surface_t *s = mv_win_surface(w);
	if (s) mv_copy(s, 0, 0, os, 0);
	mv_ui_draw(u);
	mv_win_update(w, 0);
}

/* ---------------------------------------------------------------- the menu */
enum { A_PAIR = 1, A_NOW, A_QUIT, A_CUT, A_COPY, A_PASTE, A_FIND, A_REPLY, A_AGAIN, A_DROP, A_PREV, A_NEXT, A_HELP, A_ABOUT, A_ALL, A_M_REPLY, A_M_COPY, A_M_AGAIN, A_M_DROP, A_M_TAKE };
static long menu_on;                    /* the message of the menu opened by the right button */
static int failed(void) { for (int i = 0; i < nouts; i++) if (outs[i].bad && !strcmp(outs[i].chat, M.cur)) return i; return -1; }
static int may_write(void) { struct tl_chat *c = pairing ? 0 : tl_find_chat(&M, M.cur); return c && !(c->flags & TL_CLOSED); }
static unsigned menu_state(void) { return (unsigned)pairing | (unsigned)may_write() << 1 | (unsigned)(failed() >= 0) << 2 | (unsigned)(M.nmsgs > 0) << 3 | (unsigned)(M.nchats > 1) << 4; }
static unsigned menu_sig;
static void menu_set(void)
{
	static struct mv_menu_item m[24];
	int n = 0, wr = may_write() ? 0 : MV_MENU_OFF, bad = failed() >= 0 ? 0 : MV_MENU_OFF, more = M.nchats > 1 && !pairing ? 0 : MV_MENU_OFF;
	menu_sig = menu_state();
	#define ITEM(t_, id_, fl_, lv_, key_, mods_) m[n++] = (struct mv_menu_item){ t_, id_, (uint16_t)(fl_), lv_, 0, key_, mods_, 0, 0 }
	ITEM(T(100, "File"), 90, 0, 0, 0, 0);
	ITEM(T(101, "Another gateway…"), A_PAIR, pairing ? MV_MENU_OFF : 0, 1, 0, 0);
	ITEM(T(102, "Ask what is new"), A_NOW, pairing ? MV_MENU_OFF : 0, 1, 0x3E, 0);
	ITEM("", 91, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(103, "Close"), A_QUIT, 0, 1, 0x14, MV_MOD_CTRL);
	ITEM(T(104, "Edit"), 92, 0, 0, 0, 0);
	ITEM(T(105, "Cut"), A_CUT, 0, 1, 0x1B, MV_MOD_CTRL);
	ITEM(T(106, "Copy"), A_COPY, 0, 1, 0x06, MV_MOD_CTRL);
	ITEM(T(107, "Paste"), A_PASTE, 0, 1, 0x19, MV_MOD_CTRL);
	ITEM(T(118, "Select all"), A_ALL, 0, 1, 0x04, MV_MOD_CTRL);
	ITEM(T(108, "Find a chat"), A_FIND, pairing ? MV_MENU_OFF : 0, 1, 0x09, MV_MOD_CTRL);
	ITEM(T(109, "Chat"), 93, 0, 0, 0, 0);
	ITEM(T(110, "Answer a message"), A_REPLY, wr || !M.nmsgs ? MV_MENU_OFF : 0, 1, 0x52, MV_MOD_CTRL);
	ITEM(T(111, "Send again"), A_AGAIN, bad, 1, 0x15, MV_MOD_CTRL);
	ITEM(T(112, "Take back what is not sent"), A_DROP, bad, 1, 0, 0);
	ITEM("", 94, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(113, "The chat above"), A_PREV, more, 1, 0x4B, MV_MOD_CTRL);
	ITEM(T(114, "The chat below"), A_NEXT, more, 1, 0x4E, MV_MOD_CTRL);
	ITEM(T(115, "Help"), 95, 0, 0, 0, 0);
	ITEM(T(116, "How to connect"), A_HELP, 0, 1, 0x3A, 0);
	ITEM(T(117, "About"), A_ABOUT, 0, 1, 0, 0);
	#undef ITEM
	mv_win_menu(w, m, (uint32_t)n);
}

/* ---------------------------------------------------------------- the window: its elements anew for each view */
static int built_closed, in_find;        /* in_find: the search has the keys: Enter there is not «Отправить» */
static void build(int32_t focus)        /* focus: 1 the field, 2 the search */
{
	struct mv_ui_item it = { .size = sizeof it };
	struct tl_chat *c = tl_find_chat(&M, M.cur);
	int32_t h = wh - FOOT;
	char b[140];
	if (u) mv_ui_free(u);
	a_file = e_find = e_field = e_send = e_plus = e_gate = e_code = e_pair = e_back = 0;
	if (!(u = mv_ui_new(w))) { quit = 1; return; }
	it.kind = MV_UI_OWN; it.w = (int16_t)ww; it.h = (int16_t)wh;
	mv_ui_add(u, &it);
	it.h = 0;
	built_closed = !c || c->flags & TL_CLOSED;
	if (pairing) {
		it.kind = MV_UI_LABEL; it.x = SIDE_W + 40; it.y = 188; it.w = 116; it.text = T(90, "Address:");
		mv_ui_add(u, &it);
		it.y = 222; it.text = T(91, "Code:");
		mv_ui_add(u, &it);
		it.kind = MV_UI_FIELD; it.x = SIDE_W + 160; it.y = 184; it.w = 200; it.max = 80; it.hint = "192.168.1.5"; it.text = typed_gate;
		e_gate = mv_ui_add(u, &it);
		it.y = 218; it.w = 110; it.max = 12; it.hint = "0000 0000"; it.text = typed_code;
		e_code = mv_ui_add(u, &it);
		it.kind = MV_UI_BUTTON; it.y = 254; it.w = 130; it.max = 0; it.hint = 0; it.flags = MV_UI_DEFAULT; it.text = T(92, "Connect");
		e_pair = mv_ui_add(u, &it);
		it.x += 140; it.w = 100; it.flags = MV_UI_CANCEL; it.text = T(93, "Cancel");
		if (key[0]) e_back = mv_ui_add(u, &it);
		mv_ui_focus(u, typed_gate[0] ? e_code : e_gate);
	} else {
		it.kind = MV_UI_FIELD; it.x = 8; it.y = 8; it.w = SIDE_W - 16; it.max = 60; it.hint = T(94, "Find a chat"); it.text = find;
		e_find = mv_ui_add(u, &it);
		if (!built_closed) {
			it.x = SIDE_W + 50; it.y = (int16_t)(h - 34); it.w = (int16_t)(ww - SIDE_W - 50 - 116); it.max = TL_TEXT; it.hint = T(95, "A message"); it.text = draft;
			e_field = mv_ui_add(u, &it);
			it.kind = MV_UI_BUTTON; it.x = (int16_t)(ww - 106); it.w = 96; it.max = 0; it.hint = 0; it.text = T(96, "Send"); it.flags = MV_UI_DEFAULT | (draft[0] ? 0 : MV_UI_OFF);
			e_send = mv_ui_add(u, &it);
			it.x = SIDE_W + 10; it.w = 34; it.flags = 0; it.text = "+"; it.hint = T(155, "Send a file");
			e_plus = mv_ui_add(u, &it);
		}
		mv_ui_focus(u, focus == 1 && e_field ? e_field : e_find);
		in_find = !(focus == 1 && e_field);
	}
	menu_set();
	if (c && !pairing) snprintf(b, sizeof b, "%s — %s", T(0, "Telega"), chat_name(c));
	else snprintf(b, sizeof b, "%s", T(0, "Telega"));
	char plain[200];
	tl_true(plain, sizeof plain, b, 1);
	mv_win_title(w, plain);
	draw_all();
}
static void resize(int32_t nw, int32_t nh)
{
	if (os) mv_surface_free(os);
	ww = nw;
	wh = nh;
	os = mv_surface_new((uint32_t)ww, (uint32_t)wh, MV_FMT_RGB565, 0);
}
static void unmeasured(void) { for (int i = 0; i < M.nmsgs; i++) M.msg[i]->h = 0; }
static void draft_keep(void)
{
	struct tl_chat *c = tl_find_chat(&M, M.cur);
	if (e_field) mv_ui_text_get(u, e_field, draft, sizeof draft);
	if (!c) return;
	free(c->draft);
	c->draft = draft[0] ? strdup(draft) : 0;
}
static void go(const char *id)                  /* a chat opened */
{
	draft_keep();
	if (N.kind == Q_PIC) net_cut();
	struct tl_chat *c = tl_find_chat(&M, id);
	tl_open(&M, c ? c->id : "");
	snprintf(draft, sizeof draft, "%s", c && c->draft ? c->draft : "");
	reply = new_from = read_id = 0;
	scroll = 0;
	talk_note[0] = 0;
	ikind = 0;
	need_last = need_info = c != 0;
	need_old = 0;
	if (c) {                                /* its row is seen */
		list_make();
		int32_t fits = (wh - FOOT - LIST_Y) / ROW;
		for (int k = 0; k < nlist; k++) if (!strcmp(M.chat[list[k]]->id, M.cur)) { if (k < top) top = k; if (k >= top + fits) top = k - fits + 1; }
	}
	build(1);
}
static void step(int d)
{
	int k = 0;
	list_make();
	while (k < nlist && strcmp(M.chat[list[k]]->id, M.cur)) k++;
	if (!nlist) return;
	k = k == nlist ? 0 : k + d;
	if (k >= 0 && k < nlist) go(M.chat[list[k]]->id);
}

/* ---------------------------------------------------------------- what goes */
static void nonce(char *b)
{
	static uint32_t s[2];
	uint32_t e[4] = { 0 };
	mv_entropy(e, sizeof e);
	for (int i = 0; i < 4; i++) {
		s[i & 1] = (s[i & 1] ^ e[i] ^ (uint32_t)mv_time_us()) * 2654435761u + s[~i & 1];
		s[i & 1] ^= s[i & 1] >> 15;
	}
	snprintf(b, 17, "%08lx%08lx", (unsigned long)s[0], (unsigned long)s[1]);
}
static void out_drop(int i)
{
	free(outs[i].text);
	free(outs[i].path);
	memmove(outs + i, outs + i + 1, (size_t)(--nouts - i) * sizeof *outs);
}
static void reply_to(uint32_t id)
{
	if (reply == id || (id && !may_write())) return;
	draft_keep();
	reply = id;
	build(1);
}
static void reply_step(int d)                   /* Ctrl+↑, Ctrl+↓ */
{
	int i = M.nmsgs;
	if (reply) while (i > 0 && M.msg[i - 1]->id >= reply) i--;
	if (d < 0) while (--i >= 0 && M.msg[i]->flags & TL_SYSTEM) {}
	else if (reply) while (++i < M.nmsgs && M.msg[i]->flags & TL_SYSTEM) {}
	if (i >= 0) reply_to(i < M.nmsgs ? M.msg[i]->id : 0);
}
static void box(const char *s) { const char *ok[] = { "OK" }; mv_ui_alert(u, T(0, "Telega"), s, ok, 1); }
static struct out *out_new(void)
{
	if (nouts == OUTS) { box(T(97, "Too much is not sent yet. Wait for the connection.")); return 0; }
	struct out *o = &outs[nouts];
	memset(o, 0, sizeof *o);
	strcpy(o->chat, M.cur);
	nonce(o->nonce);
	o->reply = reply;
	o->time = now();
	o->part = 1;
	return o;
}
static int esp(void) { struct mv_net_status s = { .size = sizeof s }; return mv_net_status(&s) == 0 && (s.joined >> MV_NET_ESP8266 & 1); }
static char from_dir[260];              /* the folder of the file sent last */
static void file_ask(void)              /* «+» */
{
	if (!may_write()) return;
	if (!esp()) { box(T(156, "A file can be sent only through the ESP8266, and it is not in a network now.")); return; }
	struct mv_ui_file f = { sizeof f, 0, T(155, "Send a file"), from_dir[0] ? from_dir : "/sd2", 0 };
	a_file = mv_ui_file(u, &f);
}
static void file_send(void)
{
	char p[260], n[TL_NAME + 1];
	struct mv_stat st = { .size = sizeof st };
	if (mv_ui_file_path(u, p, sizeof p) <= 0 || !may_write()) return;
	const char *s = strrchr(p, '/');
	if (mv_stat(p, &st) || !s) { box(T(157, "The file cannot be read.")); return; }
	if (!st.bytes) { box(T(158, "The file is empty: Telegram takes no such ones.")); return; }
	if (st.bytes > MOST_UP) { box(T(159, "The file is over 50 MB: the gateway takes no more.")); return; }
	struct out *o = out_new();
	if (!o || !(o->text = strdup("")) || !(o->path = strdup(p))) { if (o) { free(o->text); o->text = 0; } return; }
	snprintf(from_dir, sizeof from_dir, "%.*s", (int)(s - p), p);
	tl_name(n, s + 1);
	o->size = (uint32_t)st.bytes;
	snprintf(o->info, sizeof o->info, "%lu %s", (unsigned long)o->size, n);
	nouts++;
	new_from = 0;
	scroll = 0;
	if (reply) { draft_keep(); reply = 0; build(1); }
	else draw_talk();
}
static void file_stop(int i)            /* a file on its way: not sent, if its end has not gone yet */
{
	if (N.kind == Q_UP && !strcmp(outs[i].nonce, asked_nonce)) { if (N.got >= N.size) return; net_cut(); }
	out_drop(i);
	draw_talk();
}
static void send_line(void)
{
	if (!e_field) return;
	mv_ui_text_get(u, e_field, draft, sizeof draft);
	if (!draft[strspn(draft, " ")]) return;
	struct out *o = out_new();
	if (!o || !(o->text = strdup(draft))) return;
	nouts++;
	draft[0] = 0;
	new_from = 0;
	scroll = 0;
	if (reply) { reply = 0; mv_ui_text(u, e_field, ""); build(1); return; }
	mv_ui_text(u, e_field, "");
	mv_ui_enable(u, e_send, 0);
	draw_talk();
}
static void again(int i)
{
	struct out *o = &outs[i];
	if (o->bad != TL_E_JUNK) { nonce(o->nonce); o->tried = 0; }
	o->absent = 0;      /* the gateway remembers what it said to the old one; not reached: the same, it is sent once */
	o->part = 1;
	o->bad = o->fails = 0;
	draw_talk();
	if (menu_state() != menu_sig) menu_set();
}
static void take_back(int i)                    /* into the field, if it is empty */
{
	if (e_field) mv_ui_text_get(u, e_field, draft, sizeof draft);
	if (!draft[0] && !outs[i].path) snprintf(draft, sizeof draft, "%s", outs[i].text);
	out_drop(i);
	build(1);
}

/* ---------------------------------------------------------------- what is taken */
static void files_forget(void)          /* another gateway may be another account */
{
	for (int i = 0; i < PICS; i++) if (pics[i].s) mv_surface_free(pics[i].s);
	memset(pics, 0, sizeof pics);
	ndowns = 0;
	big_id = 0;
}
static void take(uint32_t id)           /* a click on a file: to SD2; one more: not */
{
	struct mv_volume q = { .size = sizeof q };
	struct down *d = down_of(id);
	if (d && d->state == D_OK) { char b[200]; snprintf(b, sizeof b, T(160, "Saved: %s"), d->path); say(b); return; }
	if (d && d->state == D_WANT) { if (going(Q_FILE, id)) net_cut(); d->state = D_NONE; draw_talk(); return; }
	if (mv_volume_info(2, &q) != 0 || !(q.flags & MV_VOL_PRESENT)) { box(T(161, "There is no card in SD2.")); return; }
	if (q.flags & MV_VOL_READONLY) { box(T(162, "The card is write-protected.")); return; }
	mv_mkdir(SAVE, 0755);
	if (!d) {
		if (ndowns == DOWNS) {          /* the oldest one that is not on its way */
			int i = 0;
			while (i < DOWNS && downs[i].state == D_WANT) i++;
			if (i == DOWNS) return;
			memmove(downs + i, downs + i + 1, (size_t)(--ndowns - i) * sizeof *downs);
		}
		d = &downs[ndowns++];
		memset(d, 0, sizeof *d);
		strcpy(d->chat, M.cur);
		d->id = id;
	}
	uint32_t size;
	struct tl_msg *m = tl_find_msg(&M, id);
	d->state = D_WANT;
	tl_name(d->path, m ? tl_info(m->info, &size) : "");
	draw_talk();
}
static void saved(struct down *d)       /* whole: under its own name (kept in path), or the first free one like it */
{
	char n[TL_NAME + 1], b[200];
	struct mv_stat st = { .size = sizeof st };
	snprintf(n, sizeof n, "%s", d->path);
	const char *e = strrchr(n, '.');
	if (!e || e == n) e = n + strlen(n);
	snprintf(d->path, sizeof d->path, SAVE "/%s", n);
	for (int k = 2; mv_stat(d->path, &st) == 0 && k < 1000; k++) snprintf(d->path, sizeof d->path, SAVE "/%.*s (%d)%s", (int)(e - n), n, k, e);
	int32_t r = mv_stat(d->path, &st) == 0 ? MV_EEXIST : mv_rename(PART, d->path);
	if (r) { mv_unlink(PART); d->state = D_BAD; d->why = r; return; }
	d->state = D_OK;
	snprintf(b, sizeof b, T(160, "Saved: %s"), d->path);
	say(b);
}
static void view(uint32_t id)           /* the photo in the Viewer; its file goes with this program */
{
	char p[48];
	mv_mkdir(OPENED, 0755);
	snprintf(p, sizeof p, OPENED "/%lu.png", (unsigned long)id);
	mv_unlink(p);
	if (mv_rename("/ram/telega.big", p)) { mv_unlink("/ram/telega.big"); return; }
	int i = 0;
	while (i < nopened && opened[i] != id) i++;
	if (i == nopened) {
		if (nopened == 16) { char o[48]; snprintf(o, sizeof o, OPENED "/%lu.png", (unsigned long)opened[0]); mv_unlink(o); memmove(opened, opened + 1, 15 * sizeof *opened); nopened--; }
		opened[nopened++] = id;
	}
	const char *av[] = { "/disk/Programs/View.mvx", p, 0 };
	struct mv_exec x = { sizeof x, av[0], av, 0, "/ram", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	if (mv_exec(&x) < 0) box(T(163, "The Viewer does not start."));
}
static void opened_drop(void)
{
	char p[48];
	for (int i = 0; i < nopened; i++) { snprintf(p, sizeof p, OPENED "/%lu.png", (unsigned long)opened[i]); mv_unlink(p); }
	mv_rmdir(OPENED);
}

/* ---------------------------------------------------------------- the questions, the answers */
static uint32_t hold_from, hold_ms, since_at;
static int fails, soon = 1;
static void hold(uint32_t t) { hold_from = ms(); hold_ms = t; }
static void linked(int l) { if (link != l) { link = l; draw_foot(); if (!M.cur[0]) draw_talk(); } }
static void again_all(void)                     /* the gateway began anew */
{
	draft_keep();
	tl_forget(&M);
	need_last = M.cur[0] != 0;
	new_from = read_id = 0;
	soon = 1;
}
static void outs_stop(void)             /* another gateway may be another account: nothing goes there by itself */
{
	for (int i = nouts - 1; i >= 0; i--) if (outs[i].id) out_drop(i); else outs[i].bad = TL_E_TOKEN;
}
static void unpaired(const char *why)
{
	key[0] = 0;
	outs_stop();
	files_forget();
	pairing = 1;
	snprintf(typed_gate, sizeof typed_gate, "%s", gate[0] ? gate + 7 : "");
	typed_code[0] = 0;
	snprintf(pair_note, sizeof pair_note, "%s", why);
	cfg_write();
	build(0);
}
static void pair_ask(void)
{
	char g[90];
	mv_ui_text_get(u, e_gate, typed_gate, sizeof typed_gate);
	mv_ui_text_get(u, e_code, typed_code, sizeof typed_code);
	pair_note[0] = 0;
	if (tl_gate(typed_gate, g, sizeof g)) { snprintf(pair_note, sizeof pair_note, "%s", T(120, "The address looks like this: 192.168.1.5")); mv_ui_focus(u, e_gate); }
	else if (tl_url_pair(pair_url, sizeof pair_url, g, typed_code)) { snprintf(pair_note, sizeof pair_note, "%s", T(121, "The code has eight digits: it is on the gateway's page.")); mv_ui_focus(u, e_code); }
	else { pair_run = 1; net_cut(); }          /* poll() asks: the old gateway may be silent for a minute */
	draw_pair();
}
static void pair_came(int r)
{
	pair_run = 0;
	if (r == TL_OK && M.token[0]) {
		tl_gate(typed_gate, gate, sizeof gate);
		snprintf(key, sizeof key, "%s", M.token);
		pairing = 0;
		outs_stop();
		files_forget();
		tl_open(&M, "");
		tl_forget(&M);
		link = L_NEW;
		hold_ms = 0;
		soon = 1;
		cfg_write();
		build(1);
		return;
	}
	snprintf(pair_note, sizeof pair_note, "%s", r < 0 ? T(122, "The gateway does not answer: is it running, is the address right?") : r == TL_E_CODE ? T(123, "The code is wrong or too old: take a new one on the page.")
	         : r == TL_E_OFF ? T(127, "The gateway has no part for Telegram: see its page.") : T(124, "This is not the gateway, or an old one: 1.1 is needed."));
	if (r == TL_E_CODE) { typed_code[0] = 0; mv_ui_text(u, e_code, ""); mv_ui_focus(u, e_code); }
	draw_pair();
}
static void sent_came(int r)
{
	int i = 0;
	while (i < nouts && strcmp(outs[i].nonce, asked_nonce)) i++;
	if (i == nouts) return;
	struct out *o = &outs[i];
	int l = o->part, file = o->path != 0;
	if (file && N.disk) o->bad = E_DISK;
	else if (file && N.code == NETWORK_ERROR_NOT_IMPLEMENTED) o->bad = E_ESP;
	else	if (r < 0) { o->absent = 0; if (++o->fails >= 8) o->bad = TL_E_JUNK; }
	else if (r == TL_OK) {
		o->fails = 0;
		if (!file && l < tl_parts(strlen(o->text))) { o->part++; return; }
		o->id = M.sent;
		soon = 1;
		if (strcmp(o->chat, M.cur) || tl_find_msg(&M, o->id)) out_drop(i);
	} else if (r == TL_E_BUSY) { hold(1000); return; }
	else if (r == TL_E_PART && file) { o->absent = 1; return; }
	else if (r == TL_E_AGAIN) { o->tried = 0; o->part = 1; again_all(); return; }
	else if (r == TL_E_PART && !o->fails) { o->fails = 1; o->part = 1; nonce(o->nonce); return; }
	else { o->bad = r == TL_E_JUNK ? TL_E_BAD : r; o->wait = M.wait; }
	if (!strcmp(N.chat, M.cur)) draw_talk();
	if (menu_state() != menu_sig) menu_set();
}
static void changed(int ev)
{
	struct tl_chat *c = tl_find_chat(&M, M.cur);
	if (ev & TL_EV_CHATS) {
		if (!M.cur[0] && last[0] && tl_find_chat(&M, last)) { char id[TL_ID]; strcpy(id, last); last[0] = 0; go(id); return; }
		if (M.cur[0] && !c && !M.more) { go(""); return; }
		draw_list();
		draw_foot();
		if (c && built_closed != !!(c->flags & TL_CLOSED)) { draft_keep(); build(1); return; }
	}
	if (ev & TL_EV_MSGS || (ev && !M.cur[0])) draw_talk();
	if (reply && !tl_find_msg(&M, reply)) reply_to(0);
	if (menu_state() != menu_sig) menu_set();
}
static int data_came(int k, int r, mv_surface_t *pic)   /* a picture, a file; 1: nothing more to be done */
{
	int ours = !strcmp(N.chat, M.cur), here = r == TL_OK && N.data;
	int general = !N.disk && (r < 0 || r == TL_E_TOKEN || r == TL_E_AGAIN || r == TL_E_LOGIN || r == TL_E_OFF || r == TL_E_WAIT || r == TL_E_BUSY);      /* came() knows what to do */
	if (k == Q_PIC) {
		struct pic *p = pic_of(N.chat, N.id);
		if (p && here && pic) { p->s = pic; p->state = P_OK; }
		else {
			if (pic) mv_surface_free(pic);
			if (p && (++p->tries >= 3 || here || (!general && r != TL_E_NET))) p->state = P_BAD;
			if (r == TL_E_NET) hold(1000);
		}
		if (ours) draw_talk();
	} else if (k == Q_BIG) {
		if (here && big_id) view(big_id);
		else if (here) mv_unlink("/ram/telega.big");
		big_id = 0;
		if (here) draw_foot(); else say(T(164, "The photo did not come. Try again."));
	} else {
		struct down *d = 0;
		for (int i = 0; i < ndowns; i++) if (downs[i].id == N.id && !strcmp(downs[i].chat, N.chat)) d = &downs[i];
		if (d && here) saved(d);
		else if (here) mv_unlink(PART);
		else if (d) { d->state = D_BAD; d->why = N.disk ? N.disk : r > 0 ? r : TL_E_NET; }
		if (ours) draw_talk();
	}
	if (here) { fails = 0; linked(L_OK); }
	return here || !general;
}
static void came(void)
{
	static const int how[] = { [Q_PAIR] = TL_WORD, [Q_SINCE] = TL_SINCE, [Q_LAST] = TL_LAST, [Q_OLDER] = TL_OLDER, [Q_INFO] = TL_WORD, [Q_READ] = TL_WORD, [Q_SEND] = TL_WORD, [Q_UP] = TL_WORD, [Q_PIC] = TL_WORD, [Q_BIG] = TL_WORD, [Q_FILE] = TL_WORD };
	mv_surface_t *pic = N.pic;
	int k = N.kind, ours = !strcmp(N.chat, M.cur);
	int32_t before = k == Q_SINCE && scroll && M.nmsgs ? walk(0, 0, 0, 0) : 0;
	uint32_t had = M.nmsgs ? M.msg[M.nmsgs - 1]->id : 0;
	N.kind = Q_NONE;
	N.pic = 0;
	if (N.cut && k != Q_PAIR) { if (pic) mv_surface_free(pic); if (N.data && k != Q_PIC) mv_unlink(N.sink); N.cut = 0; return; }
	M.token[0] = 0;
	int r = N.data ? TL_OK : N.code || N.disk ? -1 : tl_answer(&M, N.b, how[k], N.chat);
	if (k == Q_PAIR) { pair_came(r); return; }
	if (pairing) { if (pic) mv_surface_free(pic); return; }
	if ((k == Q_PIC || k == Q_BIG || k == Q_FILE) && data_came(k, r, pic)) return;
	if (k == Q_UP) { k = Q_SEND; if (N.disk) { sent_came(-1); return; } }
	if (r < 0) {
		if (k == Q_READ) read_id = 0;
		if (k == Q_SEND) sent_came(r);
		if (++fails >= 3) linked(L_DOWN);
		hold(fails < 5 ? (uint32_t)fails * 1000 : 10000);
		return;
	}
	fails = 0;
	if (r == TL_E_TOKEN) { unpaired(T(125, "The gateway does not know this machine any more: type a new code.")); return; }
	if (k == Q_SEND) sent_came(r);
	if (r == TL_OK || r >= TL_EV_CHATS) {
		now_at = ms();
		linked(L_OK);
	}
	switch (r) {
	case TL_E_JUNK: linked(L_OLD); hold(10000); return;
	case TL_E_LOGIN: linked(L_LOGIN); hold(4000); return;
	case TL_E_OFF: linked(L_OFF); hold(10000); return;
	case TL_E_NET: if (k != Q_SEND) { linked(L_TG); hold(4000); } return;
	case TL_E_WAIT: if (k != Q_SEND) { linked(L_WAIT); hold(M.wait < 300 ? M.wait * 1000 + 500 : 300000); } return;
	case TL_E_AGAIN: if (k != Q_SEND) again_all(); return;
	case TL_E_BUSY: hold(1000); return;
	}
	if (k == Q_SEND) return;
	if (r > TL_OK && r < TL_EV_CHATS) {             /* no, gone, bad: of this question */
		if (!ours) return;
		if (k == Q_LAST) { need_last = 0; snprintf(talk_note, sizeof talk_note, T(126, "The messages did not come: %s"), why_not(r, 0)); draw_talk(); }
		if (k == Q_OLDER) { M.full = 1; draw_talk(); }
		return;
	}
	if (k == Q_SINCE) {
		since_at = ms();
		for (int i = nouts - 1; i >= 0; i--) if (outs[i].id && (strcmp(outs[i].chat, M.cur) || tl_find_msg(&M, outs[i].id) || !r)) out_drop(i), r |= TL_EV_MSGS;
		if (before && M.nmsgs && M.msg[M.nmsgs - 1]->id != had) scroll += walk(0, 0, 0, 0) - before;
	}
	if (!ours) return;
	if (k == Q_LAST) {
		struct tl_chat *c = tl_find_chat(&M, M.cur);
		int n = c ? c->unread : 0;
		need_last = 0;
		if (!new_from) for (int i = M.nmsgs - 1; i >= 0 && n > 0; i--) if (!(M.msg[i]->flags & TL_MINE)) { new_from = M.msg[i]->id; n--; }
		to_new = 1;
		r |= TL_EV_MSGS;
	}
	if (k == Q_OLDER) need_old = 0, r |= TL_EV_MSGS;
	if (k == Q_INFO) { ikind = M.ikind; inum = M.inum; draw_head(); }
	changed(r & ~0xFF);
}
static int since_due(void) { return soon || M.more || ms() - since_at >= (uint32_t)(!seen ? 15000 : focused ? 2000 : 5000); }
static int ask_data(void)               /* the pictures on the screen, the files */
{
	for (int i = 0; seen && i < PICS; i++) {
		struct pic *p = &pics[i];
		if (!p->id || p->state != P_WANT || p->used != drawn || strcmp(p->chat, M.cur)) continue;
		snprintf(URL, URL_N, "%s/g/p?k=%s&c=%s&m=%lu", gate, key, p->chat, (unsigned long)p->id);
		N.id = p->id;
		ask(Q_PIC);
		return 1;
	}
	for (int i = 0; i < ndowns; i++) {
		struct down *d = &downs[i];
		if (d->state != D_WANT) continue;
		snprintf(URL, URL_N, "%s/g/f?k=%s&c=%s&m=%lu", gate, key, d->chat, (unsigned long)d->id);
		N.id = d->id;
		ask(Q_FILE);
		strcpy(N.chat, d->chat);
		return 1;
	}
	return 0;
}
static void ask_next(void)
{
	if (pairing || !key[0] || ms() - hold_from < hold_ms) return;
	hold_ms = 0;
	struct tl_chat *c = tl_find_chat(&M, M.cur);
	if (M.epoch[0]) {
		for (int i = 0; i < nouts; i++) {
			struct out *o = &outs[i];
			if (o->bad || o->id) continue;
			if (o->path) {                  /* did it go already? only then all of it again */
				int only = o->tried && !o->absent;
				if (tl_url_up(URL, TL_URL, gate, key, M.epoch, o->chat, o->nonce, o->reply, tl_info(o->info, &(uint32_t){ 0 })) < 0) { o->bad = TL_E_BIG; draw_talk(); return; }
				strcpy(asked_nonce, o->nonce);
				snprintf(N.path, sizeof N.path, "%s", o->path);
				o->tried = 1;
				o->absent = 0;
				ask(only ? Q_SEND : Q_UP);
				strcpy(N.chat, o->chat);
				return;
			}
			if (tl_url_part(URL, TL_URL, gate, key, M.epoch, o->chat, o->nonce, o->reply, o->text, o->part) < 0) { o->bad = TL_E_BIG; draw_talk(); return; }
			strcpy(asked_nonce, o->nonce);
			ask(Q_SEND);
			strcpy(N.chat, o->chat);
			return;
		}
		uint32_t end = M.nmsgs ? M.msg[M.nmsgs - 1]->id : 0;
		if (c && need_last) { snprintf(URL, URL_N, "%s/g/h?k=%s&c=%s&n=20", gate, key, M.cur); ask(Q_LAST); return; }
		if (c && c->unread > 0 && end && end != read_id && !scroll && focused && seen) {
			snprintf(URL, URL_N, "%s/g/r?k=%s&c=%s&m=%lu", gate, key, M.cur, (unsigned long)end);
			read_id = end;
			ask(Q_READ);
			return;
		}
		if (big_id) {
			snprintf(URL, URL_N, "%s/g/p?k=%s&c=%s&m=%lu&b=1", gate, key, big_chat, (unsigned long)big_id);
			N.id = big_id;
			ask(Q_BIG);
			return;
		}
		if (c && need_old && M.nmsgs) { snprintf(URL, URL_N, "%s/g/h?k=%s&c=%s&n=30&b=%lu", gate, key, M.cur, (unsigned long)M.msg[0]->id); ask(Q_OLDER); return; }
		if (c && c->kind != 's' && (need_info || (c->kind == 'u' && seen && ms() - info_at > 60000))) {
			need_info = 0;
			info_at = ms();
			snprintf(URL, URL_N, "%s/g/i?k=%s&c=%s", gate, key, M.cur);
			ask(Q_INFO);
			return;
		}
	}
	if (!since_due()) { if (M.epoch[0]) ask_data(); return; }
	soon = 0;
	snprintf(URL, URL_N, "%s/g/s?k=%s&e=%s&a=%lu&c=%s", gate, key, M.epoch, (unsigned long)M.seq, M.cur);
	ask(Q_SINCE);
}
static void poll(void)
{
	static uint32_t minute;
	if (N.kind != Q_NONE && N.done) { fn_malvina_break(0); came(); }
	if (N.kind == Q_NONE && pair_run == 1) { pair_run = 2; snprintf(URL, URL_N, "%s", pair_url); ask(Q_PAIR); }
	if (N.kind == Q_NONE) ask_next();
	static unsigned was;
	static uint32_t was_at;
	if ((N.kind == Q_UP || N.kind == Q_FILE) && !N.done && percent() != was && ms() - was_at > 400) { was = percent(); was_at = ms(); if (!strcmp(N.chat, M.cur) && !pairing) draw_talk(); }
	if (said[0] && ms() - said_at > 8000) draw_foot();
	if (now() / 60 != minute) { minute = now() / 60; if (!pairing && M.nchats) { draw_list(); if (M.cur[0]) draw_head(); } }
}

/* ---------------------------------------------------------------- what is done */
static uint32_t about_tick(int got) { (void)got; poll(); return 50000; }
static void copy_msg(uint32_t id)
{
	struct tl_msg *m = tl_find_msg(&M, id);
	char b[300];
	if (!m) return;
	words(m->what, m->info, b, sizeof b);
	const char *s = m->text[0] ? m->text : b;
	size_t l = strlen(s) * 4 / 3 + 5;       /* an emoji is a byte longer than its picture's code */
	char *o = malloc(l);
	if (!o) return;
	tl_true(o, l, s, 0);
	mv_clip_put("text/plain;charset=utf-8", o, (uint32_t)strlen(o));
	free(o);
}
static void leave(void)
{
	int left = 0, down = 0;
	for (int i = 0; i < nouts; i++) left += !outs[i].id;
	for (int i = 0; i < ndowns; i++) down += downs[i].state == D_WANT;
	if (!left && !down) { quit = 1; return; }
	const char *b[] = { T(130, "Close"), T(131, "Wait") };
	a_quit = mv_ui_alert(u, T(0, "Telega"), left ? T(132, "Not all messages are sent. Close anyway?") : T(165, "A file is still being taken. Close anyway?"), b, 2);
}
static void typed(void)                 /* the fields changed: by a key, by the menu */
{
	static char f[sizeof find];
	if (e_field) { mv_ui_text_get(u, e_field, draft, sizeof draft); mv_ui_enable(u, e_send, draft[strspn(draft, " ")] != 0); }
	if (!e_find) return;
	mv_ui_text_get(u, e_find, f, sizeof f);
	if (strcmp(f, find)) { strcpy(find, f); top = 0; draw_list(); }
}
static void act(uint32_t id)
{
	int f = failed();
	switch (id) {
	case A_PAIR:
		draft_keep();
		pairing = 1;
		pair_note[0] = typed_code[0] = 0;
		snprintf(typed_gate, sizeof typed_gate, "%s", gate[0] ? gate + 7 : "");
		build(0);
		break;
	case A_NOW: soon = 1; hold_ms = 0; break;
	case A_QUIT: leave(); break;
	case A_CUT: mv_ui_edit(u, MV_UI_CUT); typed(); break;
	case A_COPY: mv_ui_edit(u, MV_UI_COPY); break;
	case A_PASTE: mv_ui_edit(u, MV_UI_PASTE); typed(); break;
	case A_ALL: mv_ui_edit(u, MV_UI_ALL); break;
	case A_FIND: if (e_find) { mv_ui_focus(u, e_find); in_find = 1; } break;
	case A_REPLY: reply_step(-1); break;
	case A_AGAIN: if (f >= 0) again(f); break;
	case A_DROP: if (f >= 0) take_back(f); break;
	case A_PREV: step(-1); break;
	case A_NEXT: step(1); break;
	case A_M_REPLY: if (menu_on > 0) reply_to((uint32_t)menu_on); break;
	case A_M_COPY: if (menu_on > 0) copy_msg((uint32_t)menu_on); break;
	case A_M_AGAIN: if (menu_on < 0 && -1 - menu_on < nouts && outs[-1 - menu_on].bad) again((int)(-1 - menu_on)); break;
	case A_M_DROP: if (menu_on < 0 && -1 - menu_on < nouts) { int i = (int)(-1 - menu_on); if (outs[i].bad) take_back(i); else if (outs[i].path) file_stop(i); } break;
	case A_M_TAKE: if (menu_on > 0) take((uint32_t)menu_on); break;
	case A_HELP: {
		char b[700];
		const char *ok[] = { "OK" };
		snprintf(b, sizeof b, "%s\n%s\n%s\n%s\n%s", T(81, "1.  Start the gateway of Burrow on your computer and open its page."), T(82, "2.  Sign in to Telegram there: the number, the code, the password."),
		         T(83, "3.  The gateway shows a code for Malvina. Type it here, once."), T(84, "The phone number and the password are never typed on Malvina and do not come here."),
		         T(85, "The messages come from the gateway unencrypted: only in your home network."));
		mv_ui_alert(u, T(116, "How to connect"), b, ok, 1);
		break;
	}
	case A_ABOUT: {
		const char *const what[] = { T(133, "The chats of Telegram through the gateway on your computer"), T(86, "An unofficial client: it uses the Telegram API."), 0 };
		mv_about_show(&(struct mv_about){ .title = T(117, "About"), .name = T(0, "Telega"), .version = T(134, "Version %s"), .what = what, .tick = about_tick });
		break;
	}
	}
}
static void ui_act(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_ANSWER) { if (a->id == a_quit && a_quit) { a_quit = 0; if (a->value == 0) quit = 1; } else if (a->id == a_file && a_file > 0) { a_file = 0; if (a->value == 0) file_send(); if (e_field) mv_ui_focus(u, e_field); } return; }
	if (a->id == e_field && e_field) {
		if (a->what == MV_UI_ENTER) send_line();
		else if (a->what == MV_UI_EDIT) { in_find = 0; typed(); }
	} else if (a->id == e_plus && e_plus) { if (a->what == MV_UI_PRESS) file_ask(); }
	else if (a->id == e_send && e_send) { if (a->what == MV_UI_PRESS) { send_line(); if (e_field) mv_ui_focus(u, e_field); } }
	else if (a->id == e_find && e_find) {
		if (a->what == MV_UI_EDIT) { in_find = 1; typed(); }
	} else if (pairing && !pair_run && ((a->id == e_pair && a->what == MV_UI_PRESS) || (a->id == e_code && a->what == MV_UI_ENTER))) pair_ask();
	else if (a->id == e_gate && e_gate && a->what == MV_UI_ENTER) mv_ui_focus(u, e_code);
	else if (a->id == e_back && e_back && a->what == MV_UI_PRESS && pair_run != 2) { pairing = pair_run = 0; soon = 1; build(1); }
}
static void fonts(void)
{
	th_font(&r11, 0, 11, 0);
	th_font(&b11, 0, 11, MV_FONT_BOLD);
	th_font(&r12, 0, 12, 0);
	th_font(&b12, 0, 12, MV_FONT_BOLD);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b14, 0, 14, MV_FONT_BOLD);
	th_font(&b15, 0, 15, MV_FONT_BOLD);
}
static void roll(int32_t d) { int32_t s = scroll; scroll += d; if (scroll < 0) scroll = 0; if (scroll != s) draw_talk(); }
static int own_key(const struct mv_event *e)    /* 1: taken */
{
	uint32_t k = e->key, m = e->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI);
	if (pairing) return 0;
	if (k == 0x28 && !m && in_find) { if (find[0] && nlist) go(M.chat[list[0]]->id); return 1; }
	if (k == 0x2B && !m && e_field) {               /* Tab: the search, the field, the button if there is a text, «+» */
		static int at;
		int all = draft[strspn(draft, " ")] ? 4 : 3;
		if (in_find) at = 0;
		else if (at == 0) at = 1;
		at = (at + (e->mods & MV_MOD_SHIFT ? all - 1 : 1)) % all;
		in_find = at == 0;
		return 0;
	}
	if ((k == 0x4B || k == 0x4E) && !m) { roll(k == 0x4B ? talk_h() - 60 : 60 - talk_h()); return 1; }
	if (k == 0x4D && m == MV_MOD_CTRL) { roll(-scroll); return 1; }
	if (k == 0x51 && m == MV_MOD_CTRL) { if (reply) reply_step(1); return 1; }
	if (k == 0x29 && !m) {
		if (reply) reply_to(0);
		else if (find[0]) { find[0] = 0; mv_ui_text(u, e_find, ""); draw_list(); }
		return 1;
	}
	if (m == MV_MOD_ALT && k >= 0x1E && k <= 0x26) { list_make(); if ((int)(k - 0x1E) < nlist) go(M.chat[list[k - 0x1E]]->id); return 1; }     /* Alt+1..9 */
	return 0;
}
static int own_click(const struct mv_event *e)
{
	int32_t h = wh - FOOT;
	if (pairing || e->y >= h) return 0;
	if (e->button == 1) in_find = e->x < SIDE_W && e->y < LIST_Y;
	if (e->x < SIDE_W && e->y >= LIST_Y) {
		int k = (e->y - LIST_Y) / ROW + top;
		if (e->button == 1 && k < nlist && strcmp(M.chat[list[k]]->id, M.cur)) go(M.chat[list[k]]->id);
		return 1;
	}
	if (e->x < SIDE_W || !M.cur[0]) return 0;
	if (reply && e->button == 1 && e->y >= h - LINE_W - BAR && e->y < h - LINE_W) { if (e->x >= ww - 34) reply_to(0); return 1; }
	if (e->y <= HEAD || e->y >= HEAD + 1 + talk_h()) return 0;
	if (e->button == 1 && scroll > 40 && e->y >= HEAD + 1 + talk_h() - 26 && e->x >= ww - 180) { roll(-scroll); return 1; }
	if (talk_note[0] || need_last) return 1;
	long hit = 0;
	walk(talk_y(walk(0, 0, 0, 0)), 0, e->y, &hit);
	struct tl_msg *hm = hit > 0 ? tl_find_msg(&M, (uint32_t)hit) : 0;
	if (hm && e->button == 1) {             /* a file, a photo: a click on it */
		struct view v;
		of_msg(hm, &v);
		layout(&v);
		if (v.flags & TL_SYSTEM || e->x < bub_x(&v) || e->x >= bub_x(&v) + L.bw) return 1;
		if (L.file) take(hm->id);
		else if (L.ph) {
			struct pic *p = pic_of(M.cur, hm->id);
			if (p && p->state == P_BAD) { p->state = P_WANT; p->tries = 0; draw_talk(); }
			else if (!big_id) { strcpy(big_chat, M.cur); big_id = hm->id; draw_foot(); }
		}
		return 1;
	}
	if (hit > 0 && e->button == 2) {
		struct down *d = down_of((uint32_t)hit);
		struct mv_menu_item m[3] = { { T(135, "Answer"), A_M_REPLY, may_write() ? 0 : MV_MENU_OFF, 0, 0, 0, 0, 0, 0 }, { T(136, "Copy the text"), A_M_COPY, 0, 0, 0, 0, 0, 0, 0 },
			{ d && d->state == D_WANT ? T(166, "Do not take the file") : T(167, "Take to SD2"), A_M_TAKE, 0, 0, 0, 0, 0, 0, 0 } };
		menu_on = hit;
		mv_menu_popup(w, m, hm && !strcmp(hm->what, "file") ? 3 : 2, e->x, e->y);
	} else if (hit < 0 && outs[-1 - hit].path && !outs[-1 - hit].bad) {
		struct mv_menu_item m[1] = { { T(168, "Do not send the file"), A_M_DROP, outs[-1 - hit].id ? MV_MENU_OFF : 0, 0, 0, 0, 0, 0, 0 } };
		menu_on = hit;
		mv_menu_popup(w, m, 1, e->x, e->y);
	} else if (hit < 0 && outs[-1 - hit].bad) {
		struct mv_menu_item m[2] = { { T(111, "Send again"), A_M_AGAIN, 0, 0, 0, 0, 0, 0, 0 }, { T(112, "Take back what is not sent"), A_M_DROP, 0, 0, 0, 0, 0, 0, 0 } };
		menu_on = hit;
		mv_menu_popup(w, m, 2, e->x, e->y);
	}
	return 1;
}
int main(void)
{
	l10n_cat = mv_cat_open("telega");
	tl_emoji = emoji_bin;
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Telega"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR | MV_WIN_RESIZE | MV_WIN_VISIBILITY, MV_FMT_RGB565, 255, 600, 400 };
	if (!(w = mv_win_open(&n))) return 1;
	resize(CW, CH);
	memcpy(N.url, "N:", 2);
	cfg_read();
	snprintf(typed_gate, sizeof typed_gate, "%s", gate[0] ? gate + 7 : "");
	if (!net_start()) return 1;
	build(1);
	struct mv_event ev = { .size = sizeof ev };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		uint32_t t = mv_ui_timeout(u), t1 = N.kind != Q_NONE ? 20000 : 100000;
		int got = mv_event(&ev, t < t1 ? t : t1) == 1;
		if (th_new()) { fonts(); unmeasured(); draft_keep(); build(1); }
		poll();
		if (quit) break;
		if (!got) { if (mv_ui_event(u, 0, &a) == 1) ui_act(&a); continue; }
		if (ev.win != w) { if (mv_ui_event(u, &ev, &a) == 1) ui_act(&a); continue; }     /* its alert */
		switch (ev.type) {
		case MV_EV_CLOSE: leave(); break;
		case MV_EV_MENU: act(ev.key); break;
		case MV_EV_RESIZE: draft_keep(); resize(ev.w, ev.h); unmeasured(); build(1); break;
		case MV_EV_VISIBLE: seen = ev.key != 0; if (seen) soon = 1; break;
		case MV_EV_KEY_DOWN: if (!own_key(&ev) && mv_ui_event(u, &ev, &a) == 1) ui_act(&a); break;
		case MV_EV_WHEEL:
			if (pairing) break;
			if (ev.x < SIDE_W) { top += ev.dy > 0 ? -2 : 2; draw_list(); }
			else roll(ev.dy > 0 ? 60 : -60);
			break;
		case MV_EV_BUTTON_DOWN: if (own_click(&ev)) break;
			/* fall through */
		default:
			if (ev.type == MV_EV_FOCUS_IN) focused = 1, soon = 1;
			if (ev.type == MV_EV_FOCUS_OUT) focused = 0;
			if (mv_ui_event(u, &ev, &a) == 1) ui_act(&a);
		}
	}
	if (key[0]) cfg_write();
	net_end();
	opened_drop();
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
