/* Malvina OS (О24): the network and the card of Catalog.mvx (cstore.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "cstore.h"
#include CAT_KEY_H               /* CAT_KEY: tools/mkcatalog.py --pub (the tests have their own) */
#include "bearssl_hash.h"

#define CFG "/disk/System/Settings/catalog.cfg"
#define TEXT_F PKG_DIR "/catalog.txt"
#define ICONS_F PKG_DIR "/icons.bin"
#define UPD_F PKG_DIR "/updates.txt"
#define SYS_F PKG_DIR "/system.txt"
#define WAIT_MS 20000

struct cs_cfg cs_cfg = { 1, CS_CDN, "" };
static char srv[CS_ADDR];               /* the order's server: one for all of it */

/* ---------------------------------------------------------------- files */
static int32_t get_file(const char *p, void *b, uint32_t max)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n;
	if (fd < 0) return fd;
	n = mv_read(fd, b, max);
	mv_close(fd);
	return n;
}
static int put_file(const char *p, const void *b, uint32_t n)   /* beside, then renamed: never a half under its name */
{
	char t[160];
	snprintf(t, sizeof t, "%s.part", p);
	int32_t fd = mv_open(t, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return 0;
	int ok = mv_write(fd, b, n) == (int32_t)n;
	ok &= mv_close(fd) >= 0;
	int32_t r = ok ? mv_rename(t, p) : -1;
	for (int k = 0; r == MV_EBUSY && k < 50; k++) { mv_sleep_us(20000); r = mv_rename(t, p); }      /* read by the top bar (wm) just now */
	if (r < 0) { mv_unlink(t); return 0; }
	return 1;
}
void cs_cfg_read(void)
{
	char b[800], s[CS_ADDR];
	int32_t n = get_file(CFG, b, sizeof b - 1);
	if (n <= 0) return;
	b[n] = 0;
	for (char *l = strtok(b, "\n"); l; l = strtok(0, "\n")) {
		int v;
		if (sscanf(l, "daily = %d", &v) == 1) cs_cfg.daily = v != 0;
		else if (sscanf(l, "server = %119s", s) == 1 && !strncmp(s, "http://", 7)) strcpy(cs_cfg.server, s);
		else if (sscanf(l, "own = %119s", s) == 1 && !strncmp(s, "http://", 7)) strcpy(cs_cfg.own, s);
	}
	if (strcmp(cs_cfg.server, CS_CDN) && strcmp(cs_cfg.server, CS_DIRECT)) strcpy(cs_cfg.own, cs_cfg.server);      /* one written by hand too */
}
void cs_cfg_write(void)
{
	char b[600];
	int n = snprintf(b, sizeof b, "# The catalogue of programs: asked once a day (0: only by the button); the server (its catalogue is signed)\ndaily = %d\nserver = %s\n", cs_cfg.daily, cs_cfg.server);
	if (cs_cfg.own[0]) n += snprintf(b + n, sizeof b - (size_t)n, "own = %s\n", cs_cfg.own);
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
}
static int card(uint64_t *free_b)       /* a card that can be written */
{
	struct mv_volume v = { .size = sizeof v };
	if (mv_volume_info(2, &v) < 0 || !(v.flags & MV_VOL_PRESENT) || (v.flags & MV_VOL_READONLY)) return 0;
	if (free_b) *free_b = v.free_bytes;
	mv_mkdir("/sd2/malvina", 0755);
	mv_mkdir(PKG_DIR, 0755);
	struct mv_stat st = { .size = sizeof st };
	return mv_stat(PKG_DIR, &st) == 0;
}

/* ---------------------------------------------------------------- HTTP */
static volatile int stop;
static int by_socket(const char *url, struct chttp *h)
{
	static char host[128], port[8], req[600];
	static uint8_t b[2048];
	const char *s = url + 7, *e = s + strcspn(s, ":/");
	if ((size_t)(e - s) >= sizeof host) return CSE_NET;
	memcpy(host, s, (size_t)(e - s));
	host[e - s] = 0;
	strcpy(port, "80");
	if (*e == ':') { size_t k = strspn(e + 1, "0123456789"); if (!k || k > 5) return CSE_NET; memcpy(port, e + 1, k); port[k] = 0; e += 1 + k; }
	if (*e != '/') return CSE_NET;
	struct addrinfo hint, *ai = 0;
	memset(&hint, 0, sizeof hint);
	hint.ai_family = AF_INET;
	hint.ai_socktype = SOCK_STREAM;
	if (getaddrinfo(host, port, &hint, &ai) || !ai) return CSE_NET;
	int fd = stop ? -1 : socket(AF_INET, SOCK_STREAM, 0), r = fd < 0 ? CSE_NET : 0;
	if (!r && connect(fd, ai->ai_addr, ai->ai_addrlen) < 0) r = CSE_NET;
	freeaddrinfo(ai);
	int n = snprintf(req, sizeof req, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: Malvina-Catalog/1\r\nConnection: close\r\n\r\n", e, host);
	for (int at = 0; !r && at < n; ) {
		ssize_t k = send(fd, req + at, (size_t)(n - at), 0);
		if (k <= 0) r = CSE_NET;
		else at += (int)k;
	}
	for (int waited = 0; !r; ) {
		if (stop) { r = CSE_STOP; break; }
		struct pollfd p = { fd, POLLIN, 0 };
		int pr = poll(&p, 1, 500);
		if (!pr) { if ((waited += 500) >= WAIT_MS) r = CSE_NET; continue; }
		if (pr < 0) { if (errno != EINTR) r = CSE_NET; continue; }
		waited = 0;
		ssize_t k = recv(fd, b, sizeof b, 0);
		if (k < 0) { if (errno != EINTR) r = CSE_NET; }
		else if (!k) r = h_end(h) == 1 ? 1 : CSE_NET;
		else if ((r = h_feed(h, b, (uint32_t)k)) == -1) r = h->code >= 300 && h->code < 500 ? CSE_NONE : CSE_NET;
	}
	if (fd >= 0) close(fd);
	return r;
}
static int by_fetch(const char *url, struct chttp *h)   /* the ZiFi32: the body only */
{
	static uint8_t b[2048];
	struct mv_net_fetch f = { .size = sizeof f };
	int32_t fd = mv_net_fetch(url, &f);
	if (fd < 0) return fd == MV_ENOENT ? CSE_NONE : CSE_NET;
	int r = 0;
	h->body = 1;
	h->code = 200;
	while (!r) {
		if (stop) { r = CSE_STOP; break; }
		int32_t k = mv_read(fd, b, sizeof b);
		if (k < 0) r = CSE_NET;
		else if (!k) r = h->got ? 1 : CSE_NET;
		else if ((r = h_feed(h, b, (uint32_t)k)) == -1) r = CSE_NET;
	}
	mv_close(fd);
	return r;
}
static int get(const char *url, uint32_t max, int (*sink)(void *, const uint8_t *, uint32_t), void *ctx)        /* CSE_OK, CSE_* */
{
	struct chttp h;
	struct mv_net_status st = { .size = sizeof st };
	h_start(&h, max, sink, ctx);
	int zifi = mv_net_status(&st) == 0 && !(st.joined >> MV_NET_ESP8266 & 1) && (st.joined >> MV_NET_ESP32 & 1);
	int r = zifi ? by_fetch(url, &h) : by_socket(url, &h);
	return r == 1 ? CSE_OK : r;
}

/* ---------------------------------------------------------------- the catalogue */
struct mem { uint8_t *b; uint32_t n, max; };
static int to_mem(void *ctx, const uint8_t *b, uint32_t n)
{
	struct mem *m = ctx;
	if (n > m->max - m->n) return CSE_NET;
	memcpy(m->b + m->n, b, n);
	m->n += n;
	return 0;
}
static struct cs_set *volatile fresh;
struct cs_set *cs_take(void)
{
	mv_forbid();
	struct cs_set *s = fresh;
	fresh = 0;
	mv_permit();
	return s;
}
static struct { int op; char id[PKG_ID + 1]; char text[PKG_TEXT]; int n; struct cat_file f[CAT_FILES]; char place[CAT_FILES][PKG_PATH + 1]; uint32_t bytes;
	struct cs_sys *sys; int sys_left; uint8_t chg[32]; uint32_t chg_n; } ord;        /* sys: the order is the system; sys_left: its set was given back meanwhile */
void cs_free(struct cs_set *s)
{
	if (!s) return;
	mv_forbid();
	int held = s->sys && s->sys == ord.sys;
	if (held) ord.sys_left = 1;
	mv_permit();
	if (!held) free(s->sys);
	free(s->icons);
	free(s);
}
static void give(struct cs_set *s)
{
	mv_forbid();
	struct cs_set *o = fresh;
	fresh = s;
	mv_permit();
	cs_free(o);
}
void cs_here(struct cs_set *s)
{
	static char b[4097];
	memset(s->here, 0, sizeof s->here);
	int32_t n = get_file(PKG_IMAGE, b, sizeof b - 1);
	b[n < 0 ? 0 : n] = 0;
	for (char *l = strtok(b, "\n"); l; l = strtok(0, "\n")) {
		char id[PKG_ID + 1], show[PKG_SHOW + 1] = "";
		long v;
		if (sscanf(l, "%24s %ld %11s", id, &v, show) < 2) continue;
		for (int k = 0; k < s->c.n; k++) if (!strcmp(id, s->c.p[k].id)) { s->here[k].img = (int32_t)v; strcpy(s->here[k].img_show, show); }
	}
	struct pkg *p = malloc(sizeof *p);
	int32_t d = p ? mv_opendir(PKG_DIR) : -1;
	if (d >= 0) {
		struct mv_dirent e = { .size = sizeof e };
		while (mv_readdir(d, &e) == 0) {
			size_t x = strlen(e.name);
			if (x < 5 || strcmp(e.name + x - 4, ".pkg")) continue;
			e.name[x - 4] = 0;
			for (int k = 0; k < s->c.n; k++)
				if (!strcmp(e.name, s->c.p[k].id) && pkg_read(e.name, ".pkg", p) == 0) { s->here[k].sd = p->ver; strcpy(s->here[k].sd_show, p->show); }
		}
		mv_close(d);
	}
	free(p);
	if (s->sysk < 0) return;
	struct sys_now *w = &s->sys->now;
	struct cs_here *h = &s->here[s->sysk];
	csys_now(w);
	h->img = (int32_t)w->img.ver;
	strcpy(h->img_show, w->img.show);
	if (w->next) { h->sd = (int32_t)w->card.ver; strcpy(h->sd_show, w->card.show); }
}
static struct cs_sys *sys_read(const char *t, uint32_t n)       /* a system's description, when it is for this machine */
{
	struct cs_sys *y = n <= SYSD_TEXT ? malloc(sizeof *y) : 0;
	if (!y) return 0;
	csys_now(&y->now);
	memcpy(y->text, t, n);
	y->text[n] = 0;
	if (y->now.img.ver && sysd_open(y->text, n, CAT_KEY, y->now.img.ver, &y->d) == CE_OK) return y;
	free(y);
	return 0;
}
static void sys_row(struct cs_set *s, char *b, int net)         /* b: CAT_TEXT + 1 bytes to work in; the card's or the server's, the newer */
{
	int32_t n = get_file(SYS_F, b, CAT_TEXT);
	struct cs_sys *y = n > 0 ? sys_read(b, (uint32_t)n) : 0, *z = 0;
	if (net) {
		struct mem m = { (uint8_t *)b, 0, CAT_TEXT };
		char url[160];
		snprintf(url, sizeof url, "%s/system.txt", srv);
		if (get(url, CAT_TEXT, to_mem, &m) == CSE_OK) { b[m.n] = 0; z = sys_read(b, m.n); }
		if (z && (!y || z->d.ver > y->d.ver)) { put_file(SYS_F, b, m.n); free(y); y = z; }
		else free(z);
	}
	if (!y) return;
	struct cat_pkg *p = &s->c.p[s->c.n];
	memset(p, 0, sizeof *p);
	p->id = SYS_ID;
	p->show = y->d.show;
	p->name[0] = p->name[1] = p->name[2] = "Malvina";
	p->about[0] = p->about[1] = p->about[2] = "";
	p->ver = (int32_t)y->d.ver;
	p->kind = CK_SYSTEM;
	p->bytes = y->d.bytes;
	s->sys = y;
	s->sysk = s->c.n++;
}
static int sum_ok(const void *b, uint32_t n, const uint8_t want[32])
{
	uint8_t got[32];
	br_sha256_context h;
	br_sha256_init(&h);
	br_sha256_update(&h, b, n);
	br_sha256_out(&h, got);
	return !memcmp(got, want, 32);
}
static void icons(struct cs_set *s, int net)    /* the card's when they are the catalogue's, else the server's */
{
	uint32_t n = s->c.icons_bytes;
	if (!(s->icons = malloc(n + 1))) return;
	if (get_file(ICONS_F, s->icons, n + 1) == (int32_t)n && sum_ok(s->icons, n, s->c.icons)) return;
	struct mem m = { s->icons, 0, n };
	char url[240];
	cat_url(srv, s->c.icons, url, sizeof url);
	if (net && get(url, n, to_mem, &m) == CSE_OK && m.n == n && sum_ok(s->icons, n, s->c.icons)) { put_file(ICONS_F, s->icons, n); return; }
	free(s->icons);
	s->icons = 0;
}
static int32_t this_os(void)                   /* О34: the "old" for it taken */
{
	struct mv_os_info oi = { .size = sizeof oi };
	mv_os_info(&oi);
	return oi.version;
}
static struct cs_set *kept(void)                /* the card's catalogue */
{
	struct cs_set *s = malloc(sizeof *s);
	if (!s) return 0;
	s->icons = 0;
	s->sys = 0;
	s->sysk = -1;
	int32_t n = get_file(TEXT_F, s->text, CAT_TEXT);
	if (n > 0) {
		s->text[n] = 0;
		if (cat_open(s->text, (uint32_t)n, CAT_KEY, this_os(), &s->c) == CE_OK) return s;
	}
	free(s);
	return 0;
}
int64_t cs_checked(void)
{
	char b[40];
	long long t;
	int32_t n = get_file(UPD_F, b, sizeof b - 1);
	b[n < 0 ? 0 : n] = 0;
	return sscanf(b, "checked %lld", &t) == 1 ? t : 0;
}
void cs_updates_put(const struct cs_set *s, int64_t when, int ru)
{
	char *b = malloc((CAT_MAX + 1) * 80 + 40);
	if (!b) return;
	if (!when) when = cs_checked();
	int at = sprintf(b, "checked %lld%s\n", (long long)when, cs_cfg.daily ? "" : " off");
	struct mv_os_info oi = { .size = sizeof oi };
	mv_os_info(&oi);
	if (s && s->sysk >= 0 && s->sys->now.fell != s->sys->d.ver && cat_state(&s->c.p[s->sysk], s->here[s->sysk].img, s->here[s->sysk].sd, oi.version) == CS_UPDATE)
		at += snprintf(b + at, 80, "Malvina %s\n", s->sys->d.show);
	for (int k = 0; s && k < s->c.n; k++)
		if (k != s->sysk && cat_state(&s->c.p[k], s->here[k].img, s->here[k].sd, oi.version) == CS_UPDATE)
			at += snprintf(b + at, 80, "%s %s\n", s->c.p[k].name[ru], s->c.p[k].show);
	put_file(UPD_F, b, (uint32_t)at);
	free(b);
}
static int ask(struct cs_set **out)             /* the server's catalogue; *out: what is to be shown (the kept one when it is not older) */
{
	struct cs_set *s = malloc(sizeof *s), *old;
	char *raw = malloc(CAT_TEXT + 1);
	int r = CSE_DISK;
	*out = 0;
	if (s && raw) {
		struct mem m = { (uint8_t *)raw, 0, CAT_TEXT };
		char url[160];
		s->icons = 0;
		s->sys = 0;
		s->sysk = -1;
		snprintf(url, sizeof url, "%s/catalog.txt", srv);
		if ((r = get(url, CAT_TEXT, to_mem, &m)) == CSE_OK) {
			raw[m.n] = 0;
			if (strncmp(raw, "sig ", 4)) r = CSE_NONE;              /* some page */
		}
		if (r == CSE_OK) {
			memcpy(s->text, raw, m.n + 1);
			int c = cat_open(s->text, m.n, CAT_KEY, this_os(), &s->c);
			r = c == CE_OK ? CSE_OK : c == CE_NEW ? CSE_NEW : CSE_SIG;
		}
		if (r == CSE_OK && (old = kept())) {
			if (old->c.serial > s->c.serial) { cs_free(s); s = old; }       /* an old one sent again: not taken */
			else { if (old->c.serial != s->c.serial) put_file(TEXT_F, raw, m.n); cs_free(old); }
		} else if (r == CSE_OK) put_file(TEXT_F, raw, m.n);
		if (r == CSE_OK) { icons(s, 1); sys_row(s, raw, 1); cs_here(s); }
		if (r == CSE_OK && stop) r = CSE_STOP;
		if (r == CSE_OK) { *out = s; s = 0; }
	}
	free(raw);
	cs_free(s);
	return r;
}

/* ---------------------------------------------------------------- installing */
static struct cs_view view;
struct to_file { int32_t fd; br_sha256_context h; };
static int into_file(void *ctx, const uint8_t *b, uint32_t n)
{
	struct to_file *t = ctx;
	br_sha256_update(&t->h, b, n);
	if (mv_write(t->fd, b, n) != (int32_t)n) return CSE_DISK;
	view.done += n;
	return 0;
}
static int have(const char *p, const struct cat_file *f)        /* fetched before, whole: the rest goes on after a lost connection */
{
	struct mv_stat st = { .size = sizeof st };
	static uint8_t b[4096];
	uint8_t got[32];
	if (mv_stat(p, &st) < 0 || st.bytes != f->bytes) return 0;
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n;
	if (fd < 0) return 0;
	br_sha256_context h;
	br_sha256_init(&h);
	while ((n = mv_read(fd, b, sizeof b)) > 0 && !stop) br_sha256_update(&h, b, (size_t)n);
	mv_close(fd);
	br_sha256_out(&h, got);
	return !n && !memcmp(got, f->sum, 32);
}
static void unstage(const char *id)
{
	char p[120];
	for (int k = 0; k < PKG_FILES; k++) { snprintf(p, sizeof p, PKG_DIR "/%s.new/%d", id, k); mv_unlink(p); }
	snprintf(p, sizeof p, PKG_DIR "/%s.new", id);
	mv_rmdir(p);
}
static int copied(const char *from, const char *to, const struct cat_file *f)  /* the image's file, when it is this one */
{
	static uint8_t b[4096];
	struct mv_stat st = { .size = sizeof st };
	uint8_t got[32];
	int32_t n = -1, in;
	if (mv_stat(from, &st) < 0 || st.bytes != f->bytes || (in = mv_open(from, MV_O_RDONLY, 0)) < 0) return 0;
	struct to_file t;
	uint32_t before = view.done;
	if ((t.fd = mv_open(to, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) >= 0) {
		br_sha256_init(&t.h);
		while (!stop && (n = mv_read(in, b, sizeof b)) > 0) if (into_file(&t, b, (uint32_t)n)) { n = -1; break; }
		if (mv_close(t.fd) < 0) n = -1;
		br_sha256_out(&t.h, got);
	}
	mv_close(in);
	if (!n && view.done - before == f->bytes && !memcmp(got, f->sum, 32)) return 1;
	mv_unlink(to);
	view.done = before;
	return 0;
}
static int fetch(const char *to, const struct cat_file *f)      /* CSE_*: nothing is left under that name then */
{
	char url[240];
	struct to_file t;
	uint32_t before = view.done;
	uint8_t got[32];
	if ((t.fd = mv_open(to, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) < 0) return card(0) ? CSE_DISK : CSE_CARD;
	br_sha256_init(&t.h);
	cat_url(srv, f->sum, url, sizeof url);
	int r = get(url, f->bytes, into_file, &t);
	if (mv_close(t.fd) < 0 && r == CSE_OK) r = CSE_DISK;
	br_sha256_out(&t.h, got);
	if (r == CSE_OK && (view.done - before != f->bytes || memcmp(got, f->sum, 32))) r = CSE_SUM;
	if (r != CSE_OK) mv_unlink(to);
	return r == CSE_DISK && !card(0) ? CSE_CARD : r;
}
static int room(uint32_t need)
{
	uint64_t b;
	return !card(&b) ? CSE_CARD : b < (uint64_t)need + 65536 ? CSE_FULL : 0;
}
static int32_t finish(void)             /* a new version not in its place yet (CSE_BUSY: by the next start): now; 0: none left */
{
	char p[120];
	struct pkg *left = malloc(sizeof *left);
	int32_t c = !left ? MV_ENOMEM : pkg_read(ord.id, ".do", left) == 0 ? pkg_commit(ord.id) : 0;
	free(left);
	if (c != MV_ENOENT) return c;
	snprintf(p, sizeof p, PKG_DIR "/%s.do", ord.id);        /* a file of it is nowhere: never to be finished */
	mv_unlink(p);
	unstage(ord.id);
	return 0;
}
static void file_shown(int k)
{
	const char *nm = strrchr(ord.place[k], '/');
	snprintf(view.file, sizeof view.file, "%s", nm ? nm + 1 : ord.place[k]);
}
static int install(void)
{
	char p[120], at[sizeof PKG_ROOT + PKG_PATH + 1];
	uint8_t stays[CAT_FILES];
	int e;
	if (!card(0)) return CSE_CARD;
	int32_t c = finish();
	if (c < 0) return c == MV_EBUSY ? CSE_BUSY : CSE_DISK;
	uint32_t need = 0;
	for (int k = 0; k < ord.n && !stop; k++) {       /* О31: in its place already, the same: stays (pkg_commit: not staged, there) */
		file_shown(k);
		snprintf(at, sizeof at, PKG_ROOT "%s", ord.place[k]);
		if ((stays[k] = (uint8_t)have(at, &ord.f[k]))) view.done += ord.f[k].bytes;
		else need += ord.f[k].bytes;
	}
	if (stop) { unstage(ord.id); return CSE_STOP; }
	if ((e = room(need))) return e;
	snprintf(p, sizeof p, PKG_DIR "/%s.new", ord.id);
	mv_mkdir(p, 0755);
	for (int k = 0; k < ord.n; k++) {
		const struct cat_file *f = &ord.f[k];
		file_shown(k);
		snprintf(p, sizeof p, PKG_DIR "/%s.new/%d", ord.id, k);
		if (stays[k]) { mv_unlink(p); continue; }        /* an older fetch of another version there: not over it */
		if (have(p, f)) { view.done += f->bytes; continue; }
		snprintf(at, sizeof at, "/disk/%s", ord.place[k]);
		if (copied(at, p, f)) continue;
		if (stop) { unstage(ord.id); return CSE_STOP; }
		int r = fetch(p, f);
		if (r == CSE_STOP) unstage(ord.id);
		if (r != CSE_OK) return r;
	}
	if (stop) { unstage(ord.id); return CSE_STOP; }
	snprintf(p, sizeof p, PKG_DIR "/%s.do", ord.id);
	if (!put_file(p, ord.text, (uint32_t)strlen(ord.text))) return CSE_DISK;
	c = pkg_commit(ord.id);
	return c == MV_EBUSY ? CSE_BUSY : c < 0 ? CSE_DISK : CSE_OK;
}
static void drop(void)                  /* a new version not in its place yet: not wanted any more, with what it put already */
{
	char p[sizeof PKG_ROOT + PKG_PATH + 1];
	struct pkg *n = malloc(sizeof *n);
	if (n && pkg_read(ord.id, ".do", n) == 0) {
		snprintf(p, sizeof p, PKG_DIR "/%s.do", ord.id);
		mv_unlink(p);                   /* first: the next start would look for its files */
		for (int k = 0; k < n->nfiles; k++) { snprintf(p, sizeof p, PKG_ROOT "%s", n->file[k]); mv_unlink(p); }   /* a running one: pkg_remove's */
		unstage(ord.id);
	}
	free(n);
}
static int do_remove(void)
{
	if (!card(0)) return CSE_CARD;
	drop();
	int32_t c = pkg_remove(ord.id);
	return c == MV_EBUSY ? CSE_BUSY : c < 0 ? CSE_DISK : CSE_OK;
}

/* ---------------------------------------------------------------- the system (О31) */
static int halt(void) { return stop; }
static void counted(const struct cat_file *f) { view.done += f->bytes; }
static int install_sys(void)
{
	static const struct sys_io io = { have, copied, fetch, room, halt, counted };
	struct sys_now n;
	struct mv_stat st = { .size = sizeof st };
	if (!card(0)) return CSE_CARD;
	csys_now(&n);
	if (mv_stat("/disk/Malvina.mvx", &st) < 0) view.total += ord.sys->d.file[SYSD_START].bytes;     /* the starter too */
	int r = csys_install(&ord.sys->d, &n, &io);
	if (r == CSE_STOP) csys_drop(&n);
	return r == CSE_DISK && !card(0) ? CSE_CARD : r;
}
static int remove_sys(void)
{
	struct sys_now n;
	if (!card(0)) return CSE_CARD;
	csys_now(&n);
	return sys_take(n.run) < 0 ? CSE_DISK : CSE_OK;
}

/* ---------------------------------------------------------------- О34: a history, kept on the card as <id>.chg */
static char *chg_got;
static uint32_t chg_n;
static int chg_kept;
char *cs_changes_take(uint32_t *n, int *kept)
{
	mv_forbid();
	char *b = chg_got;
	*n = chg_n;
	*kept = chg_kept;
	chg_got = 0;
	mv_permit();
	return b;
}
static int changes(void)
{
	char p[80], url[CS_ADDR + 80];
	uint32_t n = ord.chg_n;
	char *b = malloc(CHG_TEXT + 1);
	int r = CSE_OK, kept = 0;
	if (!b) return CSE_DISK;
	snprintf(p, sizeof p, PKG_DIR "/%s.chg", ord.id);
	int32_t got = card(0) ? get_file(p, b, CHG_TEXT) : -1;
	if (got != (int32_t)n || !sum_ok(b, n, ord.chg)) {
		struct mem m = { (uint8_t *)b, 0, n };
		cat_url(srv, ord.chg, url, sizeof url);
		r = get(url, n, to_mem, &m);
		if (r == CSE_OK && (m.n != n || !sum_ok(b, n, ord.chg))) r = CSE_SUM;
		if (r == CSE_OK) { got = (int32_t)n; if (card(0)) put_file(p, b, n); }
		else { got = card(0) ? get_file(p, b, CHG_TEXT) : -1; kept = 1; }     /* the one kept, older: better than none */
	}
	if (got <= 0) { free(b); return r == CSE_OK ? CSE_SUM : r; }
	b[got] = 0;
	mv_forbid();
	char *o = chg_got;
	chg_got = b;
	chg_n = (uint32_t)got;
	chg_kept = kept;
	mv_permit();
	free(o);
	return CSE_OK;
}

/* ---------------------------------------------------------------- the task */
static volatile int quit_;
static mv_tid_t tid;
static int32_t store_task(void *arg)
{
	(void)arg;
	while (!quit_) {
		if (!ord.op) { mv_sleep_us(50000); continue; }
		struct cs_set *s = 0;
		int r = CSE_OK;
		if (ord.op == CO_LOAD) {
			char *b = malloc(CAT_TEXT + 1);
			if (card(0)) { struct sys_now n; csys_now(&n); sys_clean(n.run); }      /* of a system taken away while it ran */
			if ((s = kept())) { icons(s, 0); if (b) sys_row(s, b, 0); cs_here(s); }
			free(b);
		}
		else if (ord.op == CO_CHECK || ord.op == CO_TRY) { card(0); r = ask(&s); }
		else if (ord.op == CO_CHANGES) r = changes();
		else if (ord.op == CO_INSTALL) r = ord.sys ? install_sys() : install();
		else r = ord.sys ? remove_sys() : do_remove();
		if (s) give(s);
		if (!card(&view.room)) view.room = 0;
		mv_forbid();
		view.err = r;
		view.ended++;
		view.op = ord.op = CO_NONE;
		struct cs_sys *left = ord.sys_left ? ord.sys : 0;
		ord.sys = 0;
		ord.sys_left = 0;
		mv_permit();
		free(left);
	}
	return 0;
}
int cs_start(void)
{
	struct mv_spawn sp = { sizeof sp, store_task, 0, 16384, MV_PRI_NORMAL, { 0 }, "store" };
	return (tid = mv_task_spawn(&sp)) > 0;
}
void cs_quit(void)
{
	stop = quit_ = 1;
	for (int k = 0; tid > 0 && k < 3000; k++) {     /* not ended in the middle of a write to the card */
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info(tid, &ti) < 0 || ti.state == MV_TASK_DONE) break;
		mv_sleep_us(10000);
	}
}
static int order_at(const char *server, int op, const struct cs_set *s, int k)
{
	if (ord.op) return 0;
	snprintf(srv, sizeof srv, "%s", server);
	stop = 0;
	view.done = view.total = 0;
	view.file[0] = view.id[0] = ord.id[0] = 0;
	if (s) {
		const struct cat_pkg *p = &s->c.p[k];
		strcpy(ord.id, p->id);
		strcpy(view.id, p->id);
		cat_do_text(&s->c, p, ord.text, sizeof ord.text);
		ord.n = p->nfiles;
		for (int i = 0; i < p->nfiles; i++) { ord.f[i] = s->c.file[p->file0 + i]; strcpy(ord.place[i], ord.f[i].place); }
		view.total = ord.bytes = p->bytes;
		ord.sys = k == s->sysk ? s->sys : 0;
	}
	mv_forbid();
	view.op = op;
	ord.op = op;
	mv_permit();
	return 1;
}
int cs_order(int op, const struct cs_set *s, int k) { return order_at(cs_cfg.server, op, s, k); }
int cs_changes(const struct cs_set *s, int k)
{
	const struct cat_pkg *p = &s->c.p[k];
	const uint8_t *sum = k == s->sysk ? s->c.chg : p->chg;
	uint32_t n = k == s->sysk ? s->c.chg_bytes : p->chg_bytes;
	if (ord.op || !n) return 0;
	snprintf(srv, sizeof srv, "%s", cs_cfg.server);
	stop = 0;
	view.done = view.total = 0;
	view.file[0] = view.id[0] = 0;          /* not an install's: tick() tells nothing */
	memcpy(ord.chg, sum, 32);
	ord.chg_n = n;
	snprintf(ord.id, sizeof ord.id, "%s", p->id);
	mv_forbid();
	view.op = ord.op = CO_CHANGES;
	mv_permit();
	return 1;
}
int cs_try(const char *server) { return order_at(server, CO_TRY, 0, 0); }
void cs_stop(void) { stop = 1; }
void cs_look(struct cs_view *v) { mv_forbid(); *v = view; mv_permit(); }

int cs_daily(int ru)
{
	int64_t t = mv_clock(), was;
	cs_cfg_read();
	strcpy(srv, cs_cfg.server);
	if (!cs_cfg.daily || !card(0)) return 0;
	was = cs_checked();
	if (was && t >= was && t - was < 24 * 3600) return 0;
	struct mv_net_status st = { .size = sizeof st };
	if (mv_net_status(&st) < 0 || !st.joined) return 1;
	struct cs_set *s;
	if (ask(&s) != CSE_OK) return 1;
	cs_updates_put(s, t, ru);
	cs_free(s);
	return 0;
}
