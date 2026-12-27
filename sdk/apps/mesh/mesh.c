/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: /disk/Programs/Mesh.mvx, «Меш-чат» (О64, the approved sketch docs/sketches/o64-mesh.png): the screen and the keyboard of
 * a Meshtastic node (LoRa) on the board's USB. At the left the nodes, the channels #, the private talks @; the talk with the fate of
 * each message at its right; the table of the nodes. The node's own name is changed in a window (О66, o66-mesh-name.png). The protocol, the talks: meshcore.c (built on the PC too: tests/o64mesh).
 * /dev/usb is read by a task of its own into a ring: the port keeps 1024 bytes, 90 ms of the line, and a drawing may take longer.
 * The port is held only while the program runs; busy (another program's) or gone: tried again every 5 s, as the node is.
 * The texts: English, the catalog "mesh". */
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
#include "meshcore.h"

static mv_catalog_t *l10n_cat;

#define CW 758                          /* the content (the sketch's window 760 x 500) */
#define CH 474
#define SIDE_W 160
#define FOOT 24                         /* the status line */
#define ROW_H 18
#define TALK_X (SIDE_W + 10)
#define COUNT_W 62                      /* the counter after the field */
#define LIVE 7200                       /* s: heard so lately, a node is there */
#define PORT_S 5                        /* the port, tried again */
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_SIDE TH(0xFFE8EBF0u, TD_SIDE)
#define C_SEP TH(0xFFD2D6DCu, TD_SEP)
#define C_BOX TH(0xFFD6DAE0u, TD_SEP)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF606874u, TD_DIM)
#define C_OFF TH(0xFFA0A6B0u, TD_OFF)
#define C_SYS TH(0xFF787E88u, TD_DIM)
#define C_GOOD TH(0xFF288250u, 0xFF6CC88Au)
#define C_WARN TH(0xFFB47814u, 0xFFE6B45Au)
#define C_BAD TH(0xFFB4342Cu, 0xFFF08078u)
#define C_ME TH(0xFF2E6EBEu, 0xFF78B0F4u)
#define C_WHO TH(0xFF1E828Cu, 0xFF64C8D0u)
#define C_ACC 0xFF384E88u
#define C_BADGE 0xFFD65A28u

static mv_win_t *w;
static mv_ui_t *u;
static mv_surface_t *os;                /* the window's picture: drawn here, then copied */
static mv_font_t *r11, *r12, *b12, *r13, *b13, *b15;
static int32_t ww = CW, wh = CH;
static int quit;
static struct mc *M;
#define NODES MC_ALL
static uint32_t cur = NODES;            /* what is shown: a talk's key or the nodes */
static int scroll;                      /* the talk: rows up from its end */
static int met;                         /* the settings came once: the talks are there */
static int was_link = MC_NONE;
static char draft[MC_SEND + 1];
static int32_t e_field, e_table, e_write, e_check;
static uint32_t rows[MC_NODES];         /* the table's: node numbers */
static int nrows;
static uint32_t node_sel;
static int64_t fixed_now;               /* MESH_NOW: seconds since 1970 (the test's frames) */

static uint32_t now(void) { return (uint32_t)(fixed_now ? fixed_now : mv_clock()); }
static uint32_t ms(void) { return (uint32_t)(mv_time_us() / 1000); }

/* ---------------------------------------------------------------- the card: mesh.cfg, the talk shown last; the history */
static char dir[40], cfg[60];           /* the settings' folder, mesh.cfg in it */
static int card;                        /* /malvina on SD2: the history is kept */
static uint32_t last = NODES;           /* shown again when the node has come; NODES: the first channel */
static void cfg_read(void)
{
	struct mv_stat st = { .size = sizeof st };
	card = mv_stat("/sd2/malvina", &st) == 0;
	snprintf(dir, sizeof dir, "%s", card ? "/sd2/malvina/Settings" : "/disk/System/Settings");
	snprintf(cfg, sizeof cfg, "%s/mesh.cfg", dir);
	char b[200];
	int32_t fd = mv_open(cfg, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return;
	b[n] = 0;
	const char *p = strstr(b, "talk = ");
	if (p && p[7] >= '0' && p[7] <= '9') last = (uint32_t)strtoul(p + 7, 0, 10);
}
static void cfg_write(void)
{
	char b[200];
	if (!met || cur == last || cur == NODES) return;
	int n = snprintf(b, sizeof b, "# «Меш-чат»: the talk shown last (below 8: a channel, else a node)\ntalk = %lu\n", (unsigned long)cur);
	mv_mkdir(dir, 0755);
	int32_t fd = mv_open(cfg, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
}


/* The history: a file for each node of ours, /sd2/malvina/Mesh/<its number>.txt, lines of meshcore's mc_line. Written at once, at the
 * file's end; read when the node has come. It grows: over HIST_MAX it is written anew from what is in the memory (the last 400). */
#define HIST "/sd2/malvina/Mesh"
#define HIST_MAX 200000
static uint32_t hist_of;                /* whose is read: a node's number */
static char hist[48];
static void hist_put(uint32_t closed, int anew)         /* what is not in the file yet (anew: all); closed: this talk is */
{
	char b[MC_LINE], to[60];
	int32_t fd = -1;
	if (!card || !hist_of) return;
	snprintf(to, sizeof to, "%s%s", hist, anew ? ".new" : "");
	for (int i = 0; i <= M->nmsgs; i++) {
		struct mc_msg *g = i < M->nmsgs ? mc_msg_at(M, i) : 0;
		int n;
		if (g ? g->state == MC_NOTE || (!anew && g->kept == g->state + 1) : !closed) continue;
		if (fd < 0) {
			mv_mkdir(HIST, 0755);
			if ((fd = mv_open(to, MV_O_WRONLY | MV_O_CREAT | (anew ? MV_O_TRUNC : MV_O_APPEND), 0644)) < 0) return;
		}
		if (!g) n = snprintf(b, sizeof b, "c %lx", (unsigned long)closed);
		else n = g->kept && !anew ? mc_line_state(g, b) : mc_line(g, b);
		b[n++] = '\n';
		if (mv_write(fd, b, (uint32_t)n) != n) { mv_close(fd); return; }
		if (g) g->kept = (uint8_t)(g->state + 1);
	}
	if (fd < 0) return;
	if (mv_close(fd) == 0 && anew) mv_rename(to, hist);
}
static void hist_get(void)
{
	static char b[4096], ln[2 * MC_LINE];
	uint32_t n = 0, all = 0;
	int32_t k;
	char to[60];
	if (hist_of) mc_forget(M);
	hist_of = M->my;
	snprintf(hist, sizeof hist, HIST "/%08lx.txt", (unsigned long)hist_of);
	if (!card) return;
	int32_t fd = mv_open(hist, MV_O_RDONLY, 0);
	if (fd < 0) {                           /* the power went between the two steps of a rename */
		snprintf(to, sizeof to, "%s.new", hist);
		if (mv_rename(to, hist) == 0) fd = mv_open(hist, MV_O_RDONLY, 0);
	}
	if (fd < 0) return;
	while ((k = mv_read(fd, b, sizeof b)) > 0) {
		all += (uint32_t)k;
		for (int32_t i = 0; i < k; i++) {
			if (b[i] != '\n') { if (n < sizeof ln - 1) ln[n++] = b[i]; continue; }
			ln[n] = 0;
			n = 0;
			mc_line_in(M, ln);
		}
	}
	mv_close(fd);
	if (n && (fd = mv_open(hist, MV_O_WRONLY | MV_O_APPEND, 0)) >= 0) { mv_write(fd, "\n", 1); mv_close(fd); }     /* a line cut by the power: the next begins anew */
	for (int i = 0; i < M->nmsgs; i++) {
		struct mc_msg *g = mc_msg_at(M, i);
		if (g->kept && g->state == MC_SENDING) { g->state = MC_FAILED; g->err = MC_E_TIMEOUT; }         /* nobody waits for it any more */
	}
	if (all > HIST_MAX) hist_put(0, 1);
}

/* ---------------------------------------------------------------- the port */
#define RING 16384
static struct {
	int32_t fd;                     /* < 0: not ours, why */
	volatile int stop, ended;
	volatile uint32_t head, tail;
	mv_tid_t tid;
	uint32_t tried;
	uint8_t b[RING];
} P = { .fd = -1 };
static int32_t port_task(void *arg)
{
	static uint8_t b[512];
	(void)arg;
	while (!P.stop) {
		int32_t n = mv_read(P.fd, b, sizeof b);
		if (n < 0 && n != MV_EINTR && n != MV_EAGAIN) break;
		for (int32_t i = 0; i < n && P.head - P.tail < RING; i++) { P.b[P.head % RING] = b[i]; P.head++; }
		mv_sleep_us(10000);                     /* by pieces, not a byte at a time */
	}
	P.ended = 1;
	return 0;
}
static int port_out(void *ctx, const uint8_t *b, int n) { (void)ctx; return P.fd < 0 ? -1 : (int)mv_write(P.fd, b, (uint32_t)n); }
static void port_close(void)
{
	int32_t code;
	if (P.tid > 0) {
		P.stop = 1;
		mv_signal(P.tid, MV_SIG_BREAK);
		if (mv_task_wait(P.tid, &code, 3000000) != 0) mv_task_kill(P.tid);
	}
	P.tid = 0;
	if (P.fd >= 0) mv_close(P.fd);
	P.fd = -1;
}
static void port_open(void)
{
	P.tried = ms();
	P.fd = mv_open("/dev/usb", MV_O_RDWR, 0);
	if (P.fd < 0) return;
	P.stop = P.ended = 0;
	P.head = P.tail = 0;
	struct mv_spawn sp = { sizeof sp, port_task, 0, 4096, MV_PRI_NORMAL + 1, { 0 }, "mesh port" };
	P.tid = mv_task_spawn(&sp);
	if (P.tid <= 0) { port_close(); P.fd = MV_ENOMEM; return; }
	mc_ask(M, ms());
}

/* ---------------------------------------------------------------- the texts */
static void hhmm(uint32_t t, char b[8])
{
	int64_t s = (int64_t)t, d = (int64_t)now();
	s += mv_tz_offset(s);
	d += mv_tz_offset(d);
	uint32_t m = (uint32_t)(s / 60 % 1440);
	if (s / 86400 != d / 86400) {           /* another day: its date (the days from 1 March 1600, the leap year's end) */
		uint32_t z = (uint32_t)(s / 86400) + 135080, y, n;
		z %= 146097;
		y = (z - z / 1460 + z / 36524 - z / 146096) / 365;
		z -= 365 * y + y / 4 - y / 100;
		n = (5 * z + 2) / 153;
		snprintf(b, 8, "%02u.%02u", (unsigned)(z - (153 * n + 2) / 5 + 1), (unsigned)(n < 10 ? n + 3 : n - 9));
		return;
	}
	snprintf(b, 8, "%02u:%02u", (unsigned)(m / 60), (unsigned)(m % 60));
}
static void snr_text(int v, char *b, size_t n) { int a = v < 0 ? -v : v; snprintf(b, n, "%s%d.%d", v < 0 ? "-" : "", a / 10, a % 10); }
static void ago(uint32_t t, char *b, size_t n)
{
	uint32_t s = now() - t;
	if (!t) { b[0] = 0; return; }
	if (s >= 0x80000000u || s < 60) snprintf(b, n, "%s", T(60, "now"));
	else if (s < 3600) snprintf(b, n, T(61, "%u min ago"), (unsigned)(s / 60));
	else if (s < 86400) snprintf(b, n, T(62, "%u h ago"), (unsigned)(s / 3600));
	else if (s < 172800) snprintf(b, n, "%s", T(63, "yesterday"));
	else snprintf(b, n, T(64, "%u d ago"), (unsigned)(s / 86400));
}
static const char *why_not(int e)
{
	static char b[60];
	switch (e) {
	case MC_E_TIMEOUT: case MC_E_NOACK: case 1: case 8: return T(70, "not delivered: no answer");
	case MC_E_NOPKI: case MC_E_NOKEY: case MC_E_NOKEY_OURS: return T(71, "not delivered: no key yet");
	case MC_E_NOCHAN: return T(72, "not delivered: no common channel");
	case MC_E_LONG: return T(73, "not sent: too long");
	case MC_E_DUTY: case 38: return T(74, "not sent: the air time is used up");
	case MC_E_LINK: return T(75, "not sent: no node");
	}
	snprintf(b, sizeof b, T(76, "not delivered: error %d"), e);
	return b;
}
static void note_of(const struct mc_msg *g, char *b, size_t n, uint32_t *c)     /* at the right of a message */
{
	*c = C_OFF;
	b[0] = 0;
	switch (g->state) {
	case MC_SENDING: *c = C_WARN; snprintf(b, n, "%s", T(77, "sending…")); return;
	case MC_AIR: *c = C_GOOD; snprintf(b, n, "%s", T(78, "on the air")); return;
	case MC_DONE: *c = C_GOOD; snprintf(b, n, "%s", T(79, "delivered")); return;
	case MC_FAILED: *c = C_BAD; snprintf(b, n, "%s", why_not(g->err)); return;
	case MC_NOTE: return;
	}
	if (g->hops == 0) snprintf(b, n, "%s", T(80, "directly"));
	else if (g->hops < 255) snprintf(b, n, P(81, g->hops, "%d hop", "%d hops"), g->hops);
	if (g->has_snr) {
		char s[12];
		size_t l = strlen(b);
		snr_text(g->snr, s, sizeof s);
		snprintf(b + l, n - l, "%sSNR %s", l ? ", " : "", s);
	}
}
static const char *msg_text(const struct mc_msg *g)
{
	return g->state == MC_SEALED ? T(84, "(a message your node could not open: it does not know the sender's key yet)") : g->text;
}

/* ---------------------------------------------------------------- drawing */
static void fill(int32_t x, int32_t y, int32_t cw, int32_t ch, uint32_t c) { mv_rect_t r = { x, y, cw, ch }; mv_fill(os, &r, c); }
static void box(int32_t x, int32_t y, int32_t cw, int32_t ch, uint32_t bg)
{
	fill(x, y, cw, ch, bg);
	mv_rect_t r = { x, y, cw, ch };
	mv_frame(os, &r, C_BOX);
}
static int batch;                       /* draw_all: the window at once at its end */
static void show(int32_t x, int32_t y, int32_t cw, int32_t ch)
{
	if (batch) return;
	mv_surface_t *s = mv_win_surface(w);
	mv_rect_t r = { x, y, cw, ch };
	if (s) mv_copy(s, x, y, os, &r);
	mv_win_update(w, &r);
}
static int ready(void) { return M->link == MC_READY; }
static int nodeless(void) { return cur == NODES && !met; }      /* the page «Подключите узел» */
static int nside(void) { return 1 + (met ? M->ntalks : 0); }
static uint32_t side_key(int k) { return k ? M->talk[k - 1].key : NODES; }
static const char *talk_name(uint32_t key, char b[40]) { return key < MC_CHANS ? mc_chan_name(M, (int)key) : mc_name(M, key, b); }
static void draw_side(void)
{
	int32_t h = wh - FOOT;
	char nb[40], badge[8];
	fill(0, 0, SIDE_W - 1, h, C_SIDE);
	fill(SIDE_W - 1, 0, 1, h, C_SEP);
	for (int k = 0; k < nside(); k++) {
		int32_t y = 8 + k * 24, bw = 0;
		uint32_t key = side_key(k);
		int sel = key == cur, unread = k ? M->talk[k - 1].unread : 0;
		if (y + 22 > h) break;
		if (sel) fill(4, y, 151, 22, C_ACC);
		uint32_t mc = sel ? 0xFFFFFFFFu : C_DIM;
		if (!k) {                               /* three joined dots */
			fill(12, y + 12, 4, 4, mc);
			fill(20, y + 12, 4, 4, mc);
			fill(16, y + 5, 4, 4, mc);
		} else mv_text(os, b13, 12, y + 16, key < MC_CHANS ? "#" : "@", -1, mc);
		if (unread) {
			snprintf(badge, sizeof badge, "%d", unread);
			bw = mv_text_width(b12, badge, -1) + 10;
		}
		const char *name = k ? talk_name(key, nb) : T(1, "Nodes");
		mv_font_t *f = unread ? b13 : r13;
		mv_text(os, f, 30, y + 16, name, mv_text_fit(f, name, -1, 150 - 30 - (bw ? bw + 4 : 0)), sel ? 0xFFFFFFFFu : C_TXT);
		if (bw) {
			fill(150 - bw, y + 4, bw, 15, C_BADGE);
			mv_text(os, b12, 155 - bw, y + 16, badge, -1, 0xFFFFFFFFu);
		}
	}
	show(0, 0, SIDE_W, h);
}
static void draw_foot(void)
{
	char b[200], r[80] = "", nb[40];
	int32_t y = wh - FOOT;
	uint32_t dot = C_BAD;
	fill(0, y, ww, FOOT, C_PAGE);
	fill(0, y, ww, 1, C_SEP);
	if (ready() || M->restart) {
		int live = 0;
		for (int i = 0; i < M->nnodes; i++) {
			uint32_t t = mc_heard(M, &M->node[i]);
			live += M->node[i].num != M->my && t && now() - t + 60 < LIVE + 60;
		}
		snprintf(r, sizeof r, T(11, "nodes: %d, on the air: %d"), M->nnodes, live);
	}
	if (M->restart) {
		dot = C_WARN;
		snprintf(b, sizeof b, "%s", T(17, "The node restarts…"));
	} else if (ready()) {
		struct mc_node *me = mc_node_of(M, M->my);
		dot = *mc_region(M) ? C_GOOD : C_WARN;
		snprintf(b, sizeof b, "%s%s%s%s%s%s, %s, %s", mc_name(M, M->my, nb), me && me->sname[0] ? " (" : "", me ? me->sname : "", me && me->sname[0] ? ")" : "",
		         M->hw_env[0] ? ", " : "", M->hw_env, *mc_region(M) ? mc_region(M) : T(10, "no region set"), mc_preset(M));
	} else if (M->link == MC_ASKED) {
		dot = C_WARN;
		snprintf(b, sizeof b, "%s", T(12, "The node answers, its settings come…"));
	} else {
		snprintf(b, sizeof b, "%s", P.fd == MV_EBUSY ? T(13, "The USB port is taken by another program") : P.fd < 0 ? T(14, "No USB port: an old version of the core")
		         : T(15, "The node does not answer"));
		if (P.fd != MV_ENODEV) snprintf(r, sizeof r, "%s", T(16, "asked every 5 s"));
	}
	int32_t rw = mv_text_width(r12, r, -1);
	fill(12, y + 9, 7, 7, dot);
	mv_text(os, r12, 26, y + 17, b, mv_text_fit(r12, b, -1, ww - 26 - 24 - rw), C_DIM);
	mv_text(os, r12, ww - 12 - rw, y + 17, r, -1, C_DIM);
	show(0, y, ww, FOOT);
}
static void draw_count(void)
{
	char b[24];
	int32_t x = ww - COUNT_W - 4, y = wh - FOOT - 34;
	snprintf(b, sizeof b, "%u / %d", (unsigned)strlen(draft), MC_SEND);
	fill(x, y, COUNT_W + 4, 26, C_PAGE);
	mv_text(os, r11, ww - 10 - mv_text_width(r11, b, -1), y + 16, b, -1, strlen(draft) > MC_SEND - 20 ? C_WARN : C_OFF);
	show(x, y, COUNT_W + 4, 26);
}
static void draw_nodeless(void)
{
	int32_t x = TALK_X, y = 10;
	box(x, y, ww - SIDE_W - 20, wh - FOOT - 20, C_WHITE);
	mv_text(os, b15, x + 40, y + 90, T(20, "Connect a Meshtastic node to the board's USB"), -1, C_TXT);
	const char *s[3] = { T(21, "1.  Put the antenna on: without it the node's transmitter may burn out."),
	                     T(22, "2.  Plug the node into the port of the keyboard and the mouse, or a USB hub."),
	                     T(23, "3.  The region (EU_868 and others) is set once, from a phone or a PC.") };
	for (int k = 0; k < 3; k++) mv_text(os, r13, x + 40, y + 124 + 24 * k, s[k], -1, C_TXT);
	mv_text(os, r12, x + 40, y + 210, T(24, "No other USB-UART adapter may be plugged in meanwhile."), -1, C_DIM);
}

/* a message's rows: the first after its time and name, up to its note; the rest from the text's column */
struct lay { int32_t x0, notew; int rows; int32_t cut[40]; char who[42], note[80]; uint32_t nc; };
static void layout(const struct mc_msg *g, int32_t width, struct lay *l)
{
	const char *s = msg_text(g);
	int32_t left = (int32_t)strlen(s), at = 0;
	l->who[0] = 0;
	if (g->state != MC_NOTE) mc_name(M, g->from, l->who);
	note_of(g, l->note, sizeof l->note, &l->nc);
	l->notew = l->note[0] ? mv_text_width(r11, l->note, -1) + 12 : 0;
	l->x0 = 50 + (l->who[0] ? mv_text_width(b12, l->who, -1) + 8 : 0);
	int32_t room = width - l->x0 - 10 - l->notew;
	l->rows = 0;
	while (left > 0 && l->rows < 40) {
		if (room < 40) room = 40;
		int32_t n = mv_text_fit(r12, s + at, left, room);
		if (n < left) {                         /* at a space if there is one in the row */
			int32_t sp = n;
			while (sp > 0 && s[at + sp] != ' ') sp--;
			if (sp > 0) n = sp + 1;
			else if (n <= 0) n = 1;
			while (n < left && ((unsigned char)s[at + n] & 0xC0) == 0x80) n++;
		}
		l->cut[l->rows++] = at + n;
		at += n;
		left -= n;
		room = width - 50 - 10;
	}
	if (!l->rows) l->cut[l->rows++] = 0;
}
static void talk_box(int32_t *x, int32_t *y, int32_t *bw, int32_t *bh) { *x = TALK_X; *y = 10; *bw = ww - SIDE_W - 20; *bh = wh - FOOT - 54; }
static void draw_talk(void)
{
	static struct lay l;
	int32_t x, y, bw, bh, seen = 0;
	talk_box(&x, &y, &bw, &bh);
	int32_t fits = (bh - 8) / ROW_H, all = 0;
	for (int i = 0; i < M->nmsgs && all < 100000; i++) if (mc_msg_at(M, i)->key == cur && scroll) { layout(mc_msg_at(M, i), bw, &l); all += l.rows; }
	if (scroll > all - fits) scroll = all > fits ? all - fits : 0;
	box(x, y, bw, bh, C_WHITE);
	mv_rect_t clip = { x + 1, y + 1, bw - 2, bh - 2 };
	mv_clip(os, &clip);
	all = 0;
	for (int i = 0; i < M->nmsgs && all < fits; i++) if (mc_msg_at(M, i)->key == cur) { layout(mc_msg_at(M, i), bw, &l); all += l.rows; }
	int32_t low = all < fits ? y + 18 + (all - 1) * ROW_H : y + bh - 9;      /* the last row's base line: a short talk begins at the top */
	for (int i = M->nmsgs - 1; i >= 0 && seen < scroll + fits; i--) {
		const struct mc_msg *g = mc_msg_at(M, i);
		if (g->key != cur) continue;
		layout(g, bw, &l);
		seen += l.rows;
		for (int j = 0; j < l.rows; j++) {
			int32_t up = seen - 1 - j - scroll, by = low - up * ROW_H, s0 = j ? l.cut[j - 1] : 0, n = l.cut[j] - s0;
			const char *s = msg_text(g);
			if (up < 0 || up >= fits) continue;
			while (n > 0 && s[s0 + n - 1] == ' ') n--;
			if (!j) {
				char t[8];
				hhmm(g->time, t);
				mv_text(os, r12, x + 8, by, t, -1, C_OFF);
				if (l.who[0]) mv_text(os, b12, x + 50, by, l.who, -1, g->state < MC_IN ? C_ME : C_WHO);
				if (l.note[0]) mv_text(os, r11, x + bw - 10 - (l.notew - 12), by, l.note, -1, l.nc);
			}
			mv_text(os, r12, x + (j ? 50 : l.x0), by, s + s0, n, g->state >= MC_SEALED ? C_SYS : C_TXT);
		}
	}
	mv_clip(os, 0);
	if (scroll) {
		const char *m = T(90, "New lines below (PgDn)");
		int32_t mw = mv_text_width(r11, m, -1) + 12;
		fill(x + bw - mw - 6, y + bh - 22, mw, 17, C_ACC);
		mv_text(os, r11, x + bw - mw, y + bh - 9, m, -1, 0xFFFFFFFFu);
	}
	show(x, y, bw, bh);
}
static void draw_nodes_foot(void)
{
	mv_text(os, r12, TALK_X + 124, wh - FOOT - 18, T(25, "A double click on a node: a private talk"), -1, C_DIM);
}

/* ---------------------------------------------------------------- the table of the nodes */
static int before(const struct mc_node *a, const struct mc_node *b)     /* we, then the lately heard */
{
	if (a->num == M->my || b->num == M->my) return a->num == M->my;
	uint32_t x = mc_heard(M, a), y = mc_heard(M, b);
	return x != y ? x > y : a->num < b->num;
}
static void table_fill(void)
{
	static struct mv_ui_row r[MC_NODES];
	static char txt[MC_NODES][150];
	const struct mc_node *o[MC_NODES];
	int sel = -1;
	if (!e_table) return;
	nrows = 0;
	for (int i = 0; i < M->nnodes; i++) {
		int k = nrows++;
		for (; k > 0 && before(&M->node[i], o[k - 1]); k--) o[k] = o[k - 1];
		o[k] = &M->node[i];
	}
	for (int i = 0; i < nrows; i++) {
		const struct mc_node *n = o[i];
		int me = n->num == M->my;
		char nb[40], heard[40], hops[8] = "", snr[12] = "", bat[24] = "";
		uint32_t t = mc_heard(M, n);
		char sh[8];
		snprintf(sh, sizeof sh, "%04x", (unsigned)(n->num & 0xFFFF));   /* as the nodes themselves call a nameless one */
		ago(t, heard, sizeof heard);
		if (!me && n->hops < 255) snprintf(hops, sizeof hops, "%d", n->hops);
		if (!me && n->has_snr) snr_text(n->snr, snr, sizeof snr);
		if (n->battery == 101) snprintf(bat, sizeof bat, "%s", T(26, "USB power"));
		else if (n->battery < 101) snprintf(bat, sizeof bat, "%d %%", n->battery);
		snprintf(txt[i], sizeof txt[i], me ? T(27, "%s (you)\t%s\t%s\t%s\t%s\t%s") : "%s\t%s\t%s\t%s\t%s\t%s", mc_name(M, n->num, nb), n->sname[0] ? n->sname : sh,
		         me ? T(60, "now") : heard, hops, snr, bat);
		r[i] = (struct mv_ui_row){ txt[i], 0, -1, !me && (!t || (now() - t >= LIVE && now() - t < 0x80000000u)) ? MV_UI_ROW_OFF : 0 };
		rows[i] = n->num;
		if (n->num == node_sel) sel = i;
	}
	mv_ui_rows(u, e_table, r, (uint32_t)nrows);
	if (sel < 0 && nrows > 1) sel = 1;
	node_sel = sel >= 0 ? rows[sel] : 0;
	mv_ui_set(u, e_table, sel);
	mv_ui_enable(u, e_write, node_sel && node_sel != M->my);
}

/* ---------------------------------------------------------------- the menu */
enum { A_ASK = 1, A_QUIT, A_CUT, A_COPY, A_PASTE, A_WRITE, A_AGAIN, A_CLOSE, A_HELP, A_ABOUT, A_NAME };
static struct mc_msg *failed(void)      /* the last of ours in this talk that did not go */
{
	for (int i = M->nmsgs - 1; i >= 0; i--) {
		struct mc_msg *g = mc_msg_at(M, i);
		if (g->key == cur && g->state < MC_IN) return g->state == MC_FAILED ? g : 0;
	}
	return 0;
}
static unsigned menu_state(void) { return (unsigned)(cur == NODES) | (unsigned)(cur != NODES && cur >= MC_CHANS) << 1 | (unsigned)(cur != NODES && failed() != 0) << 2 | (unsigned)met << 3 | (unsigned)ready() << 4; }
static unsigned menu_sig;
static void menu_set(void)
{
	static struct mv_menu_item m[20];
	int n = 0, talk = cur == NODES ? MV_MENU_OFF : 0;
	menu_sig = menu_state();
	#define ITEM(t_, id_, fl_, lv_, key_, mods_) m[n++] = (struct mv_menu_item){ t_, id_, (uint16_t)(fl_), lv_, 0, key_, mods_, 0, 0 }
	ITEM(T(30, "File"), 90, 0, 0, 0, 0);
	ITEM(T(31, "Ask the node now"), A_ASK, 0, 1, 0x11, MV_MOD_CTRL);
	ITEM(T(47, "The node's name…"), A_NAME, ready() ? 0 : MV_MENU_OFF, 1, 0, 0);
	ITEM("", 91, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(32, "Close"), A_QUIT, 0, 1, 0x14, MV_MOD_CTRL);
	ITEM(T(33, "Edit"), 92, 0, 0, 0, 0);
	ITEM(T(34, "Cut"), A_CUT, talk, 1, 0x1B, MV_MOD_CTRL);
	ITEM(T(35, "Copy"), A_COPY, talk, 1, 0x06, MV_MOD_CTRL);
	ITEM(T(36, "Paste"), A_PASTE, talk, 1, 0x19, MV_MOD_CTRL);
	ITEM(T(37, "Talk"), 93, 0, 0, 0, 0);
	ITEM(T(38, "Write to the node"), A_WRITE, cur == NODES && met ? 0 : MV_MENU_OFF, 1, 0, 0);
	ITEM(T(39, "Send again"), A_AGAIN, cur != NODES && failed() ? 0 : MV_MENU_OFF, 1, 0x15, MV_MOD_CTRL);
	ITEM(T(40, "Close the talk"), A_CLOSE, cur != NODES && cur >= MC_CHANS ? 0 : MV_MENU_OFF, 1, 0x1A, MV_MOD_CTRL);
	ITEM(T(41, "Help"), 94, 0, 0, 0, 0);
	ITEM(T(42, "How to connect"), A_HELP, 0, 1, 0x3A, 0);
	ITEM(T(43, "About"), A_ABOUT, 0, 1, 0, 0);
	#undef ITEM
	mv_win_menu(w, m, (uint32_t)n);
}

/* ---------------------------------------------------------------- the window: its elements anew for each view */
static void title(void)
{
	char b[120], nb[40];
	const char *t = cur == NODES ? met ? T(2, "nodes") : T(3, "no node") : talk_name(cur, nb);
	snprintf(b, sizeof b, "%s — %s%s", T(0, "Mesh Chat"), cur != NODES && cur < MC_CHANS ? "#" : "", t);
	mv_win_title(w, b);
}
static void draw_all(void)
{
	if (!os) return;
	batch = 1;
	fill(0, 0, ww, wh, C_PAGE);
	draw_side();
	draw_foot();
	if (cur != NODES) { draw_talk(); draw_count(); }
	else if (nodeless()) draw_nodeless();
	else draw_nodes_foot();
	batch = 0;
	mv_surface_t *s = mv_win_surface(w);
	if (s) mv_copy(s, 0, 0, os, 0);
	mv_ui_draw(u);
	mv_win_update(w, 0);
}
static void build(void)
{
	struct mv_ui_item it = { .size = sizeof it };
	int32_t h = wh - FOOT;
	if (u) mv_ui_free(u);
	e_field = e_table = e_write = e_check = 0;
	if (!(u = mv_ui_new(w))) { quit = 1; return; }
	it.kind = MV_UI_OWN; it.w = (int16_t)ww; it.h = (int16_t)wh;
	mv_ui_add(u, &it);
	it.x = TALK_X;
	it.h = 0;
	if (cur != NODES) {
		it.kind = MV_UI_FIELD; it.y = (int16_t)(h - 34); it.w = (int16_t)(ww - SIDE_W - 20 - COUNT_W); it.max = MC_SEND; it.text = draft;
		it.hint = cur < MC_CHANS ? T(5, "A message to the channel") : T(6, "A private message");
		e_field = mv_ui_add(u, &it);
		mv_ui_focus(u, e_field);
	} else if (nodeless()) {
		it.kind = MV_UI_BUTTON; it.x = TALK_X + 40; it.y = 10 + 232; it.w = 150; it.flags = MV_UI_DEFAULT; it.text = T(7, "Ask now");
		e_check = mv_ui_add(u, &it);
	} else {
		static const struct mv_tstr ct[6] = { TS(50, "Name"), TS(51, "Short"), TS(52, "Heard"), TS(53, "Hops"), TS(54, "SNR"), TS(55, "Battery") };
		static const int16_t cw[6] = { 0, 76, 104, 60, 60, 84 };
		struct mv_ui_col c[6];
		for (int k = 0; k < 6; k++) c[k] = (struct mv_ui_col){ TT(ct[k]), cw[k], k == 3 || k == 4 ? MV_UI_COL_RIGHT : 0 };
		it.kind = MV_UI_TABLE; it.y = 10; it.w = (int16_t)(ww - SIDE_W - 20); it.h = (int16_t)(h - 54); it.value = -1;
		e_table = mv_ui_add(u, &it);
		mv_ui_columns(u, e_table, c, 6);
		it.kind = MV_UI_BUTTON; it.y = (int16_t)(h - 36); it.w = 110; it.h = 0; it.value = 0; it.flags = MV_UI_DEFAULT; it.text = T(8, "Write");
		e_write = mv_ui_add(u, &it);
		table_fill();
		mv_ui_focus(u, e_table);
	}
	menu_set();
	title();
	draw_all();
}
static void go(uint32_t key)
{
	if (key != cur) draft[0] = 0;
	cur = key;
	scroll = 0;
	mc_open(M, key);
	build();
}
static void resize(int32_t nw, int32_t nh)
{
	if (os) mv_surface_free(os);
	ww = nw;
	wh = nh;
	os = mv_surface_new((uint32_t)ww, (uint32_t)wh, MV_FMT_RGB565, 0);
}

/* ---------------------------------------------------------------- what comes */
static void note(uint32_t key, const char *s) { mc_note(M, key, s, now()); }
static void keys_told(void)             /* a message refused for the want of a key: what to do, once a talk */
{
	for (int i = 0; i < M->nmsgs; i++) {
		struct mc_msg *g = mc_msg_at(M, i);
		if (g->state != MC_FAILED || g->told || (g->err != MC_E_NOKEY && g->err != MC_E_NOKEY_OURS && g->err != MC_E_NOPKI)) continue;
		g->told = 1;
		uint32_t key = g->key;
		int said = 0;
		for (int j = 0; j < M->nmsgs; j++) said += mc_msg_at(M, j)->key == key && mc_msg_at(M, j)->state == MC_NOTE;
		if (!said) { note(key, T(91, "The two nodes have not exchanged their keys yet. They do it by themselves when they hear each other: try again later (Ctrl+R).")); i = -1; }
	}
}
static int renaming;                     /* the node took a new name: it is back, was it kept? */
static char old_name[2][40];
static void renamed(void)
{
	struct mc_node *d = mc_node_of(M, M->my);
	if (!renaming || !d) return;
	renaming = 0;
	if (!strcmp(d->name, old_name[0]) && !strcmp(d->sname, old_name[1]) && M->ntalks) note(M->talk[0].key, T(97, "The node kept its old name"));
}
static void linked(void)
{
	if (M->link == was_link) return;
	int was = was_link;
	char b[120];
	was_link = M->link;
	if (M->link == MC_READY) {
		int first = !met;
		met = 1;
		snprintf(b, sizeof b, T(92, "The node is connected: its settings are here, nodes: %d"), M->nnodes);
		if (M->ntalks) note(M->talk[0].key, b);
		renamed();
		if (M->ntalks && !*mc_region(M)) note(M->talk[0].key, T(93, "No region is set in the node: it sends nothing. Set it from a phone or a PC."));
		if (cur != NODES) {                     /* the talk shown may be gone with the old node */
			int there = 0;
			for (int i = 0; i < M->ntalks; i++) there |= M->talk[i].key == cur;
			if (!there) { go(NODES); return; }
		}
		if (first) {
			int there = last < MC_CHANS ? M->chan[last].role != 0 : last != NODES && mc_node_of(M, last) != 0;
			go(there ? last : M->ntalks ? M->talk[0].key : NODES);
			return;
		}
	} else if (was == MC_READY && M->ntalks) note(M->talk[0].key, T(94, "The node is lost"));
	title();
}
static void poll(void)
{
	static uint8_t b[512];
	int ev = 0, n;
	uint32_t before_link = M->link;
	if (P.fd >= 0 && P.ended) port_close();
	if (P.fd < 0 && P.fd != MV_ENODEV && ms() - P.tried >= PORT_S * 1000) { port_open(); ev |= MC_EV_LINK; }
	if (P.fd < 0) return;
	do {
		for (n = 0; n < (int)sizeof b && P.tail != P.head; n++) { b[n] = P.b[P.tail % RING]; P.tail++; }
		if (n) ev |= mc_feed(M, b, n, now(), ms());
	} while (n == (int)sizeof b);
	ev |= mc_tick(M, now(), ms());
	static uint32_t minute;
	if (now() / 60 != minute) { minute = now() / 60; ev |= MC_EV_NODES; }      /* "4 min ago" */
	if (!ev) return;
	if (ready() && M->my != hist_of) {
		hist_get();
		if (was_link == MC_READY) was_link = MC_NONE;           /* another node in place of the first */
		ev |= MC_EV_LINK;
	}
	if (ev & (MC_EV_MSG | MC_EV_STATE)) hist_put(0, 0);
	if (ev & MC_EV_LINK || M->link != before_link) {
		uint32_t c0 = cur;
		linked();
		if (cur != c0) return;                  /* all drawn */
		ev |= MC_EV_MSG | MC_EV_TALKS | MC_EV_NODES;
	}
	if (ev & MC_EV_STATE) keys_told();
	if (cur == NODES ? 0 : ev & (MC_EV_MSG | MC_EV_STATE | MC_EV_NODES)) draw_talk();
	if (ev & (MC_EV_TALKS | MC_EV_NODES)) draw_side();
	if (ev & (MC_EV_LINK | MC_EV_NODES)) { draw_foot(); table_fill(); }
	if (menu_state() != menu_sig) menu_set();
}

/* ---------------------------------------------------------------- what is done */
static void sent(uint32_t key, const char *s)
{
	if (mc_send(M, key, s, now(), ms())) {
		draft[0] = 0;
		if (e_field) mv_ui_text(u, e_field, "");
	} else if (!ready()) note(cur, T(95, "No node: not sent"));
	hist_put(0, 0);
	scroll = 0;
	draw_talk();
	draw_count();
	if (menu_state() != menu_sig) menu_set();
}
static void send_line(void)
{
	mv_ui_text_get(u, e_field, draft, sizeof draft);
	const char *s = draft;
	while (*s == ' ') s++;
	if (*s) sent(cur, draft);
}
static void write_to(void)
{
	int32_t r = e_table ? mv_ui_get(u, e_table) : -1;
	if (r >= 0 && r < nrows && rows[r] != M->my) go(rows[r]);
}
/* ---------------------------------------------------------------- the window «Имя узла…» */
#define DW 400
#define DH 206
static mv_win_t *dw;
static mv_ui_t *du;
static int32_t d_name, d_short, d_ok, d_cancel;
static void dlg_close(void)
{
	if (du) mv_ui_free(du);
	if (dw) mv_win_close(dw);
	du = 0;
	dw = 0;
}
static char *dlg_get(int32_t id, char *b, size_t n)     /* without the spaces around */
{
	mv_ui_text_get(du, id, b, (uint32_t)n);
	while (*b == ' ') b++;
	for (size_t k = strlen(b); k && b[k - 1] == ' '; k--) b[k - 1] = 0;
	return b;
}
static void dlg_state(void)             /* the counters, the button; the program's own drawing */
{
	char b[80], n[24];
	int ok = ready();
	mv_surface_t *s = mv_win_surface(dw);
	for (int k = 0; k < 2; k++) {
		int32_t x = 96 + (k ? 80 : 226) + 10, y = 13 + 36 * k;
		int len = (int)strlen(dlg_get(k ? d_short : d_name, b, sizeof b)), max = k ? MC_SNAME : MC_NAME;
		ok &= len > 0 && len <= max;
		snprintf(n, sizeof n, "%d / %d", len, max);
		if (s) { mv_fill(s, &(mv_rect_t){ x, y, 58, 26 }, C_PAGE); mv_text(s, r11, x, y + 16, n, -1, len > max ? C_BAD : C_DIM); }
	}
	mv_ui_enable(du, d_ok, ok);
	mv_win_update(dw, 0);
}
static void dlg_draw(void)
{
	mv_ui_draw(du);
	mv_surface_t *s = mv_win_surface(dw);
	const char *t[3] = { T(67, "Counted in bytes: a Latin letter is 1, a Cyrillic one 2."), T(68, "The node keeps the name; everyone in the network sees it."),
	                     T(69, "After the change the node restarts and comes back by itself.") };
	if (s) mv_fill(s, &(mv_rect_t){ 15, 86, DW - 30, 62 }, C_PAGE);
	for (int k = 0; s && k < 3; k++) mv_text(s, r12, 16, 100 + 20 * k, t[k], mv_text_fit(r12, t[k], -1, DW - 30), C_DIM);
	dlg_state();
}
static void dlg_open(void)
{
	struct mc_node *me = mc_node_of(M, M->my);
	if (dw || !ready()) return;
	struct mv_win_new n = { sizeof n, T(48, "The node's name"), MV_WIN_CENTER, MV_WIN_CENTER, DW, DH, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	if (!(dw = mv_win_open(&n))) return;
	if (!(du = mv_ui_new(dw))) { dlg_close(); return; }
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = MV_UI_OWN; it.x = 15; it.y = 86; it.w = DW - 30; it.h = 62;
	mv_ui_add(du, &it);
	for (int k = 0; k < 2; k++) {
		it.kind = MV_UI_LABEL; it.x = 16; it.y = (int16_t)(19 + 36 * k); it.w = 78; it.h = 0; it.max = 0; it.text = k ? T(66, "Short:") : T(65, "Name:");
		mv_ui_add(du, &it);
		it.kind = MV_UI_FIELD; it.x = 96; it.y = (int16_t)(13 + 36 * k); it.w = k ? 80 : 226; it.max = k ? 12 : 60;     /* more than it may be: the counter says so */
		it.text = !me ? "" : k ? me->sname : me->name;
		*(k ? &d_short : &d_name) = mv_ui_add(du, &it);
		it.kind = MV_UI_OWN; it.x = (int16_t)(it.x + it.w + 10); it.w = 58; it.h = 26; it.max = 0; it.text = 0;
		mv_ui_add(du, &it);
	}
	it.kind = MV_UI_BUTTON; it.h = 0; it.y = DH - 38; it.x = DW - 14 - 110; it.w = 110; it.flags = MV_UI_DEFAULT; it.text = T(85, "Change");
	d_ok = mv_ui_add(du, &it);
	it.x = DW - 14 - 110 - 10 - 100; it.w = 100; it.flags = MV_UI_CANCEL; it.text = T(86, "Cancel");
	d_cancel = mv_ui_add(du, &it);
	mv_ui_focus(du, d_name);
	dlg_draw();
}
static void dlg_ok(void)
{
	char b[2][80], t[160], *v[2];
	struct mc_node *me = mc_node_of(M, M->my);
	int new[2];
	if (!me || !ready()) return;
	for (int k = 0; k < 2; k++) {
		v[k] = dlg_get(k ? d_short : d_name, b[k], sizeof b[k]);
		size_t l = strlen(v[k]);
		if (!l || l > (k ? MC_SNAME : MC_NAME)) { mv_ui_focus(du, k ? d_short : d_name); return; }
		new[k] = strcmp(v[k], k ? me->sname : me->name) != 0;
	}
	if (new[0] || new[1]) {                 /* the same: the node is left alone */
		snprintf(old_name[0], sizeof old_name[0], "%s", me->name);
		snprintf(old_name[1], sizeof old_name[1], "%s", me->sname);
		if (!mc_rename(M, new[0] ? v[0] : 0, new[1] ? v[1] : 0, ms())) return;
		renaming = 1;
		was_link = MC_NONE;                     /* not lost: it restarts */
		snprintf(t, sizeof t, T(96, "The node's name: %s (%s). The node restarts"), v[0], v[1]);
		if (M->ntalks) note(M->talk[0].key, t);
	}
	dlg_close();
	draw_all();
	menu_set();
}
static void dlg_act(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_EDIT) dlg_state();
	else if (a->what == MV_UI_ENTER || (a->what == MV_UI_PRESS && a->id == d_ok)) dlg_ok();
	else if (a->what == MV_UI_PRESS && a->id == d_cancel) dlg_close();
}
static uint32_t about_tick(int got) { (void)got; poll(); return 50000; }
static void act(uint32_t id)
{
	switch (id) {
	case A_ASK:
		if (P.fd < 0) port_open();
		else mc_ask(M, ms());
		draw_foot();
		break;
	case A_NAME: dlg_open(); break;
	case A_QUIT: quit = 1; break;
	case A_CUT: mv_ui_edit(u, MV_UI_CUT); break;
	case A_COPY: mv_ui_edit(u, MV_UI_COPY); break;
	case A_PASTE: mv_ui_edit(u, MV_UI_PASTE); break;
	case A_WRITE: write_to(); break;
	case A_AGAIN: {
		struct mc_msg *g = cur != NODES ? failed() : 0;
		char b[MC_TEXT];
		if (g) { strcpy(b, g->text); sent(cur, b); }
		break;
	}
	case A_CLOSE:
		if (cur != NODES && cur >= MC_CHANS) { hist_put(cur, 0); mc_close(M, cur); go(NODES); }
		break;
	case A_HELP: {
		char b[600];
		const char *ok[] = { "OK" };
		snprintf(b, sizeof b, "%s\n%s\n%s\n%s", T(21, "1.  Put the antenna on: without it the node's transmitter may burn out."),
		         T(22, "2.  Plug the node into the port of the keyboard and the mouse, or a USB hub."),
		         T(23, "3.  The region (EU_868 and others) is set once, from a phone or a PC."), T(24, "No other USB-UART adapter may be plugged in meanwhile."));
		mv_ui_alert(u, T(42, "How to connect"), b, ok, 1);
		break;
	}
	case A_ABOUT: {
		const char *const what[] = { T(45, "Messages by radio through a Meshtastic node on the board's USB"), 0 };
		const char *const more[] = { T(46, "Meshtastic is a trademark of Meshtastic LLC; this program is not theirs"), 0 };
		mv_about_show(&(struct mv_about){ .title = T(43, "About"), .name = T(0, "Mesh Chat"), .version = T(44, "Version %s"), .what = what, .more = more, .tick = about_tick });
		break;
	}
	}
}
static void ui_act(const struct mv_ui_act *a)
{
	if (a->id == e_field && e_field) {
		if (a->what == MV_UI_ENTER) send_line();
		else if (a->what == MV_UI_EDIT) { mv_ui_text_get(u, e_field, draft, sizeof draft); draw_count(); }
	} else if (a->id == e_check && e_check && a->what == MV_UI_PRESS) act(A_ASK);
	else if (a->id == e_write && e_write && a->what == MV_UI_PRESS) write_to();
	else if (a->id == e_table && e_table) {
		if (a->value >= 0 && a->value < nrows && a->what != MV_UI_SORT) node_sel = rows[a->value];
		if (a->what == MV_UI_ENTER) write_to();
		else mv_ui_enable(u, e_write, node_sel && node_sel != M->my);
	}
}
static void side_go(int k) { if (k >= 0 && k < nside() && side_key(k) != cur) go(side_key(k)); }
static void side_step(int d)
{
	int k = 0;
	while (k < nside() && side_key(k) != cur) k++;
	side_go((k + d + nside()) % nside());
}
static void fonts(void)
{
	th_font(&r11, 0, 11, 0);
	th_font(&r12, 0, 12, 0);
	th_font(&b12, 0, 12, MV_FONT_BOLD);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b15, 0, 15, MV_FONT_BOLD);
}
static int own_key(const struct mv_event *e)    /* 1: taken */
{
	uint32_t k = e->key, m = e->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI);
	if ((k == 0x4B || k == 0x4E) && !m && cur != NODES) {                   /* PgUp / PgDn: half the talk */
		int32_t half = (wh - FOOT - 62) / ROW_H / 2;
		scroll += k == 0x4B ? half : -half;
		if (scroll < 0) scroll = 0;
		draw_talk();
		return 1;
	}
	if ((k == 0x4B || k == 0x4E) && m == MV_MOD_CTRL) { side_step(k == 0x4B ? -1 : 1); return 1; }
	if (m == MV_MOD_ALT && k >= 0x1E && k <= 0x26) { side_go((int)(k - 0x1E)); return 1; }     /* Alt+1..9 */
	return 0;
}
int main(void)
{
	l10n_cat = mv_cat_open("mesh");
	const char *e = mv_getenv("MESH_NOW");
	if (e) fixed_now = strtoll(e, 0, 10);
	if (!(M = malloc(sizeof *M))) return 1;
	uint32_t seed[1] = { 0 };
	mv_entropy(seed, sizeof seed);
	mc_init(M, port_out, 0, seed[0] ^ now() ^ (uint32_t)mv_time_us());
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Mesh Chat"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 660, 340 };
	if (!(w = mv_win_open(&n))) return 1;
	resize(CW, CH);
	cfg_read();
	port_open();
	build();
	struct mv_event ev = { .size = sizeof ev };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		uint32_t t = mv_ui_timeout(u), t1 = du ? mv_ui_timeout(du) : t;
		if (t1 < t) t = t1;
		int got = mv_event(&ev, t < 50000 ? t : 50000) == 1;
		if (th_new()) { fonts(); build(); if (du) dlg_draw(); }
		int up = ready();
		poll();
		if (du && up != ready()) dlg_state();
		if (quit) break;
		if (!got) { if (mv_ui_event(u, 0, &a) == 1) ui_act(&a); if (du && mv_ui_event(du, 0, &a) == 1) dlg_act(&a); continue; }
		if (dw && ev.win == dw) {
			if (ev.type == MV_EV_CLOSE) dlg_close();
			else if (mv_ui_event(du, &ev, &a) == 1) dlg_act(&a);
			continue;
		}
		if (ev.win != w) { mv_ui_event(u, &ev, &a); continue; }         /* its alert */
		switch (ev.type) {
		case MV_EV_CLOSE: quit = 1; break;
		case MV_EV_MENU: act(ev.key); break;
		case MV_EV_RESIZE: resize(ev.w, ev.h); build(); break;
		case MV_EV_KEY_DOWN: if (!own_key(&ev) && mv_ui_event(u, &ev, &a) == 1) ui_act(&a); break;
		case MV_EV_WHEEL:
			if (cur == NODES) { if (mv_ui_event(u, &ev, &a) == 1) ui_act(&a); break; }
			scroll += ev.dy > 0 ? 3 : -3;
			if (scroll < 0) scroll = 0;
			draw_talk();
			break;
		case MV_EV_BUTTON_DOWN:
			if (ev.button == 1 && ev.x < SIDE_W && ev.y >= 8 && ev.y < wh - FOOT) { side_go((ev.y - 8) / 24); break; }
			/* fall through */
		default: if (mv_ui_event(u, &ev, &a) == 1) ui_act(&a);
		}
	}
	cfg_write();
	port_close();
	dlg_close();
	mv_ui_free(u);
	mv_win_close(w);
	free(M);
	return 0;
}
