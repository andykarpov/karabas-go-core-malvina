/* Malvina OS: /disk/System/Power.mvx (О28, OS-API 96; sketches o28-power.png, o28-safe.png): switching off, restarting,
 * the window of the safe mode. wm starts it from the menu at the sign, and with the argument "safe" at a start in safe mode.
 * The order: the programs asked to close (wm mv_close_all), the settings put back if that was chosen, the files written
 * and the system stopped (dos mv_shutdown). Until the last step all can be cancelled. Only in the image, never a package. */
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "../../os/dos/pkg.h"
#include "../../os/dos/sysup.h"

#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_TEXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM  TH(0xFF6E747Eu, TD_DIM)
#define C_SEP  TH(0xFFD6DAE0u, TD_SEP)
#define BLUE   0xFF3C5A8Cu
#define ORANGE 0xFFE6A028u
#define RED    0xFFDC3C32u
#define WAIT_SHOW_US 700000u            /* the window "waiting" only if the programs take longer */
#define HUNG_US 5000000u                /* a program that neither closes nor asks */

static mv_catalog_t *l10n_cat;
static mv_font_t *r13, *b13, *b16;
static void fonts(void)
{
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	if (!b16) b16 = mv_font_open(0, 16, MV_FONT_BOLD);
}

/* a window of a question: the sign, the first line bold, the buttons from the right (the first the default), one at the left */
#define LINES 4
#define BTN 4
struct box {
	const char *title, *mark, *line[LINES], *check, *btn[BTN], *left;   /* btn: from the right; left: its number is 9 */
	mv_color_t col;
	int32_t w, y;                           /* the content's width; y: MV_WIN_CENTER or the outer one */
	uint32_t flags;
	int esc;                                /* the button that Esc and the close button press */
};
struct open {
	struct box b;
	mv_win_t *w;
	mv_ui_t *u;
	int32_t id[BTN], left, check;
};

static void sign(mv_surface_t *s, int32_t x, int32_t y, const char *mark, mv_color_t col)   /* a disc of 28 with a letter */
{
	static uint16_t px[28 * 28];
	uint32_t c = (col >> 20 & 15) << 8 | (col >> 12 & 15) << 4 | (col >> 4 & 15);
	for (int j = 0; j < 28; j++)
		for (int i = 0; i < 28; i++) {
			int n = 0;
			for (int q = 0; q < 16; q++) {          /* 4 x 4 points of a pixel, in eighths of one */
				int dx = 8 * i + 1 + 2 * (q & 3) - 112, dy = 8 * j + 1 + 2 * (q >> 2) - 112;
				n += dx * dx + dy * dy < 110 * 110;
			}
			px[j * 28 + i] = (uint16_t)(n ? (uint32_t)(n - 1) << 12 | c : 0);
		}
	mv_surface_t *t = mv_surface_new(28, 28, MV_FMT_ARGB4444, 0);
	if (t) {
		mv_put(t, 0, 0, px, 28, 28, 56, MV_FMT_ARGB4444);
		mv_blend(s, x, y, t, 0);
		mv_sync();
		mv_surface_free(t);
	}
	if (b16) mv_text(s, b16, x + 14 - mv_text_width(b16, mark, -1) / 2, y + 20, mark, -1, 0xFFFFFFFFu);
}
static void paint(struct open *o)
{
	mv_ui_draw(o->u);
	mv_surface_t *s = mv_win_surface(o->w);
	sign(s, 14, 14, o->b.mark, o->b.col);
	for (int k = 0; k < LINES; k++)
		if (o->b.line[k] && (k ? r13 : b13)) mv_text(s, k ? r13 : b13, 55, 26 + 18 * k, o->b.line[k], -1, C_TEXT);
	mv_win_update(o->w, 0);
}
static int32_t button(mv_ui_t *u, const char *t, int32_t x, int32_t y, int right, uint16_t flags, int32_t *x0)
{
	int32_t w = mv_text_width(b13, t, -1) + 28;
	if (w < 90) w = 90;
	struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, flags, (int16_t)(right ? x - w : x), (int16_t)y, (int16_t)w, 0 };
	it.text = t;
	if (x0) *x0 = it.x;
	return mv_ui_add(u, &it);
}
static int box_open(struct open *o, const struct box *b)
{
	int n = 0;
	o->b = *b;
	while (n < LINES && b->line[n]) n++;
	int32_t h = 78 + 18 * n + (b->check ? 30 : 0);
	struct mv_win_new wn = { sizeof wn, b->title, MV_WIN_CENTER, b->y, b->w, h, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_HIDDEN | b->flags, MV_FMT_RGB565, 255, 0, 0 };
	if (b->y != MV_WIN_CENTER) wn.x = (800 - b->w - 2) / 2;
	if (!(o->w = mv_win_open(&wn))) return 0;
	if (!(o->u = mv_ui_new(o->w))) { mv_win_close(o->w); return 0; }
	o->check = 0; o->left = -1;
	if (b->check) {
		struct mv_ui_item it = { sizeof it, MV_UI_CHECK, 0, 55, (int16_t)(22 + 18 * n), (int16_t)(b->w - 70), 16 };
		it.text = b->check;
		o->check = mv_ui_add(o->u, &it);
	}
	int32_t x = b->w - 14;
	for (int k = 0; k < BTN; k++) {
		o->id[k] = -1;
		if (!b->btn[k]) continue;
		o->id[k] = button(o->u, b->btn[k], x, h - 38, 1, (uint16_t)((k ? 0 : MV_UI_DEFAULT) | (b->esc == k ? MV_UI_CANCEL : 0)), &x);
		x -= 10;
	}
	if (b->left) o->left = button(o->u, b->left, 14, h - 38, 0, b->esc == 9 ? MV_UI_CANCEL : 0, 0);
	mv_win_opens(o->w, 1);                  /* "Switch off…" chosen again: this window comes up */
	paint(o);
	mv_win_show(o->w, b->flags & MV_WIN_NOFOCUS ? 1 : 2);   /* drawn first: never seen half done */
	return 1;
}
static void box_close(struct open *o) { mv_ui_free(o->u); mv_win_close(o->w); o->w = 0; }
/* one event, or nothing for us microseconds: the number of the button pressed, -1 */
static int box_step(struct open *o, uint32_t us)
{
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	uint32_t t = mv_ui_timeout(o->u);
	int got = mv_event(&e, t < us ? t : us) == 1;
	if (th_new()) { fonts(); paint(o); }
	int r = mv_ui_event(o->u, got ? &e : 0, &a);
	if (got && e.type == MV_EV_CLOSE && e.win == o->w) return o->b.esc;
	if (r != 1 || a.what != MV_UI_PRESS) return -1;
	for (int k = 0; k < BTN; k++) if (a.id == o->id[k]) return k;
	return a.id == o->left ? 9 : -1;
}
static int box_ask(const struct box *b, int *checked)   /* waits for the answer; no window (no memory): its Esc */
{
	struct open o;
	int r;
	if (!box_open(&o, b)) return b->esc;
	while ((r = box_step(&o, MV_FOREVER)) < 0) ;
	if (checked) *checked = o.check > 0 && mv_ui_get(o.u, o.check);
	box_close(&o);
	return r;
}

/* ---- the settings put back, the catalogue's programs taken away (the safe mode's window) */
#define SET_CARD "/sd2/malvina/Settings"
#define SET_DISK "/disk/System/Settings"
static int fix_set, fix_pkg, fix_sys;   /* fix_sys: О31, the card's system is to be tried again */
static int there(const char *p) { struct mv_stat st = { .size = sizeof st }; return mv_stat(p, &st) == 0; }
static int32_t tree_del(const char *dir, int deep)      /* a folder with all in it */
{
	struct mv_dirent de;
	char p[300];
	int32_t r = 0;
	while (r >= 0) {                        /* opened anew after each: a deletion changes it */
		int32_t d = mv_opendir(dir);
		if (d < 0) return d == MV_ENOENT ? 0 : d;
		de.size = sizeof de;
		int32_t e = mv_readdir(d, &de);
		mv_close(d);
		if (e < 0) break;
		if (strlen(dir) + strlen(de.name) + 2 > sizeof p) return MV_EINVAL;
		strcpy(p, dir); strcat(p, "/"); strcat(p, de.name);
		r = (de.mode & MV_S_IFMT) != MV_S_IFDIR ? mv_unlink(p) : deep ? tree_del(p, deep - 1) : MV_EINVAL;
	}
	return r < 0 ? r : mv_rmdir(dir);
}
static int32_t copy(const char *from, const char *to)   /* no such file: nothing to do */
{
	static char b[2048];
	int32_t f = mv_open(from, MV_O_RDONLY, 0), n;
	if (f < 0) return f == MV_ENOENT ? 0 : f;
	int32_t t = mv_open(to, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (t < 0) { mv_close(f); return t; }
	while ((n = mv_read(f, b, sizeof b)) > 0) {
		int32_t w = mv_write(t, b, (uint32_t)n);
		if (w != n) { n = w < 0 ? w : MV_ENOSPC; break; }
	}
	mv_close(f);
	int32_t r = mv_close(t);
	return n < 0 ? n : r;
}
static int32_t settings_reset(void)
{
	int card = there(SET_CARD);
	const char *set = card ? SET_CARD : SET_DISK, *old = card ? SET_CARD ".old" : SET_DISK ".old";
	if (!there(set)) return 0;
	int32_t r = tree_del(old, 4);
	if (r >= 0) r = mv_rename(set, old);
	if (r < 0 || card) return r;            /* the card's: made from the image at the next start (os/dos/fs.c state_make) */
	r = mv_mkdir(set, 0755);
	if (r >= 0) r = copy(SET_DISK ".old/locale.cfg", SET_DISK "/locale.cfg");
	if (r >= 0) r = copy(SET_DISK ".old/games.cfg", SET_DISK "/games.cfg");
	return r;
}
static int32_t packages_remove(void)
{
	static const char *const ext[] = { ".pkg", ".del", ".do" };
	char id[PKG_ID + 1], p[sizeof PKG_DIR + PKG_ID + 12];
	for (int k = 0; k < 3; k++)
		for (;;) {
			struct mv_dirent de;
			int32_t d = mv_opendir(PKG_DIR), r;
			if (d < 0) return d == MV_ENOENT ? 0 : d;
			int found = 0;
			while (!found && (de.size = sizeof de, mv_readdir(d, &de)) == 0) {
				size_t n = strlen(de.name), x = strlen(ext[k]);
				if (n <= x || n - x > PKG_ID || strcmp(de.name + n - x, ext[k])) continue;
				memcpy(id, de.name, n - x);
				id[n - x] = 0;
				found = 1;
			}
			mv_close(d);
			if (!found) break;
			strcpy(p, PKG_DIR "/"); strcat(p, de.name);
			if (k == 2) {                   /* an install that was cut: the next start must not finish it */
				if ((r = mv_unlink(p)) < 0) return r;
				strcpy(p, PKG_DIR "/"); strcat(p, id); strcat(p, ".new");
				if (there(p) && (r = tree_del(p, 1)) < 0) return r;
			} else if ((r = pkg_remove(id)) < 0) {
				/* a broken list: its files are not known; the mark goes, so nothing takes it for a program installed */
				if (r != MV_EINVAL || (r = mv_unlink(p)) < 0) return r;
			}
		}
	return 0;
}

/* ---- О31: the system fetched to the SD2 card did not come up, this is the one before (os/start, os/sysslot.h) */
static int32_t system_again(void)
{
	struct sysstate s;
	int32_t r = sys_state(&s);
	if (r < 0) return r;
	s.phase = SYS_NEW;
	s.told = 0;
	return sys_state_put(&s);
}
static int shut(uint32_t how);
static void fell(void)
{
	static char l0[80], l1[120], take[60], why[64];
	struct mv_os_info oi = { .size = sizeof oi };
	struct sysstate s;
	struct sys_ver v;
	mv_os_info(&oi);
	if (sys_state(&s) < 0 || s.phase != SYS_BAD) return;
	sys_version(s.slot, &v);
	if (!oi.patch) snprintf(l0, sizeof l0, T(60, "Malvina %d.%d is running, the one before"), oi.version >> 8, oi.version & 255);
	else snprintf(l0, sizeof l0, T(61, "Malvina %d.%d.%d is running, the one before"), oi.version >> 8, oi.version & 255, (int)oi.patch);
	snprintf(l1, sizeof l1, T(62, "The new one, %s, did not start. Your files and settings are in place."), v.show);
	snprintf(take, sizeof take, T(64, "Remove %s"), v.show);
	struct box b = { "Malvina", "!", { l0, l1, T(63, "It can be removed from SD2 or tried again.") }, 0, { T(65, "Go on"), T(66, "Try again") }, take, ORANGE, 560, MV_WIN_CENTER, 0, 0 };
	for (;;) {
		int r = box_ask(&b, 0);
		int32_t e = 0;
		if (r == 1) {
			fix_sys = 1;
			shut(MV_DOWN_RESTART);
			fix_sys = 0;
			if (sys_state(&s) == 0 && s.phase == SYS_NEW) { s.phase = SYS_BAD; sys_state_put(&s); }         /* not restarted after all */
			continue;
		}
		if (r == 9) e = sys_take((int)oi.system);
		else { s.told = 1; e = sys_state_put(&s); }
		if (e >= 0 || r != 9) return;
		snprintf(why, sizeof why, T(12, "Error %d. The card may be full or write-protected."), (int)e);
		struct box x = { "Malvina", "!", { T(67, "It was not removed"), why }, 0, { T(15, "Close") }, 0, RED, 470, MV_WIN_CENTER, 0, 0 };
		box_ask(&x, 0);
	}
}

/* ---- the end of the work */
static int shut(uint32_t how)           /* comes back only when it was cancelled */
{
	const char *title = how == MV_DOWN_OFF ? T(1, "Switching off") : T(2, "Restarting");
	const char *stop = how == MV_DOWN_OFF ? T(3, "Do not switch off") : T(4, "Do not restart");
	static char l0[2][96];
	struct open o = { .w = 0 };
	struct mv_closing c = { .size = sizeof c };
	int32_t n = mv_close_all(MV_CLOSE_START, &c), shown_p = 0;
	uint32_t shown_s = 0, st = c.state;
	int32_t p = c.proc;
	uint64_t t0 = mv_time_us(), since = t0;
	for (; n > 0; n = mv_close_all(MV_CLOSE_POLL, &c)) {
		uint64_t now = mv_time_us();
		if (c.state == MV_CLOSING_REFUSED) break;
		if (c.proc != p || c.state != st) { p = c.proc; st = c.state; since = now; }
		if (o.w && (shown_p != p || shown_s != st)) box_close(&o);
		if (!o.w && now - t0 >= WAIT_SHOW_US) {
			snprintf(l0[0], sizeof l0[0], T(5, "Waiting for \xe2\x80\x9c%s\xe2\x80\x9d to close"), c.name);
			struct box b = { title, "i", { l0[0], st == MV_CLOSING_ASKS ? T(6, "It has a question: answer in its window.") : T(7, "The system asked it to close.") },
			                 0, { stop }, 0, BLUE, 470, 428, MV_WIN_NOFOCUS, 0 };
			if (box_open(&o, &b)) { shown_p = p; shown_s = st; }
		}
		if (st == MV_CLOSING_WAIT && now - since >= HUNG_US) {
			if (o.w) box_close(&o);
			snprintf(l0[1], sizeof l0[1], T(8, "\xe2\x80\x9c%s\xe2\x80\x9d does not answer"), c.name);
			struct box b = { title, "!", { l0[1], T(9, "If it is closed now, what is not saved in it is lost.") },
			                 0, { T(10, "Wait"), T(11, "Close the program") }, stop, ORANGE, 560, MV_WIN_CENTER, 0, 0 };
			struct open h;
			int r = -1;
			if (box_open(&h, &b)) {
				while (r < 0) {                 /* meanwhile it may close by itself, or ask */
					r = box_step(&h, 200000);
					if (r >= 0) break;
					int32_t m = mv_close_all(MV_CLOSE_POLL, &c);
					if (m <= 0 || c.proc != p || c.state != MV_CLOSING_WAIT) break;
				}
				box_close(&h);
			}
			if (r == 1) mv_task_kill(p);
			if (r == 9) break;
			since = mv_time_us();
			continue;
		}
		if (o.w) { if (box_step(&o, 100000) >= 0) break; }
		else mv_sleep_us(50000);
	}
	mv_close_all(MV_CLOSE_STOP, 0);
	if (n != 0) {                           /* cancelled */
		if (o.w) box_close(&o);
		return 0;
	}
	int32_t r = 0;
	if (fix_set) r = settings_reset();
	if (r >= 0 && fix_pkg) r = packages_remove();
	if (r >= 0 && fix_sys) r = system_again();
	if (r < 0) {
		char why[64];
		if (o.w) box_close(&o);
		snprintf(why, sizeof why, T(12, "Error %d. The card may be full or write-protected."), (int)r);
		struct box b = { title, "!", { T(13, "The repair did not succeed"), why, fix_sys ? 0 : T(14, "Malvina goes on in safe mode.") }, 0, { T(15, "Close") }, 0, RED, 470, MV_WIN_CENTER, 0, 0 };
		box_ask(&b, 0);
		return 0;
	}
	while ((r = mv_shutdown(how)) < 0) {
		if (o.w) box_close(&o);
		struct box b = { title, "!", { T(16, "The files could not be written"),
		                 r == MV_ESTALE ? T(18, "A card was taken out while a program wrote to it.") : T(19, "A disk is full or write-protected."),
		                 T(20, "If you go on, the last changes are lost.") },
		                 0, { T(22, "Try again"), how == MV_DOWN_OFF ? T(23, "Switch off anyway") : T(24, "Restart anyway") }, T(25, "Cancel"), RED, 530, MV_WIN_CENTER, 0, 9 };
		int k = box_ask(&b, 0);
		if (k == 9) return 0;
		if (k == 1) how |= MV_DOWN_FORCE;
	}
	return 0;
}

static void ask(void)
{
	struct box b = { T(1, "Switching off"), "?", { T(30, "Switch Malvina off?"), T(31, "The programs are closed and the files written to the disks first.") },
	                 T(32, "Restart into safe mode"), { T(33, "Switch off"), T(34, "Restart"), T(25, "Cancel") }, 0, BLUE, 470, MV_WIN_CENTER, 0, 2 };
	int safe = 0, r = box_ask(&b, &safe);
	if (r == 0) shut(MV_DOWN_OFF);
	if (r == 1) shut(safe ? MV_DOWN_SAFE : MV_DOWN_RESTART);
}

/* ---- the safe mode's window */
#define SW 540
#define SH 306
static void safe_window(void)
{
	struct mv_win_new wn = { sizeof wn, T(40, "Safe mode"), MV_WIN_CENTER, MV_WIN_CENTER, SW, SH, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_HIDDEN, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&wn);
	mv_ui_t *u = w ? mv_ui_new(w) : 0;
	if (!u) return;
	struct mv_ui_item it = { sizeof it, MV_UI_CHECK, 0, 55, 138, SW - 70, 16 };
	it.text = T(45, "Put the settings back as they were in the image");
	int32_t c1 = mv_ui_add(u, &it);
	it.y = 184;
	it.text = T(47, "Remove the programs installed from the catalogue");
	int32_t c2 = mv_ui_add(u, &it), x;
	int32_t fix = button(u, T(49, "Repair and restart"), SW - 14, SH - 38, 1, MV_UI_OFF, &x);
	int32_t go = button(u, T(50, "Go on working"), x - 10, SH - 38, 1, MV_UI_DEFAULT | MV_UI_CANCEL, 0);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (int again = 1, shown = 0;;) {
		if (again) {
			mv_ui_draw(u);
			mv_surface_t *s = mv_win_surface(w);
			sign(s, 14, 14, "i", BLUE);
			const char *t[] = { T(41, "Malvina has started in safe mode"), T(42, "The default look; no programs opened at the start."),
			                    T(43, "The programs from the catalogue on SD2 are not used,"), T(44, "only those of the image.") };
			for (int k = 0; k < 4; k++) mv_text(s, k ? r13 : b13, 55, 26 + 18 * k, t[k], -1, C_TEXT);
			mv_fill(s, &(mv_rect_t){ 55, 102, SW - 70, 1 }, C_SEP);
			mv_text(s, r13, 55, 126, T(51, "If the system did not start, you can:"), -1, C_TEXT);
			mv_text(s, r13, 79, 172, T(46, "The old ones go to Settings.old; the language and Wi-Fi stay."), -1, C_DIM);
			mv_text(s, r13, 79, 218, T(48, "They can be installed again. Your documents are not touched."), -1, C_DIM);
			mv_win_update(w, 0);
			if (!shown++) mv_win_show(w, 2);
			again = 0;
		}
		int got = mv_event(&e, mv_ui_timeout(u)) == 1;
		if (th_new()) { fonts(); again = 1; }
		int r = mv_ui_event(u, got ? &e : 0, &a);
		if (got && e.type == MV_EV_CLOSE && e.win == w) break;
		if (r != 1) continue;
		if (a.what == MV_UI_CHANGE) mv_ui_enable(u, fix, mv_ui_get(u, c1) || mv_ui_get(u, c2));
		if (a.what == MV_UI_PRESS && a.id == go) break;
		if (a.what == MV_UI_PRESS && a.id == fix) {
			fix_set = mv_ui_get(u, c1);
			fix_pkg = mv_ui_get(u, c2);
			shut(MV_DOWN_RESTART);
			again = 1;                      /* cancelled: the window stays */
		}
	}
	mv_ui_free(u);
	mv_win_close(w);
}

int main(int argc, char **argv)
{
	th_take();
	l10n_cat = mv_cat_open("power");
	fonts();
	if (!r13 || !b13) return 1;
	int safe = argc > 1 && !strcmp(argv[1], "safe"), back = argc > 1 && !strcmp(argv[1], "fell");
	mv_app_name(back ? "Malvina" : safe ? T(40, "Safe mode") : T(1, "Switching off"));
	if (safe) safe_window();
	else if (back) fell();
	else if (argc > 1 && !strcmp(argv[1], "restart")) shut(MV_DOWN_RESTART);        /* О31: of the Catalogue: asked already */
	else ask();
	return 0;
}
