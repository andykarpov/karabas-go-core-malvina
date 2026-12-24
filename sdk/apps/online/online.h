/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS (О46): what «Плазма» (PLATO) and «Видеотекс» (viewdata) have in common, included by each program once:
 *	the connection: a task of its own (the name, connect, reads, writes), bytes through two pipes (as in apps/irc);
 *	the services: the built-in ones, the user's own, the settings file <Settings>/<program>.cfg;
 *	the first page: the list of the services, «Добавить…» (docs/sketches/o46-online.png C, D).
 * The program gives ONL_NAME ("plasma"), ONL_PORT (a new service's), l10n_cat, the window w, its ui u and the fonts r11, r13,
 * b13. The texts 200 .. 239 are here.
 * ONL_PAGES (apps/bbs, О49): a service has a code page, onl_pages[] its names; the user's own one can be changed: the program gives
 * ONL_T_PAGE, ONL_T_EDIT, ONL_T_SAVE, ONL_T_CHANGE, ONL_T_NEEDS (its texts) too. ONL_W, ONL_ROWS: another size of the first page. */
#ifndef ONLINE_H
#define ONLINE_H
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include "net.h"

/* ---------------------------------------------------------------- the connection */
enum { ONL_IDLE, ONL_LOOKUP, ONL_CONNECT, ONL_UP, ONL_ENDED };
enum { ONL_E_NONE, ONL_E_NAME, ONL_E_CONNECT, ONL_E_CLOSED, ONL_E_IO };
static struct {
	char host[64], port[8];
	volatile int stage, stop, code;
	int in_w, out_r;                /* its ends of the pipes */
	mv_tid_t tid;
} onl_n;
static int onl_in = -1, onl_out = -1;   /* ours */

static int32_t onl_task(void *arg)
{
	(void)arg;
	static char b[1024];
	int fd = -1;
	struct addrinfo h = { 0 }, *ai = 0;
	h.ai_family = AF_INET;
	h.ai_socktype = SOCK_STREAM;
	if (getaddrinfo(onl_n.host, onl_n.port, &h, &ai)) { onl_n.code = ONL_E_NAME; goto end; }
	if (onl_n.stop) goto end;
	onl_n.stage = ONL_CONNECT;
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0 || connect(fd, ai->ai_addr, ai->ai_addrlen) < 0) { onl_n.code = ONL_E_CONNECT; goto end; }
	if (onl_n.stop) goto end;
	onl_n.stage = ONL_UP;
	while (!onl_n.stop) {
		struct pollfd p[2] = { { fd, POLLIN, 0 }, { onl_n.out_r, POLLIN, 0 } };
		if (poll(p, 2, 200) < 0) continue;
		if (p[0].revents) {
			int32_t k = (int32_t)recv(fd, b, sizeof b, 0);
			if (k <= 0) { onl_n.code = k == 0 ? ONL_E_CLOSED : ONL_E_IO; break; }
			for (int32_t at = 0; at < k;) {
				int32_t m = mv_write(onl_n.in_w, b + at, (uint32_t)(k - at));
				if (m <= 0) { onl_n.stop = 1; break; }
				at += m;
			}
		}
		if (p[1].revents) {
			int32_t k = mv_read(onl_n.out_r, b, sizeof b);
			if (k <= 0) break;              /* the program closed its end */
			for (int32_t at = 0; at < k;) {
				int32_t m = (int32_t)send(fd, b + at, (size_t)(k - at), 0);
				if (m <= 0) { onl_n.code = ONL_E_IO; goto end; }
				at += m;
			}
		}
	}
end:
	if (ai) freeaddrinfo(ai);
	if (fd >= 0) close(fd);
	mv_close(onl_n.in_w);
	mv_close(onl_n.out_r);
	onl_n.stage = ONL_ENDED;
	return 0;
}
static void onl_stop(void)
{
	int32_t code;
	if (onl_n.tid <= 0) return;
	onl_n.stop = 1;
	if (onl_out >= 0) mv_close(onl_out);
	if (onl_in >= 0) mv_close(onl_in);
	onl_in = onl_out = -1;
	mv_signal(onl_n.tid, MV_SIG_BREAK);     /* a name, a connection waited for */
	mv_task_wait(onl_n.tid, &code, 30000000);
	onl_n.tid = 0;
	onl_n.stage = ONL_IDLE;
}
static int onl_start(const char *host, int port)
{
	int32_t pi[2], po[2];
	onl_stop();
	if (mv_pipe(pi) < 0) return -1;
	if (mv_pipe(po) < 0) { mv_close(pi[0]); mv_close(pi[1]); return -1; }
	memset(&onl_n, 0, sizeof onl_n);
	snprintf(onl_n.host, sizeof onl_n.host, "%s", host);
	snprintf(onl_n.port, sizeof onl_n.port, "%d", port);
	onl_n.stage = ONL_LOOKUP;
	onl_n.in_w = pi[1];
	onl_n.out_r = po[0];
	onl_in = pi[0];
	onl_out = po[1];
	struct mv_spawn sp = { sizeof sp, onl_task, 0, 8192, MV_PRI_NORMAL, { 0 }, ONL_NAME " net" };
	onl_n.tid = mv_task_spawn(&sp);
	if (onl_n.tid > 0) return 0;
	mv_close(pi[0]); mv_close(pi[1]); mv_close(po[0]); mv_close(po[1]);
	onl_in = onl_out = -1;
	onl_n.tid = 0;
	onl_n.stage = ONL_IDLE;
	return -1;
}
static void onl_send(const void *b, uint32_t n) { if (onl_out >= 0 && onl_n.stage == ONL_UP) mv_write(onl_out, b, n); }
static int32_t onl_read(void *b, uint32_t n)    /* > 0 bytes, 0 nothing now, -1 the end */
{
	if (onl_in < 0) return -1;
	struct mv_pollfd p = { onl_in, MV_POLL_IN, 0 };
	if (mv_poll(&p, 1, 0) <= 0) return 0;
	int32_t k = mv_read(onl_in, b, n);
	return k > 0 ? k : -1;
}
static const char *onl_why(void)                /* the end's reason, a line */
{
	static char b[160];
	switch (onl_n.code) {
	case ONL_E_NAME: snprintf(b, sizeof b, T(200, "%s: not found"), onl_n.host); break;
	case ONL_E_CONNECT: snprintf(b, sizeof b, T(201, "%s:%s: no connection"), onl_n.host, onl_n.port); break;
	case ONL_E_CLOSED: snprintf(b, sizeof b, "%s", T(202, "The server closed the connection")); break;
	default: snprintf(b, sizeof b, "%s", T(203, "The connection is lost"));
	}
	return b;
}
static int onl_no_module(void)                  /* a ZiFi32 alone: it gives no sockets */
{
	struct mv_net_status st = { .size = sizeof st };
	mv_net_status(&st);
	return !(st.modules & 1u << MV_NET_ESP8266) && (st.modules & 1u << MV_NET_ESP32);
}

/* ---------------------------------------------------------------- the services, the settings */
#ifndef ONL_MAX
#define ONL_MAX 24
#endif
#define ONL_CFG (ONL_MAX * 128 > 4096 ? ONL_MAX * 128 : 4096)   /* the settings file: a line of a service is under 116 bytes */
struct onl_service { char name[32], host[64], about[96]; int port, own;
#ifdef ONL_PAGES
	int cp, plain;                  /* plain: 1 without RIPscrip, 2 without NAPLPS (bits) */
	const char *tag;                /* its graphics: shown with it in the list; 0: none */
#endif
};
static struct onl_service onl_s[ONL_MAX];
static int onl_ns, onl_sel, onl_top;
static char onl_cfg[80], onl_last[32];

static void onl_add(const char *name, const char *host, int port, const char *about, int own)
{
	if (onl_ns == ONL_MAX) return;
	struct onl_service *s = &onl_s[onl_ns++];
	snprintf(s->name, sizeof s->name, "%s", name);
	snprintf(s->host, sizeof s->host, "%s", host);
	snprintf(s->about, sizeof s->about, "%s", about);
	s->port = port;
	s->own = own;
#ifdef ONL_PAGES
	s->cp = s->plain = 0;
	s->tag = 0;
#endif
}
static int onl_port(const char *s)              /* 1 .. 65535, else 0 */
{
	int v = 0;
	if (!*s) return 0;
	for (; *s; s++) {
		if (*s < '0' || *s > '9' || v > 6553) return 0;
		v = v * 10 + *s - '0';
	}
	return v > 65535 ? 0 : v;
}
#ifdef ONL_PAGES
static const char *const onl_pages[ONL_PAGES];
static int onl_cp(char *s, int *plain)          /* the code page, <TAB>plain */
{
	char *q = strchr(s, '\t');
	if (q) *q++ = 0;
	*plain = q ? atoi(q) & 3 : 0;
	int v = onl_port(s);
	return v < ONL_PAGES ? v : 0;
}
#endif
static void onl_cfg_read(void (*line)(const char *key, int v))  /* after the built-in services were added */
{
	struct mv_stat st;
	static char b[ONL_CFG];
	snprintf(onl_cfg, sizeof onl_cfg, "%s/%s.cfg", mv_stat("/sd2/malvina", &st) == 0 ? "/sd2/malvina/Settings" : "/disk/System/Settings", ONL_NAME);
	int32_t fd = mv_open(onl_cfg, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return;
	b[n] = 0;
	for (char *ln = b, *nl; ln && *ln; ln = nl) {
		if ((nl = strchr(ln, '\n'))) *nl++ = 0;
		char *v = strchr(ln, ' ');
		if (*ln == '#' || !v) continue;
		*v++ = 0;
		if (!strcmp(ln, "last")) snprintf(onl_last, sizeof onl_last, "%s", v);
		else if (!strcmp(ln, "service")) {              /* name<TAB>host<TAB>port */
			char *h = strchr(v, '\t'), *p = h ? strchr(h + 1, '\t') : 0;
			if (!p) continue;
			*h++ = 0;
			*p++ = 0;
#ifdef ONL_PAGES                                /* ... <TAB>code page */
			char *g = strchr(p, '\t');
			if (g) *g++ = 0;
#endif
#ifdef ONL_PAGES                                /* built in since then: that one, with its characters */
			int i = 0;
			while (i < onl_ns && (onl_s[i].own || strcmp(onl_s[i].name, v) || strcmp(onl_s[i].host, h) || onl_s[i].port != onl_port(p))) i++;
			if (i < onl_ns) { if (g) onl_s[i].cp = onl_cp(g, &onl_s[i].plain); continue; }
			if (onl_ns == ONL_MAX) continue;
#endif
			if (*v && *h && onl_port(p)) onl_add(v, h, onl_port(p), "", 1);
#ifdef ONL_PAGES
			else continue;
			if (g && onl_ns && onl_s[onl_ns - 1].own && !strcmp(onl_s[onl_ns - 1].host, h)) onl_s[onl_ns - 1].cp = onl_cp(g, &onl_s[onl_ns - 1].plain);
		} else if (!strcmp(ln, "page")) {               /* a built-in one's: code page<TAB>host<TAB>port */
			char *h = strchr(v, '\t'), *p = h ? strchr(h + 1, '\t') : 0;
			if (!p) continue;
			*h++ = 0;
			*p++ = 0;
			char *f = strchr(p, '\t');
			if (f) *f++ = 0;
			int none, cp = onl_cp(v, &none);
			for (int i = 0; i < onl_ns; i++) if (!onl_s[i].own && !strcmp(onl_s[i].host, h) && onl_s[i].port == onl_port(p)) { onl_s[i].cp = cp; onl_s[i].plain = f ? atoi(f) & 3 : 0; }
#endif
		} else line(ln, atoi(v));
	}
	for (int i = 0; i < onl_ns; i++) if (!strcmp(onl_s[i].name, onl_last)) onl_sel = i;
}
static void onl_cfg_write(const char *lines)            /* lines: the program's own, "key value\n" each */
{
	static char b[ONL_CFG];
	int n = snprintf(b, sizeof b, "%s", lines);
	if (*onl_last) n += snprintf(b + n, sizeof b - (size_t)n, "last %s\n", onl_last);
#ifdef ONL_PAGES
	static const char *const plain[4] = { "", "\t1", "\t2", "\t3" };
	for (int i = 0; i < onl_ns; i++)
		if (onl_s[i].own) n += snprintf(b + n, sizeof b - (size_t)n, "service %s\t%s\t%d\t%d%s\n", onl_s[i].name, onl_s[i].host, onl_s[i].port, onl_s[i].cp, plain[onl_s[i].plain]);
		else n += snprintf(b + n, sizeof b - (size_t)n, "page %d\t%s\t%d%s\n", onl_s[i].cp, onl_s[i].host, onl_s[i].port, plain[onl_s[i].plain]);
#else
	for (int i = 0; i < onl_ns; i++)
		if (onl_s[i].own) n += snprintf(b + n, sizeof b - (size_t)n, "service %s\t%s\t%d\n", onl_s[i].name, onl_s[i].host, onl_s[i].port);
#endif
	char *e = strrchr(onl_cfg, '/');
	*e = 0;
	mv_mkdir(onl_cfg, 0755);
	*e = '/';
	int32_t fd = mv_open(onl_cfg, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
}

/* ---------------------------------------------------------------- the first page */
#define ONL_ROW 40
#ifndef ONL_ROWS
#define ONL_W 558
#define ONL_ROWS 6
#endif
#define ONL_NOTE (50 + ONL_ROWS * ONL_ROW)      /* the line under the list */
#define ONL_H (ONL_NOTE + 84)
#define ONL_C_FIELD TH(0xFFFFFFFFu, TD_FIELD)
#define ONL_C_LINE TH(0xFFB0B4BEu, TD_LINE)
#define ONL_C_TXT TH(0xFF1E2228u, TD_TXT)
#define ONL_C_DIM TH(0xFF606874u, TD_DIM)
#define ONL_C_ERR TH(0xFFB4342Cu, 0xFFF08078u)
#define ONL_C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define ONL_C_ACC 0xFF3C5A8Cu
static int32_t onl_b_add, onl_b_del, onl_b_go;
static char onl_note[200];                      /* under the list, instead of the usual line; "": that one */
static int onl_bad;                             /* onl_note: an error */
static int onl_busy(void) { return onl_n.tid > 0; }

static void onl_draw_list(void)
{
	mv_surface_t *s = mv_win_surface(w);
	mv_rect_t r = { 16, 40, ONL_W - 32, ONL_ROWS * ONL_ROW + 10 }, t = { 16, ONL_NOTE, ONL_W - 32, 30 };
	if (!s) return;
	mv_fill(s, &r, ONL_C_FIELD);
	mv_frame(s, &r, ONL_C_LINE);
	if (onl_sel < onl_top) onl_top = onl_sel;
	if (onl_sel >= onl_top + ONL_ROWS) onl_top = onl_sel - ONL_ROWS + 1;
	for (int k = 0; k < ONL_ROWS && onl_top + k < onl_ns; k++) {
		const struct onl_service *v = &onl_s[onl_top + k];
		int sel = onl_top + k == onl_sel;
		int32_t y = 42 + k * ONL_ROW;
		char a[80];
		mv_rect_t row = { 18, y, ONL_W - 36, ONL_ROW - 2 };
		if (sel) mv_fill(s, &row, ONL_C_ACC);
		snprintf(a, sizeof a, "%s:%d", v->host, v->port);
		int32_t aw = mv_text_width(r11, a, -1);
		mv_text(s, b13, 28, y + 16, v->name, mv_text_fit(b13, v->name, -1, ONL_W - 80 - aw), sel ? 0xFFFFFFFFu : ONL_C_TXT);
		mv_text(s, r11, ONL_W - 30 - aw, y + 16, a, -1, sel ? 0xFFD2DCF0u : ONL_C_DIM);
		mv_text(s, r11, 28, y + 31, v->about, -1, sel ? 0xFFD2DCF0u : ONL_C_DIM);
#ifdef ONL_PAGES
		if (v->cp || v->tag) {          /* not the usual one */
			const char *tag = v->cp ? onl_pages[v->cp] : v->tag;
			int32_t tw = mv_text_width(r11, tag, -1);
			mv_rect_t box = { ONL_W - 30 - tw - 10, y + 20, tw + 10, 15 };
			uint32_t c = sel ? 0xFFD2DCF0u : TH(ONL_C_ACC, TD_ACC);
			mv_frame(s, &box, c);
			mv_text(s, r11, box.x + 5, y + 31, tag, -1, c);
		}
#endif
	}
	if (onl_ns > ONL_ROWS) {                /* where in the list */
		int32_t h = ONL_ROWS * ONL_ROW + 6, th = h * ONL_ROWS / onl_ns;
		mv_rect_t b = { ONL_W - 22, 42 + (h - th) * onl_top / (onl_ns - ONL_ROWS), 4, th };
		mv_fill(s, &b, ONL_C_LINE);
	}
	mv_fill(s, &t, ONL_C_PAGE);
#ifdef ONL_PAGES
	const char *n = *onl_note ? onl_note : ONL_T_NEEDS;
#else
	const char *n = *onl_note ? onl_note : T(204, "Needs the ESP8266 module. The server itself asks the name; the program does not keep it.");
#endif
	mv_text(s, r11, 16, ONL_NOTE + 20, n, mv_text_fit(r11, n, -1, ONL_W - 32), onl_bad ? ONL_C_ERR : ONL_C_DIM);
	mv_win_update(w, &r);
	mv_win_update(w, &t);
}
static void onl_say(const char *text, int bad)
{
	snprintf(onl_note, sizeof onl_note, "%s", text);
	onl_bad = bad;
}
static void onl_draw(void) { mv_ui_draw(u); onl_draw_list(); }
#ifdef ONL_PAGES
static int32_t onl_b_edit;
#endif
static void onl_buttons(void)
{
#ifdef ONL_PAGES
	mv_ui_show(u, onl_b_edit, onl_ns && onl_s[onl_sel].own);
	mv_ui_enable(u, onl_b_edit, !onl_busy());
#endif
	mv_ui_text(u, onl_b_go, onl_busy() ? T(205, "Cancel") : T(206, "Connect"));
	mv_ui_show(u, onl_b_del, onl_ns && onl_s[onl_sel].own);
	mv_ui_enable(u, onl_b_del, !onl_busy());
	mv_ui_enable(u, onl_b_add, !onl_busy() && onl_ns < ONL_MAX);
}
static void onl_page(const char *head)          /* the elements of the page in a new ui */
{
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = MV_UI_LABEL; it.x = 16; it.y = 12; it.w = ONL_W - 32; it.text = head;
	mv_ui_add(u, &it);
	it.kind = MV_UI_OWN; it.y = 40; it.h = ONL_NOTE - 10; it.text = 0;
	mv_ui_add(u, &it);
	it.kind = MV_UI_BUTTON; it.y = ONL_H - 40; it.h = 0; it.w = 110; it.text = T(207, "Add…");
	onl_b_add = mv_ui_add(u, &it);
	it.x = 136; it.text = T(208, "Remove"); it.flags = MV_UI_HIDDEN;
#ifdef ONL_PAGES
	it.text = ONL_T_EDIT;
	onl_b_edit = mv_ui_add(u, &it);
	it.x = 256; it.text = T(208, "Remove");
#endif
	onl_b_del = mv_ui_add(u, &it);
	it.x = ONL_W - 16 - 120; it.w = 120; it.flags = MV_UI_DEFAULT; it.text = T(206, "Connect");
	onl_b_go = mv_ui_add(u, &it);
	mv_ui_focus(u, onl_b_go);
	onl_buttons();
	onl_draw();
}
static void onl_pick(int i)
{
	if (onl_busy() || i < 0 || i >= onl_ns || i == onl_sel) return;
	onl_sel = i;
	onl_say("", 0);
	onl_buttons();
	onl_draw_list();
}
static void onl_go(void)                        /* «Подключить» / «Отмена» */
{
	char b[160];
	if (onl_busy()) { onl_stop(); onl_say("", 0); }
	else if (onl_no_module()) onl_say(T(209, "It needs the ESP8266 module: the ZiFi32 gives programs no connections"), 1);
	else if (onl_ns) {
		const struct onl_service *s = &onl_s[onl_sel];
		snprintf(b, sizeof b, T(210, "Connecting to %s:%d…"), s->host, s->port);
		snprintf(onl_last, sizeof onl_last, "%s", s->name);
		if (onl_start(s->host, s->port) == 0) onl_say(b, 0);
		else onl_say(T(211, "Not enough memory"), 1);
	}
	onl_buttons();
	onl_draw_list();
}
static void onl_fail(void)                      /* ended before it was up */
{
	char b[160];
	snprintf(b, sizeof b, "%s", onl_why());
	onl_stop();
	onl_say(b, 1);
	onl_buttons();
	onl_draw_list();
}
static int onl_event(const struct mv_event *ev) /* the list's own events; 1: taken */
{
	int in = ev->x >= 16 && ev->x < ONL_W - 16 && ev->y >= 42 && ev->y < 42 + ONL_ROWS * ONL_ROW, k = onl_top + (ev->y - 42) / ONL_ROW;
	static uint32_t t0;
	switch (ev->type) {
	case MV_EV_BUTTON_DOWN:
		if (!in || ev->button != 1) return 0;
		if (k < onl_ns && k == onl_sel && ev->time_ms - t0 < 400 && !onl_busy()) { t0 = 0; onl_go(); return 1; }
		t0 = ev->time_ms;
		onl_pick(k);
		return 1;
	case MV_EV_WHEEL: onl_pick(onl_sel - (ev->dy > 0 ? 1 : -1)); return 1;
	case MV_EV_KEY_DOWN:
		if (ev->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) return 0;
		if (ev->key == 0x52 || ev->key == 0x51) { onl_pick(onl_sel + (ev->key == 0x51 ? 1 : -1)); return 1; }
		if (ev->key == 0x29 && onl_busy()) { onl_go(); return 1; }     /* Esc */
	}
	return 0;
}
static void onl_remove(void)
{
	if (onl_busy() || !onl_ns || !onl_s[onl_sel].own) return;
	memmove(&onl_s[onl_sel], &onl_s[onl_sel + 1], (size_t)(onl_ns - onl_sel - 1) * sizeof onl_s[0]);
	onl_ns--;
	if (onl_sel >= onl_ns) onl_sel = onl_ns ? onl_ns - 1 : 0;
	if (onl_top > onl_sel) onl_top = onl_sel;
	onl_say("", 0);
	onl_buttons();
	onl_draw_list();
}

/* «Добавить…»: a name, an address, a port */
static mv_win_t *onl_dw;
static mv_ui_t *onl_du;
static int32_t onl_d_f[3], onl_d_ok, onl_d_no, onl_d_err;
static void onl_dlg_close(void)
{
	if (onl_du) mv_ui_free(onl_du);
	if (onl_dw) mv_win_close(onl_dw);
	onl_du = 0;
	onl_dw = 0;
}
#ifdef ONL_PAGES
static int onl_d_edit = -1;                     /* the one changed; -1: a new one */
static int32_t onl_d_cp;
#define ONL_D_MORE 36
#define ONL_D_TITLE (onl_d_edit < 0 ? T(212, "A new service") : ONL_T_CHANGE)
#else
#define ONL_D_MORE 0
#define ONL_D_TITLE T(212, "A new service")
#endif
static void onl_dlg_open(void)
{
#ifdef ONL_PAGES
	if (onl_dw || onl_busy() || (onl_d_edit < 0 && onl_ns == ONL_MAX)) return;
#else
	if (onl_dw || onl_busy() || onl_ns == ONL_MAX) return;
#endif
	const int32_t aw = 380, ah = 194 + ONL_D_MORE;
	struct mv_win_new n = { sizeof n, ONL_D_TITLE, MV_WIN_CENTER, MV_WIN_CENTER, aw, ah, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	if (!(onl_dw = mv_win_open(&n))) return;
	if (!(onl_du = mv_ui_new(onl_dw))) { onl_dlg_close(); return; }
	const char *labs[3] = { T(213, "Name:"), T(214, "Address:"), T(215, "Port:") };
	char port[8];
	snprintf(port, sizeof port, "%d", ONL_PORT);
	struct mv_ui_item it = { .size = sizeof it };
	for (int k = 0; k < 3; k++) {
		it.kind = MV_UI_LABEL; it.x = 15; it.y = 18 + 36 * k; it.w = 80; it.text = labs[k]; it.max = 0;
		mv_ui_add(onl_du, &it);
		it.kind = MV_UI_FIELD; it.x = 99; it.y = 12 + 36 * k; it.w = k == 2 ? 80 : aw - 114; it.text = k == 2 ? port : ""; it.max = k == 0 ? 31 : k == 1 ? 63 : 5;
		onl_d_f[k] = mv_ui_add(onl_du, &it);
	}
#ifdef ONL_PAGES
	const struct onl_service *o = onl_d_edit < 0 ? 0 : &onl_s[onl_d_edit];
	if (o) {
		snprintf(port, sizeof port, "%d", o->port);
		mv_ui_text(onl_du, onl_d_f[0], o->name);
		mv_ui_text(onl_du, onl_d_f[1], o->host);
		mv_ui_text(onl_du, onl_d_f[2], port);
	}
	it.kind = MV_UI_LABEL; it.x = 15; it.y = 126; it.w = 80; it.text = ONL_T_PAGE; it.max = 0;
	mv_ui_add(onl_du, &it);
	it.kind = MV_UI_DROP; it.x = 99; it.y = 120; it.w = 140; it.text = "";
	onl_d_cp = mv_ui_add(onl_du, &it);
	mv_ui_items(onl_du, onl_d_cp, onl_pages, ONL_PAGES);
	mv_ui_set(onl_du, onl_d_cp, o ? o->cp : 0);
#endif
	it.kind = MV_UI_LABEL; it.x = 15; it.y = 124 + ONL_D_MORE; it.w = aw - 30; it.text = ""; it.max = 0;
	onl_d_err = mv_ui_add(onl_du, &it);
	it.kind = MV_UI_BUTTON; it.y = ah - 40; it.x = aw - 15 - 110; it.w = 110; it.flags = MV_UI_DEFAULT; it.text = T(216, "Add");
#ifdef ONL_PAGES
	if (o) it.text = ONL_T_SAVE;
#endif
	onl_d_ok = mv_ui_add(onl_du, &it);
	it.x -= 110; it.w = 100; it.flags = MV_UI_CANCEL; it.text = T(205, "Cancel");
	onl_d_no = mv_ui_add(onl_du, &it);
	mv_ui_focus(onl_du, onl_d_f[0]);
	mv_ui_draw(onl_du);
}
static int onl_dlg_ok(void)                     /* 1: added */
{
	char v[3][64];
	for (int k = 0; k < 3; k++) {
		mv_ui_text_get(onl_du, onl_d_f[k], v[k], sizeof v[k]);
		char *a = v[k], *e = a + strlen(a);
		while (e > a && e[-1] == ' ') *--e = 0;
		while (*a == ' ') a++;
		memmove(v[k], a, strlen(a) + 1);
	}
	int bad = !*v[1] || strchr(v[1], ' ') || strchr(v[1], ':') || strchr(v[1], '/') ? 1 : !onl_port(v[2]) ? 2 : 0;
	if (bad) {
		mv_ui_text(onl_du, onl_d_err, bad == 1 ? T(217, "The address: a name or numbers, without the port") : T(218, "The port: 1 to 65535"));
		mv_ui_focus(onl_du, onl_d_f[bad]);
		return 0;
	}
#ifdef ONL_PAGES
	int cp = mv_ui_get(onl_du, onl_d_cp);
	if (onl_d_edit >= 0) {
		struct onl_service *o = &onl_s[onl_d_edit];
		snprintf(o->name, sizeof o->name, "%s", *v[0] ? v[0] : v[1]);
		snprintf(o->host, sizeof o->host, "%s", v[1]);
		o->port = onl_port(v[2]);
		o->cp = cp;
		onl_dlg_close();
		onl_draw_list();
		return 1;
	}
#endif
	onl_add(*v[0] ? v[0] : v[1], v[1], onl_port(v[2]), "", 1);
#ifdef ONL_PAGES
	onl_s[onl_ns - 1].cp = cp;
#endif
	onl_dlg_close();
	onl_pick(onl_ns - 1);
	return 1;
}
static int onl_dlg_event(const struct mv_event *ev)     /* its window's event (or 0: a tick); 1: a service added */
{
	struct mv_ui_act a = { .size = sizeof a };
	if (ev && ev->type == MV_EV_CLOSE) { onl_dlg_close(); return 0; }
	if (mv_ui_event(onl_du, ev, &a) != 1) return 0;
	if ((a.what == MV_UI_PRESS && a.id == onl_d_ok) || a.what == MV_UI_ENTER) return onl_dlg_ok();
	if (a.what == MV_UI_PRESS && a.id == onl_d_no) onl_dlg_close();
	return 0;
}
#endif
