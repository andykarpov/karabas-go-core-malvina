/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: /disk/Programs/TNFS.mvx, «TNFS» (О67, the approved sketch docs/sketches/o67-tnfs.png): the folders of the network's archives
 * for retro machines, reading only. At the left the servers, at the right a folder of one; a search in it (the server does it); a file
 * copied to /sd2/malvina/TNFS/<server>/<its path> or opened (through /ram) by View or Notepad. The protocol: tnfscore.c (built on the PC
 * too: tests/o67tnfs). The network lives in a task of its own, a task for each job; its session with the server stays between them.
 * UDP: only through the ESP8266. The texts: English, the catalog "tnfs". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "net.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "about.h"
#include "tnfscore.h"
#include "../files/ficons.h"

static mv_catalog_t *l10n_cat;

#define CW 758                          /* the content (the sketch's window 760 x 500) */
#define CH 474
#define SIDE_W 170
#define FOOT 24
#define RX (SIDE_W + 10)
#define FIND_W 182
#define SRV_MAX 24
#define ENT_MAX 4000                    /* a table takes 4096 rows */
#define SAVE "/sd2/malvina/TNFS"
#define OPENED "/ram/tnfs"
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_SIDE TH(0xFFE8EBF0u, TD_SIDE)
#define C_SEP TH(0xFFD2D6DCu, TD_SEP)
#define C_PATH TH(0xFFF0F2F6u, TD_FIELD)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF606874u, TD_DIM)
#define C_GOOD TH(0xFF288250u, 0xFF6CC88Au)
#define C_WARN TH(0xFFB47814u, 0xFFE6B45Au)
#define C_BAD TH(0xFFB4342Cu, 0xFFF08078u)

static mv_win_t *w;
static mv_ui_t *u;
static mv_surface_t *os, *ic16;
static mv_font_t *r12, *r13, *b13;
static int32_t ww = CW, wh = CH;
static int quit;
static int32_t e_side, e_add, e_up, e_find, e_table, e_copy, e_open, a_over;

static struct { char host[72], name[48]; } srv[SRV_MAX] = {
	{ "tnfs.markround.com", "ZX Spectrum" }, { "tnfs.fujinet.online", "FujiNet" }, { "irata.online", "IRATA.ONLINE" }, { "zx.zapto.org", "ZX, zapto" },
};
static int nsrv = 4, cur;

struct ent { uint32_t name, size, time; uint8_t dir, known; };
struct list { struct ent *e; char *pool; uint32_t n, cap, pn, pcap; int cut; };
static struct list L;                   /* shown */
static uint16_t order[ENT_MAX];
static int sort_col = -1, sort_down;    /* -1: as the server gave */
static char path[TN_PATH] = "/", find[40];      /* of what is shown; find: "" the whole folder */
static int loaded;                      /* a list of this server came: an empty one is said to be so */
static uint32_t whole;                  /* entries of the folder when it was shown whole, 0: not known */
static char want[TN_PATH];              /* the name to select in the new list */
static int fail, fail_sys;              /* why the last job failed */
static char said[400];                  /* a line instead of the count: what was done */

/* ---------------------------------------------------------------- the network's task */
enum { E_DOWN = -20, E_ZIFI = -21, E_NAME = -22, E_MEM = -23, E_CARD = -24 };
static struct {
	int get;                        /* a file; else a list */
	char host[72], path[TN_PATH], pattern[44], to[300], part[306];
	uint32_t size, time;
	int then_open;
	struct list l;
	volatile uint32_t got;
	volatile int stop, done;
	int code, sys;
	mv_tid_t tid;
	uint64_t t0;
	int32_t fd;
	uint32_t bn;
	uint8_t b[4096];                /* a file is written by these */
} N;
static struct tnfs S;
static int32_t sock = -1;
static char linked[72];                 /* the server of sock and S */

static uint32_t io_ms(void *c) { (void)c; return (uint32_t)(mv_time_us() / 1000); }
static int io_send(void *c, const uint8_t *b, int n)
{
	(void)c;
	for (int k = 0; k < 50; k++) {
		if (N.stop && k) return TN_ESTOP;
		int32_t r = mv_write(sock, b, (uint32_t)n);
		if (r == n) return 0;
		if (r != MV_EAGAIN && r != MV_EINTR) return TN_ENET;
		mv_sleep_us(20000);
	}
	return 0;                               /* not sent: as if lost on the way, it is repeated */
}
static int io_recv(void *c, uint8_t *b, int max, uint32_t ms)
{
	uint32_t t0 = io_ms(c), gone;
	while (!N.stop && (gone = io_ms(c) - t0) < ms) {
		int32_t r = mv_read(sock, b, (uint32_t)max);
		if (r > 0) return r;
		if (r < 0 && r != MV_EAGAIN && r != MV_EINTR) return TN_ENET;
		struct mv_pollfd p = { sock, MV_POLL_IN, 0 };
		mv_poll(&p, 1, (ms - gone > 200 ? 200 : ms - gone) * 1000);
	}
	return N.stop ? TN_ESTOP : 0;
}
static void unlink_net(void)
{
	if (sock >= 0) { tn_umount(&S); mv_close(sock); }
	sock = -1;
	linked[0] = 0;
}
static int link_net(void)
{
	if (sock >= 0 && !strcmp(linked, N.host)) return 0;
	unlink_net();
	struct mv_net_status st = { .size = sizeof st };
	if (mv_net_status(&st) != 0) return E_DOWN;
	if (!(st.joined >> MV_NET_ESP8266 & 1)) return st.joined >> MV_NET_ESP32 & 1 ? E_ZIFI : E_DOWN;
	char name[72];
	uint32_t ip, port = TN_PORT;
	strcpy(name, N.host);
	char *p = strchr(name, ':');
	if (p) { *p = 0; port = (uint32_t)atoi(p + 1); }
	if (mv_net_resolve(name, &ip) != 0) return N.stop ? TN_ESTOP : E_NAME;
	if ((sock = mv_net_socket(MV_NET_UDP)) < 0) return E_DOWN;
	if (mv_net_connect(sock, ip, port) != 0) { mv_close(sock); sock = -1; return N.stop ? TN_ESTOP : TN_ENET; }
	mv_fcntl(sock, MV_F_SETFL, MV_O_NONBLOCK);
	memset(&S, 0, sizeof S);
	S.io = (struct tn_io){ 0, io_send, io_recv, io_ms };
	strcpy(linked, N.host);
	return 0;
}
static int put_entry(void *c, const struct tn_entry *e)
{
	struct list *l = c;
	if (!e) { l->n = l->pn = 0; l->cut = 0; return 0; }
	uint32_t k = (uint32_t)strlen(e->name) + 1;
	if (l->n >= ENT_MAX) { l->cut = 1; return E_MEM; }
	if (l->n == l->cap) {
		struct ent *q = realloc(l->e, (l->cap * 2 + 64) * sizeof *q);
		if (!q) return E_MEM;
		l->e = q;
		l->cap = l->cap * 2 + 64;
	}
	if (l->pn + k > l->pcap) {
		char *q = realloc(l->pool, l->pcap * 2 + 2048);
		if (!q) return E_MEM;
		l->pool = q;
		l->pcap = l->pcap * 2 + 2048;
	}
	memcpy(l->pool + l->pn, e->name, k);
	l->e[l->n++] = (struct ent){ l->pn, e->size, e->time, e->dir, e->known };
	l->pn += k;
	N.got = l->n;
	return 0;
}
static int flush(void)
{
	int32_t r = N.bn ? mv_write(N.fd, N.b, N.bn) : 0;
	if (r != (int32_t)N.bn) { N.sys = r < 0 ? r : MV_ENOSPC; return E_CARD; }
	N.bn = 0;
	return 0;
}
static int put_data(void *c, const uint8_t *b, int n)
{
	(void)c;
	if (N.bn + (uint32_t)n > sizeof N.b) { int r = flush(); if (r) return r; }
	memcpy(N.b + N.bn, b, (size_t)n);
	N.bn += (uint32_t)n;
	N.got += (uint32_t)n;
	return 0;
}
static int get_file(void)
{
	char b[300];
	strcpy(b, N.to);
	for (char *p = strchr(b + 1, '/'); p; p = strchr(p + 1, '/')) {         /* its folders */
		*p = 0;
		int32_t r = strchr(b + 1, '/') ? mv_mkdir(b, 0755) : 0;
		if (r < 0 && r != MV_EEXIST) { N.sys = r; return E_CARD; }
		*p = '/';
	}
	if ((N.fd = mv_open(N.part, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) < 0) { N.sys = N.fd; return E_CARD; }
	N.bn = 0;
	int r = tn_get(&S, N.path, N.size, put_data, 0);
	if (!r) r = flush();
	int32_t k = mv_close(N.fd);
	if (!r && k < 0) { N.sys = k; r = E_CARD; }
	if (!r && (k = mv_rename(N.part, N.to)) < 0) { N.sys = k; r = E_CARD; }
	if (r) mv_unlink(N.part);
	else if (N.time) mv_utime(N.to, N.time);
	return r;
}
static int32_t net_task(void *arg)
{
	(void)arg;
	int r = link_net();
	if (!r) r = N.get ? get_file() : tn_list(&S, N.path, N.pattern[0] ? N.pattern : 0, put_entry, &N.l);
	if (r == E_MEM && N.l.cut) r = 0;
	if (r == TN_ENET || r == TN_ESILENT) unlink_net();
	N.code = r;
	N.done = 1;
	return 0;
}
static void net_stop(void)
{
	int32_t code;
	if (N.tid <= 0) return;
	N.stop = 1;
	if (!N.done) mv_signal(N.tid, MV_SIG_BREAK);
	if (mv_task_wait(N.tid, &code, 30000000) != 0) mv_task_kill(N.tid);
	N.tid = 0;
}
static int net_start(void)
{
	N.stop = N.done = N.code = N.sys = 0;
	N.got = 0;
	N.t0 = mv_time_us();
	struct mv_spawn sp = { sizeof sp, net_task, 0, 8192, MV_PRI_NORMAL, { 0 }, "tnfs net" };
	N.tid = mv_task_spawn(&sp);
	if (N.tid > 0) return 1;
	N.tid = 0;
	return 0;
}

/* ---------------------------------------------------------------- the settings: tnfs.cfg, "server <address> <name>", "last <address>" */
static char cfg[60];
static void cfg_read(void)
{
	static char b[4096];
	struct mv_stat st = { .size = sizeof st };
	snprintf(cfg, sizeof cfg, "%s/tnfs.cfg", mv_stat("/sd2/malvina", &st) == 0 ? "/sd2/malvina/Settings" : "/disk/System/Settings");
	int32_t fd = mv_open(cfg, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return;
	b[n] = 0;
	nsrv = 0;
	char last[72] = "";
	for (char *s = strtok(b, "\r\n"); s; s = strtok(0, "\r\n")) {
		if (!strncmp(s, "last ", 5)) snprintf(last, sizeof last, "%s", s + 5);
		if (strncmp(s, "server ", 7) || nsrv == SRV_MAX) continue;
		char *h = s + 7, *nm = strchr(h, ' ');
		if (nm) *nm++ = 0;
		if (!*h || strlen(h) >= sizeof srv[0].host) continue;
		strcpy(srv[nsrv].host, h);
		tn_shown(srv[nsrv].name, sizeof srv[0].name, nm && *nm ? nm : h);
		nsrv++;
	}
	for (int k = 0; k < nsrv; k++) if (!strcmp(srv[k].host, last)) cur = k;
}
static void cfg_write(void)
{
	char b[200], dir[60];
	strcpy(dir, cfg);
	*strrchr(dir, '/') = 0;
	mv_mkdir(dir, 0755);
	int32_t fd = mv_open(cfg, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return;
	for (int k = 0; k < nsrv; k++) mv_write(fd, b, (uint32_t)snprintf(b, sizeof b, "server %s %s\n", srv[k].host, srv[k].name));
	if (nsrv) mv_write(fd, b, (uint32_t)snprintf(b, sizeof b, "last %s\n", srv[cur].host));
	mv_close(fd);
}

/* ---------------------------------------------------------------- the texts (by hand: snprintf takes 2.5 ms a row here) */
static char *put_u(char *o, uint32_t v)
{
	char t[10];
	int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
	while (n) *o++ = t[--n];
	return o;
}
static char *put2(char *o, uint32_t v) { *o++ = (char)('0' + v / 10); *o++ = (char)('0' + v % 10); return o; }
static char *put_s(char *o, const char *s) { while (*s) *o++ = *s++; return o; }
static char *put_size(char *o, uint32_t v)
{
	if (v < 1024) return put_s(put_u(o, v), T(20, "\xC2\xA0" "B"));
	if (v < 1024 * 1024) return put_s(put_u(o, (v + 1023) >> 10), T(21, "\xC2\xA0" "KB"));
	uint32_t t = ((v >> 10) * 10 + 512) >> 10;
	return put_s(put2(put_s(put_u(o, t / 10), T(23, ".")), t % 10 * 10) - 1, T(22, "\xC2\xA0" "MB"));
}
static char *put_date(char *o, uint32_t t)
{
	static uint32_t day;                    /* the last one: most of a folder is of a day or two */
	static char s[12];
	uint32_t z = t / 86400 + 135080, y, n;  /* the days from 1 March 1600, the leap year's end */
	if (!t) return o;
	if (z != day) {
		day = z;
		char *p = s;
		z %= 146097;
		y = (z - z / 1460 + z / 36524 - z / 146096) / 365;
		z -= 365 * y + y / 4 - y / 100;
		n = (5 * z + 2) / 153;
		p = put2(p, z - (153 * n + 2) / 5 + 1);
		*p++ = '.';
		p = put2(p, n < 10 ? n + 3 : n - 9);
		*p++ = '.';
		*put_u(p, 1600 + (day / 146097) * 400 + y + (n >= 10)) = 0;
	}
	return put_s(o, s);
}
static const char *size_of(uint32_t v) { static char b[2][24]; static int k; k ^= 1; *put_size(b[k], v) = 0; return b[k]; }
static const char *why(char *b, size_t n)       /* the last job's failure, a line */
{
	const char *f, *h = N.host;
	switch (fail) {
	case E_DOWN: f = T(40, "There is no network: Settings, Network."); break;
	case E_ZIFI: f = T(41, "Only through the ESP8266: the ZiFi32 has no UDP."); break;
	case E_NAME: f = T(42, "The server %s was not found."); break;
	case TN_ESILENT: f = T(43, "The server %s does not answer."); break;
	case TN_ENET: f = T(44, "The connection to %s was lost."); break;
	case E_MEM: f = T(45, "Not enough memory."); break;
	case TN_ESHORT: f = T(46, "The server %s did not give all of it."); break;
	case TN_ELONG: f = T(47, "The path is too long."); break;
	case TN_ENOENT: f = T(48, "The server %s has no such file or folder."); break;
	case 0x01: case TN_EACCES: case 0x0D: f = T(49, "The server %s does not allow it."); break;
	case E_CARD:
		f = fail_sys == MV_ENOSPC ? T(50, "No room for the file.") : fail_sys == MV_EACCES ? T(51, "The card is write-protected.")
		  : fail_sys == MV_ENOMEDIUM ? T(52, "There is no card in SD2.") : T(53, "The file cannot be written.");
		break;
	default: f = T(54, "The server %s answered with an error.");
	}
	snprintf(b, n, f, h);
	return b;
}

/* ---------------------------------------------------------------- drawing */
static void fill(int32_t x, int32_t y, int32_t cw, int32_t ch, uint32_t c) { mv_rect_t r = { x, y, cw, ch }; mv_fill(os, &r, c); }
static int batch;
static void show(int32_t x, int32_t y, int32_t cw, int32_t ch)
{
	if (batch) return;
	mv_surface_t *s = mv_win_surface(w);
	mv_rect_t r = { x, y, cw, ch };
	if (s) mv_copy(s, x, y, os, &r);
	mv_win_update(w, &r);
}
static int row_sel(void)                /* the entry chosen, -1 */
{
	int32_t r = e_table ? mv_ui_get(u, e_table) : -1;
	return r >= 0 && r < (int32_t)L.n ? order[r] : -1;
}
static const char *name_of(int k) { return L.pool + L.e[k].name; }
static void draw_foot(void)
{
	char b[400];
	uint32_t dot = C_GOOD;
	int32_t y = wh - FOOT;
	int k = row_sel();
	fill(0, y, ww, FOOT, C_PAGE);
	fill(0, y, ww, 1, C_SEP);
	if (N.tid > 0 && !N.get) {
		dot = C_WARN;
		if (N.got) snprintf(b, sizeof b, T(31, "%s: the list comes, %lu"), N.host, (unsigned long)N.got);
		else snprintf(b, sizeof b, T(30, "%s is asked…"), N.host);
	} else if (N.tid > 0) { dot = C_WARN; snprintf(b, sizeof b, T(32, "Copied from %s"), N.host); }
	else if (fail) { dot = C_BAD; why(b, sizeof b); }
	else if (said[0]) snprintf(b, sizeof b, "%s", said);
	else if (!nsrv) { dot = C_WARN; snprintf(b, sizeof b, "%s", T(33, "No servers: add one")); }
	else {
		int n;
		if (find[0]) {
			n = snprintf(b, sizeof b, T(34, "Found: %lu in %s"), (unsigned long)L.n, path);
			if (whole && n < (int)sizeof b) n += snprintf(b + n, sizeof b - (size_t)n, T(35, " (%lu in the folder)"), (unsigned long)whole);
		} else n = snprintf(b, sizeof b, P(36, (int32_t)L.n, "%lu object", "%lu objects"), (unsigned long)L.n);
		if (L.cut && n < (int)sizeof b) n += snprintf(b + n, sizeof b - (size_t)n, "%s", T(39, ", the first ones only"));
		if (k >= 0 && L.e[k].known && !L.e[k].dir && n < (int)sizeof b) snprintf(b + n, sizeof b - (size_t)n, T(55, ", 1 selected (%s)"), size_of(L.e[k].size));
	}
	fill(12, y + 9, 7, 7, dot);
	mv_text(os, r12, 26, y + 17, b, mv_text_fit(r12, b, -1, ww - 38), C_DIM);
	show(0, y, ww, FOOT);
}
static void draw_all(void)
{
	char b[TN_PATH + 4];
	int32_t h = wh - FOOT, pw = ww - RX - 10 - 70 - FIND_W - 8;
	if (!os) return;
	batch = 1;
	fill(0, 0, ww, wh, C_PAGE);
	fill(0, 0, SIDE_W - 1, h - 44, C_SIDE);
	fill(SIDE_W - 1, 0, 1, h - 44, C_SEP);
	fill(RX + 70, 8, pw, 26, C_PATH);
	tn_shown(b, sizeof b, path);
	const char *s = b;
	while (*s && mv_text_width(r13, s, -1) > pw - 16) { s++; while ((*s & 0xC0) == 0x80) s++; }     /* its end is seen */
	mv_text(os, r13, RX + 78, 26, s, -1, C_TXT);
	draw_foot();
	batch = 0;
	mv_surface_t *t = mv_win_surface(w);
	if (t) mv_copy(t, 0, 0, os, 0);
	mv_ui_draw(u);
	mv_win_update(w, 0);
}

/* ---------------------------------------------------------------- the menu, the elements */
enum { A_OPEN = 1, A_COPY, A_QUIT, A_CUT, A_COPYT, A_PASTE, A_FIND, A_UP, A_AGAIN, A_ADD, A_REMOVE, A_HELP, A_ABOUT };
static void states(void)
{
	int k = row_sel(), busy = N.tid > 0, file = k >= 0 && !L.e[k].dir;
	mv_ui_enable(u, e_open, k >= 0 && !busy);
	mv_ui_enable(u, e_copy, file && !busy);
	mv_ui_enable(u, e_up, path[1] || find[0]);
	mv_win_menu_state(w, A_OPEN, k >= 0 && !busy ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, A_COPY, file && !busy ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, A_UP, path[1] || find[0] ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, A_REMOVE, nsrv ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, A_ADD, nsrv < SRV_MAX ? 0 : MV_MENU_OFF);
}
static void menu_set(void)
{
	static struct mv_menu_item m[20];
	int n = 0;
	#define ITEM(t_, id_, fl_, lv_, key_, mods_) m[n++] = (struct mv_menu_item){ t_, id_, (uint16_t)(fl_), lv_, 0, key_, mods_, 0, 0 }
	ITEM(T(60, "File"), 90, 0, 0, 0, 0);
	ITEM(T(1, "Open"), A_OPEN, 0, 1, 0x12, MV_MOD_CTRL);
	ITEM(T(2, "Copy to SD2"), A_COPY, 0, 1, 0x16, MV_MOD_CTRL);
	ITEM("", 91, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(61, "Close"), A_QUIT, 0, 1, 0x14, MV_MOD_CTRL);
	ITEM(T(62, "Edit"), 92, 0, 0, 0, 0);
	ITEM(T(63, "Cut"), A_CUT, 0, 1, 0x1B, MV_MOD_CTRL);
	ITEM(T(64, "Copy"), A_COPYT, 0, 1, 0x06, MV_MOD_CTRL);
	ITEM(T(65, "Paste"), A_PASTE, 0, 1, 0x19, MV_MOD_CTRL);
	ITEM(T(66, "Find in the folder"), A_FIND, 0, 1, 0x09, MV_MOD_CTRL);
	ITEM(T(67, "Server"), 93, 0, 0, 0, 0);
	ITEM(T(3, "Up"), A_UP, 0, 1, 0x52, MV_MOD_ALT);
	ITEM(T(68, "Read again"), A_AGAIN, 0, 1, 0x3E, 0);
	ITEM("", 94, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(4, "Add…"), A_ADD, 0, 1, 0, 0);
	ITEM(T(69, "Remove from the list"), A_REMOVE, 0, 1, 0, 0);
	ITEM(T(70, "Help"), 95, 0, 0, 0, 0);
	ITEM(T(71, "What TNFS is"), A_HELP, 0, 1, 0x3A, 0);
	ITEM(T(72, "About"), A_ABOUT, 0, 1, 0, 0);
	#undef ITEM
	mv_win_menu(w, m, (uint32_t)n);
}
static int name_cmp(const char *a, const char *b) { int r = strcasecmp(a, b); return r ? r : strcmp(a, b); }
static int ent_cmp(const void *pa, const void *pb)
{
	uint16_t ia = *(const uint16_t *)pa, ib = *(const uint16_t *)pb;
	const struct ent *a = &L.e[ia], *b = &L.e[ib];
	if (a->dir != b->dir) return a->dir ? -1 : 1;
	int r = 0;
	if (sort_col == 1) r = a->size < b->size ? -1 : a->size > b->size;
	if (sort_col == 2) r = a->time < b->time ? -1 : a->time > b->time;
	if (!r) r = name_cmp(name_of(ia), name_of(ib));
	return sort_down ? -r : r;
}
static int kind(const char *name, int dir)      /* the icon: ficons.h */
{
	static const char *const pic[] = { "png", "bmp", "jpg", "jpeg", "scr", "atr", "mlt", "mc", "ifl", "bsc", "stl", "sxg", "nxi", "sl2", "ss3", "ss4", "ssx", "grf", "ch$", "sca", "hlr", "hrg", "lce", "mg1", "mg2", "mg4", "mg8", "3" };
	const char *e = strrchr(name, '.');
	if (dir) return 0;
	for (unsigned k = 0; e && k < sizeof pic / sizeof pic[0]; k++) if (!strcasecmp(e + 1, pic[k])) return 3;
	return 4;
}
static void columns(void)
{
	static const struct mv_tstr t[3] = { TS(10, "Name"), TS(11, "Size"), TS(12, "Changed") };
	static const int16_t cw[3] = { 0, 80, 92 };
	struct mv_ui_col c[3];
	for (int k = 0; k < 3; k++) c[k] = (struct mv_ui_col){ TT(t[k]), cw[k], (k == 1 ? MV_UI_COL_RIGHT : 0) | (k == sort_col ? sort_down ? MV_UI_COL_DOWN : MV_UI_COL_UP : 0) };
	mv_ui_columns(u, e_table, c, 3);
}
static void table_fill(void)
{
	int32_t sel = L.n ? 0 : -1;
	struct mv_ui_row *r = malloc((L.n + 1) * sizeof *r);
	char *t = malloc(L.pn + L.n * 40 + 1), *o = t;
	columns();
	if (!r || !t) { free(r); free(t); mv_ui_rows(u, e_table, 0, 0); return; }
	for (uint32_t k = 0; k < L.n; k++) {
		const struct ent *e = &L.e[order[k]];
		const char *nm = name_of(order[k]);
		r[k] = (struct mv_ui_row){ o, 0, kind(nm, e->dir), 0 };
		if (want[0] && !strcmp(nm, want)) sel = (int32_t)k;
		tn_shown(o, (int)strlen(nm) + 1, nm);
		o += strlen(o);
		*o++ = '\t';
		if (e->known && !e->dir) o = put_size(o, e->size);
		*o++ = '\t';
		if (e->known) o = put_date(o, e->time);
		*o++ = 0;
	}
	mv_ui_rows(u, e_table, r, L.n);
	mv_ui_set(u, e_table, sel);
	want[0] = 0;
	free(r);
	free(t);
}
static void side_fill(void)
{
	struct mv_ui_row r[SRV_MAX + 1];
	r[0] = (struct mv_ui_row){ T(5, "SERVERS"), 0, -1, MV_UI_ROW_HEAD };
	for (int k = 0; k < nsrv; k++) r[k + 1] = (struct mv_ui_row){ srv[k].name, srv[k].host, -1, 0 };
	mv_ui_rows(u, e_side, r, (uint32_t)nsrv + 1);
	mv_ui_set(u, e_side, nsrv ? cur + 1 : -1);
}
static void title(void)
{
	char b[80];
	if (nsrv) snprintf(b, sizeof b, "%s — %s", T(0, "TNFS"), srv[cur].name);
	else snprintf(b, sizeof b, "%s", T(0, "TNFS"));
	mv_win_title(w, b);
}
static void build(void)
{
	int32_t h = wh - FOOT, tw = ww - RX - 10, k = row_sel();
	if (k >= 0) snprintf(want, sizeof want, "%s", name_of(k));
	if (u) mv_ui_free(u);
	e_table = 0;
	if (!(u = mv_ui_new(w))) { quit = 1; return; }
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_OWN, 0, 0, 0, (int16_t)ww, (int16_t)wh, 0, 0, 0, "", 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_SIDE, 0, 0, 0, SIDE_W, (int16_t)(h - 44), 0, 0, 0, "", 0, -1, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, nsrv < SRV_MAX ? 0 : MV_UI_OFF, 10, (int16_t)(h - 36), 149, 0, 0, 0, 0, T(4, "Add…"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, 0, RX, 8, 62, 0, 0, 0, 0, T(3, "Up"), T(13, "The folder above (Alt+Up)"), 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_FIELD, 0, (int16_t)(ww - 10 - FIND_W), 8, FIND_W, 0, 0, 0, 0, find, T(14, "Find in this folder"), 0, 36, 0, 0 },
		{ sizeof it[0], MV_UI_TABLE, 0, RX, 42, (int16_t)tw, (int16_t)(h - 42 - 46), 0, 0, 0, "", loaded ? T(15, "Nothing here") : "", -1, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT, RX, (int16_t)(h - 36), 150, 0, 0, 0, 0, T(2, "Copy to SD2"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, 0, RX + 160, (int16_t)(h - 36), 90, 0, 0, 0, 0, T(1, "Open"), 0, 0, 0, 0, 0 },
	};
	int32_t own, *ids[] = { &own, &e_side, &e_add, &e_up, &e_find, &e_table, &e_copy, &e_open };
	for (unsigned i = 0; i < sizeof it / sizeof it[0]; i++) *ids[i] = mv_ui_add(u, &it[i]);
	mv_ui_icons(u, e_table, ic16);
	side_fill();
	table_fill();
	mv_ui_focus(u, e_table);
	states();
	title();
	draw_all();
}
static void resize(int32_t nw, int32_t nh)
{
	if (os) mv_surface_free(os);
	ww = nw;
	wh = nh;
	os = mv_surface_new((uint32_t)ww, (uint32_t)wh, MV_FMT_RGB565, 0);
}

/* ---------------------------------------------------------------- the jobs */
static char ask_path[TN_PATH], ask_find[40];    /* of the list asked for */
static void say(const char *t, const char *s) { const char *ok[] = { "OK" }; mv_ui_alert(u, t, s, ok, 1); }
static void ask(const char *p, const char *f)
{
	if (!nsrv) return;
	net_stop();
	N.get = 0;
	fail = 0;
	said[0] = 0;
	snprintf(N.host, sizeof N.host, "%s", srv[cur].host);
	if (p != ask_path) snprintf(ask_path, sizeof ask_path, "%s", p);
	if (f != ask_find) snprintf(ask_find, sizeof ask_find, "%s", f);
	strcpy(N.path, ask_path);
	snprintf(N.pattern, sizeof N.pattern, !ask_find[0] || strpbrk(ask_find, "*?") ? "%s" : "*%s*", ask_find);
	N.l.n = N.l.pn = 0;
	N.l.cut = 0;
	if (!net_start()) fail = E_MEM;
	states();
	draw_foot();
}
static void server(int k)
{
	if (k < 0 || k >= nsrv) return;
	net_stop();
	cur = k;
	L.n = L.pn = 0;
	whole = 0;
	strcpy(path, "/");
	find[0] = want[0] = 0;
	loaded = 0;
	build();
	ask("/", "");
}
static void up(void)
{
	char p[TN_PATH];
	if (find[0]) { ask(path, ""); return; }
	if (!path[1]) return;
	strcpy(p, path);
	snprintf(want, sizeof want, "%s", strrchr(p, '/') + 1);
	tn_up(p);
	ask(p, "");
}
/* the copying's window: o67-tnfs.png C */
#define DW 400
#define DH 176
static mv_win_t *dw;
static mv_ui_t *du;
static int32_t d_bar, d_stop, d_host, d_name, d_ok, d_cancel;
static int d_add;                       /* the window is «Новый сервер» */
static void dlg_close(void)
{
	if (du) mv_ui_free(du);
	if (dw) mv_win_close(dw);
	du = 0;
	dw = 0;
	d_add = 0;
}
static int dlg_new(const char *t, int32_t h)
{
	struct mv_win_new n = { sizeof n, t, MV_WIN_CENTER, MV_WIN_CENTER, DW, h, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	if (dw || !(dw = mv_win_open(&n))) return 0;
	if (!(du = mv_ui_new(dw))) { dlg_close(); return 0; }
	return 1;
}
static void dlg_ground(void)            /* the page under all, then the elements */
{
	mv_surface_t *s = mv_win_surface(dw);
	if (s) mv_fill(s, 0, C_PAGE);
	mv_ui_draw(du);
}
static void dlg_line(int32_t y, const char *t, mv_font_t *f, uint32_t c)        /* its end is what counts in a path */
{
	mv_surface_t *s = mv_win_surface(dw);
	if (!s) return;
	mv_fill(s, &(mv_rect_t){ 15, y - 12, DW - 30, 17 }, C_PAGE);
	mv_text(s, f, 16, y, t, mv_text_fit(f, t, -1, DW - 32), c);
}
static void get_draw(void)              /* how far it is */
{
	char b[160];
	uint32_t got = N.got, ms = (uint32_t)((mv_time_us() - N.t0) / 1000), n = 0;
	int known = N.size != 0xFFFFFFFFu;
	if (known) n = (uint32_t)snprintf(b, sizeof b, T(80, "%s of %s"), size_of(got), size_of(N.size));
	else n = (uint32_t)snprintf(b, sizeof b, "%s", size_of(got));
	uint32_t sp = ms > 1500 ? (uint32_t)((uint64_t)got * 1000 / ms) : 0;    /* bytes a second */
	if (sp >= 103) {
		uint32_t t = sp * 10 / 1024;
		n += (uint32_t)snprintf(b + n, sizeof b - n, T(81, " · %lu%s%lu KB/s"), (unsigned long)(t / 10), T(23, "."), (unsigned long)(t % 10));
		if (known && N.size > got) snprintf(b + n, sizeof b - n, T(82, " · about %lu s left"), (unsigned long)((N.size - got) / sp + 1));
	}
	dlg_line(94, b, r12, C_DIM);
	if (known) mv_ui_set(du, d_bar, N.size > 1000 ? (int32_t)(got / (N.size / 1000 + 1)) : 0);
	mv_win_update(dw, 0);
}
static void get_dlg(void)
{
	char b[TN_PATH], to[320];
	dlg_ground();
	tn_shown(b, sizeof b, strrchr(N.path, '/') + 1);
	dlg_line(26, b, b13, C_TXT);
	snprintf(b, sizeof b, "%.*s", (int)(strrchr(N.to, '/') - N.to), N.to);
	snprintf(to, sizeof to, T(83, "to %s"), b);
	dlg_line(46, to, r12, C_DIM);
	get_draw();
}
static void get_start(void)
{
	fail = 0;
	said[0] = 0;
	snprintf(N.part, sizeof N.part, "%s.part", N.to);
	if (!dlg_new(N.then_open ? T(84, "Opening") : T(85, "Copying"), DH)) return;
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_OWN, 0, 15, 12, DW - 30, 40, 0, 0, 0, "", 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_OWN, 0, 15, 80, DW - 30, 20, 0, 0, 0, "", 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_PROGRESS, 0, 16, 60, DW - 34, 0, 0, 0, 0, "", 0, 0, 1000, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_CANCEL, DW - 114, DH - 40, 100, 0, 0, 0, 0, T(86, "Stop"), 0, 0, 0, 0, 0 },
	};
	int32_t own, *ids[] = { &own, &own, &d_bar, &d_stop };
	for (unsigned i = 0; i < 4; i++) *ids[i] = mv_ui_add(du, &it[i]);
	net_stop();
	N.get = 1;
	if (!net_start()) { fail = E_MEM; dlg_close(); draw_foot(); return; }
	get_dlg();
	states();
	draw_foot();
}
static int target(const char *root)     /* N.to: root/<server>/<path>, each part a name FAT takes */
{
	char p[TN_PATH], part[TN_PATH];
	int n = snprintf(N.to, sizeof N.to, "%s", root);
	tn_local(part, sizeof part, N.host);
	n += snprintf(N.to + n, sizeof N.to - (size_t)n, "/%s", part);
	strcpy(p, N.path);
	for (char *s = strtok(p, "/"); s; s = strtok(0, "/")) {
		tn_local(part, sizeof part, s);
		if (n + strlen(part) + 1 >= 250) return 0;
		n += snprintf(N.to + n, sizeof N.to - (size_t)n, "/%s", part);
	}
	return 1;
}
static void get(int then_open)
{
	int k = row_sel();
	struct mv_stat st = { .size = sizeof st };
	struct mv_volume v = { .size = sizeof v };
	if (k < 0 || N.tid > 0 || dw) return;
	const struct ent *e = &L.e[k];
	if (e->dir) {
		char p[TN_PATH];
		if (!then_open) return;
		if (tn_join(p, sizeof p, path, name_of(k))) { fail = TN_ELONG; draw_foot(); return; }
		ask(p, "");
		return;
	}
	snprintf(N.host, sizeof N.host, "%s", srv[cur].host);
	N.size = e->known ? e->size : 0xFFFFFFFFu;
	N.time = e->known ? e->time : 0;
	N.then_open = then_open;
	if (tn_join(N.path, sizeof N.path, path, name_of(k)) || !target(then_open ? OPENED : SAVE)) { fail = TN_ELONG; draw_foot(); return; }
	if (!then_open) {
		if (mv_volume_info(2, &v) != 0 || !(v.flags & MV_VOL_PRESENT)) { say(T(2, "Copy to SD2"), T(52, "There is no card in SD2.")); return; }
		if (v.flags & MV_VOL_READONLY) { say(T(2, "Copy to SD2"), T(51, "The card is write-protected.")); return; }
		if (mv_stat(N.to, &st) == 0) {
			char b[400];
			const char *q[] = { T(87, "Replace"), T(88, "Cancel") };
			snprintf(b, sizeof b, T(89, "%s is on the card already."), strrchr(N.to, '/') + 1);
			a_over = mv_ui_alert(u, T(2, "Copy to SD2"), b, q, 2);
			return;
		}
	}
	get_start();
}
static void open_got(void)
{
	static uint8_t b[512];
	int32_t fd = mv_open(N.to, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b);
	if (fd >= 0) mv_close(fd);
	int pic = kind(N.to, 0) == 3;
	if (!pic && n > 0 && memchr(b, 0, (size_t)n)) {
		mv_unlink(N.to);
		say(T(1, "Open"), T(90, "Malvina has no program for such a file. It can be copied to SD2."));
		return;
	}
	const char *prog = pic ? "/disk/Programs/View.mvx" : "/disk/Programs/Notepad.mvx", *av[] = { prog, N.to, 0 };
	struct mv_exec x = { sizeof x, prog, av, 0, "/ram", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	if (mv_exec(&x) < 0) say(T(1, "Open"), T(91, "The program for it does not start."));
}
static void poll(void)
{
	static uint32_t shown;
	if (N.tid <= 0) return;
	if (!N.done) {
		uint32_t t = io_ms(0);
		if (t - shown < 400) return;
		shown = t;
		if (N.get) { if (dw) get_draw(); } else draw_foot();
		return;
	}
	int code = N.code;
	net_stop();
	fail_sys = N.sys;
	fail = code == TN_ESTOP ? 0 : code;
	if (N.get) {
		dlg_close();
		if (!code && !N.then_open) snprintf(said, sizeof said, T(92, "Copied: %s"), N.to);
		if (code == TN_ESTOP) snprintf(said, sizeof said, "%s", T(93, "Stopped, nothing was written"));
		states();
		draw_foot();
		if (!code && N.then_open) open_got();
		return;
	}
	if (code) { want[0] = 0; states(); draw_foot(); return; }
	struct list l = L;                      /* the new list is shown, the old one's memory takes the next */
	L = N.l;
	N.l = l;
	strcpy(path, ask_path);
	strcpy(find, ask_find);
	whole = !find[0] ? L.n : whole;
	for (uint32_t k = 0; k < L.n; k++) order[k] = (uint16_t)k;
	if (sort_col >= 0) qsort(order, L.n, sizeof order[0], ent_cmp);
	int first = !loaded;
	loaded = 1;
	if (first) { build(); return; }
	mv_ui_text(u, e_find, find);
	table_fill();
	mv_ui_focus(u, e_table);
	states();
	draw_all();
}

/* ---------------------------------------------------------------- the window «Новый сервер»: o67-tnfs.png D */
#define AH 206
static char *dlg_get(int32_t id, char *b, size_t n)     /* without the spaces around */
{
	mv_ui_text_get(du, id, b, (uint32_t)n);
	while (*b == ' ') b++;
	for (size_t k = strlen(b); k && b[k - 1] == ' '; k--) b[k - 1] = 0;
	return b;
}
static const char *address(char *b, size_t n)   /* what was typed, "tnfs://host/" too; "": none */
{
	char *s = dlg_get(d_host, b, n);
	if (!strncasecmp(s, "tnfs://", 7)) s += 7;
	s[strcspn(s, "/ ")] = 0;
	for (char *p = s; *p; p++) if ((unsigned char)*p <= 32 || (unsigned char)*p > 126) return "";
	return s;
}
static void add_draw(void)
{
	dlg_ground();
	dlg_line(104, T(94, "Your own will do: the program tnfsd on a PC shares a folder."), r12, C_DIM);
	dlg_line(124, T(95, "The connection is not encrypted: not for private files."), r12, C_DIM);
	mv_win_update(dw, 0);
}
static void add_open(void)
{
	if (nsrv >= SRV_MAX || !dlg_new(T(96, "A new server"), AH)) return;
	d_add = 1;
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_OWN, 0, 15, 88, DW - 30, 44, 0, 0, 0, "", 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_LABEL, 0, 16, 19, 78, 0, 0, 0, 0, T(97, "Address:"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_FIELD, 0, 96, 13, DW - 114, 0, 0, 0, 0, "", 0, 0, 70, 0, 0 },
		{ sizeof it[0], MV_UI_LABEL, 0, 16, 55, 78, 0, 0, 0, 0, T(98, "Name:"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_FIELD, 0, 96, 49, DW - 114, 0, 0, 0, 0, "", 0, 0, 46, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_OFF, DW - 124, AH - 40, 110, 0, 0, 0, 0, T(99, "Add"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_CANCEL, DW - 234, AH - 40, 100, 0, 0, 0, 0, T(88, "Cancel"), 0, 0, 0, 0, 0 },
	};
	int32_t own, *ids[] = { &own, &own, &d_host, &own, &d_name, &d_ok, &d_cancel };
	for (unsigned i = 0; i < sizeof it / sizeof it[0]; i++) *ids[i] = mv_ui_add(du, &it[i]);
	mv_ui_focus(du, d_host);
	add_draw();
}
static void add_ok(void)
{
	char b[80], n[60];
	const char *h = address(b, sizeof b), *nm = dlg_get(d_name, n, sizeof n);
	int k = 0;
	if (!*h) { mv_ui_focus(du, d_host); return; }
	while (k < nsrv && strcasecmp(srv[k].host, h)) k++;     /* there already: gone to */
	if (k == nsrv) {
		snprintf(srv[k].host, sizeof srv[k].host, "%s", h);
		tn_shown(srv[k].name, sizeof srv[k].name, *nm ? nm : h);
		nsrv++;
	}
	dlg_close();
	cur = k;
	side_fill();
	cfg_write();
	server(k);
}
static void dlg_act(const struct mv_ui_act *a)
{
	if (!d_add) { if (a->id == d_stop && a->what == MV_UI_PRESS) { N.stop = 1; mv_signal(N.tid, MV_SIG_BREAK); mv_ui_enable(du, d_stop, 0); } return; }
	char b[80];
	if (a->what == MV_UI_EDIT) mv_ui_enable(du, d_ok, *address(b, sizeof b) != 0);
	else if (a->what == MV_UI_ENTER || (a->what == MV_UI_PRESS && a->id == d_ok)) add_ok();
	else if (a->what == MV_UI_PRESS && a->id == d_cancel) dlg_close();
}

/* ---------------------------------------------------------------- what is done */
static uint32_t about_tick(int got) { (void)got; poll(); return 100000; }
static void act(uint32_t id)
{
	if (dw && id != A_QUIT) return;
	switch (id) {
	case A_OPEN: get(1); break;
	case A_COPY: get(0); break;
	case A_QUIT: quit = 1; break;
	case A_CUT: mv_ui_edit(u, MV_UI_CUT); break;
	case A_COPYT: mv_ui_edit(u, MV_UI_COPY); break;
	case A_PASTE: mv_ui_edit(u, MV_UI_PASTE); break;
	case A_FIND: mv_ui_focus(u, e_find); break;
	case A_UP: up(); break;
	case A_AGAIN: { int k = row_sel(); if (k >= 0) snprintf(want, sizeof want, "%s", name_of(k)); ask(fail ? ask_path : path, fail ? ask_find : find); break; }
	case A_ADD: add_open(); break;
	case A_REMOVE:
		if (!nsrv) break;
		net_stop();
		memmove(&srv[cur], &srv[cur + 1], (size_t)(nsrv - cur - 1) * sizeof srv[0]);
		nsrv--;
		if (cur >= nsrv && cur) cur--;
		side_fill();
		cfg_write();
		if (nsrv) server(cur);
		else { L.n = L.pn = 0; strcpy(path, "/"); find[0] = 0; fail = 0; said[0] = 0; build(); }
		break;
	case A_HELP: {
		char b[700];
		snprintf(b, sizeof b, "%s\n%s\n%s", T(100, "TNFS is a simple network file system of retro computers: archives of programs and pictures, open to all."),
		         T(101, "Files are only read here. A copied one is on SD2, in malvina/TNFS, in the same folders as on the server."),
		         T(95, "The connection is not encrypted: not for private files."));
		say(T(71, "What TNFS is"), b);
		break;
	}
	case A_ABOUT: {
		const char *const what[] = { T(73, "Network archives for retro computers"), 0 };
		mv_about_show(&(struct mv_about){ .title = T(72, "About"), .name = T(0, "TNFS"), .version = T(74, "Version %s"), .what = what, .tick = about_tick });
		break;
	}
	}
}
static void find_enter(void)
{
	char b[40], *s = b;
	mv_ui_text_get(u, e_find, b, sizeof b);
	while (*s == ' ') s++;
	ask(path, s);
}
static void ui_act(const struct mv_ui_act *a, int enter)        /* enter: by that key */
{
	if (a->what == MV_UI_ANSWER) {
		if (a->id == a_over && a_over > 0) { a_over = 0; if (a->value == 0) get_start(); }
		return;
	}
	if (dw) return;
	if (a->id == e_side) { if (a->what == MV_UI_CHANGE && a->value > 0 && a->value - 1 != cur) server(a->value - 1); }
	else if (a->id == e_find) {
		if (a->what == MV_UI_ENTER) find_enter();
	} else if (a->id == e_table) {
		if (a->what == MV_UI_SORT) {
			sort_col = a->value & 0xFF;
			sort_down = a->value >> 8 & 1;
			int k = row_sel();
			if (k >= 0) snprintf(want, sizeof want, "%s", name_of(k));
			qsort(order, L.n, sizeof order[0], ent_cmp);
			table_fill();
		} else if (a->what == MV_UI_ENTER) { get(1); return; }
		if (said[0]) said[0] = 0;
		states();
		draw_foot();
	} else if (a->what == MV_UI_PRESS) {
		if (a->id == e_add) act(A_ADD);
		else if (a->id == e_up) act(A_UP);
		else if (a->id == e_copy && enter) find_enter();        /* ui gives a field's Enter to the blue button; the table keeps its own */
		else if (a->id == e_copy) act(A_COPY);
		else if (a->id == e_open) act(A_OPEN);
	}
}
static void fonts(void)
{
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
}
int main(void)
{
	l10n_cat = mv_cat_open("tnfs");
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "TNFS"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 600, 320 };
	ic16 = mv_surface_new(256, 16, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (!ic16 || !(w = mv_win_open(&n))) return 1;
	for (int k = 0; k < FI_KINDS; k++) mv_put(ic16, 16 * k, 0, ficon16[k], 16, 16, 32, MV_FMT_ARGB4444);
	resize(CW, CH);
	cfg_read();
	menu_set();
	build();
	if (nsrv) ask("/", "");
	struct mv_event ev = { .size = sizeof ev };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		uint32_t t = mv_ui_timeout(u), t1 = du ? mv_ui_timeout(du) : t;
		if (t1 < t) t = t1;
		if (N.tid > 0 && t > 50000) t = 50000;
		int got = mv_event(&ev, t) == 1;
		if (th_new()) { fonts(); build(); if (du && d_add) add_draw(); else if (du) get_dlg(); }
		poll();
		if (!got) { if (mv_ui_event(u, 0, &a) == 1) ui_act(&a, 0); if (du && mv_ui_event(du, 0, &a) == 1) dlg_act(&a); continue; }
		if (dw && ev.win == dw) {
			if (ev.type == MV_EV_CLOSE) { if (d_add) dlg_close(); else N.stop = 1; }
			else if (mv_ui_event(du, &ev, &a) == 1) dlg_act(&a);
			continue;
		}
		if (ev.win != w) { if (mv_ui_event(u, &ev, &a) == 1) ui_act(&a, 0); continue; }    /* its alert */
		if (ev.type == MV_EV_CLOSE) quit = 1;
		else if (ev.type == MV_EV_MENU) act(ev.key);
		else if (ev.type == MV_EV_RESIZE) { resize(ev.w, ev.h); build(); }
		else if (mv_ui_event(u, &ev, &a) == 1) ui_act(&a, ev.type == MV_EV_KEY_DOWN && ev.key == 0x28);
	}
	net_stop();
	unlink_net();
	cfg_write();
	dlg_close();
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
