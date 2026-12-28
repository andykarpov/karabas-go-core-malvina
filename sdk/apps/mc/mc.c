/* Malvina OS: Malvina Commander, mc (О9; the sketch o9-mc.png, look A: the terminal's theme). Two panels of files
 * in the terminal (term, О5.3): the keyboard first. The screen: scr.c (only the changed cells go out), the keys:
 * keys.c; the file operations shared with Files: apps/common (fileops.h).
 * О9.4: the panels (a folder sorted: folders first, by name / extension / time / size), Up Down PgUp PgDn Home End,
 * Enter (a folder; a .mvx / .lua / .bas / .sh runs in the terminal; another file: its program by open.cfg / MVX2, detached),
 * Tab, Ins (selected: yellow, their sum on the panel), Ctrl+R (read again), Ctrl+F3..F6 (the sort), the command
 * line (sh -c on the terminal's main screen, the panels away while it runs; "cd <path>" here), Ctrl+O (the panels
 * away: the terminal as it is), a new size (MV_SIG_WINCH), F10 (out: the terminal's screen back as it was).
 * О9.5: F5-F8 (dlg.c); О9.6: F3 the viewer (vw.c), F4 runs the console editor edit.mvx (apps/edit); F9 the menus,
 * F2 the user menu (mc.menu), the settings (mc.cfg), Ctrl+U the panels swapped (menu.c, sketch o96-menu.png).
 * О70.3 (sketch o70-mcftp.png): an FTP server in a panel (Alt+F1 / Alt+F2, below the volumes): common/ftpcore.c, fjob.c. What goes over the
 * network is done at once, here: tick() keeps the keys, the progress and "Stop" alive meanwhile.
 * The texts: English, the catalog "commander" (ru: apps/mc/ru.cat). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <netdb.h>
#include "exec.h"
#include "dos.h"
#include "locale.h"
#include "l10n.h"
#include "fileops.h"
#include "scr.h"
#include "keys.h"
#include "dlg.h"
#include "vw.h"
#include "menu.h"
#include "fjob.h"

mv_catalog_t *l10n_cat;
#define SH "/disk/System/Bin/sh.mvx"
#define LUA "/disk/System/Bin/lua.mvx"
#define BASIC "/disk/System/Bin/basic.mvx"   /* О10.5 */
#define EDIT "/disk/System/Bin/edit.mvx"

/* look A (o9-mc.png): the terminal's 16 colours */
enum { C_FR = 6, C_DIR = 15, C_EXE = 10, C_CBG = 4, C_CFG = 0, C_SEL = 11, C_HEAD = 11, C_INFO = 8, C_TEXT = 7,
       C_PROMPT = 12, C_KNUM = 7, C_KBG = 6, C_KFG = 0 };
#define BG SC_DEF

struct ent { uint32_t name; uint8_t dir, sel, exe, link; uint64_t bytes; int64_t mtime; char sz[12], dt[9]; };   /* sz, dt: the columns, made at load */
struct panel {
	char path[FPATH];
	struct ent *e;
	int32_t n, cap, cur, top;
	char *pool;
	uint32_t pn, pcap;
	int sort;                       /* 0 name, 1 extension, 2 time, 3 size */
	char err[64];                   /* the folder not read: why */
	char free[64];                  /* "N MB free of M MB", made at load */
	struct ftp *ftp;                /* О70.3: path is "ftp://host/folder" of this server, 0: a folder here */
	char back[FPATH];               /* the folder before the server: where ".." of its root goes */
};
static struct panel pan[2];
static int act;                         /* the active panel */
static struct scr S;
static struct kd D;
static struct le cmdl;                  /* the command line */
static uint32_t tty_mode0;              /* the terminal's mode at the start (the commands run in it) */
static int quit;
static int hidden = 1;                  /* names with "." and FAT hidden / system shown (Ctrl+H); the sketch shows .Trash */
static struct { int on, side, cur, n, nf; uint32_t id[4]; } vol;   /* Alt+F1 / Alt+F2 (Ctrl+1 / 2): the volumes of a panel, nf last servers, "another" */
static mv_port_t *watch;                /* a medium changed: the panels read again */
enum { D_NONE, D_COPY, D_MOVE, D_MKDIR, D_TRASH, D_DELETE, D_ERR, D_PROG, D_TAKEN, D_VFIND, D_FTP, D_WAIT, D_ASK };
static int dk;                          /* the dialog open (О9.5) */
static struct dlg G;
#define WATCH_TYPE 0x6D01
static const char *cost_file;          /* MC_COST (the test): the last draw's time and bytes written there */
static struct { int on; int32_t fd; char path[FPATH]; char what[LE_MAX]; int exact; char far[FPATH]; } vv;   /* F3: the viewer (О9.6); far: a server's file, path is its copy */
static struct vw V;
static struct menu M;                   /* F9 (О9.6, o96-menu.png D1-D5); M.open -1: none */
static struct um U;                     /* F2 (D6) */
static int um_on;
static struct mcfg CF, CF0;             /* mc.cfg: now, as read */
static struct ftp FS[2];                /* О70.3: the servers of the panels (host: taken) */
static struct fj J;                     /* what goes over the network */
static struct { int stop, side; uint64_t t0, drawn, polled; const char *title; char what[FPATH + 64], where[FPATH]; } W;   /* its window: after 0.4 s */
#define SETTINGS "/disk/System/Settings"
#define MC_MENU SETTINGS "/mc.menu"
#define MC_CFG SETTINGS "/mc.cfg"

/* ---------------------------------------------------------------- the terminal */
static void out(void *c, const char *s, int n) { (void)c; while (n > 0) { int32_t k = mv_write(1, s, (uint32_t)n); if (k <= 0) return; s += k; n -= k; } }
static void outs(const char *s) { out(0, s, (int)strlen(s)); }
static void tty_set(uint32_t mode)
{
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	if (mv_tty_get(0, &t) < 0) return;
	t.mode = mode;
	t.fg_process = (uint32_t)getpid();
	mv_tty_set(0, &t);
}
static void tty_size(int *c, int *r)
{
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	*c = 80; *r = 25;
	if (mv_tty_get(0, &t) == 0 && t.cols && t.rows) { *c = t.cols; *r = t.rows; }
}
static void screen_on(void)             /* the panels' screen: raw keys, the alternate screen */
{
	tty_set(MV_TTY_SIGNALS);
	outs("\033[?1049h");
	sc_invalidate(&S);
}
static void screen_off(void)            /* the terminal's own screen back, the cursor on, its mode */
{
	outs("\033[0m\033[?1049l\033[?25h");
	tty_set(tty_mode0);
}

/* ---------------------------------------------------------------- the text of numbers, dates */
static void group(char *b, uint64_t v)  /* "1 048 576" */
{
	char t[32];
	int n = 0, k = 0;
	do { if (n && n % 3 == 0) t[k++] = ' '; t[k++] = (char)('0' + v % 10); v /= 10; n++; } while (v);
	while (k) *b++ = t[--k];
	*b = 0;
}
static void size_cell(char *b, uint64_t v)      /* 9 columns at most */
{
	if (v >= 1000000000ull) { group(b, (v + (1 << 20) - 1) >> 20); strcat(b, " M"); return; }
	group(b, v);
	if (strlen(b) > 9) { group(b, (v + 1023) >> 10); strcat(b, " K"); }
}
static void civil(int64_t t, int *d, int *m, int *y, int *hh, int *mm)
{
	uint32_t s = (uint32_t)t, days = s / 86400, r = s - days * 86400;
	uint32_t z = days + 719468, era = z / 146097, doe = z - era * 146097;   /* civil from days (H. Hinnant) */
	uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	uint32_t mp = (5 * doy + 2) / 153;
	*d = (int)(doy - (153 * mp + 2) / 5 + 1);
	*m = (int)(mp < 10 ? mp + 3 : mp - 9);
	*y = (int)(yoe + era * 400 + (*m <= 2));
	*hh = (int)(r / 3600); *mm = (int)(r / 60 % 60);
}
static char *two(char *b, int v) { b[0] = (char)('0' + v / 10 % 10); b[1] = (char)('0' + v % 10); return b + 2; }
static void date_cell(char *b, int64_t t)       /* "09.12.26" */
{
	int d, m, y, hh, mm;
	if (t <= 0 || t > 0xFFFFFFFFll) { b[0] = 0; return; }
	civil(t, &d, &m, &y, &hh, &mm);
	char *o = two(b, d); *o++ = '.'; o = two(o, m); *o++ = '.'; o = two(o, y % 100); *o = 0;
}
static void amount(char *b, size_t n, uint64_t v, int unit)   /* "12,3" in MB (unit 20) or GB (30) */
{
	uint64_t t = (v * 10 + (1ull << unit) / 2) >> unit;
	if (t % 10) snprintf(b, n, "%lu,%lu", (unsigned long)(t / 10), (unsigned long)(t % 10));
	else snprintf(b, n, "%lu", (unsigned long)(t / 10));
}
static void free_text(char *b, size_t n, const char *path)
{
	static const char *const mounts[] = { "/disk", "/sd2", "/ram" };
	b[0] = 0;
	for (uint32_t i = 0; i < 3; i++) {
		size_t l = strlen(mounts[i]);
		if (strncmp(path, mounts[i], l) || (path[l] && path[l] != '/')) continue;
		struct mv_volume v = { .size = sizeof v };
		if (mv_volume_info(i + 1, &v) < 0 || !v.total_bytes) return;
		char f[24], t[24];
		uint64_t fb = v.free_bytes, tb = v.total_bytes;
		const char *u = T(30, "MB");
		uint32_t sh = 20;
		if (tb >= (1ull << 30)) { u = T(31, "GB"); sh = 30; }
		amount(f, sizeof f, fb, (int)sh);
		amount(t, sizeof t, tb, (int)sh);
		snprintf(b, n, T(32, "%s %s free of %s %s"), f, u, t, u);
		return;
	}
}

/* ---------------------------------------------------------------- the panels' contents */
static uint32_t pool_add(struct panel *p, const char *s)
{
	uint32_t n = (uint32_t)strlen(s) + 1;
	if (p->pn + n > p->pcap) {
		uint32_t c = p->pcap ? p->pcap * 2 : 4096;
		while (c < p->pn + n) c *= 2;
		char *q = realloc(p->pool, c);
		if (!q) return 0xFFFFFFFFu;
		p->pool = q; p->pcap = c;
	}
	memcpy(p->pool + p->pn, s, n);
	p->pn += n;
	return p->pn - n;
}
static const char *nm(const struct panel *p, const struct ent *e) { return p->pool + e->name; }
static int is_root(const char *path) { const char *s = strchr(path + 1, '/'); return !s || !s[1]; }   /* "/disk" */
static const char *ext_of(const char *n) { const char *e = strrchr(n, '.'); return e && e != n ? e + 1 : ""; }
static int exe_of(const char *n) { const char *e = ext_of(n); return !strcasecmp(e, "mvx") || !strcasecmp(e, "lua") || !strcasecmp(e, "bas") || !strcasecmp(e, "sh"); }

/* О70.3: a panel's path on its server: "ftp://host/pub" - "/pub"; the text of a path: the server's root with its "/" */
static const char *far(const char *path) { const char *s = strchr(path + 6, '/'); return s ? s : "/"; }
static int is_far(const char *path) { return !strncmp(path, "ftp://", 6); }
static const char *shown(const struct panel *p)
{
	static char b[FPATH + 2];
	snprintf(b, sizeof b, "%s%s", p->path, p->ftp && !strchr(p->path + 6, '/') ? "/" : "");
	return b;
}
static const char *here(int k)          /* a folder on the disks for the commands: the panel's, else the other's */
{
	return !pan[k].ftp ? pan[k].path : !pan[!k].ftp ? pan[!k].path : "/disk";
}
static struct panel *SP;                /* the panel being sorted */
static int ent_cmp(const void *pa, const void *pb)
{
	const struct ent *a = pa, *b = pb;
	const char *x = nm(SP, a), *y = nm(SP, b);
	if (!strcmp(x, "..")) return -1;
	if (!strcmp(y, "..")) return 1;
	if (a->dir != b->dir) return a->dir ? -1 : 1;
	int r = 0;
	if (SP->sort == 1) r = name_cmp(ext_of(x), ext_of(y));
	else if (SP->sort == 2) r = a->mtime > b->mtime ? -1 : a->mtime < b->mtime;       /* the newest first */
	else if (SP->sort == 3 && !a->dir) r = a->bytes > b->bytes ? -1 : a->bytes < b->bytes;   /* the largest first */
	return r ? r : name_cmp(x, y);
}
static void sort_panel(struct panel *p)
{
	SP = p;
	qsort(p->e, (size_t)p->n, sizeof p->e[0], ent_cmp);
}
static int find(const struct panel *p, const char *name)
{
	for (int32_t i = 0; i < p->n; i++) if (!strcmp(nm(p, &p->e[i]), name)) return (int)i;
	return -1;
}
static int add_ent(struct panel *p, const char *name, int dir, int link, uint64_t bytes, int64_t mtime)  /* 0: no memory */
{
	if (p->n >= p->cap) {
		int32_t c = p->cap ? p->cap * 2 : 256;
		struct ent *q = realloc(p->e, (size_t)c * sizeof p->e[0]);
		if (!q) return 0;
		p->e = q; p->cap = c;
	}
	uint32_t at = pool_add(p, name);
	if (at == 0xFFFFFFFFu) return 0;
	struct ent *e = &p->e[p->n];
	*e = (struct ent){ at, (uint8_t)dir, 0, (uint8_t)(!dir && !p->ftp && exe_of(name)), (uint8_t)link, dir ? 0 : bytes, mtime, "", "" };
	if (dir) snprintf(e->sz, sizeof e->sz, "%s", T(5, "FOLDER")); else size_cell(e->sz, e->bytes);
	date_cell(e->dt, e->mtime);
	p->n++;
	return 1;
}
static int far_ent(void *c, const struct ftp_ent *e) { return (!hidden && e->name[0] == '.') ? 0 : !add_ent(c, e->name, e->dir, e->link, e->bytes, e->mtime); }
static int session(struct panel *p);
static const char *ftp_why(const struct ftp *f, int r);
static void wait_on(const char *title, const char *what);
static void wait_off(void);
static int32_t far_load(struct panel *p)        /* 0, FTP_* */
{
	char b[FPATH + 32];
	snprintf(b, sizeof b, T(221, "Reading %s"), shown(p));
	int in = dk == D_WAIT;
	if (!in) wait_on(T(210, "FTP server"), b);
	int r = session(p);
	if (!r) r = ftp_list(p->ftp, far(p->path), fj_now(), far_ent, p);
	if (!in) wait_off();
	if (r) snprintf(p->err, sizeof p->err, "%s", r == FTP_STOP ? T(228, "stopped") : r == FTP_DISK ? T(206, "not enough memory") : ftp_why(p->ftp, r));
	snprintf(p->free, sizeof p->free, T(219, "%s \xC2\xB7 the connection is not encrypted"), p->ftp->user);
	return r;
}
/* the folder read again; the cursor kept on its name (or on `on`), the selected kept by names */
static void load(struct panel *p, const char *on)
{
	char keep[FPATH] = "";
	if (!on && p->cur >= 0 && p->cur < p->n) { snprintf(keep, sizeof keep, "%s", nm(p, &p->e[p->cur])); on = keep; }
	char *old = 0;                          /* the selected names: "a\0b\0\0" */
	uint32_t on_n = 0;
	for (int32_t i = 0; i < p->n; i++) if (p->e[i].sel) on_n += (uint32_t)strlen(nm(p, &p->e[i])) + 1;
	if (on_n && (old = malloc(on_n + 1))) {
		char *o = old;
		for (int32_t i = 0; i < p->n; i++) if (p->e[i].sel) { strcpy(o, nm(p, &p->e[i])); o += strlen(o) + 1; }
		*o = 0;
	}
	p->n = 0; p->pn = 0; p->err[0] = 0;
	int32_t d = p->ftp ? 0 : mv_opendir(p->path);
	if (p->ftp || !is_root(p->path)) {      /* ".." of a server's root: off the server */
		if (d >= 0 && add_ent(p, "..", 1, 0, 0, 0)) snprintf(p->e[0].sz, sizeof p->e[0].sz, "%s", T(4, "UP"));
	}
	if (p->ftp) far_load(p);
	else if (d < 0) {
		snprintf(p->err, sizeof p->err, "%s", d == MV_ENOMEDIUM ? T(20, "No medium") : d == MV_ENOENT ? T(21, "No such folder") : T(22, "Cannot read the folder"));
	} else {
		struct mv_dirent de = { .size = sizeof de };
		while (mv_readdir(d, &de) == 0) {
			if (!strcmp(de.name, ".") || !strcmp(de.name, "..")) continue;
			if (!hidden && (de.name[0] == '.' || (de.attr & 6))) continue;
			if (!add_ent(p, de.name, (de.mode & MV_S_IFDIR) != 0, 0, de.bytes, de.mtime)) break;
		}
		mv_close(d);
	}
	if (!p->ftp) free_text(p->free, sizeof p->free, p->path);
	sort_panel(p);
	if (old) {
		for (char *o = old; *o; o += strlen(o) + 1) { int k = find(p, o); if (k >= 0) p->e[k].sel = 1; }
		free(old);
	}
	int k = on ? find(p, on) : -1;
	p->cur = k >= 0 ? k : p->cur < p->n ? p->cur : p->n - 1;
	if (p->cur < 0) p->cur = 0;
}
static void far_off(struct panel *p, int bye)    /* the panel leaves its server */
{
	if (!p->ftp) return;
	p->ftp->tick = 0;
	ftp_close(p->ftp, bye);
	memset(p->ftp->pass, 0, sizeof p->ftp->pass);
	p->ftp->host[0] = 0;
	p->ftp = 0;
}
static void load_here(int k) { if (!pan[k].ftp) load(&pan[k], 0); }      /* the disks changed: a server's panel did not */
static void go_dir(struct panel *p, const char *path, const char *on)
{
	if (p->ftp && !is_far(path)) far_off(p, 1);
	if (p->ftp) {                                   /* a folder it does not give: the panel stays where it was */
		char was[FPATH], why[64], last[256];
		const char *s;
		snprintf(was, sizeof was, "%s", p->path);
		snprintf(last, sizeof last, "%s", (s = strrchr(path, '/')) ? s + 1 : path);
		snprintf(p->path, sizeof p->path, "%s", path);
		for (int32_t i = 0; i < p->n; i++) p->e[i].sel = 0;
		p->cur = p->top = 0;
		load(p, on);
		if (p->err[0] && strcmp(was, path) && p->ftp->fd >= 0) {
			snprintf(why, sizeof why, "%s", p->err);
			snprintf(p->path, sizeof p->path, "%s", was);
			load(p, last);
			if (!p->err[0]) snprintf(p->err, sizeof p->err, "%s", why);
		}
		return;
	}
	snprintf(p->path, sizeof p->path, "%s", path);
	p->cur = 0; p->top = 0;
	for (int32_t i = 0; i < p->n; i++) p->e[i].sel = 0;
	p->n = 0;
	load(p, on);
	if (p->err[0] && strcmp(path, "/disk")) {          /* not there: to the disk, the reason kept */
		char why[64];
		snprintf(why, sizeof why, "%s", p->err);
		snprintf(p->path, sizeof p->path, "/disk");
		load(p, 0);
		snprintf(p->err, sizeof p->err, "%s", why);
	}
}
static void enter_dir(struct panel *p, const char *name)
{
	char to[FPATH], came[256] = "";
	if (!strcmp(name, "..")) {
		if (p->ftp && !strcmp(far(p->path), "/")) { snprintf(to, sizeof to, "%s", p->back); go_dir(p, to, 0); return; }
		char *s = strrchr(p->path, '/');
		if (!s || s == p->path) return;
		snprintf(came, sizeof came, "%s", s + 1);
		snprintf(to, sizeof to, "%.*s", (int)(s - p->path), p->path);
	} else if (!join(to, p->path, name)) return;
	go_dir(p, to, came[0] ? came : 0);
}

/* ---------------------------------------------------------------- drawing */
static void box(int x, int y, int w, int h, int fg, int bg)
{
	sc_fill(&S, x, y, 1, 1, 0x2554, fg, bg); sc_fill(&S, x + 1, y, w - 2, 1, 0x2550, fg, bg); sc_fill(&S, x + w - 1, y, 1, 1, 0x2557, fg, bg);
	sc_fill(&S, x, y + 1, 1, h - 2, 0x2551, fg, bg); sc_fill(&S, x + w - 1, y + 1, 1, h - 2, 0x2551, fg, bg);
	sc_fill(&S, x + 1, y + 1, w - 2, h - 2, ' ', C_TEXT, bg);
	sc_fill(&S, x, y + h - 1, 1, 1, 0x255A, fg, bg); sc_fill(&S, x + 1, y + h - 1, w - 2, 1, 0x2550, fg, bg); sc_fill(&S, x + w - 1, y + h - 1, 1, 1, 0x255D, fg, bg);
}
static void put_c(int x, int y, int w, const char *s, int fg, int bg, int attr)   /* centred in w */
{
	int n = sc_width(s);
	if (n > w) n = w;
	sc_put(&S, x + (w - n) / 2, y, s, n, fg, bg, attr);
}
static void put_r(int x, int y, int w, const char *s, int fg, int bg)              /* right in w */
{
	int n = sc_width(s);
	if (n > w) { sc_put(&S, x, y, s, w, fg, bg, 0); return; }
	sc_put(&S, x + w - n, y, s, n, fg, bg, 0);
}
static int body_rows(void) { return S.rows - 2 - 6; }
static void fit(struct panel *p)        /* the cursor in sight */
{
	int h = body_rows();
	if (h < 1) h = 1;
	if (p->cur < p->top) p->top = p->cur;
	if (p->cur >= p->top + h) p->top = p->cur - h + 1;
	if (p->top > p->n - h) p->top = p->n - h;
	if (p->top < 0) p->top = 0;
}
static void draw_panel(int k, int x, int w)
{
	struct panel *p = &pan[k];
	int h = S.rows - 2, on = k == act, nw = w - 2 - 1 - 9 - 1 - 8;
	if (nw < 4) nw = 4;
	int c1 = x + 1 + nw, c2 = c1 + 10;
	box(x, 0, w, h, C_FR, BG);
	char t[FPATH + 2];
	snprintf(t, sizeof t, " %.*s ", FPATH - 1, shown(p));
	int tw = sc_width(t);
	if (tw > w - 4) {                       /* the end of the path: its first characters skipped */
		const char *q = t;
		for (int k = tw - (w - 4); k > 0 && *q; k--) { q++; while (((uint8_t)*q & 0xC0) == 0x80) q++; }
		sc_put(&S, x + 2, 0, q, w - 4, on ? 0 : C_FR, on ? C_FR : BG, 1);
	}
	else sc_put(&S, x + (w - tw) / 2, 0, t, -1, on ? 0 : C_FR, on ? C_FR : BG, 1);
	put_c(x + 1, 1, nw, T(1, "Name"), C_HEAD, BG, SC_BOLD);
	put_c(c1 + 1, 1, 9, T(2, "Size"), C_HEAD, BG, SC_BOLD);
	put_c(c2 + 1, 1, 8, T(3, "Date"), C_HEAD, BG, SC_BOLD);
	int rows = body_rows();
	fit(p);
	for (int i = 0; i <= rows; i++) { sc_fill(&S, c1, 1 + i, 1, 1, 0x2502, C_FR, BG); sc_fill(&S, c2, 1 + i, 1, 1, 0x2502, C_FR, BG); }
	sc_fill(&S, x, h - 4, 1, 1, 0x255F, C_FR, BG); sc_fill(&S, x + 1, h - 4, w - 2, 1, 0x2500, C_FR, BG); sc_fill(&S, x + w - 1, h - 4, 1, 1, 0x2562, C_FR, BG);
	sc_fill(&S, c1, h - 4, 1, 1, 0x2534, C_FR, BG); sc_fill(&S, c2, h - 4, 1, 1, 0x2534, C_FR, BG);
	if (p->err[0]) put_c(x + 1, p->n > 1 ? h - 4 : 3, w - 2, p->err, 1, BG, SC_BOLD);
	for (int i = 0; i < rows && p->top + i < p->n; i++) {
		const struct ent *e = &p->e[p->top + i];
		const char *n = nm(p, e);
		int up = !strcmp(n, "..");
		int fg = e->sel ? C_SEL : e->dir ? C_DIR : e->exe ? C_EXE : C_TEXT, bg = BG, attr = e->dir && !up ? SC_BOLD : 0;
		if (on && p->top + i == p->cur) { bg = C_CBG; fg = e->sel ? C_SEL : C_CFG; }
		int y = 2 + i;
		sc_fill(&S, x + 1, y, nw, 1, ' ', fg, bg);
		sc_put(&S, x + 1, y, n, nw, fg, bg, attr);
		if (sc_width(n) > nw) sc_fill(&S, x + nw, y, 1, 1, 0x2192, C_FR == fg ? fg : 8, bg);   /* → cut */
		sc_fill(&S, c1 + 1, y, 9, 1, ' ', fg, bg);
		put_r(c1 + 1, y, 9, e->sz, fg, bg);
		sc_fill(&S, c2 + 1, y, 8, 1, ' ', fg, bg);
		put_r(c2 + 1, y, 8, e->dt, fg, bg);
		if (bg != BG) { sc_fill(&S, c1, y, 1, 1, 0x2502, C_CFG, bg); sc_fill(&S, c2, y, 1, 1, 0x2502, C_CFG, bg); }
	}
	/* the selected: their sum on the line; the file under the cursor; the free space */
	int ns = 0;
	uint64_t sum = 0;
	for (int32_t i = 0; i < p->n; i++) if (p->e[i].sel) { ns++; sum += p->e[i].bytes; }
	char b[FPATH + 64];
	if (ns) {
		char g[32];
		group(g, sum);
		snprintf(b, sizeof b, " %s %d: %s %s ", T(6, "Selected"), ns, g, P(7, (int32_t)(sum % 1000000000u), "byte", "bytes"));
		put_c(x + 1, h - 4, w - 2, b, C_SEL, BG, SC_BOLD);
	}
	if (p->cur >= 0 && p->cur < p->n) {
		const struct ent *e = &p->e[p->cur];
		const char *n = nm(p, e);
		if (!strcmp(n, "..")) snprintf(b, sizeof b, "..");
		else {
			char sz[32], dt[24] = "";
			if (e->dir) snprintf(sz, sizeof sz, "%s", T(10, "folder")); else group(sz, e->bytes);
			if (e->mtime > 0 && e->mtime <= 0xFFFFFFFFll) { int d, m, y, hh, mm; civil(e->mtime, &d, &m, &y, &hh, &mm); snprintf(dt, sizeof dt, "%02d.%02d.%02d %02d:%02d", d, m, y % 100, hh, mm); }
			snprintf(b, sizeof b, "%s  %s  %s", n, sz, dt);
		}
		sc_put(&S, x + 1, h - 3, b, w - 2, C_INFO, BG, 0);
	}
	put_c(x + 1, h - 2, w - 2, p->free, C_INFO, BG, 0);
}
static const struct mv_tstr KEYS[10] = { TS(40, "Help"), TS(41, "Menu"), TS(42, "View"), TS(43, "Edit"), TS(44, "Copy"),
	TS(45, "RenMov"), TS(46, "MkFold"), TS(47, "Delete"), TS(48, "PullDn"), TS(49, "Quit") };
static void keybar(const struct mv_tstr *K)
{
	int w = S.cols / 10, x = 0;
	for (int i = 0; i < 10; i++) {
		int ww = i < 9 ? w : S.cols - x;
		char n[4];
		snprintf(n, sizeof n, "%d", i + 1);
		int l = (int)strlen(n);
		sc_put(&S, x, S.rows - 1, n, -1, C_KNUM, BG, 0);
		sc_fill(&S, x + l, S.rows - 1, ww - l, 1, ' ', C_KFG, C_KBG);
		sc_put(&S, x + l, S.rows - 1, K[i].s ? TT(K[i]) : "", ww - l, C_KFG, C_KBG, 0);
		x += ww;
	}
}
static void draw_vol(void)              /* A7: "1  /disk  Disk  12,3 MB of 16" */
{
	int lw = S.cols / 2, pw = vol.side ? S.cols - lw : lw, w = S.cols - 2 < 40 ? S.cols - 2 : 40, y = 5, h = vol.n + 1 + vol.nf + 1 + 4;
	int x = (vol.side ? lw : 0) + (pw - w) / 2;      /* over its panel, on the screen */
	if (x + w > S.cols) x = S.cols - w;
	if (x < 0) x = 0;
	box(x, y, w, h, 0, 7);
	char ti[48];
	snprintf(ti, sizeof ti, " %s ", vol.side ? T(51, "Right panel") : T(50, "Left panel"));
	put_c(x + 1, y, w - 2, ti, 0, 7, SC_BOLD);
	for (int i = 0; i < vol.n; i++) {
		struct mv_volume v = { .size = sizeof v };
		char b[64], f[24], t[24], d[4] = { (char)('1' + i), 0 };
		int on = mv_volume_info(vol.id[i], &v) == 0, sel = i == vol.cur, fg = sel ? 15 : 0, bg = sel ? C_CBG : 7, a = sel ? SC_BOLD : 0;
		const char *name = vol.id[i] == 1 ? T(52, "Disk") : vol.id[i] == 3 ? T(53, "Memory") : "SD2";
		if (!on || !v.total_bytes) snprintf(b, sizeof b, "%s", T(20, "No medium"));
		else {
			int u = v.total_bytes >= (1ull << 30) ? 30 : 20;
			amount(f, sizeof f, v.free_bytes, u);
			amount(t, sizeof t, v.total_bytes, u);
			snprintf(b, sizeof b, T(54, "%s %s of %s"), f, u == 30 ? T(31, "GB") : T(30, "MB"), t);
		}
		int r = y + 1 + i;                      /* columns: the digit, the mount, the name, the space */
		sc_fill(&S, x + 1, r, w - 2, 1, ' ', fg, bg);
		sc_put(&S, x + 2, r, d, -1, fg, bg, a);
		sc_put(&S, x + 5, r, on ? v.mount : "?", 6, fg, bg, a);
		sc_put(&S, x + 12, r, name, 8, fg, bg, a);
		sc_put(&S, x + 21, r, b, w - 22, fg, bg, a);
	}
	int r = y + 1 + vol.n;                  /* О70.3: the last servers, another one */
	sc_fill(&S, x, r, 1, 1, 0x255F, 0, 7); sc_fill(&S, x + 1, r, w - 2, 1, 0x2500, 0, 7); sc_fill(&S, x + w - 1, r, 1, 1, 0x2562, 0, 7);
	for (int i = 0; i <= vol.nf; i++) {
		char b[FPATH], d[4] = { (char)('1' + vol.n + i), 0 };
		int sel = vol.n + i == vol.cur, fg = sel ? 15 : 0, bg = sel ? C_CBG : 7, a = sel ? SC_BOLD : 0;
		const struct mcftp *f = &CF.ftp[i < vol.nf ? i : 0];
		if (i == vol.nf) snprintf(b, sizeof b, "%s", T(211, "Another FTP server\xE2\x80\xA6"));
		else snprintf(b, sizeof b, f->user[0] ? "%s%s%s  (%s)" : "%s%s%s", f->host, f->port[0] ? ":" : "", f->port, f->user);
		sc_fill(&S, x + 1, ++r, w - 2, 1, ' ', fg, bg);
		sc_put(&S, x + 2, r, d, -1, fg, bg, a);
		sc_put(&S, x + 5, r, b, w - 6, fg, bg, a);
	}
	put_c(x + 1, y + h - 2, w - 2, vol.side ? T(56, "Alt+F2, without Alt: Ctrl+2") : T(55, "Alt+F1, without Alt: Ctrl+1"), 8, 7, 0);
}
static void draw_view(void)             /* A8: the file, its encoding, the line / lines, the percent; the text; the keys */
{
	static const struct mv_tstr VK[10] = { TS(130, "Help"), TS(131, "Wrap"), TS(132, "Quit"), TS(133, "Hex"), { 0, 0 },
		TS(135, "Edit"), TS(136, "Find"), TS(137, "Codes"), { 0, 0 }, TS(139, "Quit") };
	char r[96], ln[40];
	uint64_t b = vw_bottom(&V);
	int pc = V.size ? (int)(b * 100 / V.size) : 100;
	if (V.hex) snprintf(r, sizeof r, "%s   %08llX / %08llX   %d %% ", vw_enc_name(V.enc), (unsigned long long)V.top, (unsigned long long)V.size, pc);
	else {
		if (V.line < 0) snprintf(ln, sizeof ln, "%s ?", T(142, "line"));
		else if (V.lines < 0) snprintf(ln, sizeof ln, "%s %lld", T(142, "line"), (long long)V.line);
		else snprintf(ln, sizeof ln, "%s %lld / %lld", T(142, "line"), (long long)V.line, (long long)V.lines);
		snprintf(r, sizeof r, "%s   %s   %d %% ", vw_enc_name(V.enc), ln, pc);
	}
	int rw = sc_width(r);
	sc_fill(&S, 0, 0, S.cols, 1, ' ', C_KFG, C_KBG);
	const char *q = vv.far[0] ? vv.far : vv.path;
	int pw = sc_width(q), room = S.cols - rw - 3, x = 1;
	if (pw > room && room > 4) {
		sc_put(&S, x++, 0, "\xE2\x80\xA6", 1, C_KFG, C_KBG, SC_BOLD);
		while (pw > room - 1) { q++; while (((uint8_t)*q & 0xC0) == 0x80) q++; pw--; }
	}
	sc_put(&S, x, 0, q, room > 0 ? room : 0, C_KFG, C_KBG, SC_BOLD);
	sc_put(&S, S.cols - rw, 0, r, -1, C_KFG, C_KBG, 0);
	vw_draw(&S, &V, 1, C_TEXT, BG, 15, C_CBG, C_INFO);
	keybar(VK);                             /* the keys switch (F2, F4, F8): as the sketch, one name each */
	sc_cursor(&S, 0, 0, 0);
	if (dk) dlg_draw(&S, &G);
	sc_flush(&S);
}
static void draw(void)
{
	if (vv.on) { draw_view(); return; }
	sc_clear(&S, C_TEXT, BG);
	int lw = S.cols / 2;
	draw_panel(0, 0, lw);
	draw_panel(1, lw, S.cols - lw);
	char pr[FPATH + 4];
	snprintf(pr, sizeof pr, "%s> ", here(act));
	const char *q = pr;
	int pw = sc_width(pr);
	while (pw > S.cols / 2 && *q) { q++; while (((uint8_t)*q & 0xC0) == 0x80) q++; pw--; }
	sc_put(&S, 0, S.rows - 2, q, -1, C_PROMPT, BG, SC_BOLD);
	int cx = le_draw(&S, pw, S.rows - 2, S.cols - pw, &cmdl, C_TEXT, BG);
	keybar(KEYS);
	sc_cursor(&S, cx, S.rows - 2, 1);
	if (vol.on) { draw_vol(); sc_cursor(&S, 0, 0, 0); }
	if (um_on) um_draw(&S, &U, T(181, "User menu"), T(188, "A letter: at once; Enter; F4: edit the menu"));
	menu_draw(&S, &M);
	if (dk) dlg_draw(&S, &G);
	sc_flush(&S);
}
static void draw_cost(void)             /* MC_COST: the time of a draw and the bytes it sent, into that file */
{
	uint64_t t0 = mv_time_us();
	uint32_t b0 = S.sent;
	draw();
	if (!cost_file) return;
	char b[64];
	int n = snprintf(b, sizeof b, "%lu %lu\n", (unsigned long)(mv_time_us() - t0), (unsigned long)(S.sent - b0));
	int32_t f = mv_open(cost_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
}

/* ---------------------------------------------------------------- running */
static void run_argv(const char *const *argv, const char *dir, const char *echo)
{
	screen_off();
	if (echo) { outs(dir); outs("> "); outs(echo); outs("\n"); }
	struct mv_exec x = { sizeof x, argv[0], argv, 0, dir, { 0, 1, 2 }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	if (t < 0) {
		char b[300];
		snprintf(b, sizeof b, "%s: %s\n", argv[0], t == MV_ENOENT ? T(23, "not found") : t == MV_ENOMEM ? T(206, "not enough memory")
		         : t == MV_ELIBBAD ? T(207, "a library it needs is missing") : t == MV_ENOEXEC ? T(208, "not a program, or a damaged one")
		         : T(24, "cannot run"));   /* О15.3 */
		outs(b);
	} else {
		for (;;) {
			int32_t code = 0;
			if (mv_proc_wait(t, &code, 0) == t) break;
			uint32_t s = mv_wait(MV_SIG_BREAK | MV_SIG_WINCH | MV_SIG_CHILD, 50000);
			if (s & MV_SIG_BREAK) mv_signal(t, MV_SIG_BREAK);
			if (s & MV_SIG_WINCH) mv_signal(t, MV_SIG_WINCH);
		}
	}
	mv_wait(MV_SIG_BREAK, 0);
	int c, r;
	tty_size(&c, &r);
	sc_resize(&S, c, r);
	screen_on();
	load_here(0);
	load_here(1);
}
static void run_line(void)
{
	char line[256];
	snprintf(line, sizeof line, "%s", cmdl.s);
	le_set(&cmdl, "", 0);
	char *s = line;
	while (*s == ' ') s++;
	if (!*s) return;
	if (!strncmp(s, "cd", 2) && (s[2] == ' ' || !s[2])) {   /* here: the panel goes */
		char *a = s + 2, to[FPATH];
		while (*a == ' ') a++;
		size_t l = strlen(a);
		while (l && a[l - 1] == ' ') a[--l] = 0;
		if (!*a) snprintf(to, sizeof to, "/disk");
		else if (*a == '/' && pan[act].ftp) snprintf(to, sizeof to, "%.*s%s", (int)strcspn(pan[act].path + 6, "/") + 6, pan[act].path, a[1] ? a : "");
		else if (*a == '/') snprintf(to, sizeof to, "%s", a);
		else if (!strcmp(a, "..")) { enter_dir(&pan[act], ".."); return; }
		else if (!join(to, pan[act].path, a)) return;
		go_dir(&pan[act], to, 0);
		return;
	}
	const char *argv[] = { "sh", "-c", s, 0 };
	argv[0] = SH;
	run_argv(argv, here(act), s);
}
static void err_show(const char *what, const char *name, int32_t r, const char *more);
static void view_ent(void);
static int far_no(const char *what)     /* not with a server's file: said */
{
	struct panel *p = &pan[act];
	if (!p->ftp) return 0;
	char b[FPATH + 64];
	dlg_init(&G, T(94, "Error"), 46);
	snprintf(b, sizeof b, "%s \xC2\xAB%s\xC2\xBB:", what, p->cur >= 0 && p->cur < p->n ? nm(p, &p->e[p->cur]) : "");
	dlg_text(&G, b, 0, 0);
	dlg_text(&G, T(229, "copy it to a disk first"), 1, SC_BOLD);
	dlg_buttons(&G, "OK", 0, 0, 0);
	dk = D_ERR;
	return 1;
}
static void open_ent(void)
{
	struct panel *p = &pan[act];
	if (p->cur < 0 || p->cur >= p->n) return;
	const struct ent *e = &p->e[p->cur];
	const char *n = nm(p, e);
	if (e->dir) { enter_dir(p, n); return; }
	if (p->ftp) {                           /* a file: looked at; a link may be a folder */
		if (e->link) {
			char was[FPATH];
			snprintf(was, sizeof was, "%s", p->path);
			enter_dir(p, n);
			if (strcmp(was, p->path)) return;
			p->err[0] = 0;
		}
		view_ent();
		return;
	}
	char path[FPATH];
	if (!join(path, p->path, n)) return;
	const char *x = ext_of(n);
	if (!strcasecmp(x, "mvx")) { const char *a[] = { path, 0 }; run_argv(a, p->path, n); return; }
	if (!strcasecmp(x, "lua")) { const char *a[] = { LUA, path, 0 }; run_argv(a, p->path, n); return; }
	if (!strcasecmp(x, "bas")) { const char *a[] = { BASIC, path, 0 }; run_argv(a, p->path, n); return; }
	if (!strcasecmp(x, "sh")) { const char *a[] = { SH, path, 0 }; run_argv(a, p->path, n); return; }
	int k = prog_default(x);                /* another file: its program, detached (a window) */
	if (k < 0) return;
	const char *a[] = { prog_at(k)->path, path, 0 };
	struct mv_exec ex = { sizeof ex, a[0], a, 0, p->path, { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	int32_t r = mv_exec(&ex);
	if (r < 0) err_show(T(209, "Cannot start"), prog_at(k)->name, r, 0);   /* О15.3: it was silent */
}
static void edit_ent(void)              /* F4: the console editor (О9.6) on the terminal's main screen */
{
	struct panel *p = &pan[act];
	if (p->cur < 0 || p->cur >= p->n || p->e[p->cur].dir) return;
	if (far_no(T(154, "Not opened"))) return;
	char path[FPATH];
	if (!join(path, p->path, nm(p, &p->e[p->cur]))) return;
	const char *a[] = { EDIT, path, 0 };
	run_argv(a, p->path, 0);
}
static void panels_away(void)           /* Ctrl+O: the terminal as it is until a key */
{
	outs("\033[0m\033[?1049l\033[?25h");
	uint8_t b[16];
	for (;;) {
		struct mv_pollfd q = { 0, MV_POLL_IN, 0 };
		if (mv_poll(&q, 1, 200000) == 1 && mv_read(0, b, sizeof b) > 0) break;
		if (mv_wait(MV_SIG_BREAK, 0)) break;
	}
	kd_init(&D);
	outs("\033[?1049h");
	sc_invalidate(&S);
}

/* ---------------------------------------------------------------- the operations (О9.5; o9-mc.png A4-A6, o95-ops.png C1-C6)
 * F5 / F6 copy / move the selected (or the one under the cursor) by copy.c in steps between the keys (a move on one
 * volume: renamed); F6 of one with a name without "/": renamed here; F7 a folder; F8 to the Trash (in a trash or on
 * /ram: for good, asked), Shift+F8 for good. As Files does (apps/files/files.c, slices 3-4). */
static struct {
	char dir[FPATH];                /* the source panel's folder */
	char *pool;                     /* the names, "a\0b\0" */
	const char **v;
	int32_t n, nf, nd;              /* items, files, folders among them */
	uint64_t bytes;                 /* the files' */
	int side, move;
	uint64_t t0, drawn;
	char what[48];                  /* the error's verb */
} O;
static void op_free(void) { free(O.pool); free(O.v); O.pool = 0; O.v = 0; O.n = 0; }
static int op_take(void)                /* the selected, else the one under the cursor (not ".."): their count */
{
	struct panel *p = &pan[act];
	op_free();
	O.nf = O.nd = 0; O.bytes = 0;
	int any = 0;
	uint32_t l = 0;
	for (int32_t i = 0; i < p->n; i++) if (p->e[i].sel) any = 1;
	for (int pass = 0; pass < 2; pass++) {
		int32_t k = 0;
		uint32_t at = 0;
		for (int32_t i = 0; i < p->n; i++) {
			const struct ent *e = &p->e[i];
			const char *n = nm(p, e);
			if (any ? !e->sel : i != p->cur) continue;
			if (!strcmp(n, "..")) continue;
			if (!pass) { l += (uint32_t)strlen(n) + 1; k++; continue; }
			strcpy(O.pool + at, n);
			O.v[k++] = O.pool + at;
			at += (uint32_t)strlen(n) + 1;
			if (e->dir) O.nd++; else { O.nf++; O.bytes += e->bytes; }
		}
		if (!pass) {
			if (!k || !(O.pool = malloc(l)) || !(O.v = malloc(sizeof *O.v * (size_t)k))) { op_free(); return 0; }
			O.n = k;
		}
	}
	snprintf(O.dir, sizeof O.dir, "%s", p->path);
	O.side = act;
	return (int)O.n;
}
static void bytes_text(char *b, size_t n, uint64_t v)   /* "4 714 байт" */
{
	char g[32];
	group(g, v);
	snprintf(b, n, "%s %s", g, P(7, (int32_t)(v % 1000000000u), "byte", "bytes"));
}
static void items_text(char *b, size_t n)       /* "2 файла (4 640 байт) и 1 папку" */
{
	char f[96] = "", d[48] = "", by[40];
	if (O.nf) { bytes_text(by, sizeof by, O.bytes); snprintf(f, sizeof f, "%ld %s (%s)", (long)O.nf, P(123, O.nf, "file", "files"), by); }
	if (O.nd) snprintf(d, sizeof d, "%ld %s", (long)O.nd, P(126, O.nd, "folder", "folders"));
	snprintf(b, n, "%s%s%s", f, O.nf && O.nd ? T(66, " and ") : "", d);
}
static void err_show(const char *what, const char *name, int32_t r, const char *more)
{
	const char *why = r == MV_ENOSPC ? T(100, "no room") : r == MV_EACCES || r == MV_EPERM ? T(101, "no access")
	                : r == MV_ENOMEDIUM ? T(102, "the card is out") : r == MV_ENOTEMPTY ? T(103, "the folder is not empty")
	                : r == MV_ENOENT ? T(104, "no such file or folder") : r == MV_EEXIST ? T(105, "the name is taken")
	                : r == CP_EINTO ? T(106, "into itself") : r == MV_EINVAL ? T(107, "not a name")
	                : r == MV_ENOMEM ? T(206, "not enough memory") : r == MV_ELIBBAD ? T(207, "a library it needs is missing")
	                : r == MV_ENOEXEC ? T(208, "not a program, or a damaged one") : T(108, "an error");
	char b[FPATH + 64];
	dlg_init(&G, T(94, "Error"), 46);
	snprintf(b, sizeof b, "%s «%s»:", what, name);
	dlg_text(&G, b, 0, 0);
	dlg_text(&G, why, 1, SC_BOLD);
	if (more) dlg_text(&G, more, 8, 0);
	dlg_buttons(&G, "OK", 0, 0, 0);
	dk = D_ERR;
}
/* ---------------------------------------------------------------- О70.3: a server's words, the wait, the connection */
static const char *ftp_why(const struct ftp *f, int r)
{
	switch (r) {
	case FTP_NOHOST: return f->err == EAI_AGAIN ? T(227, "no network") : T(223, "no such server");
	case FTP_NOLINK: return T(224, "the server does not answer");
	case FTP_LOST: return T(225, "the connection is lost");
	case FTP_LOGIN: return T(226, "the name or the password is wrong");
	case FTP_BAD: return T(107, "not a name");
	}
	return strlen(f->last) > 4 ? f->last + 4 : T(108, "an error");  /* its own words */
}
static void far_err(const char *what, const char *name, const struct ftp *f, int r)
{
	if (r == FTP_STOP) return;
	if (r == FTP_DISK) { err_show(what, name, f->err, 0); return; }
	char b[FPATH + 64], w[160];
	snprintf(w, sizeof w, "%s", ftp_why(f, r));
	dlg_init(&G, T(94, "Error"), 46);
	snprintf(b, sizeof b, "%s «%s»:", what, name);
	dlg_text(&G, b, 0, 0);
	dlg_text(&G, w, 1, SC_BOLD);
	dlg_buttons(&G, "OK", 0, 0, 0);
	dk = D_ERR;
}
static void wait_dlg(void)              /* A5's look: the file, where to, the bar; before it: what is waited for */
{
	char b[FPATH + 64], d[40], t[40];
	if (!J.name || J.looking) {
		dlg_init(&G, W.title, 46);
		dlg_text(&G, W.what, 0, 0);
		if (J.looking) { snprintf(b, sizeof b, T(222, "Files: %ld"), (long)J.files); dlg_text(&G, b, 8, 0); }
	} else {
		dlg_init(&G, W.title, 56);
		dlg_text(&G, J.name, 0, 0);
		if (W.where[0]) { snprintf(b, sizeof b, "→ %s", W.where); dlg_text(&G, b, 0, 0); }
		dlg_bar(&G);
		uint64_t done = J.done < J.bytes ? J.done : J.bytes;
		G.bar = J.bytes ? (int)(done * 1000 / J.bytes) : J.files ? (int)((J.at > 0 ? J.at - 1 : 0) * 1000 / J.files) : 0;
		if (J.bytes) {
			group(d, done); bytes_text(t, sizeof t, J.bytes);
			snprintf(b, sizeof b, T(77, "File %ld of %ld · %s of %s · %d %%"), (long)(J.at ? J.at : 1), (long)J.files, d, t, G.bar / 10);
		} else snprintf(b, sizeof b, "%ld / %ld", (long)J.at, (long)J.files);
		dlg_text(&G, b, 0, 0);
	}
	dlg_buttons(&G, T(78, "Stop"), 0, 0, 0);
	dk = D_WAIT;
}
static uint32_t kq[64];                 /* the keys not looked at yet: read before the one that began the work, or typed before its window is there */
static int nkq;
static void key_in(void *c, uint32_t k) { (void)c; if (nkq < 64) kq[nkq++] = k; }
static int asked;                       /* the question of a dialog in the middle of the work: its answer */
static void wait_key(void *c, uint32_t k)
{
	(void)c;
	if (dk == D_ASK) { if (asked == DLG_GOING) asked = dlg_key(&G, k); }
	else if (dk == D_WAIT) { if (dlg_key(&G, k) != DLG_GOING) W.stop = 1; }
	else if ((k & ~K_MODS) == K_ESC) { W.stop = 1; nkq = 0; }       /* the window not there yet */
	else key_in(0, k);
}
static void wait_keys(int32_t us)       /* the terminal's input, its size: while the main loop does not turn */
{
	static uint64_t esc_at;
	struct mv_pollfd q = { 0, MV_POLL_IN, 0 };
	int32_t n = mv_poll(&q, 1, us);
	if (mv_wait(MV_SIG_WINCH | MV_SIG_BREAK, 0) & MV_SIG_WINCH) { int c, r; tty_size(&c, &r); sc_resize(&S, c, r); W.drawn = 0; }
	if (n == 1) {
		uint8_t b[64];
		int32_t k = mv_read(0, b, sizeof b);
		if (k <= 0) { W.stop = quit = 1; return; }
		for (int32_t i = 0; i < k; i++) kd_feed(&D, b[i], wait_key, 0);
		esc_at = kd_pending(&D) ? (esc_at ? esc_at : mv_time_us()) : 0;
	} else if (kd_pending(&D) && mv_time_us() - esc_at >= 50000) { kd_timeout(&D, wait_key, 0); esc_at = 0; }
}
static int tick(void *c)
{
	(void)c;
	uint64_t now = mv_time_us();
	if (now - W.polled < 50000) return W.stop;
	W.polled = now;
	wait_keys(0);
	if (now - W.t0 > 400000 && now - W.drawn > 250000) { wait_dlg(); draw(); W.drawn = now; }
	return W.stop;
}
static void wait_on(const char *title, const char *what)
{
	W.stop = 0;
	W.t0 = mv_time_us();
	W.drawn = W.polled = 0;
	W.title = title;
	W.where[0] = 0;
	snprintf(W.what, sizeof W.what, "%s", what);
	J.name = 0;
	J.looking = 0;
	J.files = J.at = 0;
	J.bytes = J.done = 0;
	dk = D_WAIT;
	dlg_init(&G, title, 46);
	dlg_buttons(&G, T(78, "Stop"), 0, 0, 0);
	dk = D_NONE;
}
static void wait_off(void) { if (dk == D_WAIT) dk = D_NONE; W.where[0] = 0; }
static int log_on(struct ftp *f)        /* connected, in; 0 or FTP_* */
{
	f->tick = tick;
	int r = ftp_open(f);
	if (!r) r = ftp_login(f, f->user, f->pass);
	if (r == 1) r = FTP_LOGIN;
	if (!r) r = ftp_ask(f);
	if (r && f->fd >= 0) { f->tick = 0; ftp_close(f, 0); }
	return r;
}
static int session(struct panel *p)     /* the server may have closed an idle connection: connected again, once */
{
	struct ftp *f = p->ftp;
	if (f->fd >= 0) {
		int c = ftp_cmd(f, "NOOP", 0);
		if (c == FTP_STOP) return c;
		if (c >= 200 && c < 300) return 0;
		if (c > 0 && c != 421) return 0;
		f->tick = 0;
		ftp_close(f, 0);
	}
	return log_on(f);
}
static void ftp_dlg(int side, const struct mcftp *f, int remember)     /* o70-mcftp.png B */
{
	vol.side = side;
	dlg_init(&G, T(210, "FTP server"), 52);
	int lw = 0;
	const char *l[5] = { T(212, "Address:"), T(213, "Port:"), T(214, "Name:"), T(215, "Password:"), T(216, "Folder:") };
	for (int i = 0; i < 5; i++) if (sc_width(l[i]) + 2 > lw) lw = sc_width(l[i]) + 2;
	dlg_field(&G, l[0], lw, f ? f->host : "", 0);
	dlg_field(&G, l[1], lw, f && f->port[0] ? f->port : "21", 0);
	dlg_field(&G, l[2], lw, f ? f->user : "", 0);
	dlg_field(&G, l[3], lw, f ? f->pass : "", 1);
	dlg_field(&G, l[4], lw, f && f->dir[0] ? f->dir : "/", 0);
	dlg_text(&G, "", 0, 0);
	dlg_check(&G, T(217, "remember the password (as plain text)"), remember);
	dlg_buttons(&G, T(218, "Connect"), T(76, "Cancel"), 0, 0);
	if (f && f->host[0]) G.focus = 3;               /* a known server, its password not kept */
	dk = D_FTP;
}
static void ftp_go(const struct mcftp *g, int keep)     /* the panel vol.side onto the server g */
{
	struct panel *p = &pan[vol.side];
	struct mcftp t = *g;
	char b[FPATH];
	if (!strcmp(t.port, "21")) t.port[0] = 0;
	struct ftp *f = &FS[pan[!vol.side].ftp == &FS[0]];       /* not the other panel's */
	static struct ftp n;                            /* the one before stays until this one is in */
	ftp_init(&n);
	snprintf(n.host, sizeof n.host, "%s", t.host);
	snprintf(n.port, sizeof n.port, "%s", t.port);
	snprintf(n.user, sizeof n.user, "%s", t.user[0] ? t.user : "anonymous");
	snprintf(n.pass, sizeof n.pass, "%s", t.user[0] ? t.pass : "malvina@");
	snprintf(b, sizeof b, T(220, "Connecting to %s"), t.host);
	wait_on(T(210, "FTP server"), b);
	int r = log_on(&n);
	wait_off();
	if (r) { far_err(T(230, "Not connected to"), t.host, &n, r); memset(&n, 0, sizeof n); return; }
	if (p->ftp) far_off(p, 1);
	else snprintf(p->back, sizeof p->back, "%s", p->path);
	*f = n;
	memset(&n, 0, sizeof n);
	p->ftp = f;
	act = vol.side;
	if (!keep) t.pass[0] = 0;
	cfg_ftp_first(&CF, &t);
	size_t l = strlen(t.dir);
	while (l && t.dir[l - 1] == '/') t.dir[--l] = 0;
	snprintf(p->path, sizeof p->path, "ftp://%s%s%s", t.host, t.port[0] ? ":" : "", t.port);
	for (int32_t i = 0; i < p->n; i++) p->e[i].sel = 0;
	p->n = p->cur = p->top = 0;
	if (t.dir[0]) {
		snprintf(b, sizeof b, "%s%s%s", p->path, t.dir[0] == '/' ? "" : "/", t.dir);
		go_dir(p, b, 0);
	} else load(p, 0);
}
static void ftp_typed(void)             /* the dialog's Connect */
{
	struct mcftp t;
	memset(&t, 0, sizeof t);
	const char *h = G.in.s;
	if (is_far(h)) h += 6;
	size_t n = strcspn(h, "/ ");
	int keep = G.check, ok = n > 0 && n < sizeof t.host;
	if (ok) memcpy(t.host, h, n);
	ok = ok && (size_t)snprintf(t.port, sizeof t.port, "%s", dlg_in(&G, 1)->s) < sizeof t.port && (size_t)snprintf(t.user, sizeof t.user, "%s", dlg_in(&G, 2)->s) < sizeof t.user
	     && (size_t)snprintf(t.pass, sizeof t.pass, "%s", dlg_in(&G, 3)->s) < sizeof t.pass && (size_t)snprintf(t.dir, sizeof t.dir, "%s", dlg_in(&G, 4)->s) < sizeof t.dir;
	memset(dlg_in(&G, 3)->s, 0, LE_MAX);
	dk = D_NONE;
	if (!ok) { if (h[0]) err_show(T(230, "Not connected to"), h, MV_EINVAL, 0); return; }
	ftp_go(&t, keep);
}
static struct fj_item *far_items(struct panel *p, int32_t *n)   /* O's names with what the panel knows of them */
{
	struct fj_item *v = malloc(sizeof *v * (size_t)O.n);
	*n = 0;
	for (int32_t i = 0; v && i < O.n; i++) {
		int k = find(p, O.v[i]);
		if (k >= 0) v[(*n)++] = (struct fj_item){ O.v[i], p->e[k].dir, p->e[k].link, p->e[k].bytes, p->e[k].mtime };
	}
	return v;
}
static void stat_line(char *b, size_t n, const char *label, uint64_t bytes, int dir, int64_t mtime);
static int far_taken(struct fj *j, const char *dir, const char *name, uint64_t there, int64_t tt, uint64_t bytes, int64_t mtime)  /* C2's question */
{
	char b[FPATH + 64];
	uint64_t t0 = mv_time_us();
	dlg_init(&G, T(71, "Copying"), 56);
	snprintf(b, sizeof b, T(79, "%s has already"), dir);
	dlg_text(&G, b, 0, 0);
	dlg_text(&G, name, 0, SC_BOLD);
	stat_line(b, sizeof b, T(80, "there:"), there, 0, tt);
	dlg_text(&G, b, 8, 0);
	stat_line(b, sizeof b, T(81, "new:"), bytes, 0, mtime);
	dlg_text(&G, b, 8, 0);
	if (j->at < j->files) dlg_check(&G, T(82, "the same for the others"), 0);
	dlg_buttons(&G, T(83, "Replace"), T(84, "Skip"), T(78, "Stop"), 0);
	dk = D_ASK;
	asked = DLG_GOING;
	W.stop = 0;
	while (asked == DLG_GOING && !quit) { draw(); wait_keys(100000); }
	int a = quit || asked == DLG_CANCEL || asked == 2 ? CP_STOP : (asked == 0 ? CP_REPLACE : CP_SKIP) + (G.check ? 16 : 0);
	dk = D_NONE;
	W.t0 += mv_time_us() - t0;
	W.drawn = 0;
	return a;
}
/* F5 between the panels, one of them a server's: O's items; to: a folder here, or a path there */
static void far_copy(const char *to, int up)
{
	struct panel *src = &pan[O.side], *q = up ? &pan[!O.side] : src;
	char title[64], what[FPATH + 64];
	snprintf(title, sizeof title, "%s", T(71, "Copying"));
	snprintf(what, sizeof what, "%s", O.n == 1 ? O.v[0] : shown(src));
	int32_t n;
	struct fj_item *v = far_items(src, &n);
	J.f = q->ftp;
	J.taken = far_taken;
	wait_on(title, what);
	snprintf(W.where, sizeof W.where, "%s", to);
	int r = v ? session(q) : FTP_DISK;
	if (!v) q->ftp->err = MV_ENOMEM;
	if (!r) r = up ? fj_up(&J, O.dir, v, n, far(to)) : fj_down(&J, far(O.dir), v, n, to);
	free(v);
	wait_off();
	if (!r) for (int32_t k = 0; k < src->n; k++) src->e[k].sel = 0;
	for (int i = 0; i < 2; i++) if (up ? &pan[i] == q : !pan[i].ftp) load(&pan[i], r ? 0 : O.v[0]);
	if (r) far_err(T(95, "Not copied"), J.failed[0] ? J.failed : O.v[0], q->ftp, r);
	op_free();
}
static int far_do(struct panel *p, const char *a, const char *aarg, const char *b, const char *barg)    /* one or two commands: 0, FTP_* */
{
	int r = session(p);
	if (!r) { int c = ftp_cmd(p->ftp, a, aarg); r = c < 0 ? c : c >= 400 ? FTP_NO : 0; }
	if (!r && b) { int c = ftp_cmd(p->ftp, b, barg); r = c < 0 ? c : c >= 400 ? FTP_NO : 0; }
	return r;
}
static void far_rename(const char *t)   /* F6 of one on a server: a new name there */
{
	struct panel *p = &pan[O.side];
	char from[FPATH], to[FPATH], name[256];
	snprintf(name, sizeof name, "%s", t);
	dk = D_NONE;
	if (strchr(name, '/') || !strcmp(name, "..") || !join(from, p->path, O.v[0]) || !join(to, p->path, name)) { err_show(T(233, "Not renamed"), O.v[0], MV_EINVAL, 0); op_free(); return; }
	wait_on(T(72, "Moving"), O.v[0]);
	int r = far_do(p, "RNFR", far(from), "RNTO", far(to));
	wait_off();
	load(p, r ? 0 : name);
	if (r) far_err(T(233, "Not renamed"), O.v[0], p->ftp, r);
	op_free();
}

static void op_copy(int move)           /* F5 / F6: the dialog (A4, C1, C3) */
{
	if (!op_take()) return;
	O.move = move;
	char b[FPATH + 96], it[160], to[FPATH + 1];
	if (O.n == 1) snprintf(b, sizeof b, move ? T(68, "Move «%s» to a folder or a new name:") : T(67, "Copy «%s» to:"), O.v[0]);
	else { items_text(it, sizeof it); snprintf(b, sizeof b, move ? T(70, "Move %s to:") : T(69, "Copy %s to:"), it); }
	dlg_init(&G, move ? T(72, "Moving") : T(71, "Copying"), 56);
	dlg_text(&G, b, 0, 0);
	int name = move && O.n == 1 && (pan[act].ftp || pan[!act].ftp);         /* О70.3: with a server F6 is a new name */
	if (name) snprintf(to, sizeof to, "%s", O.v[0]);
	else snprintf(to, sizeof to, "%s/", pan[!act].path);
	dlg_input(&G, to, name);
	if (name) dlg_text(&G, T(232, "between a disk and a server: F5, then F8"), 8, 0);
	else if (move && O.n == 1) dlg_text(&G, T(73, "a name without «/»: renamed here"), 8, 0);
	dlg_buttons(&G, move ? T(75, "Move") : T(74, "Copy"), T(76, "Cancel"), 0, 0);
	dk = move ? D_MOVE : D_COPY;
}
static void job_end(int32_t r)          /* the copy done / stopped / failed: the panels read again */
{
	char top[FPATH], where[FPATH];
	snprintf(top, sizeof top, "%s", cp_top());
	snprintf(where, sizeof where, "%s", cp_where());
	dk = D_NONE;
	if (r < 0 && r != CP_EINTO)             /* a medium gone meanwhile: said so (fs gives an I/O error) */
		for (uint32_t id = 1; id <= 3; id++) {
			struct mv_volume v = { .size = sizeof v };
			size_t l;
			if (mv_volume_info(id, &v) < 0 || (v.flags & MV_VOL_PRESENT) || !(l = strlen(v.mount))) continue;
			if ((!strncmp(O.dir, v.mount, l) && (!O.dir[l] || O.dir[l] == '/')) || (!strncmp(where, v.mount, l) && (!where[l] || where[l] == '/'))) r = MV_ENOMEDIUM;
		}
	for (int i = 0; i < 2; i++) {
		struct panel *p = &pan[i];
		if (p->ftp) continue;
		if (r >= 0 && i == O.side && !strcmp(p->path, O.dir)) for (int32_t k = 0; k < p->n; k++) p->e[k].sel = 0;
		load(p, !strcmp(p->path, where) && r >= 0 ? top : 0);
		if (p->err[0]) { char was[FPATH]; snprintf(was, sizeof was, "%s", p->path); go_dir(p, was, 0); }
	}
	if (r < 0) { const struct cp_info *i = cp_info(); err_show(O.move ? T(96, "Not moved") : T(95, "Not copied"), i->name ? i->name : top, r, 0); }
	op_free();
}
static void copy_to(const char *typed)  /* the dialog's path: a folder (copy.c), or for one moved a new name */
{
	char in[LE_MAX];
	snprintf(in, sizeof in, "%s", typed);         /* the dialog's line: err_show takes the dialog */
	char to[FPATH];
	size_t l = strlen(in);
	while (l > 1 && in[l - 1] == '/') l--;  /* "/disk/Documents/" */
	if (!l) { dk = D_NONE; op_free(); return; }
	char t[FPATH];
	snprintf(t, sizeof t, "%.*s", (int)l, in);
	if (pan[O.side].ftp || is_far(t)) {     /* О70.3 */
		struct panel *q = &pan[!O.side];
		size_t h = q->ftp ? strcspn(q->path + 6, "/") + 6 : 0;
		if (O.move) {
			if (pan[O.side].ftp && O.n == 1 && t[0] != '/' && !is_far(t)) { far_rename(t); return; }
			dk = D_NONE;
			dlg_init(&G, T(94, "Error"), 46);
			dlg_text(&G, T(232, "between a disk and a server: F5, then F8"), 1, SC_BOLD);
			dlg_buttons(&G, "OK", 0, 0, 0);
			dk = D_ERR;
			op_free();
			return;
		}
		if (pan[O.side].ftp && is_far(t)) {
			dlg_init(&G, T(94, "Error"), 46);
			dlg_text(&G, T(231, "Not between two servers: to a disk first"), 1, SC_BOLD);
			dlg_buttons(&G, "OK", 0, 0, 0);
			dk = D_ERR;
			op_free();
			return;
		}
		if (is_far(t)) {                        /* the other panel's server: its connection */
			if (!h || strncmp(t, q->path, h) || (t[h] && t[h] != '/')) { err_show(T(95, "Not copied"), t, MV_ENOENT, 0); op_free(); return; }
			dk = D_NONE;
			far_copy(t, 1);
			return;
		}
		struct mv_stat s = { .size = sizeof s };
		if (t[0] != '/' || mv_stat(t, &s) || (s.mode & MV_S_IFMT) != MV_S_IFDIR) { err_show(T(95, "Not copied"), t, MV_ENOENT, 0); op_free(); return; }
		dk = D_NONE;
		far_copy(t, 0);
		return;
	}
	if (t[0] == '/') snprintf(to, sizeof to, "%s", t);
	else if (!join(to, O.dir, t)) { err_show(T(96, "Not moved"), O.v[0], MV_EINVAL, 0); return; }
	struct mv_stat st = { .size = sizeof st };
	int dir = mv_stat(to, &st) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFDIR;
	if (!dir) {
		if (!O.move || O.n != 1) { err_show(O.move ? T(96, "Not moved") : T(95, "Not copied"), to, MV_ENOENT, 0); return; }
		char from[FPATH];                       /* F6 of one: a new name (its folder must be there) */
		int32_t r = join(from, O.dir, O.v[0]) ? mv_rename(from, to) : MV_EINVAL;
		dk = D_NONE;
		if (r < 0) { err_show(T(96, "Not moved"), O.v[0], r, 0); return; }
		const char *sl = strrchr(to, '/');
		for (int i = 0; i < 2; i++) if (!pan[i].ftp) load(&pan[i], i == O.side && sl && !strncmp(to, O.dir, (size_t)(sl - to)) && O.dir[sl - to] == 0 ? sl + 1 : 0);
		op_free();
		return;
	}
	if (O.move && !strcasecmp(to, O.dir)) { dk = D_NONE; op_free(); return; }   /* to where it is */
	int32_t r = cp_start_many(O.dir, O.v, O.n, to, O.move);
	if (r < 0) { job_end(r); return; }
	O.t0 = mv_time_us(); O.drawn = 0;
	dk = D_NONE;                            /* the progress after 0.4 s */
}
static void prog_dlg(void)              /* A5: the item, where to, the bar, the count */
{
	const struct cp_info *i = cp_info();
	char b[FPATH + 64], d[40], t[40];
	dlg_init(&G, O.move ? T(72, "Moving") : T(71, "Copying"), 56);
	dlg_text(&G, i->name ? i->name : "", 0, 0);
	snprintf(b, sizeof b, "→ %s", cp_where());
	dlg_text(&G, b, 0, 0);
	dlg_bar(&G);
	G.bar = i->bytes ? (int)(i->done * 1000 / i->bytes) : i->files ? (int)((i->at > 0 ? i->at - 1 : 0) * 1000 / i->files) : 0;
	group(d, i->done); bytes_text(t, sizeof t, i->bytes);
	snprintf(b, sizeof b, T(77, "File %ld of %ld · %s of %s · %d %%"), (long)(i->at ? i->at : 1), (long)i->files, d, t, G.bar / 10);
	dlg_text(&G, b, 0, 0);
	dlg_buttons(&G, T(78, "Stop"), 0, 0, 0);
	dk = D_PROG;
}
static void stat_line(char *b, size_t n, const char *label, uint64_t bytes, int dir, int64_t mtime)   /* "там:   3 108 байт, 06.12.26 18:42"; dir < 0: nothing known */
{
	char by[40] = "", dt[20] = "";
	if (dir >= 0) {
		if (dir) snprintf(by, sizeof by, "%s", T(10, "folder")); else bytes_text(by, sizeof by, bytes);
		if (mtime > 0 && mtime <= 0xFFFFFFFFll) { int d, m, y, hh, mm; civil(mtime, &d, &m, &y, &hh, &mm); snprintf(dt, sizeof dt, ", %02d.%02d.%02d %02d:%02d", d, m, y % 100, hh, mm); }
	}
	int pad = 1 + sc_width(T(80, "there:")) - sc_width(label);   /* the two labels as wide */
	if (sc_width(T(81, "new:")) > sc_width(T(80, "there:"))) pad = 1 + sc_width(T(81, "new:")) - sc_width(label);
	snprintf(b, n, "%s%*s%s%s", label, pad, "", by, dt);
}
static void stat_text(char *b, size_t n, const char *label, const char *path)
{
	struct mv_stat st = { .size = sizeof st };
	int ok = path && mv_stat(path, &st) == 0;
	stat_line(b, n, label, st.bytes, ok ? (st.mode & MV_S_IFMT) == MV_S_IFDIR : -1, st.mtime);
}
static void taken_dlg(void)             /* C2: the name taken there */
{
	const struct cp_info *i = cp_info();
	char b[FPATH + 64], there[FPATH];
	dlg_init(&G, O.move ? T(72, "Moving") : T(71, "Copying"), 56);
	snprintf(b, sizeof b, T(79, "%s has already"), i->dir);
	dlg_text(&G, b, 0, 0);
	dlg_text(&G, i->name, 0, SC_BOLD);
	stat_text(b, sizeof b, T(80, "there:"), join(there, i->dir, i->name) ? there : 0);
	dlg_text(&G, b, 8, 0);
	stat_text(b, sizeof b, T(81, "new:"), i->src);
	dlg_text(&G, b, 8, 0);
	if (cp_more_taken()) dlg_check(&G, T(82, "the same for the others"), 0);
	dlg_buttons(&G, T(83, "Replace"), T(84, "Skip"), T(78, "Stop"), 0);
	dk = D_TAKEN;
}
static void job_step(void)              /* copy.c's turn: ~40 ms between the keys */
{
	int32_t r = cp_step(40000);
	uint64_t now = mv_time_us();
	if (r == CP_ASK) { if (dk != D_TAKEN) taken_dlg(); return; }
	if (r == CP_MORE) {
		if ((dk == D_NONE && now - O.t0 > 400000) || (dk == D_PROG && now - O.drawn > 250000)) { prog_dlg(); O.drawn = now; }
		return;
	}
	job_end(r);
}
static void op_mkdir(void)              /* F7 (C4) */
{
	char b[FPATH + 32];
	dlg_init(&G, T(85, "New folder"), 46);
	snprintf(b, sizeof b, T(86, "Folder name in %s:"), shown(&pan[act]));
	dlg_text(&G, b, 0, 0);
	dlg_input(&G, T(85, "New folder"), 1);
	dlg_buttons(&G, T(87, "Create"), T(76, "Cancel"), 0, 0);
	dk = D_MKDIR;
}
static void mkdir_done(const char *typed)
{
	char p[FPATH], name[LE_MAX];
	snprintf(name, sizeof name, "%s", typed);     /* the dialog's line: err_show takes the dialog */
	dk = D_NONE;
	if (pan[act].ftp) {
		if (!name[0] || strchr(name, '/') || !strcmp(name, "..") || !join(p, pan[act].path, name)) { err_show(T(99, "Not made"), name, MV_EINVAL, 0); return; }
		wait_on(T(85, "New folder"), name);
		int k = far_do(&pan[act], "MKD", far(p), 0, 0);
		wait_off();
		if (k) far_err(T(99, "Not made"), name, pan[act].ftp, k);
		else load(&pan[act], name);
		return;
	}
	int32_t r = !name_ok(name) ? MV_EINVAL : !join(p, pan[act].path, name) ? MV_EINVAL : exists(p) ? MV_EEXIST : mv_mkdir(p, 0755);
	if (r < 0) { err_show(T(99, "Not made"), name, r, 0); return; }
	load(&pan[act], name);
	if (!strcmp(pan[!act].path, pan[act].path)) load(&pan[!act], 0);
}
static int ram_of(const char *p) { return !strncmp(p, "/ram", 4) && (!p[4] || p[4] == '/'); }
static void op_delete(int good)         /* F8 (A6), Shift+F8 / no trash there (C5) */
{
	if (!op_take()) return;
	char b[FPATH + 96], it[160];
	int ram = ram_of(O.dir), away = pan[O.side].ftp != 0;
	if (away) good = 1;
	if (!good && (ram || in_a_trash(O.dir))) good = 1;   /* no trash there / already in it: for good */
	dlg_init(&G, T(88, "Deleting"), 46);
	if (O.n == 1) {
		dlg_text(&G, good ? (O.nd ? T(90, "Delete for good the folder") : T(89, "Delete for good the file"))
		                  : (O.nd ? T(92, "Move to the Trash the folder") : T(91, "Move to the Trash the file")), 0, 0);
		snprintf(b, sizeof b, "%s?", O.v[0]);
		dlg_text(&G, b, 0, SC_BOLD);
	} else {
		snprintf(b, sizeof b, good ? T(93, "Delete for good %ld %s") : T(57, "Move to the Trash %ld %s"), (long)O.n, P(120, O.n, "object", "objects"));
		dlg_text(&G, b, 0, 0);
		items_text(it, sizeof it);
		snprintf(b, sizeof b, "(%s)?", it);
		dlg_text(&G, b, 0, SC_BOLD);
	}
	if (good && ram) dlg_text(&G, T(61, "the RAM disk has no Trash"), 8, 0);
	if (away) dlg_text(&G, T(234, "a server has no Trash"), 8, 0);
	if (good) dlg_text(&G, T(62, "it cannot be undone"), 1, 0);
	else dlg_text(&G, T(64, "(Shift+F8: delete for good)"), 8, 0);
	dlg_buttons(&G, good ? T(65, "Delete for good") : T(59, "To the Trash"), T(76, "Cancel"), 0, good);   /* for good: Cancel focused */
	dk = good ? D_DELETE : D_TRASH;
}
static void delete_run(int good)
{
	char p[FPATH], got[FPATH], first[256] = "";
	int32_t bad = 0, r0 = 0;
	char t[FPATH];
	int top = trash_of(t, O.dir) && !strcasecmp(O.dir, t);
	dk = D_NONE;
	if (pan[O.side].ftp) {
		struct panel *q = &pan[O.side];
		int32_t n;
		struct fj_item *v = far_items(q, &n);
		J.f = q->ftp;
		wait_on(T(88, "Deleting"), O.n == 1 ? O.v[0] : shown(q));
		int r = v ? session(q) : FTP_DISK;
		if (!v) q->ftp->err = MV_ENOMEM;
		if (!r) r = fj_delete(&J, far(O.dir), v, n);
		free(v);
		wait_off();
		load(q, 0);
		if (r) far_err(T(98, "Not deleted"), J.failed[0] ? J.failed : O.v[0], q->ftp, r);
		op_free();
		return;
	}
	for (int32_t k = 0; k < O.n; k++) {
		int32_t r = join(p, O.dir, O.v[k]) ? 0 : MV_EINVAL;
		if (r >= 0) r = good ? rm_tree(p) : trash_put(p, got);
		if (r >= 0 && good && top) trash_forget(O.dir, O.v[k]);
		if (r < 0 && !bad++) { snprintf(first, sizeof first, "%s", O.v[k]); r0 = r; }
	}
	for (int i = 0; i < 2; i++) load_here(i);
	if (bad) {
		char more[64];
		snprintf(more, sizeof more, T(97, "and %ld more"), (long)(bad - 1));
		err_show(good ? T(98, "Not deleted") : T(109, "Not moved to the Trash"), first, r0, bad > 1 ? more : 0);
	}
	op_free();
}
static void view_find(void);
static void dlg_keyed(uint32_t k)       /* a key to the dialog open */
{
	int a = dlg_key(&G, k);
	if (a == DLG_GOING) return;
	switch (dk) {
	case D_COPY: case D_MOVE: if (a == 0) copy_to(G.in.s); else { dk = D_NONE; op_free(); } break;
	case D_FTP: if (a == 0) ftp_typed(); else { memset(dlg_in(&G, 3)->s, 0, LE_MAX); dk = D_NONE; } break;
	case D_MKDIR: if (a == 0) mkdir_done(G.in.s); else dk = D_NONE; break;
	case D_TRASH: case D_DELETE: if (a == 0) delete_run(dk == D_DELETE); else { dk = D_NONE; op_free(); } break;
	case D_PROG: cp_cancel(); job_end(0); break;            /* Стоп, Esc */
	case D_VFIND:
		dk = D_NONE;
		if (a == 0) { snprintf(vv.what, sizeof vv.what, "%s", G.in.s); vv.exact = G.check; V.hitn = 0; view_find(); }
		break;
	case D_TAKEN:
		dk = D_PROG;
		if (a == DLG_CANCEL || a == 2) { cp_answer(CP_STOP, 0); job_end(0); break; }
		{ int32_t r = cp_answer(a == 0 ? CP_REPLACE : CP_SKIP, G.check); if (r < 0) job_end(r); else prog_dlg(); }
		break;
	default: dk = D_NONE;
	}
}

/* ---------------------------------------------------------------- F3: the viewer */
static int32_t vrd(void *c, uint64_t off, void *b, uint32_t n)
{
	(void)c;
	if (mv_seek(vv.fd, (int64_t)off, MV_SEEK_SET, 0) < 0) return MV_EIO;
	return mv_read(vv.fd, b, n);
}
static int view_open(const char *path, int64_t line, int keep)     /* keep: the modes of the view before */
{
	struct mv_stat st = { .size = sizeof st };
	if (mv_stat(path, &st) < 0 || (st.mode & MV_S_IFMT) == MV_S_IFDIR) return -1;
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) return -1;
	int wrap = V.wrap, hex = V.hex, enc = V.enc;
	vv.fd = fd; vv.on = 1;
	if (path != vv.path) snprintf(vv.path, sizeof vv.path, "%s", path);
	vw_open(&V, st.bytes, vrd, 0, S.cols, S.rows - 2);
	if (keep) { V.wrap = wrap; V.hex = hex; V.enc = enc; }
	if (line > 1) vw_goto_line(&V, line);
	return 0;
}
static void view_close(void)
{
	if (vv.on) mv_close(vv.fd);
	vv.on = 0;
	if (vv.far[0]) mv_unlink(vv.path);      /* a server's file: its copy goes */
	vv.far[0] = 0;
}
static void view_find(void)
{
	if (vw_find(&V, vv.what, !vv.exact)) return;
	char b[LE_MAX + 40];
	snprintf(b, sizeof b, T(143, "\xC2\xAB%s\xC2\xBB not found to the end"), vv.what);
	dlg_init(&G, T(144, "Find"), 46);
	dlg_text(&G, b, 0, 0);
	dlg_buttons(&G, "OK", 0, 0, 0);
	dk = D_ERR;
}
static void view_key(uint32_t k)
{
	switch (k) {
	case K_F3: case K_F10: case K_ESC: case 'q': view_close(); return;
	case K_F7:
		dlg_init(&G, T(144, "Find"), 46);
		dlg_text(&G, T(145, "Find:"), 0, 0);
		dlg_input(&G, vv.what, 1);
		dlg_check(&G, T(146, "Match case"), vv.exact);
		dlg_buttons(&G, T(147, "Find"), T(76, "Cancel"), 0, 0);
		dk = D_VFIND;
		return;
	case K_F7 | K_SHIFT: if (vv.what[0]) view_find(); return;
	case K_F6: case K_F4 | K_SHIFT: if (vv.far[0]) { far_no(T(154, "Not opened")); return; } {           /* the editor on the top's line, then the view again */
		char path[FPATH], at[24];
		int64_t l = V.line > 0 ? V.line : 1;
		snprintf(path, sizeof path, "%s", vv.path);
		snprintf(at, sizeof at, "+%lld", (long long)l);
		view_close();
		const char *a[] = { EDIT, path, at, 0 };
		run_argv(a, here(act), 0);
		view_open(path, l, 1);
		return;
	}
	case K_F1:
		dlg_init(&G, T(148, "Help"), 56);
		dlg_text(&G, T(149, "Arrows, PgUp / PgDn, Home / End: move"), 0, 0);
		dlg_text(&G, T(150, "F2: wrap / cut the lines (then Left / Right)"), 0, 0);
		dlg_text(&G, T(151, "F4: hex   F8: UTF-8 / CP1251 / CP866"), 0, 0);
		dlg_text(&G, T(152, "F7: find, Shift+F7: the next   F6: edit"), 0, 0);
		dlg_text(&G, T(153, "F3, F10, Esc: back to the panels"), 0, 0);
		dlg_buttons(&G, "OK", 0, 0, 0);
		dk = D_ERR;
		return;
	}
	vw_key(&V, k);
}
static void view_ent(void)               /* F3 on the cursor's file */
{
	struct panel *p = &pan[act];
	if (p->cur < 0 || p->cur >= p->n) return;
	const struct ent *e = &p->e[p->cur];
	if (e->dir) { enter_dir(p, nm(p, e)); return; }
	char path[FPATH];
	if (!join(path, p->path, nm(p, e))) return;
	if (p->ftp) {                           /* О70.3: its copy in the RAM disk */
		char tmp[40];
		snprintf(tmp, sizeof tmp, "/ram/mc-view.%ld", (long)getpid());
		J.f = p->ftp;
		wait_on(T(42, "View"), nm(p, e));
		int r = session(p);
		if (!r) r = fj_file(&J, far(path), e->link ? 0 : e->bytes, tmp);
		wait_off();
		if (r) { far_err(T(154, "Not opened"), nm(p, e), p->ftp, r); return; }
		V.wrap = 1; V.hex = 0; V.enc = 0;
		if (view_open(tmp, 1, 0) < 0) { mv_unlink(tmp); err_show(T(154, "Not opened"), nm(p, e), MV_ENOENT, 0); return; }
		snprintf(vv.far, sizeof vv.far, "%s", path);
		return;
	}
	V.wrap = 1; V.hex = 0; V.enc = 0;
	if (view_open(path, 1, 0) < 0) err_show(T(154, "Not opened"), nm(p, e), MV_ENOENT, 0);
}

/* ---------------------------------------------------------------- keys */
static void move(struct panel *p, int d)
{
	p->cur += d;
	if (p->cur >= p->n) p->cur = p->n - 1;
	if (p->cur < 0) p->cur = 0;
}
static void vol_open(int side)
{
	vol.n = (int)mv_volumes(vol.id, 4);
	if (vol.n > 4) vol.n = 4;
	if (vol.n <= 0) { vol.on = 0; return; }
	for (vol.nf = 0; vol.nf < CFG_FTP && CF.ftp[vol.nf].host[0]; ) vol.nf++;
	vol.on = 1; vol.side = side; vol.cur = 0;
	for (int i = 0; i < vol.n; i++) {                 /* the cursor on the panel's own volume */
		struct mv_volume v = { .size = sizeof v };
		size_t l;
		if (mv_volume_info(vol.id[i], &v) == 0 && (l = strlen(v.mount)) && !strncmp(pan[side].path, v.mount, l)
		    && (!pan[side].path[l] || pan[side].path[l] == '/')) vol.cur = i;
	}
	if (pan[side].ftp && vol.nf) vol.cur = vol.n;
}
static void vol_key(uint32_t m, uint32_t b)
{
	if ((m == K_ALT && (b == K_F1 || b == K_F2)) || (m == K_CTRL && (b == '1' || b == '2'))) {
		vol_open(b == K_F2 || b == '2');
		return;
	}
	if (m) return;
	int to = -1;
	switch (b) {
	case K_UP: if (vol.cur > 0) vol.cur--; break;
	case K_DOWN: if (vol.cur < vol.n + vol.nf) vol.cur++; break;
	case K_HOME: vol.cur = 0; break;
	case K_END: vol.cur = vol.n + vol.nf; break;
	case K_ESC: case K_F10: vol.on = 0; break;
	case K_ENTER: to = vol.cur; break;
	default: if (b >= '1' && b <= '1' + (uint32_t)(vol.n + vol.nf)) to = (int)(b - '1');
	}
	if (to < 0) return;
	struct mv_volume v = { .size = sizeof v };
	vol.on = 0;
	if (to == vol.n + vol.nf) { ftp_dlg(vol.side, 0, 0); return; }
	if (to >= vol.n) {
		struct mcftp f = CF.ftp[to - vol.n];
		if (f.user[0] && !f.pass[0]) ftp_dlg(vol.side, &f, 0); else ftp_go(&f, 1);
		return;
	}
	if (mv_volume_info(vol.id[to], &v) < 0) return;
	act = vol.side;
	go_dir(&pan[vol.side], v.mount, 0);
}
static void select_all(struct panel *p, int how)  /* + all files, - none, * the other way */
{
	for (int32_t i = 0; i < p->n; i++)
		if (!p->e[i].dir) p->e[i].sel = how == '+' ? 1 : how == '-' ? 0 : !p->e[i].sel;
}

/* ---------------------------------------------------------------- О9.6: F9's menus, F2's user menu, mc.cfg
 * One table of actions: the menus' items give these ids, act_do does them (the keys call the same functions). */
enum { A_SORT = 1 /* + side * 4 + the sort */, A_VOL = 9 /* + side */, A_REREAD = 11 /* + side */, A_VIEW = 13, A_EDIT,
       A_COPY, A_MOVE, A_MKDIR, A_TRASH, A_DELETE, A_SELALL, A_UNSEL, A_INVERT, A_USER, A_USEREDIT, A_SWAP, A_AWAY,
       A_HIDDEN, A_REMEMBER };
static void mi_add(int w, const char *t, const char *k, int on, int id)
{
	if (M.ni[w] < MI_MAX) M.it[w][M.ni[w]++] = (struct mi){ t, k, (uint8_t)on, id };
}
static void menu_build(void)            /* the texts and the marks as things are now */
{
	static const char *const sk[4] = { "Ctrl+F3", "Ctrl+F4", "Ctrl+F5", "Ctrl+F6" };
	static const struct mv_tstr ST[4] = { TS(165, "By name"), TS(166, "By extension"), TS(167, "By time"), TS(168, "By size") };
	memset(&M, 0, sizeof M);
	M.open = -1;
	M.n = 5;
	M.name[0] = T(160, "Left"); M.name[1] = T(161, "File"); M.name[2] = T(162, "Commands");
	M.name[3] = T(163, "Options"); M.name[4] = T(164, "Right");
	for (int side = 0; side < 2; side++) {
		int w = side ? 4 : 0;
		for (int i = 0; i < 4; i++) mi_add(w, TT(ST[i]), sk[i], pan[side].sort == i, A_SORT + side * 4 + i);
		mi_add(w, 0, 0, 0, 0);
		mi_add(w, T(169, "Volume\xE2\x80\xA6"), side ? "Alt+F2" : "Alt+F1", 0, A_VOL + side);
		mi_add(w, T(170, "Read again"), "Ctrl+R", 0, A_REREAD + side);
	}
	mi_add(1, T(171, "View"), "F3", 0, A_VIEW);
	mi_add(1, T(172, "Edit"), "F4", 0, A_EDIT);
	mi_add(1, T(173, "Copy"), "F5", 0, A_COPY);
	mi_add(1, T(174, "Rename or move"), "F6", 0, A_MOVE);
	mi_add(1, T(175, "New folder"), "F7", 0, A_MKDIR);
	mi_add(1, T(176, "To the Trash"), "F8", 0, A_TRASH);
	mi_add(1, T(177, "Delete for good"), "Shift+F8", 0, A_DELETE);
	mi_add(1, 0, 0, 0, 0);
	mi_add(1, T(178, "Select all"), T(197, "Gray +"), 0, A_SELALL);
	mi_add(1, T(179, "Unselect all"), T(198, "Gray \xE2\x88\x92"), 0, A_UNSEL);
	mi_add(1, T(180, "Invert the selection"), T(199, "Gray *"), 0, A_INVERT);
	mi_add(2, T(181, "User menu"), "F2", 0, A_USER);
	mi_add(2, T(182, "Edit the user menu"), "", 0, A_USEREDIT);
	mi_add(2, 0, 0, 0, 0);
	mi_add(2, T(183, "Swap the panels"), "Ctrl+U", 0, A_SWAP);
	mi_add(2, T(184, "Panels off"), "Ctrl+O", 0, A_AWAY);
	mi_add(3, T(185, "Hidden files"), "Ctrl+H", hidden, A_HIDDEN);
	mi_add(3, T(186, "Remember the panels' folders"), "", CF.remember, A_REMEMBER);
}
static int um_default_text(char *b, size_t n)
{
	char hdr[600];
	snprintf(hdr, sizeof hdr, "%s\n%s\n%s\n%s\n%s\n%s",
		T(189, "# The user menu of Malvina Commander (F2)."),
		T(190, "# A line from its first column is an item: its key, a space, its title."),
		T(191, "# The lines indented below it: its commands for sh, in the panel's folder."),
		T(192, "#   %f the file under the cursor     %d the panel's folder"),
		T(193, "#   %s the selected (or the cursor's)   %D the other panel's folder"),
		T(194, "#   %% the sign itself; what goes in is quoted for sh"));
	const char *t[UM_NDEF + 1] = { hdr, T(195, "Last 20 lines"), T(196, "Page by page"), T(200, "Lines, words, bytes"),
		T(201, "Run in Lua"), T(202, "Run as sh"), T(203, "Space on the volumes"), T(204, "A copy beside it: .bak") };
	return um_default(b, n, t);
}
static void um_open(void)
{
	static char b[8192];                    /* more of mc.menu: not read */
	int32_t fd = mv_open(MC_MENU, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n >= 0) b[n] = 0;
	else if (um_default_text(b, sizeof b) < 0) b[0] = 0;
	um_parse(&U, b);
	um_on = 1;
}
static void menu_file_edit(void)        /* mc.menu in edit; no file yet: the default menu written first */
{
	struct mv_stat st = { .size = sizeof st };
	if (mv_stat(MC_MENU, &st) < 0) {
		static char b[4096];
		int n = um_default_text(b, sizeof b);
		mv_mkdir(SETTINGS, 0755);
		int32_t fd = n < 0 ? -1 : mv_open(MC_MENU, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
		if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
	}
	const char *a[] = { EDIT, MC_MENU, 0 };
	run_argv(a, here(act), 0);
}
static void um_run(int i)               /* the item's commands: %-s put in, sh -c in the panel's folder */
{
	if (far_no(U.e[i].title)) return;
	struct panel *p = &pan[act];
	const char *f = p->cur >= 0 && p->cur < p->n ? nm(p, &p->e[p->cur]) : 0;
	int ns = 0;
	for (int32_t k = 0; k < p->n; k++) ns += p->e[k].sel;
	const char **sel = ns ? malloc((size_t)ns * sizeof *sel) : 0;
	if (ns && !sel) ns = 0;
	ns = 0;
	for (int32_t k = 0; sel && k < p->n; k++) if (p->e[k].sel) sel[ns++] = nm(p, &p->e[k]);
	struct um_ctx c = { f, p->path, here(!act), sel, ns };
	static char line[2048];
	int r = um_expand(U.e[i].cmd, &c, line, sizeof line);
	free(sel);
	if (r < 0) {
		dlg_init(&G, T(94, "Error"), 46);
		dlg_text(&G, U.e[i].title, 0, 0);
		dlg_text(&G, T(205, "the command is too long"), 1, SC_BOLD);
		dlg_buttons(&G, "OK", 0, 0, 0);
		dk = D_ERR;
		return;
	}
	const char *argv[] = { SH, "-c", line, 0 };
	run_argv(argv, p->path, line);
}
static void um_keyed(uint32_t k)
{
	if (k == K_F4) { um_on = 0; menu_file_edit(); return; }
	int a = um_key(&U, k);
	if (a == MENU_CLOSED) um_on = 0;
	else if (a >= 0) { um_on = 0; um_run(a); }
}
static void act_do(int a)
{
	struct panel *p = &pan[act];
	if (a >= A_SORT && a < A_VOL) { struct panel *q = &pan[(a - A_SORT) / 4]; q->sort = (a - A_SORT) % 4; load(q, 0); return; }
	if (a == A_VOL || a == A_VOL + 1) { vol_open(a - A_VOL); return; }
	if (a == A_REREAD || a == A_REREAD + 1) { load(&pan[a - A_REREAD], 0); return; }
	switch (a) {
	case A_VIEW: view_ent(); break;
	case A_EDIT: edit_ent(); break;
	case A_COPY: op_copy(0); break;
	case A_MOVE: op_copy(1); break;
	case A_MKDIR: op_mkdir(); break;
	case A_TRASH: op_delete(0); break;
	case A_DELETE: op_delete(1); break;
	case A_SELALL: select_all(p, '+'); break;
	case A_UNSEL: select_all(p, '-'); break;
	case A_INVERT: select_all(p, '*'); break;
	case A_USER: um_open(); break;
	case A_USEREDIT: menu_file_edit(); break;
	case A_SWAP: { struct panel t = pan[0]; pan[0] = pan[1]; pan[1] = t; act ^= 1; break; }
	case A_AWAY: panels_away(); break;
	case A_HIDDEN: hidden = !hidden; load(&pan[0], 0); load(&pan[1], 0); break;
	case A_REMEMBER: CF.remember = !CF.remember; break;
	}
}
static void cfg_load(void)              /* before the panels are read: the sorts, the hidden, the folders */
{
	static char b[4096];
	cfg_defaults(&CF);
	int32_t fd = mv_open(MC_CFG, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n > 0) { b[n] = 0; cfg_parse(&CF, b); }
	CF0 = CF;
	hidden = CF.hidden;
	pan[0].sort = CF.sort[0];
	pan[1].sort = CF.sort[1];
}
static void cfg_save(void)              /* when mc ends: written only if changed; a failure keeps nothing back */
{
	for (int i = 0; i < 2; i++) { snprintf(CF.path[i], sizeof CF.path[i], "%s", pan[i].ftp ? pan[i].back : pan[i].path); CF.sort[i] = pan[i].sort; }
	CF.hidden = hidden;
	static char a[4096], b[4096];
	int na = cfg_format(&CF0, a, sizeof a), nb = cfg_format(&CF, b, sizeof b);
	if (nb < 0 || (na == nb && !memcmp(a, b, (size_t)nb))) return;
	mv_mkdir(SETTINGS, 0755);
	int32_t fd = mv_open(MC_CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, b, (uint32_t)nb); mv_close(fd); }
}

static void key(void *ctx, uint32_t k)
{
	(void)ctx;
	struct panel *p = &pan[act];
	int h = body_rows();
	uint32_t m = k & K_MODS, b = k & ~K_MODS;
	if (dk) { dlg_keyed(k); return; }
	if (vv.on) { view_key(k); return; }
	if (cp_running()) { if (b == K_ESC) { cp_cancel(); job_end(0); } return; }   /* the progress not shown yet */
	if (M.open >= 0) { int a = menu_key(&M, k); if (a >= 0) act_do(a); return; }
	if (um_on) { um_keyed(k); return; }
	if (vol.on) { vol_key(m, b); return; }
	if (!m && !cmdl.n && b == ' ') b = K_INS;               /* the space: as Ins while the command line is empty */
	if (!m && !cmdl.n && (b == '+' || b == '-' || b == '*')) { select_all(p, (int)b); return; }
	if ((m == K_ALT && (b == K_F1 || b == K_F2)) || (m == K_CTRL && (b == '1' || b == '2'))) { vol_open(b == K_F2 || b == '2'); return; }
	if (b < K_KEY && !(m & (K_CTRL | K_ALT))) { le_key(&cmdl, k); return; }   /* a character: the command line */
	if (cmdl.n && !m && (b == K_HOME || b == K_END || b == K_LEFT || b == K_RIGHT || b == K_BS || b == K_DEL)) { le_key(&cmdl, k); return; }
	if (m == K_CTRL) switch (b) {
	case 'r': load(&pan[0], 0); load(&pan[1], 0); return;
	case 'h': hidden = !hidden; load(&pan[0], 0); load(&pan[1], 0); return;
	case 'l': sc_invalidate(&S); return;
	case 'o': panels_away(); return;
	case 'u': act_do(A_SWAP); return;
	case K_F3: case K_F4: case K_F5: case K_F6:
		p->sort = (int)(b - K_F3);
		load(p, 0);
		return;
	}
	if (m == K_SHIFT && b == K_F8) { op_delete(1); return; }
	if (m) return;
	switch (b) {
	case K_UP: move(p, -1); break;
	case K_DOWN: move(p, 1); break;
	case K_PGUP: move(p, -(h - 1)); break;
	case K_PGDN: move(p, h - 1); break;
	case K_HOME: p->cur = 0; break;
	case K_END: move(p, p->n); break;
	case K_ESC: le_set(&cmdl, "", 0); break;
	case K_F2: um_open(); break;
	case K_F3: view_ent(); break;
	case K_F4: edit_ent(); break;
	case K_F5: op_copy(0); break;
	case K_F6: op_copy(1); break;
	case K_F7: op_mkdir(); break;
	case K_F8: op_delete(0); break;
	case K_TAB: act ^= 1; break;
	case K_INS:
		if (p->cur >= 0 && p->cur < p->n && strcmp(nm(p, &p->e[p->cur]), "..")) p->e[p->cur].sel ^= 1;
		move(p, 1);
		break;
	case K_ENTER: if (cmdl.n) run_line(); else open_ent(); break;
	case K_F9: menu_build(); menu_open(&M, act ? 4 : 0); break;
	case K_F10: quit = 1; break;
	}
}

int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("commander");
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	if (mv_tty_get(0, &t) < 0) { fprintf(stderr, "mc: %s\n", T(25, "not a terminal")); return 1; }
	tty_mode0 = t.mode;
	int c, r;
	tty_size(&c, &r);
	sc_init(&S, c, r, out, 0);
	kd_init(&D);
	M.open = -1;
	cfg_load();
	char cwd[FPATH];
	if (mv_getcwd(cwd, sizeof cwd) <= 0) snprintf(cwd, sizeof cwd, "/disk");
	int mem = argc < 2 && CF.remember;      /* the folders from the command line first, then mc.cfg's */
	go_dir(&pan[0], argc > 1 ? argv[1] : mem && CF.path[0][0] ? CF.path[0] : cwd, 0);
	go_dir(&pan[1], argc > 2 ? argv[2] : mem && CF.path[1][0] ? CF.path[1] : pan[0].path, 0);
	cost_file = mv_getenv("MC_COST");
	if ((watch = mv_port_create(0))) mv_volume_watch(watch, WATCH_TYPE);
	screen_on();
	int dirty = 1;
	uint64_t esc_at = 0;                    /* a lone ESC pending since (its timeout by the clock: a copy polls with 0) */
	while (!quit) {
		if (dirty) draw_cost();
		dirty = 0;
		int busy = cp_running() && dk != D_TAKEN;
		struct mv_pollfd q = { 0, MV_POLL_IN, 0 };
		int32_t n = mv_poll(&q, 1, busy ? 0 : kd_pending(&D) ? 50000 : 100000);    /* a new size: seen within 0.1 s */
		uint32_t s = mv_wait(MV_SIG_WINCH | MV_SIG_BREAK, 0);
		if (s & MV_SIG_WINCH) { tty_size(&c, &r); sc_resize(&S, c, r); if (vv.on) vw_size(&V, c, r - 2); dirty = 1; }
		struct mv_msg *wm_;
		int changed = 0;
		while (watch && (wm_ = mv_msg_get(watch))) { changed = 1; mv_free(wm_); }
		if (changed) progs_forget();
		for (int i = 0; changed && i < 2; i++) {        /* a medium in or out: read again; the folder gone: to /disk */
			if (pan[i].ftp) continue;
			load(&pan[i], 0);
			if (pan[i].err[0]) { char was[FPATH]; snprintf(was, sizeof was, "%s", pan[i].path); go_dir(&pan[i], was, 0); }
			dirty = 1;
		}
		if (n == 1) {
			dirty = 1;
			uint8_t b[64];
			int32_t k = mv_read(0, b, sizeof b);
			if (k <= 0) break;              /* the terminal gone */
			for (int32_t i = 0; i < k; i++) kd_feed(&D, b[i], key_in, 0);
			esc_at = kd_pending(&D) ? (esc_at ? esc_at : mv_time_us()) : 0;
		} else if (kd_pending(&D) && mv_time_us() - esc_at >= 50000) { kd_timeout(&D, key_in, 0); esc_at = 0; dirty = 1; }
		while (nkq && !quit) {
			uint32_t k = kq[0];
			memmove(kq, kq + 1, (size_t)--nkq * sizeof kq[0]);
			key(0, k);
		}
		if (cp_running() && dk != D_TAKEN) {
			int was = dk;
			uint64_t d0 = O.drawn;
			job_step();
			if (dk != was || O.drawn != d0 || !cp_running()) dirty = 1;
		}
	}
	if (cp_running()) cp_cancel();
	view_close();
	cfg_save();
	for (int i = 0; i < 2; i++) far_off(&pan[i], 1);
	if (watch) { mv_volume_watch(0, 0); mv_port_delete(watch); }
	screen_off();
	return 0;
}
