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
struct out { char chat[TL_ID], nonce[17]; uint32_t reply, time, id; char *text; int part, fails, bad; uint32_t wait; };    /* bad: TL_E_..., why it did not go; id: it went */
static struct out outs[OUTS];
static int nouts;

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
enum { Q_NONE, Q_PAIR, Q_SINCE, Q_LAST, Q_OLDER, Q_INFO, Q_READ, Q_SEND };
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
} N;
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
		N.n = 0;
		if (network_init() != FN_ERR_OK || network_open(N.url, OPEN_MODE_READ, OPEN_TRANS_NONE) != FN_ERR_OK) N.code = fn_network_error ? fn_network_error : NETWORK_ERROR_GENERAL;
		else {
			while (N.n < ANSWER && (k = network_read_nb("N:", N.b + N.n, (uint16_t)(ANSWER - N.n > 4096 ? 4096 : ANSWER - N.n))) > 0) N.n += (uint32_t)k;
			if (k < 0) N.code = fn_network_error ? fn_network_error : NETWORK_ERROR_GENERAL;
		}
		N.b[N.n] = 0;
		network_close("N:");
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
	N.done = 0;
	N.go = 1;
	mv_signal(N.tid, N.mask);
}
static void net_cut(void)               /* what is being asked: given up */
{
	if (N.kind == Q_NONE || N.done) return;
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
static int32_t text(mv_font_t *f, int32_t x, int32_t y, const char *s, int32_t maxw, uint32_t c)        /* cut with "…"; its width */
{
	int32_t tw = mv_text_width(f, s, -1);
	if (tw <= maxw) { mv_text(os, f, x, y, s, -1, c); return tw; }
	int32_t e = mv_text_width(f, "…", -1), n = maxw > e ? mv_text_fit(f, s, -1, maxw - e) : 0;
	while (n > 0 && s[n - 1] == ' ') n--;
	tw = mv_text(os, f, x, y, s, n, c);
	mv_text(os, f, x + tw, y, "…", -1, c);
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
		mv_text(os, b15, 25 - mv_text_width(b15, n1, -1) / 2, y + 26, n1, -1, WHITE);
		if (c->time && now() / 86400 == c->time / 86400) clock_of(c->time, t, sizeof t);
		else if (c->time) day_of(c->time, t, sizeof t);
		int32_t tw = mv_text_width(r11, t, -1);
		mv_text(os, r11, SIDE_W - 12 - tw, y + 16, t, -1, on ? WHITE : C_OFF);
		text(b13, 48, y + 17, name, SIDE_W - 68 - tw, on ? WHITE : C_TXT);
		if (c->unread > 0) {
			snprintf(badge, sizeof badge, c->unread > 999 ? "999+" : "%d", (int)c->unread);
			bw = mv_text_width(b11, badge, -1) + 10;
			fill(SIDE_W - 12 - bw, y + 22, bw, 15, c->flags & TL_MUTED ? C_QUIET : C_BADGE);
			mv_text(os, b11, SIDE_W - 7 - bw, y + 34, badge, -1, WHITE);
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
	if (pairing) { dot = C_BAD; snprintf(b, sizeof b, "%s", T(60, "No gateway")); }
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
	int32_t rw = mv_text_width(r12, r, -1);
	fill(12, y + 9, 7, 7, dot);
	text(r12, 26, y + 17, b, ww - 26 - 24 - rw, C_DIM);
	mv_text(os, r12, ww - 12 - rw, y + 17, r, -1, C_DIM);
	show(0, y, ww, FOOT);
}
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
struct view { uint32_t flags, time; const char *who, *what, *info, *rwho, *rwhat, *rtext, *text; int answers, state; const struct out *o; };
#define LMAX 300
static struct {
	int n, one, file, name;         /* rows; the time stands in the last one */
	int32_t bw, h, foot;
	struct { const char *s; int32_t len; } ln[LMAX];
	char what[300], time[100], reply[200];
	uint32_t tc;
} L;
static int32_t talk_h(void) { return wh - FOOT - LINE_W - (reply ? BAR : 0) - HEAD - 1; }
static void of_msg(const struct tl_msg *m, struct view *v)
{
	*v = (struct view){ m->flags, m->time, m->who, m->what, m->info, m->rwho, m->rwhat, m->rtext, m->text, m->reply != 0, 0, 0 };
}
static void of_out(const struct out *o, struct view *v)
{
	struct tl_msg *m = o->reply ? tl_find_msg(&M, o->reply) : 0;
	*v = (struct view){ TL_MINE, o->time, "", "", "", m ? m->who : "", m ? m->what : "", m ? m->text : "", o->text, o->reply != 0, 1, o };
}
static void rows(mv_font_t *f, const char *s, int32_t width, int32_t *tw)
{
	while (L.n < LMAX) {
		int32_t end = (int32_t)strcspn(s, "\n"), n = mv_text_fit(f, s, end, width);
		if (n < end) {                          /* at a space if there is one in the row */
			int32_t sp = n;
			while (sp > 0 && s[sp] != ' ') sp--;
			if (sp > 0) n = sp;
			else if (n <= 0) { n = 1; while (n < end && ((uint8_t)s[n] & 0xC0) == 0x80) n++; }
		}
		int32_t x = mv_text_width(f, s, n);
		L.ln[L.n].s = s;
		L.ln[L.n++].len = n;
		if (x > *tw) *tw = x;
		s += n;
		if (*s == ' ') s++;
		if (!*s) break;
		if (*s == '\n' && n == end) s++;
	}
}
static void layout(const struct view *v)
{
	int32_t cw = ww - SIDE_W, width = cw - 120 < 330 ? cw - 120 : 330, tw = 0;
	struct tl_chat *c = tl_find_chat(&M, M.cur);
	char t[8];
	L.n = 0;
	L.tc = C_OFF;
	words(v->what, v->info, L.what, sizeof L.what);
	if (v->flags & TL_SYSTEM) { L.h = 22; return; }
	L.file = !strcmp(v->what, "file");
	L.name = c && c->kind == 'g' && !(v->flags & TL_MINE) && v->who[0];
	if (!L.file && L.what[0]) {
		uint32_t a;
		if (!strcmp(v->what, "photo")) { const char *b = tl_info(v->info, &a); size_t k = strlen(L.what); if (a) snprintf(L.what + k, sizeof L.what - k, " %u × %s", (unsigned)a, b); }
		rows(r13, L.what, width, &tw);
	}
	if (v->text[0]) rows(r13, v->text, width, &tw);
	if (L.file && tw < 210) tw = 210;
	clock_of(v->time, t, sizeof t);
	if (!v->state) snprintf(L.time, sizeof L.time, "%s%s%s", v->flags & TL_EDITED ? T(70, "edited") : "", v->flags & TL_EDITED ? " " : "", t);
	else if (!v->o->bad) { L.tc = C_WARN; snprintf(L.time, sizeof L.time, "%s", T(71, "sending…")); }
	else { L.tc = C_BAD; snprintf(L.time, sizeof L.time, T(72, "not sent: %s"), why_not(v->o->bad, v->o->wait)); }
	int32_t tk = v->flags & TL_MINE && !v->state ? 16 : 0;
	L.foot = mv_text_width(r11, L.time, -1) + tk + 10;
	if (L.name) { int32_t x = mv_text_width(b12, v->who, -1); if (x > width) x = width; if (x > tw) tw = x; }
	if (v->answers) {
		char q[80];
		words(v->rwhat, "", q, sizeof q);
		snprintf(L.reply, sizeof L.reply, "%s", v->rtext[0] ? v->rtext : q[0] ? q : "…");
		L.reply[strcspn(L.reply, "\n")] = 0;
		int32_t x = 12 + mv_text_width(r12, L.reply, -1), y = 12 + mv_text_width(b12, v->rwho[0] ? v->rwho : T(52, "You"), -1);
		if (y > x) x = y;
		if (x > width) x = width;
		if (x > tw) tw = x;
	}
	L.one = L.file ? L.n == 0 : L.n == 1 && L.foot < 150;
	if (L.one) { int32_t x = (L.file ? 150 : mv_text_width(r13, L.ln[0].s, L.ln[0].len)) + L.foot; if (x > tw) tw = x; }
	else if (L.foot - 10 > tw) tw = L.foot - 10;
	L.bw = tw + 20;
	L.h = 10 + (L.name ? 16 : 0) + (v->answers ? 32 : 0) + (L.file ? 34 : 0) + 17 * L.n + (L.one ? 0 : 13) + 6;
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
	int32_t cw = ww - SIDE_W, tw = mv_text_width(r11, s, -1), m = cw - 40;
	text(r11, SIDE_W + (cw - (tw < m ? tw : m)) / 2, y + 12, s, m, c);
}
static void bubble(const struct view *v, int32_t y)
{
	int32_t x = SIDE_W, cw = ww - SIDE_W, mine = v->flags & TL_MINE;
	char b[300];
	if (v->flags & TL_SYSTEM) {
		snprintf(b, sizeof b, "%s: %s%s%s", v->who[0] ? v->who : T(52, "You"), L.what, L.what[0] && v->text[0] ? " " : "", v->text);
		middle(y, b, C_DIM);
		return;
	}
	int32_t bh = L.h - 6, bx = mine ? x + cw - 12 - L.bw : x + 12, yy = y + 5, in = L.bw - 20;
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
		size_of(size, b, sizeof b);
		fill(bx + 10, yy + 3, 26, 28, TINT[2]);
		mv_text(os, i > 3 ? r11 : b11, bx + 23 - mv_text_width(i > 3 ? r11 : b11, e, -1) / 2, yy + 21, e, -1, WHITE);
		text(b12, bx + 44, yy + 14, name[0] ? name : T(29, "File"), in - 34, C_TXT);
		text(r11, bx + 44, yy + 29, b, in - 34, C_DIM);
		yy += 34;
	}
	for (int i = 0; i < L.n; i++) {
		int own = L.ln[i].s >= L.what && L.ln[i].s < L.what + sizeof L.what;
		mv_text(os, r13, bx + 10, yy + 13, L.ln[i].s, L.ln[i].len, own ? C_DIM : C_TXT);
		yy += 17;
	}
	int32_t tk = mine && !v->state ? 16 : 0;
	mv_text(os, r11, bx + L.bw - 10 - tk - mv_text_width(r11, L.time, -1), y + bh - 6, L.time, -1, L.tc);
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
			int32_t sw = mv_text_width(r11, s, -1) + 16;
			fill(x + cw - sw - 12, y + h - 24, sw, 18, C_ACC);
			mv_text(os, r11, x + cw - sw - 4, y + h - 11, s, -1, WHITE);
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
enum { A_PAIR = 1, A_NOW, A_QUIT, A_CUT, A_COPY, A_PASTE, A_FIND, A_REPLY, A_AGAIN, A_DROP, A_PREV, A_NEXT, A_HELP, A_ABOUT, A_ALL, A_M_REPLY, A_M_COPY, A_M_AGAIN, A_M_DROP };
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
	e_find = e_field = e_send = e_gate = e_code = e_pair = e_back = 0;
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
			it.x = SIDE_W + 10; it.y = (int16_t)(h - 34); it.w = (int16_t)(ww - SIDE_W - 20 - 106); it.max = TL_TEXT; it.hint = T(95, "A message"); it.text = draft;
			e_field = mv_ui_add(u, &it);
			it.kind = MV_UI_BUTTON; it.x = (int16_t)(ww - 106); it.w = 96; it.max = 0; it.hint = 0; it.text = T(96, "Send"); it.flags = MV_UI_DEFAULT | (draft[0] ? 0 : MV_UI_OFF);
			e_send = mv_ui_add(u, &it);
		}
		mv_ui_focus(u, focus == 1 && e_field ? e_field : e_find);
		in_find = !(focus == 1 && e_field);
	}
	menu_set();
	if (c && !pairing) snprintf(b, sizeof b, "%s — %s", T(0, "Telega"), chat_name(c));
	else snprintf(b, sizeof b, "%s", T(0, "Telega"));
	mv_win_title(w, b);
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
static void send_line(void)
{
	if (!e_field) return;
	mv_ui_text_get(u, e_field, draft, sizeof draft);
	if (!draft[strspn(draft, " ")]) return;
	if (nouts == OUTS) { const char *ok[] = { "OK" }; mv_ui_alert(u, T(0, "Telega"), T(97, "Too much is not sent yet. Wait for the connection."), ok, 1); return; }
	struct out *o = &outs[nouts];
	memset(o, 0, sizeof *o);
	if (!(o->text = strdup(draft))) return;
	nouts++;
	strcpy(o->chat, M.cur);
	nonce(o->nonce);
	o->reply = reply;
	o->time = now();
	o->part = 1;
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
	if (o->bad != TL_E_JUNK) nonce(o->nonce);       /* the gateway remembers what it said to the old one; not reached: the same, it is sent once */
	o->part = 1;
	o->bad = o->fails = 0;
	draw_talk();
	if (menu_state() != menu_sig) menu_set();
}
static void take_back(int i)                    /* into the field, if it is empty */
{
	if (e_field) mv_ui_text_get(u, e_field, draft, sizeof draft);
	if (!draft[0]) snprintf(draft, sizeof draft, "%s", outs[i].text);
	out_drop(i);
	build(1);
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
static char asked_nonce[17];            /* of the message asked now */
static void sent_came(int r)
{
	int i = 0;
	while (i < nouts && strcmp(outs[i].nonce, asked_nonce)) i++;
	if (i == nouts) return;
	struct out *o = &outs[i];
	int l = o->part;
	if (r < 0) { if (++o->fails >= 8) o->bad = TL_E_JUNK; }
	else if (r == TL_OK) {
		o->fails = 0;
		if (l < tl_parts(strlen(o->text))) { o->part++; return; }
		o->id = M.sent;
		soon = 1;
		if (strcmp(o->chat, M.cur) || tl_find_msg(&M, o->id)) out_drop(i);
	} else if (r == TL_E_BUSY) { hold(1000); return; }
	else if (r == TL_E_AGAIN) { o->part = 1; again_all(); return; }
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
static void came(void)
{
	static const int how[] = { [Q_PAIR] = TL_WORD, [Q_SINCE] = TL_SINCE, [Q_LAST] = TL_LAST, [Q_OLDER] = TL_OLDER, [Q_INFO] = TL_WORD, [Q_READ] = TL_WORD, [Q_SEND] = TL_WORD };
	int k = N.kind, ours = !strcmp(N.chat, M.cur);
	int32_t before = k == Q_SINCE && scroll && M.nmsgs ? walk(0, 0, 0, 0) : 0;
	uint32_t had = M.nmsgs ? M.msg[M.nmsgs - 1]->id : 0;
	N.kind = Q_NONE;
	M.token[0] = 0;
	int r = N.code ? -1 : tl_answer(&M, N.b, how[k], N.chat);
	if (k == Q_PAIR) { pair_came(r); return; }
	if (pairing) return;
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
static void ask_next(void)
{
	if (pairing || !key[0] || ms() - hold_from < hold_ms) return;
	hold_ms = 0;
	struct tl_chat *c = tl_find_chat(&M, M.cur);
	if (M.epoch[0]) {
		for (int i = 0; i < nouts; i++) {
			struct out *o = &outs[i];
			if (o->bad || o->id) continue;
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
		if (c && need_old && M.nmsgs) { snprintf(URL, URL_N, "%s/g/h?k=%s&c=%s&n=30&b=%lu", gate, key, M.cur, (unsigned long)M.msg[0]->id); ask(Q_OLDER); return; }
		if (c && c->kind != 's' && (need_info || (c->kind == 'u' && seen && ms() - info_at > 60000))) {
			need_info = 0;
			info_at = ms();
			snprintf(URL, URL_N, "%s/g/i?k=%s&c=%s", gate, key, M.cur);
			ask(Q_INFO);
			return;
		}
	}
	if (!soon && !M.more && ms() - since_at < (uint32_t)(!seen ? 15000 : focused ? 2000 : 5000)) return;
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
	mv_clip_put("text/plain;charset=utf-8", s, (uint32_t)strlen(s));
}
static void leave(void)
{
	int going = 0;
	for (int i = 0; i < nouts; i++) going += !outs[i].id;
	if (!going) { quit = 1; return; }
	const char *b[] = { T(130, "Close"), T(131, "Wait") };
	a_quit = mv_ui_alert(u, T(0, "Telega"), T(132, "Not all messages are sent. Close anyway?"), b, 2);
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
	case A_M_DROP: if (menu_on < 0 && -1 - menu_on < nouts && outs[-1 - menu_on].bad) take_back((int)(-1 - menu_on)); break;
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
	if (a->what == MV_UI_ANSWER) { if (a->id == a_quit && a_quit) { a_quit = 0; if (a->value == 0) quit = 1; } return; }
	if (a->id == e_field && e_field) {
		if (a->what == MV_UI_ENTER) send_line();
		else if (a->what == MV_UI_EDIT) { in_find = 0; typed(); }
	} else if (a->id == e_send && e_send) { if (a->what == MV_UI_PRESS) { send_line(); if (e_field) mv_ui_focus(u, e_field); } }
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
	if (k == 0x2B && !m && e_field) {               /* Tab: the search, the field, the button if there is a text */
		static int at;
		int all = draft[strspn(draft, " ")] ? 3 : 2;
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
	if (hit > 0 && e->button == 2) {
		struct mv_menu_item m[2] = { { T(135, "Answer"), A_M_REPLY, may_write() ? 0 : MV_MENU_OFF, 0, 0, 0, 0, 0, 0 }, { T(136, "Copy the text"), A_M_COPY, 0, 0, 0, 0, 0, 0, 0 } };
		menu_on = hit;
		mv_menu_popup(w, m, 2, e->x, e->y);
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
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
