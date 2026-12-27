/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: /disk/Programs/Mail.mvx, «Почта» (О68, the approved sketch docs/sketches/o68-mail.png): one mailbox by IMAP: the folders at the
 * left, the letters above, the chosen one under them; an answer and a new letter by SMTP. The letters stay on the server; only the heads and
 * the text of the one opened come, its files by a button. The protocols, the parts, the charsets: mailcore.c (built on the PC too:
 * tests/o68mail); a letter is laid out by burrow/webcore.c (a plain text goes through it as well), its pictures are never fetched from the
 * network. A letter is written in Notepad's editor (notecore.c, edcore.c).
 * The network lives in a task of its own, a task for each job; the connection stays between them (a handshake takes 10-20 s on the board).
 * What the server tells comes to the window by a ring of events. TCP: only through the ESP8266. The password: mail.cfg, as it is typed
 * (the user's decision, 2026-12-27). The texts: English, the catalog "mail". */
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
#include "tls.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "about.h"
#include "mailcore.h"
#include "notecore.h"
#include "keys.h"
#include "../files/ficons.h"

static mv_catalog_t *l10n_cat;

#define CW 758                          /* the content (the sketch's window 760 x 500) */
#define CH 474
#define SIDE_W 150
#define FOOT 24
#define ROW 23
#define FROW 24                         /* a folder's row */
#define FTOP 62
#define SBW 15
#define HEAD 51                         /* the letter's head */
#define FILE_H 30
#define BATCH 30                        /* letters asked for at once */
#define TEXT_MAX (96u * 1024)           /* of a letter's text, on the way */
#define CHECK_MS (5 * 60 * 1000u)
#define SAVE "/sd2/malvina/Mail"
#define OPENED "/ram/mail"
#define CLIP "text/plain;charset=utf-8"
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_SIDE TH(0xFFE8EBF0u, TD_SIDE)
#define C_SEP TH(0xFFD2D6DCu, TD_SEP)
#define C_LINE TH(0xFFA8AEB8u, TD_LINE)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF606874u, TD_DIM)
#define C_ACC 0xFF3C5A8Cu
#define C_ON 0xFFFFFFFFu                /* on the accent */
#define C_ON_DIM 0xFFD2DCECu
#define C_GREY TH(0xFFD4DAE4u, TD_SEL)  /* a selection without the keyboard */
#define C_LINK TH(0xFF2A5DB0u, TD_ACC)
#define C_QUOTE TH(0xFF46648Cu, 0xFF8FB0E0u)
#define C_TRACK TH(0xFFECEEF2u, TD_SIDE)
#define C_THUMB TH(0xFFC4CAD4u, TD_THUMB)
#define C_SEL TH(0xFFC4D6F0u, TD_SEL)
#define C_GOOD TH(0xFF288250u, 0xFF6CC88Au)
#define C_WARN TH(0xFFB47814u, 0xFFE6B45Au)
#define C_BAD TH(0xFFB4342Cu, 0xFFF08078u)

static mv_win_t *w;
static mv_ui_t *u;
static mv_surface_t *os, *ts, *ic16[2]; /* the window's picture, the letter's text, a file's and a picture's icons */
static int32_t ts_w, ts_h;
static mv_font_t *r11, *r12, *r13, *b11, *b13, *b15, *b18, *m13;
static int32_t ww = CW, wh = CH;
static int quit;

/* ---------------------------------------------------------------- the mailbox's settings: mail.cfg */
static const struct service { const char *name, *domains, *imap, *smtp; uint16_t sport; } SV[] = {
	{ "Gmail", "gmail.com googlemail.com", "imap.gmail.com", "smtp.gmail.com", 465 },
	{ "Яндекс Почта", "yandex.ru yandex.com yandex.by yandex.kz yandex.ua ya.ru narod.ru", "imap.yandex.ru", "smtp.yandex.ru", 465 },
	{ "Mail.ru", "mail.ru bk.ru inbox.ru list.ru internet.ru", "imap.mail.ru", "smtp.mail.ru", 465 },
	{ "iCloud", "icloud.com me.com mac.com", "imap.mail.me.com", "smtp.mail.me.com", 587 },
	{ "ukr.net", "ukr.net", "imap.ukr.net", "smtp.ukr.net", 465 },
	{ "Rambler", "rambler.ru lenta.ru autorambler.ru myrambler.ru ro.ru", "imap.rambler.ru", "smtp.rambler.ru", 465 },
	{ "Yahoo", "yahoo.com", "imap.mail.yahoo.com", "smtp.mail.yahoo.com", 465 },
	{ "GMX", "gmx.net gmx.de gmx.com", "imap.gmx.net", "mail.gmx.net", 465 },
	{ "Fastmail", "fastmail.com fastmail.fm", "imap.fastmail.com", "smtp.fastmail.com", 465 },
	{ "Zoho", "zoho.com", "imap.zoho.com", "smtp.zoho.com", 465 },
};
#define NSV ((int)(sizeof SV / sizeof SV[0]))
#define OTHER NSV
struct account { int sv, iport, sport, start, keep; char addr[100], user[100], pass[100], imap[72], smtp[72]; };
static struct account ac = { .sv = 0, .iport = 993, .sport = 465, .keep = 1 };
static char cfg[60];
static void cfg_read(void)
{
	static char b[1200];
	struct mv_stat st = { .size = sizeof st };
	snprintf(cfg, sizeof cfg, "%s/mail.cfg", "/disk/System/Settings");
	if (mv_stat(cfg, &st)) return;
	int32_t fd = mv_open(cfg, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	for (char *s = b, *e; *s; s = e) {
		e = s + strcspn(s, "\r\n");
		while (*e == '\r' || *e == '\n') *e++ = 0;
		char *v = strchr(s, ' ');
		if (!v) continue;
		*v++ = 0;
		#define STR(k, f) if (!strcmp(s, k)) snprintf(ac.f, sizeof ac.f, "%s", v)
		STR("address", addr);
		STR("user", user);
		STR("password", pass);
		STR("imap", imap);
		STR("smtp", smtp);
		if (!strcmp(s, "imapport")) ac.iport = atoi(v);
		if (!strcmp(s, "smtpport")) ac.sport = atoi(v);
		if (!strcmp(s, "starttls")) ac.start = atoi(v);         /* by hand: STARTTLS at a port other than 587 */
		if (!strcmp(s, "service")) { ac.sv = OTHER; for (int k = 0; k < NSV; k++) if (!strcmp(SV[k].name, v)) ac.sv = k; }
		#undef STR
	}
	memset(b, 0, sizeof b);
	if (ac.addr[0] && !ac.pass[0]) ac.keep = 0;     /* not remembered: stays so */
}
static int cfg_write(void)
{
	char b[1200];
	int n = snprintf(b, sizeof b, "service %s\naddress %s\nuser %s\nimap %s\nimapport %d\nsmtp %s\nsmtpport %d\n", ac.sv < NSV ? SV[ac.sv].name : "other", ac.addr, ac.user, ac.imap, ac.iport, ac.smtp, ac.sport);
	if (ac.start) n += snprintf(b + n, sizeof b - (size_t)n, "starttls 1\n");
	if (ac.keep) n += snprintf(b + n, sizeof b - (size_t)n, "password %s\n", ac.pass);
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(cfg, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644), r = fd < 0 ? fd : mv_write(fd, b, (uint32_t)n);
	if (fd >= 0) mv_close(fd);
	memset(b, 0, sizeof b);
	return r == n;
}
static int in_list(const char *list, const char *word)
{
	size_t l = strlen(word);
	for (const char *s = list; *s; s += strcspn(s, " "), s += strspn(s, " ")) if (strcspn(s, " ") == l && !strncasecmp(s, word, l)) return 1;
	return 0;
}
static const char *login_of(const struct account *a, int smtp)  /* the name to go in by */
{
	static char b[2][100];
	const char *d = strchr(a->addr, '@');
	int part = a->sv < NSV && d && (!strcmp(SV[a->sv].name, "iCloud") ? !smtp : a->sv == 1 && in_list(SV[1].domains, d + 1));    /* both say: the part before @ */
	if (a->sv == OTHER && a->user[0]) return a->user;
	snprintf(b[smtp], sizeof b[0], "%.*s", part ? (int)(d - a->addr) : 99, a->addr);
	return b[smtp];
}

/* ---------------------------------------------------------------- the network's task */
enum { E_DOWN = -20, E_ZIFI = -21, E_NAME = -22, E_CONNECT = -23, E_TLS = -24, E_CARD = -25 };
enum { J_BOX = 1, J_OLDER, J_OPEN, J_FILE, J_FLAG, J_MOVE, J_CHECK, J_SEND };
struct job {
	uint8_t kind, on, html, role;   /* on: J_FLAG; html: J_OPEN, HTML rather than the plain text; role: of box */
	uint32_t uid;
	char box[200], to[200];         /* the folder it is in; J_MOVE: whereto ("": for ever), J_SEND: the folder of sent ones ("": no copy) */
	struct mc_part p;               /* J_FILE */
	char path[300];
	int open;                       /* J_FILE: then opened */
	const char *flag;
};
struct out {                            /* a letter to send: the window's, kept till the job's end */
	char *to, *subj, *text;
	char irt[300], refs[800];
	uint32_t uid;                   /* the letter answered, 0 none */
	char box[200];
	struct mc_file f[10];
	int nf;
};
static struct out O;
struct link { int32_t fd; mv_tls_t *t; int n; char o[1400]; struct mv_tls_session s; char host[72]; };
static struct link A = { .fd = -1, .s = { sizeof(struct mv_tls_session), "", { 0 } } }, Z = { .fd = -1, .s = { sizeof(struct mv_tls_session), "", { 0 } } };
static struct mc_imap M;
static int up;                          /* logged in */
static char m_box[200];                 /* the folder the server has open */
static struct {
	struct job j;
	struct account ac;
	mv_tid_t tid;
	volatile int stop, done, stage;         /* stage: 0 the server is sought, 1 the handshake, 2 at work */
	volatile uint32_t got, all;
	int code, sys, reason, copy;            /* copy: J_SEND: the letter went, why its copy did not */
	uint64_t t0;
	char said[160], host[72];
	/* J_OPEN's */
	struct mc_struct st;
	char hd[3000], *tx;
	uint32_t txn, txcap;
	int tp, cut;
	/* files */
	int32_t fd;
	uint32_t bn;
	char b[4096];
} N;
struct view {
	uint32_t uid;                   /* 0: nothing in it */
	char box[200];
	int state;                      /* 1 asked for, 2 here, 3 failed */
	int html;                       /* asked for as HTML */
	struct mc_struct st;
	int tp, cut;                    /* the part shown */
	char *hd, *plain, *buf;         /* the head's fields; the plain text, UTF-8; what the doc points into */
	struct bh_doc d;
	int file[MC_PARTS], nfile, ftop;
	int32_t lw;                     /* laid out for this width */
	uint32_t used;
};
static struct view W;                   /* the letter that came: the net task's till the job's end, then the window's */
static mv_font_t *web_font(int s) { return s == BS_BOLD || s == BS_H3 ? b13 : s == BS_MONO ? m13 : s == BS_H1 ? b18 : s == BS_H2 ? b15 : r13; }
static uint8_t cwid[5][192];            /* the letters' widths: ASCII, Cyrillic; asked of gfx one by one it takes twice as long */
static int cw_of(int s) { return s == BS_BOLD || s == BS_H3 ? 1 : s == BS_MONO ? 2 : s == BS_H1 ? 3 : s == BS_H2 ? 4 : 0; }
static int32_t web_wf(void *c, int s, const char *t, int32_t n)
{
	(void)c;
	const uint8_t *p = (const uint8_t *)t, *e = p + n, *wd = cwid[cw_of(s)];
	int32_t r = 0;
	while (p < e) {
		if (*p < 128) { r += wd[*p >= 32 ? *p - 32 : 0]; p++; continue; }
		if ((*p == 0xD0 || *p == 0xD1) && e - p > 1) { uint32_t k = (uint32_t)(*p & 1) << 6 | (p[1] & 63); if (k < 96) { r += wd[96 + k]; p += 2; continue; } }
		int k = *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : 2;
		if (k > e - p) k = (int)(e - p);
		r += mv_text_width(web_font(s), (const char *)p, k);
		p += k;
	}
	return r;
}
static void widths(void)
{
	static const uint8_t st[5] = { BS_TEXT, BS_BOLD, BS_MONO, BS_H1, BS_H2 };
	for (int k = 0; k < 5; k++) for (int i = 0; i < 192; i++) {
		char b[2] = { (char)(i < 96 ? 32 + i : 0xD0 + ((i - 96) >> 6)), (char)(0x80 + ((i - 96) & 63)) };
		cwid[k][i] = (uint8_t)mv_text_width(web_font(st[k]), b, i < 96 ? 1 : 2);
	}
}
struct qev { struct mc_ev e; char s[1]; };
#define RING 128
static struct qev *volatile ring[RING];
static volatile uint32_t r_in, r_out;

static uint32_t now_ms(void) { return (uint32_t)(mv_time_us() / 1000); }
static int l_flush(struct link *l)
{
	for (int at = 0; at < l->n;) {
		if (N.stop) return MC_ESTOP;
		int32_t r = l->t ? mv_tls_write(l->t, l->o + at, (uint32_t)(l->n - at)) : mv_write(l->fd, l->o + at, (uint32_t)(l->n - at));
		if (r == MV_EINTR || r == MV_EAGAIN) continue;
		if (r <= 0) return MC_ENET;
		at += r;
	}
	l->n = 0;
	return 0;
}
static int l_send(void *c, const char *b, int n)        /* gathered: a letter is written by small pieces */
{
	struct link *l = c;
	while (n) {
		int k = (int)sizeof l->o - l->n, r;
		if (!k) { if ((r = l_flush(l))) return r; continue; }
		if (k > n) k = n;
		memcpy(l->o + l->n, b, (size_t)k);
		l->n += k;
		b += k;
		n -= k;
	}
	return 0;
}
static int l_recv(void *c, char *b, int max)
{
	struct link *l = c;
	int r = l_flush(l);
	uint32_t t0 = now_ms();
	if (r) return r;
	while (!N.stop && now_ms() - t0 < 90000) {
		struct mv_pollfd p = { l->fd, MV_POLL_IN, 0 };
		if (!(l->t && mv_tls_pending(l->t) > 0) && mv_poll(&p, 1, 200000) <= 0) continue;
		int32_t k = l->t ? mv_tls_read(l->t, b, (uint32_t)max) : mv_read(l->fd, b, (uint32_t)max);
		if (k == MV_EAGAIN || k == MV_EINTR) continue;
		return k > 0 ? k : MC_ENET;
	}
	return N.stop ? MC_ESTOP : MC_ENET;
}
static void l_close(struct link *l)
{
	if (l->t) mv_tls_close(l->t);
	if (l->fd >= 0) mv_close(l->fd);
	l->t = 0;
	l->fd = -1;
	l->n = 0;
}
static int l_tls(void *c)
{
	struct link *l = c;
	int r = l_flush(l);
	if (r) return r;
	N.stage = 1;
	r = mv_tls_open(&l->t, l->fd, l->host, 0, &l->s);
	if (r == 0) { N.stage = 2; return 0; }
	struct mv_tls_info i = { .size = sizeof i };
	N.reason = 0;
	if (l->t) mv_tls_info(l->t, &i);
	N.reason = (int)i.reason;
	return N.stop ? MC_ESTOP : E_TLS;
}
static int l_open(struct link *l, const char *host, int port, int tls)
{
	struct mv_net_status st = { .size = sizeof st };
	uint32_t ip;
	l_close(l);
	N.stage = 0;
	snprintf(N.host, sizeof N.host, "%s", host);
	if (strcmp(l->host, host)) l->s.host[0] = 0;
	snprintf(l->host, sizeof l->host, "%s", host);
	if (mv_net_status(&st) != 0) return E_DOWN;
	if (!(st.joined >> MV_NET_ESP8266 & 1)) return st.joined >> MV_NET_ESP32 & 1 ? E_ZIFI : E_DOWN;
	if (mv_net_resolve(host, &ip) != 0) return N.stop ? MC_ESTOP : E_NAME;
	if ((l->fd = mv_net_socket(MV_NET_TCP)) < 0) { l->fd = -1; return E_DOWN; }
	if (mv_net_connect(l->fd, ip, (uint32_t)port) != 0) { l_close(l); return N.stop ? MC_ESTOP : E_CONNECT; }
	int r = tls ? l_tls(l) : 0;
	N.stage = r ? N.stage : 2;
	if (r) l_close(l);
	return r;
}
static int put_ev(void *c, const struct mc_ev *e)       /* from the core, in the net task */
{
	(void)c;
	size_t a = e->s ? strlen(e->s) + 1 : 0, b = e->s2 ? strlen(e->s2) + 1 : 0, d = e->s3 ? strlen(e->s3) + 1 : 0;
	struct qev *q = malloc(sizeof *q + a + b + d);
	if (!q) return MC_EMEM;
	q->e = *e;
	if (a) q->e.s = memcpy(q->s, e->s, a);
	if (b) q->e.s2 = memcpy(q->s + a, e->s2, b);
	if (d) q->e.s3 = memcpy(q->s + a + b, e->s3, d);
	while (r_in - r_out >= RING) { if (N.stop) { free(q); return MC_ESTOP; } mv_sleep_us(10000); }
	ring[r_in % RING] = q;
	r_in++;
	return 0;
}
static void hang_up(void)
{
	up = 0;
	m_box[0] = 0;
	im_free(&M);
	l_close(&A);
}
static int go_in(const char *box, int role)             /* connected, logged in, the folder open and its last letters asked for */
{
	int r;
	if (!up) {
		hang_up();
		if ((r = l_open(&A, N.ac.imap, N.ac.iport, 1))) return r;
		memset(&M, 0, sizeof M);
		M.io = (struct mc_io){ &A, l_send, l_recv, 0 };
		M.ev = put_ev;
		if ((r = im_hello(&M)) || (r = im_login(&M, login_of(&N.ac, 0), N.ac.pass))) return r;
		if ((r = im_folders(&M))) return r;
		up = 1;
	}
	if (box && strcmp(box, m_box)) {
		m_box[0] = 0;
		if ((r = im_select(&M, box, role))) return r;
		snprintf(m_box, sizeof m_box, "%s", box);
		return im_older(&M, BATCH);
	}
	return 0;
}
static int text_put(void *c, const char *b, int n)
{
	(void)c;
	if (N.txn + (uint32_t)n + 2 > N.txcap) {
		char *q = realloc(N.tx, N.txcap * 2 + (uint32_t)n + 4096);
		if (!q) return MC_EMEM;
		N.tx = q;
		N.txcap = N.txcap * 2 + (uint32_t)n + 4096;
	}
	memcpy(N.tx + N.txn, b, (size_t)n);
	N.txn += (uint32_t)n;
	N.got = N.txn;
	return 0;
}
static int file_flush(void)
{
	int32_t r = N.bn ? mv_write(N.fd, N.b, N.bn) : 0;
	if (r != (int32_t)N.bn) { N.sys = r < 0 ? r : MV_ENOSPC; return E_CARD; }
	N.bn = 0;
	return 0;
}
static int file_put(void *c, const char *b, int n)
{
	(void)c;
	if (N.bn + (uint32_t)n > sizeof N.b) { int r = file_flush(); if (r) return r; }
	memcpy(N.b + N.bn, b, (size_t)n);
	N.bn += (uint32_t)n;
	N.got += (uint32_t)n;
	return 0;
}
static int get_file(void)
{
	char part[310];
	int32_t k;
	snprintf(part, sizeof part, "%s", N.j.path);
	for (char *p = strchr(part + 1, '/'); p; p = strchr(p + 1, '/')) {              /* its folders */
		*p = 0;
		k = strchr(part + 1, '/') ? mv_mkdir(part, 0755) : 0;
		if (k < 0 && k != MV_EEXIST) { N.sys = k; return E_CARD; }
		*p = '/';
	}
	snprintf(part, sizeof part, "%s.part", N.j.path);
	if ((N.fd = mv_open(part, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) < 0) { N.sys = N.fd; return E_CARD; }
	N.bn = 0;
	N.got = 0;
	int r = im_part(&M, N.j.uid, &N.j.p, 0, file_put, 0);
	if (!r) r = file_flush();
	k = mv_close(N.fd);
	if (!r && k < 0) { N.sys = k; r = E_CARD; }
	if (!r && (k = mv_rename(part, N.j.path)) < 0) { N.sys = k; r = E_CARD; }
	if (r) mv_unlink(part);
	return r;
}
/* a letter that came, laid out: in the net task (a second for each 20 KB: the window stays alive) */
static int32_t lay_w(void) { return ww - SIDE_W - 42; }
static int view_make(struct view *v)
{
	uint32_t n = 0;
	const char *cs = N.tp >= 0 ? N.st.p[N.tp].charset : "";
	int html = N.tp >= 0 && !strcmp(N.st.p[N.tp].type, "text/html");
	char *t = mc_utf8(N.tx ? N.tx : "", N.txn, cs, &n), *q;
	free(N.tx);
	N.tx = 0;
	N.txcap = 0;
	if (!t) return MC_EMEM;
	v->st = N.st;
	v->tp = N.tp;
	v->cut = N.cut;
	if (html) v->buf = t;
	else { v->plain = t; v->buf = mc_text_html(t, n); n = v->buf ? (uint32_t)strlen(v->buf) : 0; }
	v->hd = malloc(strlen(N.hd) + 1);
	if (!v->hd || !v->buf || !(q = realloc(v->buf, n + 2))) return MC_EMEM;
	v->buf = q;
	strcpy(v->hd, N.hd);
	if (bh_parse(&v->d, v->buf, n)) return MC_EMEM;
	for (int32_t k = 0; k < v->d.nrun; k++) {       /* pictures, a form's fields: their words only (a picture asked for tells the sender it was read) */
		struct bh_run *r = &v->d.run[k];
		if (r->kind != BR_OBJ) continue;
		const struct bh_obj *o = &v->d.obj[r->obj];
		r->kind = BR_TEXT;
		r->style = BS_TEXT;
		r->s = (o->kind == BO_IMG || o->kind == BO_SUBMIT) && o->value ? o->value : (char *)"";
		r->len = (int32_t)strlen(r->s);
		r->obj = -1;
	}
	v->lw = lay_w();
	if (bh_lay(&v->d, v->lw, web_wf, 0)) return MC_EMEM;
	for (int k = 0; k < v->st.n; k++) {
		if (k == v->st.plain || k == v->st.html) continue;
		v->file[v->nfile++] = k;
	}
	return 0;
}
static int get_letter(void)
{
	int r = im_open(&M, N.j.uid, &N.st, N.hd, sizeof N.hd);
	N.txn = 0;
	N.cut = 0;
	if (r) return r;
	N.tp = N.j.html ? N.st.html : N.st.plain;
	if (N.tp < 0) N.tp = N.st.plain >= 0 ? N.st.plain : N.st.html;
	if (N.tp >= 0) {
		const struct mc_part *p = &N.st.p[N.tp];
		N.all = p->size;
		N.cut = p->size > TEXT_MAX;
		if ((r = im_part(&M, N.j.uid, p, TEXT_MAX, text_put, 0))) return r;
	}
	if (N.j.on && (r = im_flag(&M, N.j.uid, "\\Seen", 1))) return r;       /* on: it was not seen */
	return view_make(&W);
}
static int32_t att = -1;                /* the file being sent */
static int att_open(void *c, const char *p) { (void)c; if (att >= 0) mv_close(att); att = mv_open(p, MV_O_RDONLY, 0); if (att >= 0) return 0; N.sys = att; return E_CARD; }
static int att_read(void *c, char *b, int max) { (void)c; int32_t r = mv_read(att, b, (uint32_t)max); if (r < 0) { N.sys = r; return E_CARD; } return r; }
static int count_put(void *c, const char *b, int n) { (void)b; *(uint32_t *)c += (uint32_t)n; return 0; }
static int copy_put(void *c, const char *b, int n) { N.got += (uint32_t)n; return l_send(c, b, n); }
static int send_send(void *c, const char *b, int n) { N.got += (uint32_t)n; return l_send(c, b, n); }
static int send_letter(void)
{
	static struct mc_msg q;
	uint32_t salt, size = 0;
	int64_t t = mv_clock();
	if (t < 1767225600) mv_net_time(&t);            /* the clock is not set: the module's */
	mv_entropy(&salt, sizeof salt);
	q = (struct mc_msg){ N.ac.addr, O.to, O.subj, O.text, O.irt, O.refs, (uint32_t)t, mv_tz_offset(t), salt * 2654435761u ^ (uint32_t)mv_time_us(), O.f, O.nf, att_open, att_read, 0 };
	int r = mc_compose(&q, count_put, &size);       /* its size; a file that cannot be read is known before the server is */
	if (r) return r;
	N.all = size;
	int start = N.ac.sport == 587 || (N.ac.sv == OTHER && N.ac.start);
	if ((r = l_open(&Z, N.ac.smtp, N.ac.sport, !start))) return r;
	struct mc_io io = { &Z, send_send, l_recv, l_tls };
	r = sm_send(&io, start, login_of(&N.ac, 1), N.ac.pass, &q, N.said, sizeof N.said);
	if (!r) l_flush(&Z);
	l_close(&Z);
	if (r) return r;
	/* it went: what fails from here on is of the copy */
	N.got = 0;
	N.copy = 0;
	for (int again = 0; again < 2; again++) {
		int old = up;
		if (!(r = go_in(0, 0)) && O.uid && !strcmp(m_box, O.box)) r = im_flag(&M, O.uid, "\\Answered", 1);
		if (r == MC_ENO || r == MC_EGONE) r = 0;
		if (!r && N.j.to[0]) {
			N.got = 0;
			if (!(r = im_append(&M, N.j.to, size)) && !(r = mc_compose(&q, copy_put, &A))) r = im_append_end(&M);
		}
		if (r && r != MC_ENO) hang_up();
		if (r != MC_ENET || !old) break;
	}
	N.copy = r;
	if (att >= 0) { mv_close(att); att = -1; }
	return 0;
}
static int work(void)
{
	struct job *j = &N.j;
	int r;
	if (j->kind == J_SEND) return send_letter();
	int fresh = !up || strcmp(m_box, j->box);
	if ((r = go_in(j->box, j->role))) return r;
	switch (j->kind) {
	case J_OLDER: return fresh ? 0 : im_older(&M, BATCH);
	case J_OPEN: return get_letter();
	case J_FILE: return get_file();
	case J_FLAG: return im_flag(&M, j->uid, j->flag, j->on);
	case J_MOVE: return im_move(&M, j->uid, j->to[0] ? j->to : 0);
	case J_CHECK: return fresh ? 0 : im_check(&M);
	}
	return 0;
}
static char fnames[24][200];            /* the folders whose unseen are asked for: written by the window while no job runs */
static int nfn;
static int32_t net_task(void *arg)
{
	(void)arg;
	int r;
	for (int again = 0;; again++) {
		int old = up;
		N.got = 0;
		r = work();
		if (r != MC_ENET || !old || again || N.j.kind == J_SEND) break;
		hang_up();                      /* the server hung up while nothing was asked: once more */
	}
	if (N.j.kind != J_SEND && M.said[0]) snprintf(N.said, sizeof N.said, "%s", M.said);
	int fine = !r || r == MC_ENO || r == MC_EGONE || (r == MC_ESTOP && M.halt && !N.stop);
	if (!r && (N.j.kind == J_BOX || N.j.kind == J_CHECK)) for (int k = 0; k < nfn && fine; k++) if (im_unseen(&M, fnames[k])) fine = 0;
	if (!fine && N.j.kind != J_SEND) hang_up();
	N.code = r;
	N.done = 1;
	return 0;
}
static struct job Q[12];
static int nq;
static void net_stop(void)              /* the end of the program */
{
	int32_t code;
	nq = 0;
	if (N.tid > 0) {
		N.stop = 1;
		if (!N.done) mv_signal(N.tid, MV_SIG_BREAK);
		if (mv_task_wait(N.tid, &code, 30000000) != 0) mv_task_kill(N.tid);
	}
	N.tid = 0;
	if (up) { N.stop = 0; im_logout(&M); l_flush(&A); }
	hang_up();
}
static int net_start(void)
{
	N.stop = N.done = N.code = N.sys = N.copy = 0;
	N.stage = up && N.j.kind != J_SEND ? 2 : 0;
	snprintf(N.host, sizeof N.host, "%s", ac.sv < NSV ? SV[ac.sv].imap : ac.imap);
	N.got = N.all = 0;
	N.said[0] = 0;
	M.halt = 0;
	M.said[0] = 0;
	N.ac = ac;
	if (ac.sv < NSV) {
		snprintf(N.ac.imap, sizeof N.ac.imap, "%s", SV[ac.sv].imap);
		snprintf(N.ac.smtp, sizeof N.ac.smtp, "%s", SV[ac.sv].smtp);
		N.ac.iport = 993;
		N.ac.sport = SV[ac.sv].sport;
	}
	N.t0 = mv_time_us();
	struct mv_spawn sp = { sizeof sp, net_task, 0, 32768, MV_PRI_NORMAL, { 0 }, "mail net" };
	N.tid = mv_task_spawn(&sp);
	if (N.tid > 0) return 1;
	N.tid = 0;
	return 0;
}

/* ---------------------------------------------------------------- the texts */
struct day { uint32_t y, m, d, n; };    /* n: days since 1970 */
static struct day day_of(uint32_t t)
{
	struct day r;
	uint32_t z = t / 86400 + 719468, e = z / 146097, d = z % 146097, k;
	r.n = t / 86400;
	r.y = (d - d / 1460 + d / 36524 - d / 146096) / 365;
	d -= 365 * r.y + r.y / 4 - r.y / 100;
	k = (5 * d + 2) / 153;
	r.d = d - (153 * k + 2) / 5 + 1;
	r.m = k < 10 ? k + 3 : k - 9;
	r.y += e * 400 + (r.m <= 2);
	return r;
}
static uint32_t local(uint32_t t) { return t + (uint32_t)mv_tz_offset((int64_t)t); }
static uint32_t today;                  /* the day now, 0: the clock is not set */
static void when_short(char *b, size_t n, uint32_t t)   /* the list's: the time, yesterday, the date */
{
	b[0] = 0;
	if (!t) return;
	t = local(t);
	struct day d = day_of(t);
	if (today && d.n == today) snprintf(b, n, "%02lu:%02lu", (unsigned long)(t / 3600 % 24), (unsigned long)(t / 60 % 60));
	else if (today && d.n + 1 == today) snprintf(b, n, "%s", T(30, "yesterday"));
	else if (today && d.y == day_of(today * 86400).y) snprintf(b, n, "%02lu.%02lu", (unsigned long)d.d, (unsigned long)d.m);
	else snprintf(b, n, "%02lu.%02lu.%02lu", (unsigned long)d.d, (unsigned long)d.m, (unsigned long)(d.y % 100));
}
static const struct mv_tstr MON[12] = { TS(31, "January"), TS(32, "February"), TS(33, "March"), TS(34, "April"), TS(35, "May"), TS(36, "June"),
	TS(37, "July"), TS(38, "August"), TS(39, "September"), TS(40, "October"), TS(41, "November"), TS(42, "December") };
static void when_long(char *b, size_t n, uint32_t t)
{
	b[0] = 0;
	if (!t) return;
	t = local(t);
	struct day d = day_of(t);
	snprintf(b, n, "%lu %s %lu, %lu:%02lu", (unsigned long)d.d, TT(MON[d.m - 1]), (unsigned long)d.y, (unsigned long)(t / 3600 % 24), (unsigned long)(t / 60 % 60));
}
static const char *size_of(uint32_t v)
{
	static char b[2][24];
	static int k;
	k ^= 1;
	if (v < 1024) snprintf(b[k], sizeof b[k], T(43, "%lu\xC2\xA0" "B"), (unsigned long)v);
	else if (v < 1024 * 1024) snprintf(b[k], sizeof b[k], T(44, "%lu\xC2\xA0" "KB"), (unsigned long)((v + 1023) >> 10));
	else { uint32_t t = ((v >> 10) * 10 + 512) >> 10; snprintf(b[k], sizeof b[k], T(45, "%lu.%lu\xC2\xA0" "MB"), (unsigned long)(t / 10), (unsigned long)(t % 10)); }
	return b[k];
}
static uint32_t file_size(const struct mc_part *p) { return p->enc == MC_B64 ? p->size / 78 * 57 + (p->size % 78) * 3 / 4 : p->size; }      /* lines of 76 */
static struct { int code, sys, reason, kind; char host[72], said[160]; } fail;         /* the last job's failure, code 0: none */
static const char *why(char *b, size_t n)
{
	const char *f, *h = fail.host;
	switch (fail.code) {
	case E_DOWN: f = T(50, "There is no network: Settings, Network."); break;
	case E_ZIFI: f = T(51, "Mail works only through the ESP8266, not the ZiFi32."); break;
	case E_NAME: f = T(52, "The server %s was not found."); break;
	case E_CONNECT: f = T(53, "The server %s does not answer."); break;
	case MC_ENET: f = T(54, "The connection to %s was lost."); break;
	case MC_EMEM: f = T(55, "Not enough memory."); break;
	case MC_EPLAIN: f = T(56, "The server %s takes no password from programs."); break;
	case MC_EGONE: f = T(57, "The letter is no longer on the server."); break;
	case MC_EMAYBE: f = T(58, "The connection to %s was lost at the very end: the letter may have been sent."); break;
	case E_TLS:
		switch (fail.reason) {
		case MV_TLS_UNTRUSTED: f = T(60, "%s: its certificate is not trusted. The password was not sent."); break;
		case MV_TLS_NAME: f = T(61, "%s: its certificate is for another name. The password was not sent."); break;
		case MV_TLS_EXPIRED: f = T(62, "%s: its certificate has expired, or the clock is wrong. The password was not sent."); break;
		case MV_TLS_CLOCK: f = T(63, "The clock is not set: the certificate cannot be checked."); break;
		default: f = T(64, "%s: no encrypted connection.");
		}
		break;
	case E_CARD:
		f = fail.kind == J_SEND ? T(65, "An attached file cannot be read.") : fail.sys == MV_ENOSPC ? T(66, "No room for the file.") : fail.sys == MV_EACCES ? T(67, "The card is write-protected.")
		  : fail.sys == MV_ENOMEDIUM ? T(68, "There is no card in SD2.") : T(69, "The file cannot be written.");
		break;
	case MC_EAUTH: case MC_ENO: case MC_ERCPT:
		f = fail.code == MC_EAUTH ? T(70, "%s: the address or the password is refused") : fail.code == MC_ERCPT ? T(71, "%s: this address is refused, nothing was sent") : T(72, "%s refused");
		{
			int k = snprintf(b, n, f, h);
			if (k > 0 && k < (int)n && fail.said[0]) snprintf(b + k, n - (size_t)k, ": %s", fail.said);
		}
		return b;
	default: f = T(73, "The server %s answered with something strange.");
	}
	snprintf(b, n, f, h);
	return b;
}

/* ---------------------------------------------------------------- what is shown */
struct folder { char raw[200], name[100]; uint8_t role, guess; uint32_t unseen; };
static struct folder F[64], F2[64];     /* F2: the list as it comes */
static int nf, nf2, cur, ftop;
static struct mc_box B;
static char b_box[200];                 /* the folder B is of */
static uint16_t *vis;                   /* the letters shown, the newest first: indices in B */
static int nvis, viscap, ltop;
static uint32_t sel;                    /* the letter chosen: its uid */
static uint32_t checked;                /* the time of the last look, local */
static uint32_t next_check;             /* ms */
static int f_new;                       /* the folders came just now: their unseen are not asked for yet */
static int ever, halted;                /* logged in once; the password refused: nothing by itself */
static uint32_t open_at;                /* the letter chosen by the keys: opened a little later */
static int pane = 1;                    /* the keyboard is of: 0 the folders, 1 the letters, 2 the text */
static char said[400];                  /* a line for the foot: what was done */
static struct view V[5];
static struct view *v;                  /* the letter shown, 0 none */
static int32_t vy;                      /* its text scrolled */
static int hover = -1;                  /* the link under the pointer */
static int want_html;
static int32_t e_new, e_open[3], e_save[3], e_more, a_trash, a_quit;

static int list_h(void) { return (wh - FOOT) * 365 / 1000 / ROW * ROW + 3; }
static int rows(void) { return list_h() / ROW; }
static int side_rows(void) { return (wh - FOOT - FTOP) / FROW; }
static int files_shown(void) { return v && v->state == 2 ? v->nfile - v->ftop > 3 ? 3 : v->nfile - v->ftop : 0; }
static int files_h(void) { int k = files_shown(); return k ? k * FILE_H + 12 + (v->nfile > 3 ? 30 : 0) : 0; }
static int text_y(void) { return list_h() + 1 + HEAD; }
static int text_h(void) { return wh - FOOT - files_h() - text_y(); }
static int text_w(void) { return ww - SIDE_W; }
static struct mc_letter *letter(uint32_t uid) { return mc_by_uid(&B, uid); }
static int row_of(uint32_t uid) { for (int k = 0; uid && k < nvis; k++) if (B.l[vis[k]].uid == uid) return k; return -1; }
static int by_role(int role) { for (int k = 0; k < nf; k++) if (F[k].role == role) return k; return -1; }
static int ours(void) { return nf && !strcmp(b_box, F[cur].raw); }     /* B is the folder chosen */
static void relist(void)
{
	nvis = 0;
	if (!ours()) return;
	if (viscap < (int)B.n) {
		uint16_t *q = realloc(vis, (B.n + 256) * sizeof *q);
		if (!q) return;
		vis = q;
		viscap = (int)B.n + 256;
	}
	for (uint32_t k = B.n; k--;) if (!(B.l[k].flags & MC_DELETED)) vis[nvis++] = (uint16_t)k;
	if (ltop > nvis - rows()) ltop = nvis - rows();
	if (ltop < 0) ltop = 0;
}

/* ---------------------------------------------------------------- drawing */
static mv_win_t *cwin;                  /* the window of a letter written, 0 none */
static int batch;
static void fill(int32_t x, int32_t y, int32_t cw, int32_t ch, uint32_t c) { if (cw > 0 && ch > 0) { mv_rect_t r = { x, y, cw, ch }; mv_fill(os, &r, c); } }
static void show(int32_t x, int32_t y, int32_t cw, int32_t ch)
{
	if (batch) return;
	mv_surface_t *s = mv_win_surface(w);
	mv_rect_t r = { x, y, cw, ch };
	if (s) mv_copy(s, x, y, os, &r);
	mv_win_update(w, &r);
}
static void text_cut(mv_surface_t *s, mv_font_t *f, int32_t x, int32_t y, const char *t, int32_t max, uint32_t c)       /* with … when it does not fit */
{
	int32_t n = mv_text_fit(f, t, -1, max);
	if (t[n]) {
		n = mv_text_fit(f, t, -1, max - mv_text_width(f, "…", -1));
		while (n && t[n - 1] == ' ') n--;
		x += mv_text(s, f, x, y, t, n, c);
		mv_text(s, f, x, y, "…", -1, c);
	} else mv_text(s, f, x, y, t, n, c);
}
static void text_right(mv_font_t *f, int32_t x, int32_t y, const char *t, uint32_t c) { mv_text(os, f, x - mv_text_width(f, t, -1), y, t, -1, c); }
static void bar_of(int32_t len, int32_t all, int32_t part, int32_t at, int32_t *p, int32_t *t)  /* the thumb's place, length */
{
	*t = all > part ? len * part / all : len;
	if (*t < 24) *t = 24;
	*p = all > part ? (int32_t)((int64_t)(len - *t) * at / (all - part)) : 0;
}
static void bar(int32_t y, int32_t len, int32_t all, int32_t part, int32_t at)
{
	int32_t p, t;
	if (all <= part) return;
	bar_of(len, all, part, at, &p, &t);
	fill(ww - SBW, y, SBW, len, C_TRACK);
	fill(ww - SBW + 3, y + p + 2, SBW - 6, t - 4, C_THUMB);
}
static void draw_side(void)
{
	int32_t h = wh - FOOT;
	fill(0, FTOP - 24, SIDE_W - 1, h - FTOP + 24, C_SIDE);
	fill(SIDE_W - 1, 0, 1, h, C_SEP);
	if (ac.addr[0]) text_cut(os, b11, 10, 54, ac.addr, SIDE_W - 20, C_DIM);
	for (int k = 0; k < side_rows() && ftop + k < nf; k++) {
		const struct folder *f = &F[ftop + k];
		int32_t y = FTOP + FROW * k, on = ftop + k == cur, wd = SIDE_W - 24;
		int no = f->role == MR_SENT || f->role == MR_DRAFTS || f->role == MR_TRASH ? 0 : (int)f->unseen;
		if (on) fill(4, y, SIDE_W - 9, FROW - 1, pane == 0 ? C_ACC : th_look.dark ? C_GREY : C_ACC);
		if (no) {
			char b[12];
			snprintf(b, sizeof b, "%d", no);
			text_right(b11, SIDE_W - 12, y + 16, b, on ? C_ON : C_DIM);
			wd -= mv_text_width(b11, b, -1) + 6;
		}
		text_cut(os, no ? b13 : r13, 12, y + 16, f->name, wd, on ? C_ON : C_TXT);
	}
	show(0, FTOP - 24, SIDE_W, h - FTOP + 24);
}
static void draw_list(void)
{
	int32_t x = SIDE_W, cw = ww - SIDE_W, h = list_h(), scroll = nvis > rows() || (ours() && B.first > 1 && B.n);
	fill(x, 0, cw, h, C_WHITE);
	for (int k = 0; k < rows() && ltop + k < nvis; k++) {
		const struct mc_letter *l = &B.l[vis[ltop + k]];
		int32_t y = ROW * k, on = l->uid && l->uid == sel, blue = on && pane == 1;
		uint32_t c = blue ? C_ON : C_TXT, d = blue ? C_ON_DIM : C_DIM;
		char b[32];
		if (on) fill(x, y, cw - (scroll ? SBW : 0), ROW, blue ? C_ACC : C_GREY);
		if (!l->uid) { mv_text(os, r13, x + 20, y + 16, "…", -1, C_DIM); continue; }
		mv_font_t *f = l->flags & MC_SEEN ? r13 : b13;
		if (!(l->flags & MC_SEEN)) fill(x + 7, y + 8, 6, 6, blue ? C_ON : th_look.dark ? TD_ACC : C_ACC);
		text_cut(os, f, x + 20, y + 16, l->who[0] ? l->who : l->addr[0] ? l->addr : T(80, "(nobody)"), 126, c);
		text_cut(os, f, x + 154, y + 16, l->subj[0] ? l->subj : T(81, "(no subject)"), cw - 608 + 338, c);
		if (l->file) mv_text(os, r11, x + cw - 110, y + 16, T(82, "file"), -1, d);
		when_short(b, sizeof b, l->date);
		text_right(r12, x + cw - 24, y + 16, b, d);
	}
	if (!nvis && ours() && !B.exists) mv_text(os, r13, x + 20, 40, T(83, "No letters here"), -1, C_DIM);
	bar(0, h, ours() ? (int32_t)B.exists : 0, rows(), ltop);
	fill(x, h, cw, 1, C_LINE);
	show(x, 0, cw, h + 1);
}
static void scroll_to(int32_t y)
{
	int32_t m = v && v->state == 2 ? v->d.height + 16 - text_h() : 0;
	vy = y > m ? m : y;
	if (vy < 0) vy = 0;
}
static void draw_text(void)
{
	int32_t x = SIDE_W, tw = text_w(), th = text_h(), y0 = text_y();
	if (th <= 0) return;
	if (!ts || ts_w != tw || ts_h != th) {
		if (ts) mv_surface_free(ts);
		ts = mv_surface_new((uint32_t)tw, (uint32_t)th, MV_FMT_RGB565, 0);
		ts_w = tw;
		ts_h = th;
		if (!ts) return;
	}
	mv_fill(ts, 0, C_WHITE);
	if (v && v->state == 2) {
		const struct bh_doc *d = &v->d;
		int32_t r = bh_row_at(d, vy);
		for (r = r < 0 ? 0 : r; r < d->nrow && d->row[r].y - vy + 8 < th; r++) {
			const struct bh_row *q = &d->row[r];
			int32_t y = q->y - vy + 8, x0 = 14 + q->indent, base = y + q->h - (q->h > 20 ? 6 : 4);
			if (q->kind == BB_RULE) { mv_fill(ts, &(mv_rect_t){ 14, y + 6, tw - 42, 1 }, C_SEP); continue; }
			for (int k = 0; k < q->quote; k++) mv_fill(ts, &(mv_rect_t){ x0 - 12 - 14 * k, y, 3, q->h }, C_SEP);
			if (q->num == 0) mv_fill(ts, &(mv_rect_t){ x0 - 11, base - 6, 4, 4 }, C_TXT);
			if (q->num > 0) { char b[12]; snprintf(b, sizeof b, "%d.", q->num); mv_text(ts, r13, x0 - 5 - mv_text_width(r13, b, -1), base, b, -1, C_TXT); }
			const struct bh_seg *g = &d->seg[q->seg];
			int quote = q->quote || (q->nseg && g->len && *g->s == '>');
			for (int k = 0; k < q->nseg; k++, g++) {
				uint32_t c = g->link >= 0 ? C_LINK : quote ? C_QUOTE : C_TXT;
				if (!g->len) continue;
				mv_text(ts, web_font(g->style), 14 + g->x, base, g->s, g->len, c);
				if (g->link >= 0) mv_fill(ts, &(mv_rect_t){ 14 + g->x, base + 2, g->w, 1 }, c);
			}
		}
	}
	mv_copy(os, x, y0, ts, 0);
	if (v && v->state == 2) bar(y0, th, v->d.height + 16, th, vy);
	show(x, y0, tw, th);
}
static int file_kind(const char *name)  /* 0 nothing opens it, 1 View, 2 Notepad, 3 Player */
{
	static const char *const k[3] = { "png jpg jpeg bmp scr", "txt md log csv eml ini cfg", "mp3 mod wav xm s3m it ogg flac aac m4a mid midi" };
	const char *e = strrchr(name, '.');
	for (int i = 0; e && i < 3; i++) if (in_list(k[i], e + 1)) return i + 1;
	return 0;
}
static const char *file_name(const struct mc_part *p)
{
	static char b[40];
	if (p->name[0]) return p->name;
	const char *t = strchr(p->type, '/') + 1;
	snprintf(b, sizeof b, "%s.%.10s", T(84, "file"), !strcmp(t, "rfc822") ? "eml" : !strcmp(t, "plain") ? "txt" : !strcmp(t, "jpeg") ? "jpg" : strlen(t) < 6 ? t : "bin");
	return b;
}
static void draw_letter(void)           /* its head, the text, the files */
{
	int32_t x = SIDE_W, y = list_h() + 1, tw = text_w(), fh = files_h(), fy = wh - FOOT - fh;
	const struct mc_letter *l = letter(sel);
	fill(x, y, tw, HEAD, l ? C_WHITE : C_PAGE);
	fill(x, fy, tw, fh, C_WHITE);
	if (!l) {
		fill(x, y, tw, wh - FOOT - y, C_PAGE);
		show(x, y, tw, wh - FOOT - y);
		return;
	}
	char b[400], wh_[60];
	when_long(wh_, sizeof wh_, l->date);
	text_cut(os, b13, x + 14, y + 22, l->subj[0] ? l->subj : T(81, "(no subject)"), tw - 42, C_TXT);
	if (l->who[0]) snprintf(b, sizeof b, "%s <%s>", l->who, l->addr); else snprintf(b, sizeof b, "%s", l->addr);
	if (ours() && F[cur].role == MR_SENT) { char c[400]; snprintf(c, sizeof c, T(85, "To: %s"), b); strcpy(b, c); }
	int32_t dw_ = mv_text_width(r12, wh_, -1);
	text_cut(os, r12, x + 14, y + 41, b, tw - 60 - dw_, C_DIM);
	mv_text(os, r12, x + tw - 26 - dw_, y + 41, wh_, -1, C_DIM);
	fill(x + 14, y + HEAD - 1, tw - 42, 1, C_SEP);
	if (fh) fill(x + 14, fy, tw - 42, 1, C_SEP);
	for (int k = 0; k < files_shown(); k++) {
		const struct mc_part *p = &v->st.p[v->file[v->ftop + k]];
		const char *n = file_name(p);
		int32_t yy = fy + 4 + FILE_H * k, room = tw - 28 - 210 - 38 - 90, wn = mv_text_width(r13, n, -1);
		int kind = file_kind(n);
		if (ic16[kind == 1]) mv_blend(os, x + 16, yy + 5, ic16[kind == 1], 0);
		text_cut(os, r13, x + 38, yy + 18, n, room, C_TXT);
		mv_text(os, r12, x + 38 + (wn < room ? wn : room) + 20, yy + 18, size_of(file_size(p)), -1, C_DIM);
	}
	int old = batch;
	batch = 1;
	draw_text();
	batch = old;
	show(x, y, tw, wh - FOOT - y);
}
static void ground(void)                /* ui's elements over the picture */
{
	mv_surface_t *t = mv_win_surface(w);
	if (t) mv_copy(t, 0, 0, os, 0);
	mv_ui_draw(u);
	mv_win_update(w, 0);
}
static int sending(void) { return N.tid > 0 && N.j.kind == J_SEND; }
static void draw_foot(void)
{
	char b[500];
	uint32_t dot = C_GOOD;
	int32_t y = wh - FOOT;
	int n;
	fill(0, y, ww, FOOT, C_PAGE);
	fill(0, y, ww, 1, C_SEP);
	if (hover >= 0 && v && v->state == 2 && hover < v->d.nlink) snprintf(b, sizeof b, "%s", v->d.link[hover]);       /* where it really leads */
	else if (N.tid > 0 && N.stage < 2) {
		dot = C_WARN;
		snprintf(b, sizeof b, N.stage ? T(90, "%s: an encrypted connection is made, up to half a minute…") : T(91, "%s is asked…"), N.host[0] ? N.host : ac.sv < NSV ? SV[ac.sv].imap : ac.imap);
	} else if (N.tid > 0 && N.j.kind == J_FILE) {
		uint32_t got = N.got, all = file_size(&N.j.p), s = (uint32_t)((mv_time_us() - N.t0) / 1000000);
		dot = C_WARN;
		if (M.halt) snprintf(b, sizeof b, "%s", T(92, "The file is stopped…"));
		else {
			n = snprintf(b, sizeof b, T(93, "File “%s”: %s of %s"), file_name(&N.j.p), size_of(got < all ? got : all), size_of(all));
			if (s > 2 && got / s >= 1024 && n < (int)sizeof b) snprintf(b + n, sizeof b - (size_t)n, T(94, " · %lu KB/s"), (unsigned long)(got / s / 1024));
		}
	} else if (sending()) {
		uint32_t got = N.got, all = N.all;
		dot = C_WARN;
		snprintf(b, sizeof b, T(95, "The letter is sent: %s of %s"), size_of(got < all ? got : all), size_of(all));
	} else if (N.tid > 0 && N.j.kind == J_OPEN) {
		dot = C_WARN;
		snprintf(b, sizeof b, N.all > 20000 ? T(96, "The letter comes: %s of %s") : T(97, "The letter comes…"), size_of(N.got), size_of(N.all));
	} else if (N.tid > 0 && N.j.kind != J_CHECK && N.j.kind != J_FLAG) { dot = C_WARN; snprintf(b, sizeof b, "%s", T(98, "The server works…")); }
	else if (fail.code) { dot = C_BAD; why(b, sizeof b); }
	else if (said[0]) snprintf(b, sizeof b, "%s", said);
	else if (!ac.addr[0] || !nf) { dot = C_WARN; snprintf(b, sizeof b, "%s", T(99, "No mailbox yet: File, Mailbox")); }
	else {
		n = snprintf(b, sizeof b, P(100, (int32_t)B.exists, "%s: %lu letter", "%s: %lu letters"), F[cur].name, (unsigned long)B.exists);
		if (F[cur].unseen && F[cur].role != MR_SENT) n += snprintf(b + n, sizeof b - (size_t)n, T(103, ", new %lu"), (unsigned long)F[cur].unseen);
		if (checked) snprintf(b + n, sizeof b - (size_t)n, T(104, " · checked at %lu:%02lu"), (unsigned long)(checked / 3600 % 24), (unsigned long)(checked / 60 % 60));
	}
	fill(12, y + 9, 7, 7, dot);
	text_cut(os, r12, 26, y + 17, b, ww - 38, C_DIM);
	show(0, y, ww, FOOT);
}
static void draw_all(void)
{
	if (!os) return;
	batch = 1;
	fill(0, 0, ww, wh, C_PAGE);
	fill(0, 0, SIDE_W - 1, wh - FOOT, C_SIDE);
	draw_side();
	draw_list();
	draw_letter();
	draw_foot();
	batch = 0;
	ground();
}

/* ---------------------------------------------------------------- the menu, the elements */
enum { A_NEW = 1, A_BOX, A_QUIT, A_COPYT, A_CHECK, A_REPLY, A_FORWARD, A_UNSEEN, A_SAVE, A_FILES, A_TRASH, A_HTML, A_HELP, A_ABOUT };
static int html_too(void) { return v && v->state == 2 && v->st.plain >= 0 && v->st.html >= 0; }
static int account(void) { return ac.addr[0] && ac.pass[0]; }
static void states(void)
{
	int l = letter(sel) != 0, t = l && v && v->state == 2, free_ = !cwin;
	#define ST(id, on) mv_win_menu_state(w, id, (on) ? 0 : MV_MENU_OFF)
	ST(A_NEW, account() && free_);
	ST(A_CHECK, account());
	ST(A_COPYT, t);
	ST(A_REPLY, t && free_);
	ST(A_FORWARD, t && free_);
	ST(A_UNSEEN, l);
	ST(A_SAVE, t);
	ST(A_FILES, t && v->nfile);
	ST(A_TRASH, l);
	mv_win_menu_state(w, A_HTML, (html_too() ? 0 : MV_MENU_OFF) | (want_html ? MV_MENU_CHECKED : 0));
	mv_ui_enable(u, e_new, account() && free_);
	for (int k = 0; t && k < files_shown(); k++) {
		const struct mc_part *p = &v->st.p[v->file[v->ftop + k]];
		int run = N.tid > 0 && N.j.kind == J_FILE && N.j.uid == v->uid && !strcmp(N.j.p.id, p->id);
		mv_ui_enable(u, e_open[k], file_kind(file_name(p)) && !run);
		mv_ui_text(u, e_save[k], run ? T(105, "Stop") : T(106, "To SD2"));
		mv_ui_enable(u, e_save[k], !(run && M.halt));
	}
}
#define ITEM(t_, id_, fl_, lv_, key_, mods_) m[n++] = (struct mv_menu_item){ t_, id_, (uint16_t)(fl_), lv_, 0, key_, mods_, 0, 0 }
static void menu_set(void)
{
	static struct mv_menu_item m[30];
	int n = 0;
	ITEM(T(110, "File"), 90, 0, 0, 0, 0);
	ITEM(T(1, "New letter"), A_NEW, 0, 1, 0x11, MV_MOD_CTRL);
	ITEM(T(111, "Mailbox…"), A_BOX, 0, 1, 0, 0);
	ITEM("", 91, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(112, "Close"), A_QUIT, 0, 1, 0x14, MV_MOD_CTRL);
	ITEM(T(113, "Edit"), 92, 0, 0, 0, 0);
	ITEM(T(114, "Copy the letter's text"), A_COPYT, 0, 1, 0x06, MV_MOD_CTRL);
	ITEM(T(115, "Letter"), 93, 0, 0, 0, 0);
	ITEM(T(116, "Check the mail"), A_CHECK, 0, 1, 0x3E, 0);
	ITEM("", 94, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(117, "Answer"), A_REPLY, 0, 1, 0x15, MV_MOD_CTRL);
	ITEM(T(118, "Forward"), A_FORWARD, 0, 1, 0, 0);
	ITEM("", 95, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(119, "Mark as not read"), A_UNSEEN, 0, 1, 0x18, MV_MOD_CTRL);
	ITEM(T(120, "Save the text to SD2…"), A_SAVE, 0, 1, 0x16, MV_MOD_CTRL);
	ITEM(T(121, "Save all files to SD2"), A_FILES, 0, 1, 0, 0);
	ITEM("", 96, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(122, "To the trash"), A_TRASH, 0, 1, 0x4C, 0);
	ITEM(T(123, "View"), 97, 0, 0, 0, 0);
	ITEM(T(124, "With its formatting (HTML)"), A_HTML, 0, 1, 0x0B, MV_MOD_CTRL);
	ITEM(T(125, "Help"), 98, 0, 0, 0, 0);
	ITEM(T(126, "The password for mail"), A_HELP, 0, 1, 0x3A, 0);
	ITEM(T(127, "About"), A_ABOUT, 0, 1, 0, 0);
	mv_win_menu(w, m, (uint32_t)n);
}
static void title(void)
{
	char b[160];
	if (nf) snprintf(b, sizeof b, "%s — %s", T(0, "Mail"), F[cur].name);
	else snprintf(b, sizeof b, "%s", T(0, "Mail"));
	mv_win_title(w, b);
}
static void build(void)
{
	if (u) mv_ui_free(u);
	if (!(u = mv_ui_new(w))) { quit = 1; return; }
	struct mv_ui_item it = { .size = sizeof it };
	#define ADD(kind_, fl_, x_, y_, w_, h_, text_) (it.kind = (kind_), it.flags = (fl_), it.x = (int16_t)(x_), it.y = (int16_t)(y_), it.w = (int16_t)(w_), it.h = (int16_t)(h_), it.text = (text_), mv_ui_add(u, &it))
	ADD(MV_UI_OWN, 0, 0, 0, ww, wh, "");
	e_new = ADD(MV_UI_BUTTON, 0, 10, 8, 129, 0, T(2, "Write"));
	int32_t fy = wh - FOOT - files_h();
	for (int k = 0; k < files_shown(); k++) {
		e_open[k] = ADD(MV_UI_BUTTON, 0, ww - 28 - 210, fy + 4 + FILE_H * k, 100, 0, T(107, "Open"));
		e_save[k] = ADD(MV_UI_BUTTON, 0, ww - 28 - 100, fy + 4 + FILE_H * k, 100, 0, T(106, "To SD2"));
	}
	e_more = 0;
	if (v && v->state == 2 && v->nfile > 3) {
		char b[60];
		snprintf(b, sizeof b, T(108, "Files: %d. The next ones"), v->nfile);
		e_more = ADD(MV_UI_BUTTON, 0, SIDE_W + 16, fy + files_h() - 32, 200, 0, b);
	}
	mv_ui_focus(u, 0);
	states();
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
static void say_box(const char *t, const char *s) { const char *ok[] = { "OK" }; mv_ui_alert(u, t, s, ok, 1); }
static struct job *job(int kind)        /* a new one at the queue's end, of the folder shown; 0 no room */
{
	if (nq == (int)(sizeof Q / sizeof *Q)) return 0;
	struct job *j = &Q[nq++];
	memset(j, 0, sizeof *j);
	j->kind = (uint8_t)kind;
	snprintf(j->box, sizeof j->box, "%s", nf ? F[cur].raw : "INBOX");
	j->role = nf ? F[cur].role : MR_INBOX;
	return j;
}
static void drop_jobs(int kind) { int n = 0; for (int k = 0; k < nq; k++) if (Q[k].kind != kind) Q[n++] = Q[k]; nq = n; }
static int waits(int kind) { if (N.tid > 0 && N.j.kind == kind) return 1; for (int k = 0; k < nq; k++) if (Q[k].kind == kind) return 1; return 0; }
static void next_job(void)
{
	if (N.tid > 0 || !nq || !account()) return;
	N.j = Q[0];
	memmove(Q, Q + 1, (size_t)--nq * sizeof *Q);
	if (N.j.kind != J_CHECK && N.j.kind != J_FLAG) { fail.code = 0; said[0] = 0; }
	nfn = 0;
	for (int k = 0; k < nf && nfn < 24; k++) if (F[k].role != MR_SENT && F[k].role != MR_DRAFTS && F[k].role != MR_TRASH) strcpy(fnames[nfn++], F[k].raw);
	if (!nfn) strcpy(fnames[nfn++], "INBOX");
	if (!net_start()) { fail.code = MC_EMEM; nq = 0; }
	states();
	draw_foot();
}
static void view_free(struct view *q)
{
	bh_free(&q->d);
	free(q->hd);
	free(q->plain);
	free(q->buf);
	memset(q, 0, sizeof *q);
}
static void forget(void)                /* another mailbox: nothing of the old one */
{
	for (unsigned k = 0; k < sizeof V / sizeof *V; k++) view_free(&V[k]);
	v = 0;
	mc_box_free(&B);
	b_box[0] = 0;
	nf = nf2 = cur = nvis = 0;
	sel = 0;
	checked = 0;
	ever = halted = 0;
	fail.code = 0;
}
static void relay(int fresh);
static void open_letter(uint32_t uid)
{
	static uint32_t tick;
	struct view *q = 0, *old = &V[0];
	open_at = 0;
	drop_jobs(J_OPEN);
	for (unsigned k = 0; k < sizeof V / sizeof *V; k++) {
		if (V[k].state == 2 && V[k].uid == uid && V[k].html == want_html && nf && !strcmp(V[k].box, F[cur].raw)) q = &V[k];
		if (V[k].used < old->used) old = &V[k];
	}
	vy = 0;
	hover = -1;
	if (N.tid > 0 && N.j.kind == J_OPEN && !(N.j.uid == uid && N.j.html == want_html)) M.halt = 1;  /* not wanted any more */
	if (q) { v = q; v->ftop = 0; q->used = ++tick; relay(0); build(); return; }
	v = 0;
	const struct mc_letter *l = letter(uid);
	if (!l) { build(); return; }
	view_free(old);
	v = old;
	v->uid = uid;
	v->state = 1;
	v->html = want_html;
	v->used = ++tick;
	snprintf(v->box, sizeof v->box, "%s", F[cur].raw);
	struct job *j = N.tid > 0 && N.j.kind == J_OPEN && N.j.uid == uid && !M.halt && N.j.html == want_html ? &N.j : job(J_OPEN);
	if (j && j != &N.j) {
		j->uid = uid;
		j->html = (uint8_t)want_html;
		j->on = !(l->flags & MC_SEEN);
	}
	build();
	next_job();
}
static void choose(int row, int later)  /* a letter of the list; later: the keys go on */
{
	if (row >= nvis) row = nvis - 1;
	if (row < 0) { sel = 0; v = 0; build(); return; }
	if (row < ltop) ltop = row;
	if (row >= ltop + rows()) ltop = row - rows() + 1;
	uint32_t uid = B.l[vis[row]].uid;
	if (!uid) return;
	if (uid != sel) {
		sel = uid;
		if (later) { v = 0; build(); open_at = now_ms() | 1; }
		else open_letter(uid);
	} else if (!later && !v) open_letter(uid);
	else draw_all();
	if (row > nvis - rows() && B.first > 1 && !waits(J_OLDER) && !waits(J_BOX)) { job(J_OLDER); next_job(); }
}
static void older(void)                 /* the list's end is seen */
{
	if (ours() && ltop + rows() >= nvis && B.first > 1 && !waits(J_OLDER) && !waits(J_BOX) && !halted) { job(J_OLDER); next_job(); }
}
static void folder(int k)
{
	if (k < 0 || k >= nf) return;
	cur = k;
	if (cur < ftop) ftop = cur;
	if (cur >= ftop + side_rows()) ftop = cur - side_rows() + 1;
	sel = 0;
	v = 0;
	ltop = 0;
	open_at = 0;
	drop_jobs(J_BOX);
	drop_jobs(J_OPEN);
	drop_jobs(J_OLDER);
	drop_jobs(J_CHECK);
	relist();
	job(J_BOX);
	title();
	build();
	next_job();
}
static void check(void) { if (!account()) return; halted = 0; drop_jobs(J_CHECK); if (!waits(J_BOX)) job(ours() ? J_CHECK : J_BOX); next_job(); }
static const char *role_name(int r)
{
	switch (r) {
	case MR_INBOX: return T(130, "Inbox");
	case MR_SENT: return T(131, "Sent");
	case MR_DRAFTS: return T(132, "Drafts");
	case MR_SPAM: return T(133, "Spam");
	case MR_TRASH: return T(134, "Trash");
	default: return T(135, "Archive");
	}
}
static void folders_new(void)           /* F2 is whole: one folder for a role (what the server says before a name's guess), these first */
{
	char was[200];
	uint32_t un[64];
	snprintf(was, sizeof was, "%s", nf ? F[cur].raw : "INBOX");
	int first = !nf, n = 0;
	for (int k = 0; k < nf2; k++) {
		un[k] = 0;
		for (int i = 0; i < nf; i++) if (!strcmp(F[i].raw, F2[k].raw)) un[k] = F[i].unseen;
	}
	for (int k = 0; k < nf2; k++) F2[k].unseen = un[k];
	for (int r = MR_INBOX; r <= MR_ARCHIVE; r++) {
		int b = -1;
		for (int k = 0; k < nf2; k++) if (F2[k].role == r && (b < 0 || (F2[b].guess && !F2[k].guess))) b = k;
		if (b < 0) continue;
		F[n] = F2[b];
		snprintf(F[n++].name, sizeof F[0].name, "%s", role_name(r));
		for (int k = 0; k < nf2; k++) if (k != b && F2[k].role == r) F2[k].role = MR_NONE;
		F2[b].role = 255;
	}
	for (int k = 0; k < nf2; k++) if (F2[k].role == MR_NONE) F[n++] = F2[k];
	nf = n;
	nf2 = cur = 0;
	for (int k = 0; k < nf; k++) if (!strcmp(F[k].raw, was)) cur = k;
	if (first) { title(); f_new = 1; }
}
static void unseen_by(int d) { if (!nf) return; if (d < 0 && !F[cur].unseen) return; F[cur].unseen += (uint32_t)d; }
static void events(void)                /* what the server told since the last time */
{
	int list = 0, side = 0;
	for (int k = 0; k < RING * 2 && r_out != r_in; k++) {
		struct qev *q = ring[r_out % RING];
		const struct mc_ev *e = &q->e;
		const struct mc_letter *l = B.n && e->n >= B.first && e->n - B.first < B.n ? &B.l[e->n - B.first] : 0;
		switch (e->what) {
		case ME_FOLDER:
			if (nf2 == 64) break;
			memset(&F2[nf2], 0, sizeof F2[0]);
			snprintf(F2[nf2].raw, sizeof F2[0].raw, "%s", e->s);
			mc_words(e->s2, F2[nf2].name, sizeof F2[0].name);
			F2[nf2].role = e->role;
			F2[nf2++].guess = e->file;
			break;
		case ME_FOLDERS: folders_new(); list = side = 1; break;
		case ME_UNSEEN: for (int i = 0; i < nf; i++) if (!strcmp(F[i].raw, e->s)) F[i].unseen = e->n; side = 1; break;
		case ME_SELECTED: snprintf(b_box, sizeof b_box, "%s", e->s); mc_apply(&B, e); list = 1; break;
		case ME_FLAGS:
			if (l && l->uid && ours() && (l->flags ^ e->flags) & MC_SEEN) { unseen_by(e->flags & MC_SEEN ? -1 : 1); side = 1; }
			/* fall through */
		default:
			if (e->what == ME_GONE && l && l->uid && ours() && !(l->flags & MC_SEEN)) { unseen_by(-1); side = 1; }
			mc_apply(&B, e);
			list = 1;
		}
		free(q);
		r_out++;
	}
	if (list) { relist(); draw_list(); }
	if (side) draw_side();
}
static void comp_done(int code);
static void account_open(void);
static void open_got(const char *path);
static void relay(int fresh)            /* the letter for the width now; fresh: other fonts */
{
	if (!v || v->state != 2 || !v->d.nbl || (!fresh && v->lw == lay_w())) return;
	v->lw = lay_w();
	bh_lay(&v->d, v->lw, web_wf, 0);
	scroll_to(vy);
}
static void poll(void)
{
	static uint32_t shown;
	uint32_t t = now_ms();
	events();
	if (N.tid <= 0) {
		if (open_at && t - open_at > 400) open_letter(sel);
		if (ever && !halted && !nq && t - next_check < 0x80000000u) { next_check = t + CHECK_MS; job(J_CHECK); }
		next_job();
		return;
	}
	if (!N.done) {
		if (t - shown > 500) { shown = t; draw_foot(); }
		return;
	}
	events();
	if (r_out != r_in) return;              /* more of them than fit at once */
	int32_t ec;
	int code = N.code;
	struct job j = N.j;
	mv_task_wait(N.tid, &ec, 30000000);
	N.tid = 0;
	fail.code = code == MC_ESTOP ? 0 : j.kind == J_CHECK && code == MC_ENO ? 0 : code;
	fail.sys = N.sys;
	fail.reason = N.reason;
	fail.kind = j.kind;
	snprintf(fail.host, sizeof fail.host, "%s", N.host);
	snprintf(fail.said, sizeof fail.said, "%s", N.said);
	if (!code) {
		int64_t c = mv_clock();
		ever = 1;
		next_check = now_ms() + CHECK_MS;
		if (c > 1767225600) {
			today = local((uint32_t)c) / 86400;
			if (j.kind == J_BOX || j.kind == J_CHECK) checked = local((uint32_t)c);
		}
	}
	if (code == MC_EAUTH || code == MC_EPLAIN || code == E_TLS) { if (j.kind != J_SEND) { halted = 1; nq = 0; } }
	else if (code && code != MC_ENO && code != MC_EGONE && code != MC_ESTOP && j.kind != J_SEND && j.kind != J_FILE) { nq = 0; next_check = now_ms() + CHECK_MS; }  /* the others would fail as well */
	switch (j.kind) {
	case J_OPEN:
		if (v && v->state == 1 && v->uid == j.uid && v->html == j.html) {
			v->state = 3;
			if (!code) {
				W.uid = v->uid;
				W.html = v->html;
				W.used = v->used;
				strcpy(W.box, v->box);
				view_free(v);
				*v = W;
				memset(&W, 0, sizeof W);
				v->state = 2;
				if (v->cut) snprintf(said, sizeof said, T(191, "Only the beginning of the letter is shown: its text is %s"), size_of(v->st.p[v->tp].size));
				relay(0);
			}
		}
		view_free(&W);
		free(N.tx);
		N.tx = 0;
		N.txcap = 0;
		break;
	case J_FILE:
		if (code == MC_ESTOP) snprintf(said, sizeof said, "%s", T(140, "Stopped, the file was not written"));
		if (!code && !j.open) snprintf(said, sizeof said, T(141, "Saved: %s"), j.path);
		if (!code && j.open) open_got(j.path);
		break;
	case J_SEND: comp_done(code); break;
	}
	relist();
	if (sel && !letter(sel)) { sel = 0; v = 0; }
	if (f_new && !code) { f_new = 0; job(J_CHECK); }
	build();
	if (code == MC_EAUTH && j.kind != J_SEND) account_open();
	next_job();
}

/* ---------------------------------------------------------------- the letter's actions */
static void run_prog(const char *prog, const char *arg)
{
	const char *av[] = { prog, arg, 0 };
	struct mv_exec x = { sizeof x, prog, av, 0, "/ram", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	if (mv_exec(&x) < 0) say_box(T(107, "Open"), T(142, "The program for it does not start."));
}
static char *opened[32];                /* in /ram: taken away at the end */
static int nopened;
static void open_got(const char *path)
{
	int o = 0;
	while (o < nopened && strcmp(opened[o], path)) o++;
	if (o == nopened && o < 32 && (opened[o] = malloc(strlen(path) + 1))) strcpy(opened[nopened++], path);
	int k = file_kind(path);
	run_prog(k == 1 ? "/disk/Programs/View.mvx" : k == 2 ? "/disk/Programs/Notepad.mvx" : "/disk/Programs/Play.mvx", path);
}
static int card(const char *t)          /* SD2 can be written */
{
	struct mv_volume q = { .size = sizeof q };
	if (mv_volume_info(2, &q) != 0 || !(q.flags & MV_VOL_PRESENT)) { say_box(t, T(68, "There is no card in SD2.")); return 0; }
	if (q.flags & MV_VOL_READONLY) { say_box(t, T(67, "The card is write-protected.")); return 0; }
	return 1;
}
static int path_used(const char *p)
{
	struct mv_stat st = { .size = sizeof st };
	if (mv_stat(p, &st) == 0) return 1;
	for (int k = 0; k < nq; k++) if (Q[k].kind == J_FILE && !strcmp(Q[k].path, p)) return 1;
	return N.tid > 0 && N.j.kind == J_FILE && !strcmp(N.j.path, p);
}
static void get(int i, int open)        /* the letter's file i */
{
	if (!v || v->state != 2 || i >= v->nfile) return;
	const struct mc_part *p = &v->st.p[v->file[i]];
	char name[110], *e;
	if (!open && !card(T(106, "To SD2"))) return;
	mc_local(name, sizeof name - 6, file_name(p));
	struct job *j = job(J_FILE);
	if (!j) return;
	e = strrchr(name, '.');
	if (!e || e == name) e = name + strlen(name);
	snprintf(j->path, sizeof j->path, "%s/%s", open ? OPENED : SAVE, name);
	nq--;                                   /* its own path is not in the way */
	for (int k = 2; !open && path_used(j->path) && k < 100; k++) snprintf(j->path, sizeof j->path, "%s/%.*s (%d)%s", SAVE, (int)(e - name), name, k, e);
	nq++;
	j->uid = v->uid;
	j->p = *p;
	j->open = open;
	next_job();
}
static char *text_of(void)              /* the letter shown, as a plain text; malloc'd */
{
	if (!v || v->state != 2) return 0;
	if (!v->plain) return mc_doc_text(&v->d);
	char *t = malloc(strlen(v->plain) + 1), *o = t;
	if (t) { for (const char *s = v->plain; *s; s++) if (*s != '\r') *o++ = *s; *o = 0; }
	return t;
}
static void flag_seen(int on)
{
	struct job *j = letter(sel) ? job(J_FLAG) : 0;
	if (!j) return;
	j->uid = sel;
	j->on = (uint8_t)on;
	j->flag = "\\Seen";
	next_job();
}
static void trash_go(int ever_)         /* the letter chosen moved; ever_: for ever */
{
	int t = by_role(MR_TRASH), row = row_of(sel);
	struct job *j = letter(sel) ? job(J_MOVE) : 0;
	if (!j) return;
	j->uid = sel;
	if (!ever_) strcpy(j->to, F[t].raw);
	if (N.tid > 0 && N.j.kind == J_OPEN && N.j.uid == sel) M.halt = 1;
	drop_jobs(J_OPEN);
	uint32_t next = row + 1 < nvis ? B.l[vis[row + 1]].uid : row > 0 ? B.l[vis[row - 1]].uid : 0;
	sel = next;
	v = 0;
	if (next) open_letter(next); else build();
	next_job();
}
static void trash(void)
{
	int t = by_role(MR_TRASH);
	if (!letter(sel)) return;
	if (t >= 0 && t != cur) { trash_go(0); return; }
	const char *q[] = { T(143, "Delete"), T(144, "Cancel") };
	a_trash = mv_ui_alert(u, T(145, "Delete the letter"), t < 0 ? T(146, "The mailbox has no trash: the letter will be deleted for ever.") : T(147, "The letter will be deleted for ever."), q, 2);
}
static int32_t a_save;
static void save_text(void)
{
	static const struct mv_tstr ty = TS(148, "Text\ttxt");
	char p[200], n[100];
	const struct mc_letter *l = letter(sel);
	if (!l || !card(T(120, "Save the text to SD2…"))) return;
	mc_local(n, 60, l->subj[0] ? l->subj : T(84, "file"));
	snprintf(p, sizeof p, "%s/%s.txt", SAVE, n);
	mv_mkdir("/sd2/malvina", 0755);
	mv_mkdir(SAVE, 0755);
	struct mv_ui_file f = { sizeof f, MV_UI_FILE_SAVE, 0, p, TT(ty) };
	a_save = mv_ui_file(u, &f);
}
static void save_answer(void)
{
	char p[260], b[600];
	const struct mc_letter *l = letter(sel);
	char *t = text_of();
	if (mv_ui_file_path(u, p, sizeof p) <= 0 || !t || !l) { free(t); return; }
	when_long(b + 400, 100, l->date);
	int n = snprintf(b, 400, "%s: %.60s <%.100s>\n%s\n%.160s\n\n", T(149, "From"), l->who, l->addr, b + 400, l->subj);
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644), z = (int32_t)strlen(t), ok = fd >= 0;
	if (n > 399) n = 399;
	if (ok && (mv_write(fd, b, (uint32_t)n) != n || mv_write(fd, t, (uint32_t)z) != z)) ok = 0;
	if (fd >= 0 && mv_close(fd) < 0) ok = 0;
	if (ok) snprintf(said, sizeof said, T(141, "Saved: %s"), p);
	else say_box(T(120, "Save the text to SD2…"), T(69, "The file cannot be written."));
	free(t);
	draw_foot();
}

/* ---------------------------------------------------------------- a letter written: o68-mail.png D */
#define EX 14
#define EY 78
static mv_ui_t *cu;
static struct ed E;
static struct nview NV;
static mv_font_t *fm;
static int32_t c_w = 598, c_h = 394, lh = 17, chw = 8, asc = 13;
static int c_text, c_busy, c_edited, c_drag;    /* c_text: the keyboard is the text's */
static int c_field;                     /* else the field's: 0 whom to, 1 the subject */
static int32_t c_to, c_subj, c_attach, c_send, a_drop, a_file;
static struct mc_file cf[10];
static struct { int16_t x, y, w; } cbox[10];    /* the files' words: a click takes one off */
static int ncf;
static struct { char irt[300], refs[800], box[200]; uint32_t uid; } ca;        /* the letter answered */
static int32_t e_w(void) { return c_w - 2 * EX; }
static int32_t e_h(void) { return c_h - EY - 52; }
static int32_t e_rows(void) { int32_t k = (e_h() - 8) / lh; return k > 0 ? k : 1; }
static void c_cols(void) { NV.cols = (e_w() - 14 - SBW) / chw; if (NV.cols < 8) NV.cols = 8; }
static void c_draw_text(void)
{
	static mv_surface_t *es;
	static int32_t sw, sh;
	mv_surface_t *s = mv_win_surface(cwin);
	int32_t aw = e_w() - 2, ah = e_h() - 2;
	if (!es || sw != aw || sh != ah) {
		if (es) mv_surface_free(es);
		es = mv_surface_new((uint32_t)aw, (uint32_t)ah, MV_FMT_RGB565, 0);
		sw = aw;
		sh = ah;
	}
	if (!es || !s) return;
	#define EF(x_, y_, w_, h_, c_) do { if ((w_) > 0) mv_fill(es, &(mv_rect_t){ x_, y_, w_, h_ }, c_); } while (0)
	mv_fill(es, 0, C_WHITE);
	int32_t y1, x1, y2, x2, se = ed_sel(&E, &y1, &x1, &y2, &x2), cs, cr = nc_row(&E, E.y, E.x, NV.cols, &cs), y = NV.tl, r = NV.tr;
	for (int32_t k = 0; k <= e_rows() && y < E.nl; k++) {
		const struct ed_line *l = &E.l[y];
		int32_t a = nc_start(&E, y, r, NV.cols), z = nc_next(&E, y, a, NV.cols), yy = 4 + k * lh, last = z >= l->n;
		if (se && y >= y1 && y <= y2) {
			int32_t p = y == y1 ? x1 : 0, q = y == y2 ? x2 : l->n + 1;
			if (p < a) p = a;
			if (q > z + last) q = z + last;
			if (q > p) { int32_t c1 = nc_col(&E, y, a, p), c2 = nc_col(&E, y, a, q > l->n ? l->n : q) + (q > l->n); EF(6 + c1 * chw, yy, (c2 - c1) * chw, lh, C_SEL); }
		}
		uint32_t c = l->n && l->s[0] == '>' ? C_QUOTE : C_TXT;
		for (int32_t p = a, q; p < z; p = q) {          /* between the tabs */
			for (q = p; q < z && l->s[q] != '\t'; q++) ;
			if (q > p) mv_text(es, fm, 6 + nc_col(&E, y, a, p) * chw, yy + asc + (lh - asc - 3) / 2, l->s + p, q - p, c);
			while (q < z && l->s[q] == '\t') q++;
		}
		if (y == E.y && r == cr && c_text && !c_busy) EF(6 + nc_col(&E, y, a, E.x) * chw - 1, yy, 2, lh, C_TXT);
		if (last) { y++; r = 0; } else r++;
	}
	if (E.nl > e_rows() || NV.tl) {
		int32_t p, t;
		bar_of(ah, E.nl + e_rows() - 1, e_rows(), NV.tl, &p, &t);
		EF(aw - SBW, 0, SBW, ah, C_TRACK);
		EF(aw - SBW + 3, p + 2, SBW - 6, t - 4, C_THUMB);
	}
	mv_fill(s, &(mv_rect_t){ EX, EY, e_w(), e_h() }, c_text ? th_look.dark ? TD_ACC : C_ACC : C_LINE);
	mv_copy(s, EX + 1, EY + 1, es, 0);
	mv_win_update(cwin, &(mv_rect_t){ EX, EY, e_w(), e_h() });
}
static void c_files(void)               /* what is attached, two lines at most */
{
	mv_surface_t *s = mv_win_surface(cwin);
	int32_t x0 = 156, x1 = c_w - 14 - 110 - 12, x = x0, y = c_h - 43;
	if (!s) return;
	mv_fill(s, &(mv_rect_t){ x0, y, x1 - x0, 36 }, C_PAGE);
	if (ncf == 1) y += 7;                   /* in the middle of the buttons */
	for (int k = 0; k < ncf; k++) {
		char b[200];
		cbox[k].w = 0;
		snprintf(b, sizeof b, "%s, %s ×", cf[k].name, size_of(cf[k].size));
		int32_t wd = mv_text_width(r12, b, -1);
		if (x > x0 && x + wd > x1) { x = x0; y += 17; }
		if (y > c_h - 20) break;
		if (wd > x1 - x) wd = x1 - x;
		text_cut(s, r12, x, y + 13, b, wd, C_DIM);
		cbox[k].x = (int16_t)x;
		cbox[k].y = (int16_t)y;
		cbox[k].w = (int16_t)wd;
		x += wd + 14;
	}
	mv_win_update(cwin, &(mv_rect_t){ x0, c_h - 43, x1 - x0, 36 });
}
static void c_draw(void)
{
	mv_surface_t *s = mv_win_surface(cwin);
	if (s) mv_fill(s, 0, C_PAGE);
	mv_ui_draw(cu);
	c_draw_text();
	c_files();
	mv_win_update(cwin, 0);
}
static void c_shown(void) { nc_show(&E, &NV, e_rows(), NV.cols); c_draw_text(); }
static void c_keys(int text)            /* the keyboard to the text, or to the fields */
{
	if (c_text == text) return;
	c_text = text;
	if (text) mv_ui_focus(cu, 0);
	c_draw_text();
}
static void c_build(const char *to, const char *subj)
{
	if (cu) mv_ui_free(cu);
	if (!(cu = mv_ui_new(cwin))) return;
	int32_t lw = mv_text_width(r13, T(150, "To:"), -1), l2 = mv_text_width(r13, T(151, "Subject:"), -1), x = EX + (lw > l2 ? lw : l2) + 14;
	if (x < 70) x = 70;
	struct mv_ui_item it = { .size = sizeof it };
	#undef ADD
	#define ADD(kind_, fl_, x_, y_, w_, h_, text_) (it.kind = (kind_), it.flags = (fl_), it.x = (int16_t)(x_), it.y = (int16_t)(y_), it.w = (int16_t)(w_), it.h = (int16_t)(h_), it.text = (text_), mv_ui_add(cu, &it))
	ADD(MV_UI_OWN, 0, EX, EY, e_w(), e_h(), "");
	ADD(MV_UI_OWN, 0, 156, c_h - 43, c_w - 156 - 136, 36, "");
	ADD(MV_UI_LABEL, 0, EX, 17, x - EX - 4, 0, T(150, "To:"));
	it.max = 600;
	c_to = ADD(MV_UI_FIELD, 0, x, 11, c_w - x - EX, 0, to);
	it.max = 250;
	ADD(MV_UI_LABEL, 0, EX, 49, x - EX - 4, 0, T(151, "Subject:"));
	c_subj = ADD(MV_UI_FIELD, 0, x, 43, c_w - x - EX, 0, subj);
	it.max = 0;
	c_attach = ADD(MV_UI_BUTTON, c_busy ? MV_UI_OFF : 0, EX, c_h - 40, 130, 0, T(152, "Attach a file…"));
	c_send = ADD(MV_UI_BUTTON, c_busy ? 0 : MV_UI_DEFAULT, c_w - EX - 110, c_h - 40, 110, 0, c_busy ? T(105, "Stop") : T(153, "Send"));
	c_cols();
	mv_ui_focus(cu, c_text ? 0 : c_field ? c_subj : c_to);
	c_draw();
}
static void c_again(void)               /* its size, its state, the look are new */
{
	char to[640], subj[260];
	mv_ui_text_get(cu, c_to, to, sizeof to);
	mv_ui_text_get(cu, c_subj, subj, sizeof subj);
	c_build(to, subj);
}
static void c_close(void)
{
	if (cu) mv_ui_free(cu);
	if (cwin) mv_win_close(cwin);
	cu = 0;
	cwin = 0;
	ed_free(&E);
	free(O.to);
	free(O.subj);
	free(O.text);
	memset(&O, 0, sizeof O);
	ncf = c_busy = 0;
	states();
}
enum { C_SEND = 200, C_ATTACH, C_CLOSE, C_UNDO, C_CUT, C_COPY, C_PASTE, C_ALL };
static void c_menu(void)
{
	static struct mv_menu_item m[14];
	int n = 0;
	ITEM(T(110, "File"), 290, 0, 0, 0, 0);
	ITEM(T(153, "Send"), C_SEND, 0, 1, 0x28, MV_MOD_CTRL);
	ITEM(T(152, "Attach a file…"), C_ATTACH, 0, 1, 0, 0);
	ITEM("", 291, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(112, "Close"), C_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	ITEM(T(113, "Edit"), 292, 0, 0, 0, 0);
	ITEM(T(154, "Undo"), C_UNDO, 0, 1, 0x1D, MV_MOD_CTRL);
	ITEM(T(155, "Cut"), C_CUT, 0, 1, 0x1B, MV_MOD_CTRL);
	ITEM(T(156, "Copy"), C_COPY, 0, 1, 0x06, MV_MOD_CTRL);
	ITEM(T(157, "Paste"), C_PASTE, 0, 1, 0x19, MV_MOD_CTRL);
	ITEM(T(158, "Select all"), C_ALL, 0, 1, 0x04, MV_MOD_CTRL);
	mv_win_menu(cwin, m, (uint32_t)n);
}
static void compose(const char *to, const char *subj, const char *text)
{
	struct mv_win_new n = { sizeof n, subj[0] ? subj : T(1, "New letter"), MV_WIN_CENTER, MV_WIN_CENTER, 598, 394, MV_WIN_DECOR | MV_WIN_RESIZE | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 460, 260 };
	if (cwin || ed_init(&E)) return;
	if (!(cwin = mv_win_open(&n))) { ed_free(&E); return; }
	c_w = 598;
	c_h = 394;
	memset(&NV, 0, sizeof NV);
	NV.want = -1;
	ed_load(&E, text, (int32_t)strlen(text));
	E.y = E.x = 0;
	c_text = to[0] && subj[0];              /* an answer: the text at once */
	c_field = to[0] != 0;
	c_edited = c_busy = ncf = 0;
	c_menu();
	c_build(to, subj);
	states();
}
static void answer(int fwd)
{
	const struct mc_letter *l = letter(sel);
	char *t = text_of(), *q = 0, to[640] = "", subj[340], raw[1000], when[60], head[700];
	if (!l || !t || cwin) { free(t); return; }
	memset(&ca, 0, sizeof ca);
	when_long(when, sizeof when, l->date);
	uint32_t hn = (uint32_t)strlen(v->hd);
	if (!fwd) {
		char nm[160], ad[200];
		size_t n = 0;
		int mine = nf && F[cur].role == MR_SENT;        /* one's own letter: to the same people */
		if (mine ? mc_header(v->hd, hn, "To", raw, sizeof raw) <= 0 : mc_header(v->hd, hn, "Reply-To", raw, sizeof raw) <= 0 && mc_header(v->hd, hn, "From", raw, sizeof raw) <= 0) raw[0] = 0;
		for (const char *s = raw; mc_addr(&s, nm, sizeof nm, ad, sizeof ad) && n < sizeof to;) {
			for (char *p = nm; *p; p++) if (strchr("\"<>,;", *p)) *p = ' ';
			n += (size_t)snprintf(to + n, sizeof to - n, nm[0] ? "%s%s <%s>" : "%s%s%s", n ? ", " : "", nm, ad);
		}
		mc_header(v->hd, hn, "Message-ID", ca.irt, sizeof ca.irt);
		if (mc_header(v->hd, hn, "References", raw, sizeof raw) > 0) {
			const char *s = raw;            /* the last ones are what matters */
			while (strlen(s) >= sizeof ca.refs && (s = strchr(s + 1, '<'))) ;
			if (s) strcpy(ca.refs, s);
		}
		ca.uid = l->uid;
		snprintf(ca.box, sizeof ca.box, "%s", b_box);
		snprintf(subj, sizeof subj, "%s%.300s", strncasecmp(l->subj, "Re:", 3) ? "Re: " : "", l->subj);
		snprintf(head, sizeof head, "%s, %s:", l->who[0] ? l->who : l->addr, when);
		q = mc_quote(t, head);
	} else {
		snprintf(subj, sizeof subj, "Fwd: %.300s", l->subj);
		size_t n = strlen(t) + sizeof head + 8;
		snprintf(head, sizeof head, "%s\n%s: %s <%s>\n%s\n%s", T(160, "---- A forwarded letter ----"), T(149, "From"), l->who, l->addr, when, l->subj);
		if ((q = malloc(n))) snprintf(q, n, "\n\n%s\n\n%s", head, t);
	}
	free(t);
	if (q) compose(to, subj, q);
	free(q);
}
static void c_tell(const char *t, const char *s) { const char *ok[] = { "OK" }; mv_ui_alert(cu, t, s, ok, 1); }
static char *dup(const char *s) { char *q = malloc(strlen(s) + 1); return q ? strcpy(q, s) : 0; }
static void c_go(void)                  /* sent */
{
	char to[640], subj[260], nm[160], ad[200], b[300];
	int n = 0, t = by_role(MR_SENT);
	if (c_busy) return;
	mv_ui_text_get(cu, c_to, to, sizeof to);
	mv_ui_text_get(cu, c_subj, subj, sizeof subj);
	for (const char *s = to; mc_addr(&s, nm, sizeof nm, ad, sizeof ad); n++) if (!mc_addr_ok(ad)) {
		snprintf(b, sizeof b, T(161, "This is not an address: %s"), ad);
		c_tell(T(153, "Send"), b);
		return;
	}
	if (!n) { c_tell(T(153, "Send"), T(162, "Write whom the letter is to.")); return; }
	struct job *j = job(J_SEND);
	if (!j) return;
	free(O.to);
	free(O.subj);
	free(O.text);
	O.to = dup(to);
	O.subj = dup(subj);
	int32_t z = ed_size(&E);
	if ((O.text = malloc((size_t)z + 1))) { z = ed_save(&E, O.text); O.text[z] = 0; }
	if (!O.to || !O.subj || !O.text) { nq--; c_tell(T(153, "Send"), T(55, "Not enough memory.")); return; }
	strcpy(O.irt, ca.irt);
	strcpy(O.refs, ca.refs);
	strcpy(O.box, ca.box);
	O.uid = ca.uid;
	memcpy(O.f, cf, sizeof cf);
	O.nf = ncf;
	if (t >= 0 && ac.sv != 0) strcpy(j->to, F[t].raw);      /* Gmail puts a copy there itself */
	c_busy = 1;
	c_again();
	next_job();
}
static void comp_done(int code)
{
	c_busy = 0;
	if (!cwin) return;
	if (!code) {
		snprintf(said, sizeof said, "%s", N.copy ? T(163, "The letter is sent, but its copy was not put into the folder of sent ones") : T(164, "The letter is sent"));
		c_close();
		return;
	}
	char b[400];
	why(b, sizeof b);
	c_again();
	if (code != MC_ESTOP) c_tell(code == MC_EMAYBE ? T(153, "Send") : T(165, "The letter is not sent"), b);
	fail.code = 0;                          /* told already */
}
static void c_add(const char *p)
{
	struct mv_stat st = { .size = sizeof st };
	const char *n = strrchr(p, '/');
	if (ncf == 10 || c_busy || mv_stat(p, &st) || strlen(p) >= sizeof cf[0].path) return;
	strcpy(cf[ncf].path, p);
	snprintf(cf[ncf].name, sizeof cf[0].name, "%s", n ? n + 1 : p);
	cf[ncf++].size = (uint32_t)st.bytes;
	c_edited = 1;
	c_files();
}
static void c_ask(void)                 /* closed */
{
	if (!cwin || c_busy) return;
	if (!E.changed && !c_edited) { c_close(); return; }
	const char *q[] = { T(166, "Do not send"), T(144, "Cancel") };
	a_drop = mv_ui_alert(cu, T(112, "Close"), T(167, "The letter is not sent. Close it?"), q, 2);
}
static void c_paste(void)
{
	int32_t n = mv_clip_get(CLIP, 0, 0), k = 0;
	char *t = n > 0 ? malloc((size_t)n + 1) : 0;
	if (!t) return;
	n = mv_clip_get(CLIP, t, (uint32_t)n);
	for (int32_t i = 0; i < n; i++) if (t[i] != '\r') t[k++] = t[i];
	ed_insert(&E, t, k);
	free(t);
	NV.want = -1;
	c_shown();
}
static uint32_t field_op(uint32_t id) { return id == C_UNDO ? MV_UI_UNDO : id == C_CUT ? MV_UI_CUT : id == C_COPY ? MV_UI_COPY : id == C_PASTE ? MV_UI_PASTE : MV_UI_ALL; }
static void c_act(uint32_t id)
{
	if (c_busy && id != C_CLOSE) return;
	switch (id) {
	case C_SEND: c_go(); return;
	case C_ATTACH: { struct mv_ui_file f = { sizeof f, 0, T(168, "Attach a file"), 0, 0 }; a_file = mv_ui_file(cu, &f); return; }
	case C_CLOSE: c_ask(); return;
	}
	if (!c_text) { mv_ui_edit(cu, field_op(id)); return; }
	switch (id) {
	case C_UNDO: ed_undo(&E); break;
	case C_CUT: case C_COPY: {
		int32_t a, b, c, d;
		if (!ed_sel(&E, &a, &b, &c, &d)) return;
		ed_key(&E, K_CTRL | (id == C_CUT ? 'x' : 'c'), e_rows());
		if (E.clip) mv_clip_put(CLIP, E.clip, (uint32_t)E.nclip);
		break;
	}
	case C_PASTE: c_paste(); return;
	case C_ALL: ed_key(&E, K_CTRL | 'a', e_rows()); break;
	}
	NV.want = -1;
	c_shown();
}
static uint32_t key_of(const struct mv_event *e)        /* a HID key as keys.h's, 0 none */
{
	static const struct { uint8_t h; uint32_t k; } t[] = { { 0x52, K_UP }, { 0x51, K_DOWN }, { 0x50, K_LEFT }, { 0x4F, K_RIGHT }, { 0x4A, K_HOME }, { 0x4D, K_END }, { 0x4B, K_PGUP },
		{ 0x4E, K_PGDN }, { 0x4C, K_DEL }, { 0x2A, K_BS }, { 0x28, K_ENTER }, { 0x58, K_ENTER }, { 0x2B, K_TAB } };
	for (unsigned k = 0; k < sizeof t / sizeof *t; k++) if (t[k].h == e->key)
		return t[k].k | (e->mods & MV_MOD_SHIFT ? K_SHIFT : 0) | (e->mods & MV_MOD_CTRL ? K_CTRL : 0) | (e->mods & MV_MOD_ALT ? K_ALT : 0);
	return 0;
}
static void c_type(uint32_t k)
{
	uint32_t b = k & ~K_MODS;
	if (c_busy || (k & K_ALT)) return;
	if (!nc_key(&E, &NV, k, e_rows())) ed_key(&E, k, e_rows());
	if (b != K_UP && b != K_DOWN && b != K_PGUP && b != K_PGDN) NV.want = -1;
	c_shown();
}
static void c_ui(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_ANSWER) {
		if (a->id == a_drop && a_drop > 0) { a_drop = 0; if (a->value == 0) { int q = a_quit; c_close(); if (q) quit = 1; } a_quit = 0; }
		else if (a->id == a_file && a_file > 0) { char p[260]; a_file = 0; if (a->value == 0 && mv_ui_file_path(cu, p, sizeof p) > 0) c_add(p); }
		return;
	}
	if (a->what == MV_UI_EDIT) { c_edited = 1; return; }
	if (a->what != MV_UI_PRESS) return;
	if (c_text) mv_ui_focus(cu, 0);
	if (a->id == c_attach) c_act(C_ATTACH);
	else if (a->id == c_send && c_busy) { N.stop = 1; if (N.tid > 0) mv_signal(N.tid, MV_SIG_BREAK); mv_ui_enable(cu, c_send, 0); }
	else if (a->id == c_send) c_go();
}
static void c_point(const struct mv_event *e, int32_t *y, int32_t *x)
{
	int32_t row = (e->y - EY - 5) / lh, col = (e->x - EX - 7 + chw / 2) / chw;
	if (e->y < EY + 5) { nc_scroll(&E, &NV, -1); row = 0; }
	if (row >= e_rows()) { nc_scroll(&E, &NV, 1); row = e_rows() - 1; }
	nc_hit(&E, &NV, row, col < 0 ? 0 : col, y, x);
}
static void c_event(const struct mv_event *e)
{
	struct mv_ui_act a = { .size = sizeof a };
	int in = e->x >= EX && e->x < c_w - EX && e->y >= EY && e->y < EY + e_h();
	switch (e->type) {
	case MV_EV_CLOSE: c_ask(); return;
	case MV_EV_MENU: if (e->key < C_SEND || e->key > C_ALL) break; c_act(e->key); return;
	case MV_EV_DROP: c_add(e->text); return;
	case MV_EV_RESIZE: c_w = e->w; c_h = e->h; c_again(); c_shown(); return;
	case MV_EV_KEY_DOWN: {
		uint32_t k = key_of(e), b = k & ~K_MODS;
		if (c_text) { if (k == (K_TAB | K_SHIFT)) { c_keys(0); c_field = 1; mv_ui_focus(cu, c_subj); } else if (k) c_type(k); return; }
		if ((b == K_ENTER && !(k & K_CTRL)) || b == K_TAB) {    /* a field's Enter does not send: on to the next one */
			c_field = b == K_TAB && k & K_SHIFT ? 0 : c_field + 1;
			if (c_field > 1) { c_field = 1; c_keys(1); } else mv_ui_focus(cu, c_field ? c_subj : c_to);
			return;
		}
		break;
	}
	case MV_EV_CHAR:
		if (c_text) { if (e->ch >= 0x20 && e->ch != 0x7F && !(e->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI))) c_type(e->ch); return; }
		break;
	case MV_EV_BUTTON_DOWN:
		if (e->button != 1) break;
		for (int k = 0; k < ncf && !c_busy; k++) if (cbox[k].w && e->x >= cbox[k].x && e->x < cbox[k].x + cbox[k].w && e->y >= cbox[k].y && e->y < cbox[k].y + 17) {
			memmove(&cf[k], &cf[k + 1], (size_t)(--ncf - k) * sizeof *cf);
			c_files();
			return;
		}
		if (!in) { if (e->y < EY) { c_keys(0); c_field = e->y > 39; mv_ui_focus(cu, c_field ? c_subj : c_to); } break; }
		if (e->x >= c_w - EX - SBW) { nc_scroll(&E, &NV, e->y < EY + e_h() / 2 ? -e_rows() + 1 : e_rows() - 1); c_draw_text(); return; }
		c_text = 1;
		mv_ui_focus(cu, 0);
		int32_t y, x;
		c_point(e, &y, &x);
		if (e->mods & MV_MOD_SHIFT) { if (E.ay < 0) { E.ay = E.y; E.ax = E.x; } } else { E.ay = y; E.ax = x; }
		E.y = y;
		E.x = x;
		E.mark = E.kept = E.typing = 0;
		E.want = ed_col(&E, y, x);
		NV.want = -1;
		c_drag = 1;
		c_draw_text();
		return;
	case MV_EV_MOUSE_MOVE:
		if (!c_drag) break;
		c_point(e, &y, &x);
		if (y != E.y || x != E.x) { E.y = y; E.x = x; c_draw_text(); }
		return;
	case MV_EV_BUTTON_UP: c_drag = 0; break;
	case MV_EV_WHEEL: if (in) { nc_scroll(&E, &NV, e->dy > 0 ? -3 : 3); c_draw_text(); return; }
	}
	if (mv_ui_event(cu, e, &a) == 1) c_ui(&a);
}

/* ---------------------------------------------------------------- the mailbox: o68-mail.png C, F */
#define DW 458
static mv_win_t *dw;
static mv_ui_t *du;
static struct account da;               /* as typed so far */
static int d_bad;                       /* opened because the server refused */
static int d_picked;                    /* the service was chosen by hand, or is the one in use */
static int32_t dh, d_sv, d_addr, d_imap, d_iport, d_smtp, d_sport, d_user, d_pass, d_keep, d_ok, d_cancel;
static void dlg_close(void)
{
	if (du) mv_ui_free(du);
	if (dw) mv_win_close(dw);
	du = 0;
	dw = 0;
}
static void d_draw(void)
{
	char b[500];
	mv_surface_t *s = mv_win_surface(dw);
	if (!s) return;
	mv_fill(s, 0, C_PAGE);
	mv_ui_draw(du);
	if (d_bad) why(b, sizeof b);
	else snprintf(b, sizeof b, "%s", da.sv == OTHER ? T(170, "Only encrypted (TLS). A remembered password lies on the card as it is.")
	              : T(171, "Not the usual password is needed but an “app password”: it is made at the mail's site. A remembered one lies on the card as it is."));
	const char *t = b;
	for (int k = 0; k < 3 && *t; k++) {
		int32_t n = mv_text_fit(r12, t, -1, DW - 32), z = n;
		if (t[n]) { while (z && t[z] != ' ') z--; if (!z) z = n; }
		mv_text(s, r12, 16, dh - 98 + 18 * k, t, z, d_bad ? C_BAD : C_DIM);
		t += z;
		while (*t == ' ') t++;
	}
	mv_win_update(dw, 0);
}
static void d_get(int32_t id, char *o, size_t n)        /* without the spaces around */
{
	char b[200], *s = b;
	mv_ui_text_get(du, id, b, sizeof b);
	while (*s == ' ') s++;
	for (size_t k = strlen(s); k && s[k - 1] == ' '; k--) s[k - 1] = 0;
	snprintf(o, n, "%s", s);
}
static void d_take(void)
{
	char b[12];
	d_get(d_addr, da.addr, sizeof da.addr);
	d_get(d_pass, da.pass, sizeof da.pass);
	da.keep = mv_ui_get(du, d_keep);
	if (!d_imap) return;
	d_get(d_imap, da.imap, sizeof da.imap);
	d_get(d_smtp, da.smtp, sizeof da.smtp);
	d_get(d_user, da.user, sizeof da.user);
	d_get(d_iport, b, sizeof b);
	da.iport = atoi(b);
	d_get(d_sport, b, sizeof b);
	da.sport = atoi(b);
}
static int d_good(void)
{
	return mc_addr_ok(da.addr) && da.pass[0] && (da.sv != OTHER || (da.imap[0] && da.smtp[0] && !strchr(da.imap, ' ') && !strchr(da.smtp, ' ') && da.iport > 0 && da.iport < 65536 && da.sport > 0 && da.sport < 65536));
}
static int32_t d_add(int kind, int fl, int32_t x, int32_t y, int32_t wd, const char *t, int max)
{
	struct mv_ui_item it = { .size = sizeof it, .kind = (uint16_t)kind, .flags = (uint16_t)fl, .x = (int16_t)x, .y = (int16_t)y, .w = (int16_t)wd, .text = t, .max = max };
	return mv_ui_add(du, &it);
}
static void d_build(void)               /* the window for the service chosen */
{
	static struct mv_menu_item m[6];
	const char *names[NSV + 1];
	char p[12];
	int o = da.sv == OTHER, y = 49;
	dlg_close();
	dh = o ? 372 : 264;
	struct mv_win_new wn = { sizeof wn, T(172, "Mailbox"), MV_WIN_CENTER, MV_WIN_CENTER, DW, dh, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	if (!(dw = mv_win_open(&wn))) return;
	if (!(du = mv_ui_new(dw))) { dlg_close(); return; }
	int n = 0;                              /* a password is pasted, too */
	ITEM(T(113, "Edit"), 292, 0, 0, 0, 0);
	ITEM(T(154, "Undo"), C_UNDO, 0, 1, 0x1D, MV_MOD_CTRL);
	ITEM(T(155, "Cut"), C_CUT, 0, 1, 0x1B, MV_MOD_CTRL);
	ITEM(T(156, "Copy"), C_COPY, 0, 1, 0x06, MV_MOD_CTRL);
	ITEM(T(157, "Paste"), C_PASTE, 0, 1, 0x19, MV_MOD_CTRL);
	ITEM(T(158, "Select all"), C_ALL, 0, 1, 0x04, MV_MOD_CTRL);
	mv_win_menu(dw, m, (uint32_t)n);
	#define LAB(t_) d_add(MV_UI_LABEL, 0, 16, y + 6, 136, t_, 0)
	d_add(MV_UI_LABEL, 0, 16, 19, 136, T(173, "Service:"), 0);
	d_sv = d_add(MV_UI_DROP, 0, 156, 13, DW - 174, "", 0);
	for (int k = 0; k < NSV; k++) names[k] = SV[k].name;
	names[OTHER] = T(174, "Another");
	mv_ui_items(du, d_sv, names, NSV + 1);
	mv_ui_set(du, d_sv, da.sv);
	LAB(T(175, "Address:"));
	d_addr = d_add(MV_UI_FIELD, 0, 156, y, DW - 174, da.addr, 98);
	d_imap = 0;
	if (o) {
		y += 36;
		LAB(T(176, "IMAP server:"));
		d_imap = d_add(MV_UI_FIELD, 0, 156, y, DW - 254, da.imap, 70);
		snprintf(p, sizeof p, "%d", da.iport);
		d_iport = d_add(MV_UI_FIELD, 0, DW - 88, y, 70, p, 5);
		y += 36;
		LAB(T(177, "SMTP server:"));
		d_smtp = d_add(MV_UI_FIELD, 0, 156, y, DW - 254, da.smtp, 70);
		snprintf(p, sizeof p, "%d", da.sport);
		d_sport = d_add(MV_UI_FIELD, 0, DW - 88, y, 70, p, 5);
		y += 36;
		LAB(T(178, "Login name:"));
		d_user = d_add(MV_UI_FIELD, 0, 156, y, DW - 174, da.user, 98);
	}
	y += 36;
	LAB(o ? T(179, "Password:") : T(180, "App password:"));
	d_pass = d_add(MV_UI_FIELD, MV_UI_SECRET, 156, y, DW - 174, da.pass, 98);
	d_keep = d_add(MV_UI_CHECK, 0, 156, y + 36, DW - 174, T(181, "Remember the password"), 0);
	mv_ui_set(du, d_keep, da.keep);
	d_cancel = d_add(MV_UI_BUTTON, MV_UI_CANCEL, DW - 234, dh - 40, 100, T(144, "Cancel"), 0);
	d_ok = d_add(MV_UI_BUTTON, MV_UI_DEFAULT | (d_good() ? 0 : MV_UI_OFF), DW - 124, dh - 40, 110, T(182, "Log in"), 0);
	mv_ui_focus(du, !da.addr[0] ? d_addr : o && !da.imap[0] ? d_imap : d_pass);
	d_draw();
}
static void account_open(void)
{
	if (dw || c_busy) return;
	da = ac;
	d_bad = fail.code == MC_EAUTH;
	d_picked = ac.addr[0] != 0;
	d_build();
}
static void drain(void) { while (r_out != r_in) { free(ring[r_out % RING]); r_out++; } }
static void d_enter(void)
{
	d_take();
	if (!d_good() || c_busy) return;        /* a letter being sent is not cut off */
	if (!d_picked && da.sv != OTHER && !in_list(SV[da.sv].domains, strchr(da.addr, '@') + 1)) {    /* a password does not go to a service nobody chose */
		d_picked = 1;
		da.sv = OTHER;
		d_build();
		return;
	}
	if (da.sv == 0) {                       /* Google shows it with spaces */
		char *o = da.pass;
		for (const char *s = o; *s; s++) if (*s != ' ') *o++ = *s;
		*o = 0;
	}
	dlg_close();
	net_stop();
	drain();
	forget();
	ca.uid = 0;
	ac = da;
	said[0] = 0;
	if (!cfg_write()) say_box(T(172, "Mailbox"), T(183, "The settings cannot be written to the card."));
	job(J_BOX);
	title();
	build();
	next_job();
}
static void d_act(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_CHANGE && a->id == d_sv && a->value != da.sv) {
		int o = da.sv == OTHER;
		d_take();
		da.sv = a->value;
		d_picked = 1;
		if (o != (da.sv == OTHER)) d_build();
	} else if (a->what == MV_UI_EDIT) {
		d_take();
		const char *d = strchr(da.addr, '@');
		for (int k = 0; a->id == d_addr && d && da.sv != OTHER && k < NSV; k++) if (k != da.sv && in_list(SV[k].domains, d + 1)) { da.sv = k; mv_ui_set(du, d_sv, k); }
	} else if (a->what == MV_UI_PRESS && a->id == d_cancel) { dlg_close(); return; }
	else if ((a->what == MV_UI_PRESS && a->id == d_ok) || a->what == MV_UI_ENTER) { d_enter(); return; }
	if (du) mv_ui_enable(du, d_ok, d_good());
}

/* ---------------------------------------------------------------- what is done */
static uint32_t about_tick(int got) { (void)got; poll(); return 100000; }
static void act(uint32_t id)
{
	if (dw && id != A_QUIT) return;
	switch (id) {
	case A_NEW: if (account()) { memset(&ca, 0, sizeof ca); compose("", "", ""); } break;
	case A_BOX: account_open(); break;
	case A_QUIT:
		if (c_busy) { say_box(T(112, "Close"), T(184, "The letter is still being sent.")); break; }
		if (cwin) { a_quit = 1; c_ask(); if (cwin) break; }
		quit = 1;
		break;
	case A_COPYT: { char *t = text_of(); if (t) mv_clip_put(CLIP, t, (uint32_t)strlen(t)); free(t); break; }
	case A_CHECK: check(); break;
	case A_REPLY: answer(0); break;
	case A_FORWARD:
		answer(1);
		if (cwin && v && v->nfile) c_tell(T(118, "Forward"), T(185, "The files of the letter are not forwarded: save them to SD2 and attach them."));
		break;
	case A_UNSEEN: flag_seen(0); break;
	case A_SAVE: save_text(); break;
	case A_FILES: for (int k = 0; v && k < v->nfile; k++) get(k, 0); break;
	case A_TRASH: trash(); break;
	case A_HTML: want_html = !want_html; if (sel) open_letter(sel); break;
	case A_HELP: {
		char b[900];
		snprintf(b, sizeof b, "%s\n%s\n%s", T(186, "Most services take from a program not the usual password but an “app password”. It is made at the service's site, in the account's security settings; often two-step login must be on, and IMAP allowed in the mail's settings."),
		         T(187, "The letters stay on the server. Pictures inside letters are not fetched from the network: by them the sender would know that the letter was read."),
		         T(188, "The password lies on the card as it is: whoever has the card has the mail. Without the tick it is asked at each start."));
		say_box(T(126, "The password for mail"), b);
		break;
	}
	case A_ABOUT: {
		const char *const what[] = { T(189, "One's own mailbox by IMAP and SMTP"), 0 };
		mv_about_show(&(struct mv_about){ .title = T(127, "About"), .name = T(0, "Mail"), .version = T(190, "Version %s"), .what = what, .tick = about_tick });
		break;
	}
	}
}
static void ui_act(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_ANSWER) {
		if (a->id == a_trash && a_trash > 0) { a_trash = 0; if (a->value == 0) trash_go(1); }
		else if (a->id == a_save && a_save > 0) { a_save = 0; if (a->value == 0) save_answer(); }
		return;
	}
	if (dw || a->what != MV_UI_PRESS) return;
	if (a->id == e_new) { act(A_NEW); return; }
	if (!v || v->state != 2) return;
	if (e_more && a->id == e_more) { v->ftop = v->ftop + 3 < v->nfile ? v->ftop + 3 : 0; build(); return; }
	for (int k = 0; k < files_shown(); k++) {
		if (a->id == e_open[k]) get(v->ftop + k, 1);
		else if (a->id == e_save[k]) {
			if (N.tid > 0 && N.j.kind == J_FILE && N.j.uid == v->uid && !strcmp(N.j.p.id, v->st.p[v->file[v->ftop + k]].id)) M.halt = 1;
			else get(v->ftop + k, 0);
		} else continue;
		states();
		break;
	}
	mv_ui_focus(u, 0);
}
static int link_at(int32_t x, int32_t y)        /* the letter's link under a point, -1 none */
{
	x -= SIDE_W + 14;
	y -= text_y();
	if (!v || v->state != 2 || y < 0 || y >= text_h()) return -1;
	const struct bh_doc *d = &v->d;
	int32_t r = bh_row_at(d, y + vy - 8);
	if (r < 0 || r >= d->nrow || y + vy - 8 < d->row[r].y || y + vy - 8 >= d->row[r].y + d->row[r].h) return -1;
	for (int k = 0; k < d->row[r].nseg; k++) {
		const struct bh_seg *g = &d->seg[d->row[r].seg + k];
		if (g->link >= 0 && x >= g->x && x < g->x + g->w) return g->link;
	}
	return -1;
}
static void link_go(int k)
{
	const char *s = v->d.link[k];
	if (!strncasecmp(s, "http://", 7) || !strncasecmp(s, "https://", 8)) run_prog("/disk/Programs/Burrow.mvx", s);
	else if (!strncasecmp(s, "mailto:", 7) && !cwin) {
		char b[200];
		snprintf(b, sizeof b, "%.*s", (int)strcspn(s + 7, "?"), s + 7);
		memset(&ca, 0, sizeof ca);
		compose(b, "", "");
	}
}
static void pane_set(int p) { if (pane != p) { pane = p; draw_side(); draw_list(); } }
static void list_scroll(int32_t t)
{
	if (t > nvis - rows()) t = nvis - rows();
	if (t < 0) t = 0;
	if (t != ltop) { ltop = t; draw_list(); }
	older();
}
static int drag;                        /* a bar held: 1 the list's, 2 the text's */
static int32_t drag_d;
static void drag_to(int32_t y)
{
	int32_t p, t;
	if (drag == 1) {
		bar_of(list_h(), (int32_t)B.exists, rows(), ltop, &p, &t);
		if (list_h() > t) list_scroll((int32_t)((int64_t)(y - drag_d) * ((int32_t)B.exists - rows()) / (list_h() - t)));
	} else if (v && v->state == 2) {
		int32_t all = v->d.height + 16;
		bar_of(text_h(), all, text_h(), vy, &p, &t);
		if (text_h() > t) scroll_to((int32_t)((int64_t)(y - text_y() - drag_d) * (all - text_h()) / (text_h() - t)));
		draw_text();
	}
}
static void click(const struct mv_event *e)
{
	int32_t p, t, y = e->y;
	if (y >= wh - FOOT) return;
	if (e->x < SIDE_W) {
		int k = y >= FTOP ? ftop + (y - FTOP) / FROW : -1;
		if (k >= 0 && k < nf) { pane = 0; folder(k); }
		return;
	}
	if (y < list_h()) {
		if (e->x >= ww - SBW && ours() && (int32_t)B.exists > rows()) {
			bar_of(list_h(), (int32_t)B.exists, rows(), ltop, &p, &t);
			if (y < p) list_scroll(ltop - rows());
			else if (y >= p + t) list_scroll(ltop + rows());
			else { drag = 1; drag_d = y - p; }
			return;
		}
		pane = 1;
		if (y / ROW < rows() && ltop + y / ROW < nvis) choose(ltop + y / ROW, 0); else draw_all();
		return;
	}
	pane_set(2);
	if (e->x >= ww - SBW && v && v->state == 2 && v->d.height + 16 > text_h() && y >= text_y() && y < text_y() + text_h()) {
		bar_of(text_h(), v->d.height + 16, text_h(), vy, &p, &t);
		y -= text_y();
		if (y < p) { scroll_to(vy - text_h() + 20); draw_text(); }
		else if (y >= p + t) { scroll_to(vy + text_h() - 20); draw_text(); }
		else { drag = 2; drag_d = y - p; }
		return;
	}
	int k = link_at(e->x, e->y);
	if (k >= 0) link_go(k);
}
static void key(const struct mv_event *e)
{
	uint32_t k = key_of(e), b = k & ~K_MODS;
	if (e->key == 0x29) {                   /* Esc: a file is stopped */
		if (N.tid > 0 && N.j.kind == J_FILE) { M.halt = 1; drop_jobs(J_FILE); states(); draw_foot(); }
		return;
	}
	if (k & (K_CTRL | K_ALT)) return;
	if (b == K_TAB) { pane_set((pane + (k & K_SHIFT ? 2 : 1)) % 3); return; }
	int page = b == K_PGUP ? -1 : b == K_PGDN ? 1 : 0, step = b == K_UP ? -1 : b == K_DOWN ? 1 : 0;
	if (e->key == 0x2C && pane == 1) { pane_set(2); page = 1; }
	else if (e->key == 0x2C) page = 1;
	if (pane == 0) {
		int n = b == K_HOME ? 0 : b == K_END ? nf - 1 : cur + step + page * side_rows();
		if (n < 0) n = 0;
		if (n >= nf) n = nf - 1;
		if (n != cur && nf) folder(n);
		else if (b == K_ENTER) pane_set(1);
	} else if (pane == 1) {
		int r = row_of(sel);
		if (b == K_ENTER) { if (sel) { if (open_at) open_letter(sel); pane_set(2); } return; }
		if (b == K_HOME) r = 0;
		else if (b == K_END) r = nvis - 1;
		else if (step || page) r = r < 0 ? 0 : r + step + page * (rows() - 1);
		else return;
		if (nvis) choose(r < 0 ? 0 : r, 1);
	} else if (v && v->state == 2) {
		if (b == K_HOME) scroll_to(0);
		else if (b == K_END) scroll_to(v->d.height);
		else if (step || page) scroll_to(vy + step * 36 + page * (text_h() - 20));
		else return;
		draw_text();
	}
}
static void hover_at(int32_t x, int32_t y)
{
	int k = link_at(x, y);
	if (k == hover) return;
	hover = k;
	mv_win_cursor(w, k >= 0 ? MV_CURSOR_HAND : MV_CURSOR_ARROW);
	draw_foot();
}
static void event(const struct mv_event *e)
{
	struct mv_ui_act a = { .size = sizeof a };
	switch (e->type) {
	case MV_EV_CLOSE: act(A_QUIT); return;
	case MV_EV_MENU: if (!e->key || e->key > A_ABOUT) break; act(e->key); return;
	case MV_EV_RESIZE: resize(e->w, e->h); relay(0); relist(); build(); return;
	case MV_EV_KEY_DOWN: if (!dw) key(e); return;
	case MV_EV_WHEEL:
		if (e->x < SIDE_W) { int t = ftop + (e->dy > 0 ? -1 : 1); if (t >= 0 && t <= nf - side_rows()) { ftop = t; draw_side(); } }
		else if (e->y < list_h()) list_scroll(ltop + (e->dy > 0 ? -3 : 3));
		else { scroll_to(vy + (e->dy > 0 ? -54 : 54)); draw_text(); }
		return;
	case MV_EV_MOUSE_MOVE: if (drag) { drag_to(e->y); return; } hover_at(e->x, e->y); break;
	case MV_EV_LEAVE: hover_at(-1, -1); break;
	case MV_EV_BUTTON_UP: if (drag) { drag = 0; return; } break;
	}
	if (mv_ui_event(u, e, &a) == 1) { ui_act(&a); return; }
	if (e->type == MV_EV_BUTTON_DOWN && e->button == 1 && !dw) {
		if (e->x >= 10 && e->x < 139 && e->y >= 8 && e->y < 34) return;         /* the elements are ui's */
		int32_t fy = wh - FOOT - files_h();
		if (files_h() && e->y >= fy && e->x >= SIDE_W) return;
		click(e);
	}
}
static void fonts(void)
{
	th_font(&r11, 0, 11, 0);
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b11, 0, 11, MV_FONT_BOLD);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b15, 0, 15, MV_FONT_BOLD);
	th_font(&b18, 0, 18, MV_FONT_BOLD);
	th_font(&m13, "Malvina Mono", 13, 0);
	fm = m13;
	widths();
	for (int k = 0; k < 2; k++) {
		if (!ic16[k]) ic16[k] = mv_surface_new(16, 16, MV_FMT_ARGB4444, MV_SURF_CLEAR);
		if (ic16[k]) th_put(ic16[k], 0, 0, ficon16[k ? 3 : 4], 16);
	}
	chw = mv_text_width(fm, "0", 1);
	if (chw < 1) chw = 8;
}
int main(void)
{
	l10n_cat = mv_cat_open("mail");
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Mail"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 600, 360 };
	if (!(w = mv_win_open(&n))) return 1;
	resize(CW, CH);
	cfg_read();
	int64_t c = mv_clock();
	if (c > 1767225600) today = local((uint32_t)c) / 86400;
	menu_set();
	build();
	if (account()) { job(J_BOX); next_job(); } else account_open();
	struct mv_event ev = { .size = sizeof ev };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		uint32_t t = mv_ui_timeout(u), t1 = du ? mv_ui_timeout(du) : t, t2 = cu ? mv_ui_timeout(cu) : t;
		if (t1 < t) t = t1;
		if (t2 < t) t = t2;
		if ((N.tid > 0 || open_at) && t > 50000) t = 50000;
		if (ever && t > 2000000) t = 2000000;
		int got = mv_event(&ev, t) == 1;
		if (th_new()) { fonts(); for (unsigned k = 0; k < sizeof V / sizeof *V; k++) V[k].lw = 0; relay(1); build(); if (du) d_draw(); if (cu) c_again(); }
		poll();
		if (got && ev.win == w) event(&ev);
		else if (got && cwin && ev.win == cwin) c_event(&ev);
		else if (got && dw && ev.win == dw && ev.type == MV_EV_CLOSE) dlg_close();
		else if (got && dw && ev.win == dw && ev.type == MV_EV_MENU && ev.key >= C_UNDO && ev.key <= C_ALL) {      /* others: a list's, a field's, ui's */ mv_ui_edit(du, field_op(ev.key)); d_take(); mv_ui_enable(du, d_ok, d_good()); }
		else {
			const struct mv_event *e = got ? &ev : 0;       /* a dialog's, an alert's; or a tick */
			if (mv_ui_event(u, e, &a) == 1) ui_act(&a);
			if (cu && mv_ui_event(cu, e, &a) == 1) c_ui(&a);
			if (du && mv_ui_event(du, e, &a) == 1) d_act(&a);
		}
	}
	dlg_close();
	if (cwin) c_close();
	mv_win_close(w);                        /* the farewell to the server is not waited for by the eye */
	net_stop();
	while (nopened) mv_unlink(opened[--nopened]);
	return 0;
}
