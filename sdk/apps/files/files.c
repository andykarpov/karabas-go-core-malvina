/* Malvina OS: /disk/Programs/Files.mvx, the file manager (OS-API 61 О6.2; sketch o6-files.png A, B): the volumes and
 * places at the left (free space after the first frame), back / up and the path above, the folder as a table with
 * columns (Ctrl+1) or icons 32 (Ctrl+2), sorted by a column's title (folders first), hidden files on request, a
 * status line at the bottom; a medium changed (mv_volume_watch): the side list again, the folder left if it went.
 * argv[1]: the folder to start in (the Dock's trash: /disk/.Trash). The window takes mv_app_open's requests
 * (OS-API 61 о, MV_EV_OPEN): a folder: gone to, a file: opened; busy (a copy, the name's dialog): only raised.
 * OS-API 61 с (sketch o6-files-multi.png): several selected (Ctrl / Shift, ui's MV_UI_MULTI): copied, moved, to the trash,
 * restored, deleted all at once; Открыть, Переименовать… for one only.
 * Б1.2 (OS-API 71 mv_dir_watch): the folder shown read again when another program changes it (the selection kept by
 * name, the cursor's row in view; the same listing: nothing redrawn), and by F5 (Вид → Обновить). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "os/mvx2.h"
#include "locale.h"
#include "l10n.h"
#include "about.h"
#include "ficons.h"
#include "icons.h"
#include "files.h"

/* ---------------------------------------------------------------- the window */
#define CW0 698                         /* the sketch's window 700 x 476: its content */
#define CH0 450
#define SIDE_W 140
#define LINE_C TH(0xFFD6DAE0u, TD_SEP)
#define K_ENTER 0x28
#define K_ESC 0x29
#define K_BKSP 0x2A
#define K_TAB 0x2B
#define K_F2 0x3B
#define K_DEL 0x4C
#define K_LEFT 0x50
#define K_UP 0x52

static mv_win_t *w;
static mv_ui_t *u;
mv_catalog_t *l10n_cat;                 /* О6.3: the texts' catalog "files" (ru: apps/files/ru.cat) */
static int32_t side, back_b, up_b, path_f, table, grid, status;
static int32_t cw = CW0, ch = CH0;
static mv_surface_t *ic16, *ic32;
static mv_port_t *watch, *watch2;         /* watch2: О23.3, SD2's trash while the Trash is shown */
#define WATCH_TYPE 0x6F01
#define DIR_TYPE 0x6F02                 /* Б1.2: mv_dir_watch's message, on the same port */

enum {
	M_OPEN = 11, M_NEWDIR, M_RENAME, M_TRASH, M_RESTORE, M_EMPTY, M_CLOSE, M_NEWWIN, M_PROPS,
	M_CUT = 21, M_COPY, M_PASTE, M_PASTEIN, M_CHOOSE, M_ALL,
	M_WITH = 100,                           /* + a program's index (opens.c): Открыть с помощью */
	M_LIST = 31, M_ICONS, M_HIDDEN, M_REFRESH,
	M_BACK = 41, M_UP, M_DISK, M_SD2, M_RAM, M_DOCS, M_PROGS, M_TRASHDIR,
	M_ABOUT = 51,
};
static struct mv_menu_item menu[] = {   /* the texts: menu_texts() at the start (the catalog's) */
	{ 0, 1, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_OPEN, 0, 1, 0, K_ENTER, 0, 0, 0 },
	{ 0, M_NEWDIR, 0, 1, 0, 0x11, MV_MOD_CTRL | MV_MOD_SHIFT, 0, 0 },
	{ 0, M_RENAME, 0, 1, 0, K_F2, 0, 0, 0 },
	{ 0, M_TRASH, 0, 1, 0, K_DEL, 0, 0, 0 },
	{ 0, M_RESTORE, MV_MENU_OFF, 1, 0, 0, 0, 0, 0 },
	{ 0, M_EMPTY, 0, 1, 0, 0, 0, 0, 0 },
	{ 0, 2, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_CLOSE, 0, 1, 0, 0x1A, MV_MOD_CTRL, 0, 0 },
	{ 0, 3, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_CUT, 0, 1, 0, 0x1B, MV_MOD_CTRL, 0, 0 },
	{ 0, M_COPY, 0, 1, 0, 0x06, MV_MOD_CTRL, 0, 0 },
	{ 0, M_PASTE, 0, 1, 0, 0x19, MV_MOD_CTRL, 0, 0 },
	{ 0, 9, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_ALL, 0, 1, 0, 0x04, MV_MOD_CTRL, 0, 0 },
	{ 0, 4, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_LIST, MV_MENU_CHECKED, 1, 0, 0x1E, MV_MOD_CTRL, 0, 0 },
	{ 0, M_ICONS, 0, 1, 0, 0x1F, MV_MOD_CTRL, 0, 0 },
	{ 0, 5, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_HIDDEN, 0, 1, 0, 0x0B, MV_MOD_CTRL, 0, 0 },
	{ 0, 60, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_REFRESH, 0, 1, 0, 0x3E, 0, 0, 0 },   /* Б1.2: F5 */
	{ 0, 6, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_BACK, 0, 1, 0, K_LEFT, MV_MOD_ALT, 0, 0 },
	{ 0, M_UP, 0, 1, 0, K_UP, MV_MOD_ALT, 0, 0 },
	{ 0, 7, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_DISK, 0, 1, 0, 0, 0, 0, 0 },
	{ "SD2", M_SD2, 0, 1, 0, 0, 0, 0, 0 },
	{ "RAM", M_RAM, 0, 1, 0, 0, 0, 0, 0 },
	{ 0, M_DOCS, 0, 1, 0, 0, 0, 0, 0 },
	{ 0, M_PROGS, 0, 1, 0, 0, 0, 0, 0 },
	{ 0, M_TRASHDIR, 0, 1, 0, 0, 0, 0, 0 },
	{ 0, 8, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_ABOUT, 0, 1, 0, 0, 0, 0, 0 },
};
static void menu_texts(void)
{
	menu[0].text = T(10, "File");
	menu[1].text = T(11, "Open");
	menu[2].text = T(12, "New folder");
	menu[3].text = T(13, "Rename");
	menu[4].text = T(14, "Move to Trash");
	menu[5].text = T(15, "Restore");
	menu[6].text = T(16, "Empty Trash");
	menu[8].text = T(17, "Close");
	menu[9].text = T(18, "Edit");
	menu[10].text = T(19, "Cut");
	menu[11].text = T(20, "Copy");
	menu[12].text = T(21, "Paste");
	menu[14].text = T(22, "Select all");
	menu[15].text = T(23, "View");
	menu[16].text = T(24, "As a list");
	menu[17].text = T(25, "As icons");
	menu[19].text = T(26, "Hidden files");
	menu[21].text = T(136, "Refresh");
	menu[22].text = T(27, "Go");
	menu[23].text = T(28, "Back");
	menu[24].text = T(29, "Up");
	menu[26].text = T(30, "Disk");
	menu[29].text = T(31, "Documents");
	menu[30].text = T(32, "Programs");
	menu[31].text = T(33, "Trash");
	menu[32].text = T(34, "Help");
	menu[33].text = T(35, "About");
}
static void say_ok(const char *title, const char *text)
{
	static const char *const ok[] = { "OK" };
	mv_ui_alert(u, title, text, ok, 1);
}

static void about(void)
{
	const char *const what[] = { T(134, "Disks, folders, the Trash"), 0 };
	mv_about_show(&(struct mv_about){ .title = T(35, "About"), .name = T(0, "Files"), .version = T(59, "Version %s"), .what = what });
}

/* ---------------------------------------------------------------- the folder */
char cur[FPATH] = "/disk";             /* the folder shown */
static char pto[FPATH];                 /* where a paste goes: the folder shown, or one in it (Вставить в папку) */
static char hist[NHIST][FPATH];         /* Назад */
static int nhist;
static int hidden, icons_view;
static int sort_col, sort_down;         /* 0 name, 1 size, 2 time */
struct ent *ents;
int32_t nent;
static int32_t *order, nshow;           /* the shown entries, sorted */
static struct mv_ui_row *rows;
static int32_t cap;                     /* of ents, order, rows: grown as a folder needs */
static int grow(int32_t n)
{
	if (n <= cap) return 1;
	int32_t c = cap ? cap : 128;
	while (c < n) c *= 2;
	if (c > MAXENT) c = MAXENT;
	struct ent *e = realloc(ents, sizeof *e * (size_t)c);
	if (e) ents = e;
	int32_t *o = realloc(order, sizeof *o * (size_t)c);
	if (o) order = o;
	struct mv_ui_row *r = realloc(rows, sizeof *r * (size_t)c);
	if (r) rows = r;
	if (!e || !o || !r) return 0;
	cap = c;
	return 1;
}
static char *pool;                      /* the names */
static uint32_t pool_n, pool_cap;
static int cut_off;                     /* more than MAXENT: the first ones only */

static int ent_cmp(const void *pa, const void *pb)
{
	const struct ent *a = &ents[*(const int32_t *)pa], *b = &ents[*(const int32_t *)pb];
	if (a->dir != b->dir) return a->dir ? -1 : 1;
	int r = 0;
	if (sort_col == 1 && !a->dir) r = a->bytes < b->bytes ? -1 : a->bytes > b->bytes;
	if (sort_col == 2) r = a->mtime < b->mtime ? -1 : a->mtime > b->mtime;
	if (!r) r = name_cmp(pool + a->name, pool + b->name);
	if (!r) r = a < b ? -1 : a > b;
	return sort_down ? -r : r;
}
int kind_of(const char *name, int dir)
{
	if (dir) return K_DIR;
	const char *e = strrchr(name, '.');
	if (!e) return K_DOC;
	e++;
	if (!strcasecmp(e, "mvx")) return K_PROG;
	if (!strcasecmp(e, "lua") || !strcasecmp(e, "bas")) return K_LUA;   /* О10.5: a BASIC program, the script's icon */
	if (!strcasecmp(e, "png") || !strcasecmp(e, "bmp") || !strcasecmp(e, "jpg") || !strcasecmp(e, "jpeg") || !strcasecmp(e, "gif")) return K_IMG;
	return K_DOC;
}
/* numbers written by hand: snprintf and gmtime cost ~2.5 ms a row on the 68000 (a folder of 300: 0.9 s) */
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
/* "N Б", "N КБ" (up), "X,Y МБ" / "N МБ" from 10 on, the same in ГБ; a no-break space (U+00A0) before the unit: a line
 * wraps not between them; b: 24 bytes at least */
#define NBSP "\xC2\xA0"
void size_text(char *b, uint32_t n, uint64_t v)
{
	char *o = b;
	(void)n;
	if (v < 1024) o = put_s(put_u(o, (uint32_t)v), T(36, "\xC2\xA0" "B"));
	else if (v < 1024 * 1024) o = put_s(put_u(o, ((uint32_t)v + 1023) >> 10), T(37, "\xC2\xA0" "KB"));
	else {
		int gb = v >= 1024ull * 1024 * 1024;
		uint32_t t = ((uint32_t)(gb ? v >> 20 : v >> 10) * 10 + 512) >> 10;   /* tenths */
		if (t >= 100) o = put_u(o, (t + 5) / 10);
		else { o = put_u(o, t / 10); o = put_s(o, T(38, ".")); *o++ = (char)('0' + t % 10); }
		o = put_s(o, gb ? T(39, "\xC2\xA0" "GB") : T(40, "\xC2\xA0" "MB"));
	}
	*o = 0;
}
/* "dd.mm.yyyy hh:mm" (UTC as the clock is: time zones in О6.3), "" for no time; b: 17 bytes at least */
static void date_text(char *b, int64_t t)
{
	if (t <= 0 || t > 0xFFFFFFFFll) { b[0] = 0; return; }
	static uint32_t last = 0xFFFFFFFFu;
	static char day[12];                    /* "dd.mm.yyyy " of the day last asked: a folder's files share days */
	uint32_t s = (uint32_t)t, days = s / 86400, r = s - days * 86400;
	if (days != last) {
		uint32_t z = days + 719468, era = z / 146097, doe = z - era * 146097;   /* civil from days (H. Hinnant) */
		uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
		uint32_t mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
		uint32_t y = yoe + era * 400 + (m <= 2);
		char *o = put2(day, d);
		*o++ = '.'; o = put2(o, m); *o++ = '.'; o = put_u(o, y); *o++ = ' '; *o = 0;
		last = days;
	}
	char *o = put_s(b, day);
	uint32_t mins = r / 60;
	o = put2(o, mins / 60); *o++ = ':'; o = put2(o, mins % 60);
	*o = 0;
}
static int all_trash(void) { return !strcasecmp(cur, TRASH); }   /* О23.3: the Trash: every volume's at once */
/* О34 (sketch o34-places.png): the place «Программы»: /disk/Programs and /sd2/malvina/Programs at once, a file of both
 * once (the card's: fs runs it), their folders one; cur is the image's path, the path field and the title name the place
 * («Программы › Games»). A typed /disk/Programs is that folder alone. Safe mode: the image's programs only. */
static int merged;                      /* cur is shown as «Программы» (or a folder of it) */
static int hmerged[NHIST];              /* of hist[] */
static char cur2[FPATH];                /* the folder shown with cur (SD2's trash, PROGS2's), "" none */
static int in_progs(const char *p) { size_t l = strlen(PROGS); return !strncasecmp(p, PROGS, l) && (!p[l] || p[l] == '/'); }
static int safe_mode(void)
{
	static int s = -1;
	if (s < 0) { struct mv_os_info oi = { .size = sizeof oi }; mv_os_info(&oi); s = (oi.boot_flags & MV_BOOT_SAFE) != 0; }
	return s;
}
static int second_of(const char *p, int m, char *o)   /* the folder shown with p: 1 (o), 0 none */
{
	if (!strcasecmp(p, TRASH)) { strcpy(o, TRASH2); return 1; }
	if (!m || !in_progs(p) || safe_mode()) return 0;
	return (size_t)snprintf(o, FPATH, "%s%s", PROGS2, p + strlen(PROGS)) < FPATH;
}
/* О23.3: two entries of the Trash may have one name (a volume each): an entry is known by its key, the name with KEY_SD
 * before it for SD2's; the names shown and typed stay plain */
#define KEY_SD '\1'
static const char *key_of(int32_t row) { const struct ent *e = &ents[order[row]]; return pool + e->name - e->sd; }
static const char *key_name(const char *key) { return key + (key[0] == KEY_SD); }
static const char *key_dir(const char *key) { return key[0] == KEY_SD ? cur2 : cur; }
static const char *key_in(const char *dir, const char *name)   /* the key of name in dir (cur or cur2) */
{
	static char k[FPATH + 1];
	if (cur2[0] && !strcasecmp(dir, cur2)) { k[0] = KEY_SD; snprintf(k + 1, sizeof k - 1, "%s", name); return k; }
	return name;
}
static int shown_ent(const struct ent *e)
{
	const char *n = pool + e->name;
	if (e->hide) return 0;
	if (all_trash() && !strcmp(n, ".info")) return 0;
	return hidden || (n[0] != '.' && !(e->attr & 6));
}

/* one folder read, after the entries there with sd: 0, or MV_E* (the old listing kept) */
static int32_t read_one(const char *path, int sd)
{
	int32_t d = mv_opendir(path);
	if (d < 0) return d;
	if (!sd) { nent = 0; pool_n = 0; cut_off = 0; }
	struct mv_dirent de = { .size = sizeof de };
	int32_t r;
	while ((r = mv_readdir(d, &de)) == 0) {
		if (nent == MAXENT || !grow(nent + 1)) { cut_off = 1; continue; }
		uint32_t l = (uint32_t)strlen(de.name) + 1 + (uint32_t)sd;
		if (pool_n + l > pool_cap) {
			uint32_t c = pool_cap ? pool_cap * 2 : 8192;
			while (c < pool_n + l) c *= 2;
			char *p = realloc(pool, c);
			if (!p) break;
			pool = p; pool_cap = c;
		}
		if (sd) pool[pool_n] = KEY_SD;
		memcpy(pool + pool_n + sd, de.name, l - (uint32_t)sd);
		int dir = (de.mode & MV_S_IFMT) == MV_S_IFDIR;
		ents[nent++] = (struct ent){ pool_n + (uint32_t)sd, de.attr, (uint8_t)dir, (uint8_t)kind_of(de.name, dir), (uint8_t)sd, de.bytes, de.mtime, 0, 0 };
		pool_n += l;
	}
	mv_close(d);
	return r == MV_ENOENT ? 0 : r;
}
/* the folder read again: 0, or MV_E* (the old listing kept); the Trash: SD2's too (no card, no trash there: none);
 * О34: m, a folder of «Программы»: PROGS2's too (one of the two is enough). two: the other folder, "" none */
static char *infos[2];                  /* О34: the Trash's .info texts (/disk's, SD2's) as read with it */
static int32_t read_dir(const char *path, int m, char *two)
{
	char o[FPATH];
	for (int k = 0; k < 2; k++) { free(infos[k]); infos[k] = 0; }
	if (!strcasecmp(path, TRASH)) { trash_info(TRASH, &infos[0]); trash_info(TRASH2, &infos[1]); }
	int has = second_of(path, m, o), prog = has && strcasecmp(path, TRASH);
	int32_t r = read_one(path, 0);
	if (!has) { if (r == 0 && two) two[0] = 0; return r; }
	if (r < 0 && r != MV_ENOENT) return r;
	if (r == MV_ENOENT) { nent = 0; pool_n = 0; cut_off = 0; }   /* no trash yet, a folder of the card's only: empty */
	int32_t n1 = nent, r2 = read_one(o, 1);
	if (prog && r == MV_ENOENT && r2 < 0) return r;   /* in neither */
	if (two) strcpy(two, o);
	for (int32_t i = n1; prog && i < nent; i++)
		for (int32_t j = 0; j < n1; j++) {
			if (ents[j].hide || strcasecmp(pool + ents[i].name, pool + ents[j].name)) continue;
			if (ents[i].dir && ents[j].dir) ents[i].hide = 1;   /* one folder: both ones' files in it */
			else if (!ents[i].dir && !ents[j].dir) { ents[j].hide = 1; ents[i].over = 1; }   /* the card's runs */
			break;
		}
	return 0;
}

/* ---------------------------------------------------------------- what is shown */
static char *texts;                     /* the table's rows: name \t size \t time */
static void sort_show(void)
{
	nshow = 0;
	for (int32_t k = 0; k < nent; k++) if (shown_ent(&ents[k])) order[nshow++] = k;
	qsort(order, (size_t)nshow, sizeof *order, ent_cmp);
}
static int32_t sel_of(const char *name)  /* the shown entry of that key, -1 */
{
	for (int32_t k = 0; name && k < nshow; k++) if (!strcmp(key_of(k), name)) return k;
	return -1;
}
/* OS-API 61 с: the selected rows (shown entries' indices, ascending): their count; sel_v holds them */
static int32_t *sel_v, sel_cap;
static int32_t sel_rows(void)
{
	if (sel_cap < nshow) {
		int32_t *b = realloc(sel_v, sizeof *b * (size_t)nshow);
		if (!b) return 0;
		sel_v = b; sel_cap = nshow;
	}
	int32_t n = mv_ui_marked(u, icons_view ? grid : table, sel_v, (uint32_t)nshow);
	return n < 0 ? 0 : n > nshow ? nshow : n;
}
/* the selected names kept ("a\0b\0"), to be selected again after the rows change (a sort, the view, a paste) */
static char *names_of_sel(int32_t *n)
{
	*n = sel_rows();
	uint32_t l = 1;
	for (int32_t k = 0; k < *n; k++) l += (uint32_t)strlen(key_of(sel_v[k])) + 1;
	char *b = malloc(l), *o = b;
	if (!b) { *n = 0; return 0; }
	for (int32_t k = 0; k < *n; k++) { strcpy(o, key_of(sel_v[k])); o += strlen(o) + 1; }
	return b;
}
static void mark_names(const char *b, int32_t n)   /* those of them shown selected too */
{
	for (int32_t k = 0; b && k < n; k++, b += strlen(b) + 1) {
		int32_t r = sel_of(b);
		if (r >= 0) mv_ui_mark(u, icons_view ? grid : table, r, 1);
	}
}
/* the programs' own icons (icons.c): their places in the surfaces after the kinds' row, read while no event waits */
static const char *ent_dir(const struct ent *e) { return e->sd ? cur2 : cur; }
int ic_path(int32_t k, char *p, uint32_t size)
{
	return k < nent && (size_t)snprintf(p, size, "%s/%s", ent_dir(&ents[k]), pool + ents[k].name) < size;
}
void ic_show(int i, const uint16_t *i16, const uint16_t *i32)
{
	mv_put(ic16, 16 * (i % 16), 16 * (1 + i / 16), i16 ? i16 : ficon16[K_PROG], 16, 16, 32, MV_FMT_ARGB4444);
	mv_put(ic32, 32 * (i % 16), 32 * (1 + i / 16), i32 ? i32 : ficon32[K_PROG], 32, 32, 64, MV_FMT_ARGB4444);
}
void ic_pixels(int i, uint16_t *i16, uint16_t *i32)
{
	mv_get(ic16, &(mv_rect_t){ (int16_t)(16 * (i % 16)), (int16_t)(16 * (1 + i / 16)), 16, 16 }, i16, 32);
	mv_get(ic32, &(mv_rect_t){ (int16_t)(32 * (i % 16)), (int16_t)(32 * (1 + i / 16)), 32, 32 }, i32, 64);
}
static void ic_rows(void)               /* rows[] made: the programs' places */
{
	ic_begin(cur);
	for (int32_t k = 0; k < nshow; k++) {
		const struct ent *e = &ents[order[k]];
		int i = e->kind == K_PROG ? ic_place(order[k], ent_dir(e), pool + e->name, (uint32_t)e->bytes, (uint32_t)e->mtime) : -1;
		if (i >= 0) rows[k].icon = 16 + i;
	}
}
static int ic_new;                      /* read ones not drawn yet */
static int ic_idle(void)                /* 1: the rows drawn */
{
	static uint64_t drawn;
	if (ic_step()) ic_new = 1;
	if (!ic_new || (ic_left() && mv_time_us() - drawn < 250000)) return 0;
	ic_new = 0;
	mv_ui_show(u, icons_view ? grid : table, 1);    /* shown as it is: drawn, its scroll kept */
	drawn = mv_time_us();
	return 1;
}
static void put_rows(int32_t sel)
{
	free(texts);
	texts = malloc(pool_n + (uint32_t)nshow * 40u + 1);
	uint32_t at = 0;
	for (int32_t k = 0; texts && k < nshow; k++) {
		const struct ent *e = &ents[order[k]];
		char sz[24] = "", dt[24];
		if (!e->dir) size_text(sz, sizeof sz, e->bytes);
		date_text(dt, e->mtime);
		rows[k] = (struct mv_ui_row){ texts + at, e->sd ? "SD2" : 0, e->kind, e->sd ? MV_UI_ROW_TAG : 0 };   /* О34: the card's marked */
		char *o = put_s(texts + at, pool + e->name);
		*o++ = '\t'; o = put_s(o, sz); *o++ = '\t'; o = put_s(o, dt); *o++ = 0;
		at = (uint32_t)(o - texts);
	}
	if (!texts) nshow = 0;
	ic_rows();
	int32_t el = icons_view ? grid : table;
	if (icons_view)                         /* the grid: the names only, in place after the first tab */
		for (int32_t k = 0; k < nshow; k++) { char *t = strchr(rows[k].text, '\t'); if (t) *t = 0; }
	mv_ui_rows(u, el, rows, (uint32_t)nshow);
	mv_ui_set(u, el, sel < 0 && nshow ? 0 : sel);
}
static struct mv_volume vinfo[3];
static int vknown[3];
static int vol_of(const char *p)        /* 0 /disk, 1 /sd2, 2 /ram, -1 */
{
	static const char *const m[3] = { "/disk", "/sd2", "/ram" };
	for (int k = 0; k < 3; k++) {
		size_t l = strlen(m[k]);
		if (!strncasecmp(p, m[k], l) && (p[l] == 0 || p[l] == '/')) return k;
	}
	return -1;
}
static void menu_states(void);
/* О34: one entry of «Программы», of the Trash selected: where it is, where it came from (sketch o34-places.png); the
 * trashes' .info read with the folder (infos), not at every move of the cursor */
static int where_text(char *s, size_t size, const struct ent *e)
{
	const char *nm = pool + e->name;
	if (all_trash()) {
		char old[FPATH];
		int has = trash_note(infos[e->sd], nm, old);
		char *sl = has ? strrchr(old, '/') : 0;
		if (sl) { if (sl == old) sl[1] = 0; else *sl = 0; }
		if (e->sd) return snprintf(s, size, has ? T(145, "%s — on SD2, from %s") : T(146, "%s — on SD2"), nm, old);
		return has ? snprintf(s, size, T(147, "%s — from %s"), nm, old) : 0;
	}
	if (!e->sd) return 0;
	return snprintf(s, size, e->over ? T(148, "%s — on SD2: %s, over the image's version") : T(149, "%s — on SD2: %s"), nm, cur2);
}
static void status_set(void)
{
	char s[2 * FPATH + 200], a[24], b[24];
	int n = 0;
#define CLAMP() (n = n < 0 ? 0 : n >= (int)sizeof s ? (int)sizeof s - 1 : n)
	int32_t ns = sel_rows(), sd = 0;
	if (ns == 1 && cur2[0] && (n = where_text(s, sizeof s, &ents[order[sel_v[0]]])) > 0) {
		CLAMP();
		for (int32_t k = 0; k < nshow; k++) sd += ents[order[k]].sd;
		n += snprintf(s + n, sizeof s - (size_t)n, " · %ld %s", (long)nshow, P(42, nshow, "object", "objects"));
		CLAMP();
		if (all_trash() && sd) snprintf(s + n, sizeof s - (size_t)n, T(150, " (%ld on SD2)"), (long)sd);
		mv_ui_text(u, status, s);
		menu_states();
		return;
	}
	n = 0;
	if (!nshow) n = snprintf(s, sizeof s, "%s", T(41, "empty"));
	else n = snprintf(s, sizeof s, "%ld %s", (long)nshow, P(42, nshow, "object", "objects"));
	CLAMP();
	if (ns == 1) {
		const struct ent *e = &ents[order[sel_v[0]]];
		if (e->dir) n += snprintf(s + n, sizeof s - (size_t)n, "%s", T(45, ", a folder selected"));
		else { size_text(a, sizeof a, e->bytes); n += snprintf(s + n, sizeof s - (size_t)n, T(46, ", 1 selected (%s)"), a); }
		CLAMP();
	} else if (ns > 1) {                    /* OS-API 61 с: the files' size (the folders: none) */
		uint64_t by = 0;
		int files = 0;
		for (int32_t k = 0; k < ns; k++) if (!ents[order[sel_v[k]]].dir) { by += ents[order[sel_v[k]]].bytes; files = 1; }
		size_text(a, sizeof a, by);
		n += snprintf(s + n, sizeof s - (size_t)n, files ? T(47, ", %ld selected (%s)") : T(48, ", %ld selected"), (long)ns, a);
		CLAMP();
	}
	if (cut_off) n += snprintf(s + n, sizeof s - (size_t)n, T(49, " (the first %d shown)"), MAXENT);
	CLAMP();
#undef CLAMP
	int vo = vol_of(cur);
	if (vo >= 0 && vknown[vo] && (vinfo[vo].flags & MV_VOL_PRESENT)) {
		size_text(a, sizeof a, vinfo[vo].free_bytes);
		size_text(b, sizeof b, vinfo[vo].total_bytes);
		snprintf(s + n, sizeof s - (size_t)n, T(50, " · %s free of %s"), a, b);
	}
	mv_ui_text(u, status, s);
	menu_states();
}
static void line(void)                  /* the status line's rule: on the page, after ui's drawing */
{
	mv_fill(mv_win_surface(w), &(mv_rect_t){ 0, (int16_t)(ch - 22), (int16_t)cw, 1 }, LINE_C);
	mv_win_update(w, &(mv_rect_t){ 0, (int16_t)(ch - 22), (int16_t)cw, 1 });
}

/* the side list: ТОМА (Диск, SD2, RAM: free space once known), МЕСТА (Документы, Программы, Корзина) */
enum { S_DISK = 1, S_SD2, S_RAM, S_DOCS = 5, S_PROGS, S_TRASH };
static const char *const place[] = { [S_DISK] = "/disk", [S_SD2] = "/sd2", [S_RAM] = "/ram", [S_DOCS] = MV_DOCS_DISK, [S_PROGS] = PROGS, [S_TRASH] = TRASH };
static const char *place_at(int k) { return k == S_DOCS ? mv_docs_dir() : place[k]; }
static void side_set(void)
{
	static char sub[3][40];
	for (int k = 0; k < 3; k++) {
		char a[24];
		if (!vknown[k]) strcpy(sub[k], k == 1 ? "" : "…");
		if (vknown[k] && !(vinfo[k].flags & MV_VOL_PRESENT)) snprintf(sub[k], sizeof sub[k], "%s", T(51, "no card"));
		else if (vknown[k]) { size_text(a, sizeof a, vinfo[k].free_bytes); snprintf(sub[k], sizeof sub[k], T(52, "%s free"), a); }
	}
	int sd_off = !vknown[1] || !(vinfo[1].flags & MV_VOL_PRESENT);
	if (!vknown[1]) strcpy(sub[1], "…");
	struct mv_ui_row r[8] = {
		{ T(53, "VOLUMES"), 0, -1, MV_UI_ROW_HEAD }, { T(30, "Disk"), sub[0], K_DISK, 0 }, { "SD2", sub[1], K_SD, sd_off ? MV_UI_ROW_OFF : 0 },
		{ "RAM", sub[2], K_RAM, 0 }, { T(54, "PLACES"), 0, -1, MV_UI_ROW_HEAD }, { T(31, "Documents"), 0, K_DIR, 0 },
		{ T(32, "Programs"), 0, K_DIR, 0 }, { T(33, "Trash"), 0, K_TRASHV, 0 },
	};
	mv_ui_rows(u, side, r, 8);
	int s = merged ? S_PROGS : -1;          /* О34: «Программы» only as the place; a typed /disk/Programs: Диск */
	if (!strncasecmp(cur, TRASH2 "/", sizeof TRASH2)) s = S_TRASH;   /* a folder of the Trash */
	for (int k = S_TRASH; k >= S_DOCS && s < 0; k--) {
		if (k == S_PROGS) continue;
		const char *at = place_at(k);
		size_t l = strlen(at);
		if (!strncasecmp(cur, at, l) && (cur[l] == 0 || cur[l] == '/')) s = k;
	}
	if (s < 0) { int vo = vol_of(cur); s = vo < 0 ? -1 : S_DISK + vo; }
	mv_ui_set(u, side, s);
	mv_win_menu_state(w, M_SD2, sd_off ? MV_MENU_OFF : 0);
}
static void vol_read(void)              /* after the first frame: may be slow the first time on FAT32 */
{
	for (int k = 0; k < 3; k++) {
		vinfo[k].size = sizeof vinfo[k];
		vknown[k] = mv_volume_info((uint32_t)k + 1, &vinfo[k]) == 0;
	}
	side_set();
	status_set();
}

static int in_field;
static int trash_top(void)              /* cur is a volume's trash */
{
	char t[FPATH];
	return trash_of(t, cur) && !strcasecmp(cur, t);
}
static void menu_states(void)           /* the plain keys are the path field's while it is typed into */
{
	int many = sel_rows() > 1;              /* OS-API 61 с: Открыть, Переименовать: one only */
	mv_win_menu_state(w, M_OPEN, in_field || many ? MV_MENU_OFF : 0);
	mv_win_menu_state(w, M_TRASH, in_field ? MV_MENU_OFF : 0);
	mv_win_menu_state(w, M_RENAME, in_field || many || trash_top() ? MV_MENU_OFF : 0);   /* in the trash: .info knows the names */
	mv_win_menu_state(w, M_RESTORE, !in_field && trash_top() ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, M_CUT, !in_field && trash_top() ? MV_MENU_OFF : 0);    /* out of the trash: Восстановить */
	mv_win_menu_state(w, M_PASTE, !in_field && in_a_trash(cur) ? MV_MENU_OFF : 0);   /* into it: В корзину */
}
/* ---------------------------------------------------------------- going */
#define PSEP " \xE2\x80\xBA "              /* О34: «Программы › Games» */
static const char *shown_path(void)     /* the path field's, the title's: cur, О34: a place's name */
{
	static char t[FPATH + 64];
	if (all_trash()) return T(33, "Trash");
	if (!merged) return cur;
	size_t l = (size_t)snprintf(t, sizeof t, "%s", T(32, "Programs"));
	for (const char *s = cur + strlen(PROGS); *s == '/' && l < sizeof t; ) {
		const char *e = strchr(s + 1, '/');
		int n = e ? (int)(e - s - 1) : (int)strlen(s + 1);
		l += (size_t)snprintf(t + l, sizeof t - l, PSEP "%.*s", n, s + 1);
		s += 1 + n;
	}
	return t;
}
/* О34: a place typed: «Корзина», «Программы», «Программы › Games» (or «Программы/Games»): 1, o its path */
static int typed_place(const char *p, char *o)
{
	while (*p == ' ') p++;
	if (!strcmp(p, T(33, "Trash"))) { strcpy(o, TRASH); return 1; }
	const char *pr = T(32, "Programs");
	size_t l = strlen(pr), n = strlen(PROGS);
	if (strncmp(p, pr, l)) return 0;
	strcpy(o, PROGS);
	for (p += l; *p; ) {
		while (*p == ' ') p++;
		if (!strncmp(p, "\xE2\x80\xBA", 3)) p += 3;
		else if (*p == '/') p++;
		else if (*p) return 0;
		while (*p == ' ') p++;
		const char *e = p;
		while (*e && *e != '/' && strncmp(e, "\xE2\x80\xBA", 3)) e++;
		const char *t = e;
		while (t > p && t[-1] == ' ') t--;
		if (t == p) { if (*e) return 0; break; }
		if (n + 1 + (size_t)(t - p) >= FPATH) return 0;
		o[n++] = '/'; memcpy(o + n, p, (size_t)(t - p)); n += (size_t)(t - p); o[n] = 0;
		p = e;
	}
	return 1;
}
static void title_set(void)
{
	char t[FPATH + 80];
	snprintf(t, sizeof t, "%s — %s", T(0, "Files"), shown_path());
	mv_win_title(w, t);
	mv_ui_text(u, path_f, shown_path());
}
/* Б1.2: the folder shown read again (mv_dir_watch's message, F5): the same listing - nothing redrawn; else the rows
 * again, the selected names selected, the cursor on its name (in view); the folder gone: the nearest one above it */
static uint32_t list_sum(void)
{
	uint32_t h = 2166136261u ^ (uint32_t)nent;
	for (int32_t k = 0; k < nent; k++) {
		const struct ent *e = &ents[k];
		for (const char *c = pool + e->name; *c; c++) { h ^= (uint8_t)*c; h *= 16777619u; }
		uint32_t v[4] = { e->attr | (uint32_t)e->dir << 8 | (uint32_t)e->sd << 9, (uint32_t)e->bytes, (uint32_t)e->mtime, (uint32_t)(e->mtime >> 32) };
		for (int i = 0; i < 4; i++) { h ^= v[i]; h *= 16777619u; }
	}
	return h;
}
static int32_t go(const char *path, int remember, const char *select);
static void refresh(void)
{
	int32_t el = icons_view ? grid : table, at = mv_ui_get(u, el), n;
	char cn[FPATH] = "";
	if (at >= 0 && at < nshow) strcpy(cn, key_of(at));
	char *names = names_of_sel(&n);
	uint32_t before = list_sum();
	if (read_dir(cur, merged, cur2) < 0) {  /* gone: up to one that is there */
		char p[FPATH];
		strcpy(p, cur);
		char *s;
		int r = -1;
		while (r < 0 && (s = strrchr(p, '/')) && s > p) { *s = 0; r = go(p, 0, 0); }
		if (r < 0) go("/disk", 0, 0);
		free(names);
		return;
	}
	if (list_sum() == before) { free(names); return; }
	sort_show();
	put_rows(sel_of(cn));
	mark_names(names, n);
	status_set();
	free(names);
}
static int32_t go_m(const char *path, int m, int remember, const char *select);
static int32_t go(const char *path, int remember, const char *select)   /* «Программы» kept while in it */
{
	return go_m(path, merged && in_progs(path), remember, select);
}
static int32_t go_m(const char *path, int m, int remember, const char *select)
{
	char p[FPATH];
	if (strlen(path) >= sizeof p) return MV_EINVAL;
	strcpy(p, path);
	size_t l = strlen(p);
	while (l > 1 && p[l - 1] == '/') p[--l] = 0;
	char key[FPATH + 1];
	if (!strcasecmp(p, TRASH2)) {           /* О23.3: SD2's trash is shown in the Trash */
		strcpy(p, TRASH);
		if (select) { snprintf(key, sizeof key, "%c%s", KEY_SD, select); select = key; }
	}
	if (!strcasecmp(p, MV_DOCS_DISK)) mv_mkdir(p, 0755);   /* made at its first opening */
	char old[FPATH], two[FPATH];
	strcpy(old, cur);
	m = m && in_progs(p);
	int32_t r = read_dir(p, m, two);
	if (r < 0) { read_dir(cur, merged, cur2); return r; }
	if (remember && (strcmp(old, p) || m != merged)) {
		if (nhist == NHIST) { memmove(hist[0], hist[1], sizeof hist[0] * (NHIST - 1)); memmove(hmerged, hmerged + 1, sizeof hmerged[0] * (NHIST - 1)); nhist--; }
		hmerged[nhist] = merged;
		strcpy(hist[nhist++], old);
	}
	strcpy(cur, p);
	strcpy(cur2, two);
	merged = m;
	if (watch) mv_dir_watch(watch, DIR_TYPE, cur);   /* Б1.2: its changes by others (no trash yet: none) */
	if (watch2) mv_dir_watch(watch2, DIR_TYPE, cur2[0] ? cur2 : 0);   /* a port watches one folder: the other one's */
	sort_show();
	put_rows(sel_of(select));
	title_set();
	side_set();
	status_set();
	mv_win_menu_state(w, M_BACK, nhist ? 0 : MV_MENU_OFF);
	mv_ui_enable(u, back_b, nhist != 0);
	int root = vol_of(cur) >= 0 && !strchr(cur + 1, '/');
	mv_win_menu_state(w, M_UP, root ? MV_MENU_OFF : 0);
	mv_ui_enable(u, up_b, !root);
	menu_states();
	return 0;
}
static void go_say_m(const char *path, int m, int remember, const char *select)
{
	int32_t r = go_m(path, m, remember, select);
	if (r == MV_ENOMEDIUM) say_ok(T(0, "Files"), T(55, "No card."));
	else if (r < 0) say_ok(T(0, "Files"), T(56, "No such folder."));
}
static void go_say(const char *path, int remember, const char *select) { go_say_m(path, merged && in_progs(path), remember, select); }
static int card_in(void) { return vknown[1] && (vinfo[1].flags & MV_VOL_PRESENT); }
static void up(void)
{
	if (merged && !strcasecmp(cur, PROGS)) {   /* О34: «Программы» -> /sd2/malvina (no card, safe mode: /disk) */
		int sd = card_in() && !safe_mode();
		go_say_m(sd ? SD2_HOME : "/disk", 0, 1, "Programs");
		return;
	}
	char *s = strrchr(cur, '/');
	if (!s || s == cur || vol_of(cur) < 0 || !strchr(cur + 1, '/')) return;
	char name[FPATH], p[FPATH];
	strcpy(name, s + 1);
	memcpy(p, cur, (size_t)(s - cur));
	p[s - cur] = 0;
	go_say(p, 1, name);
}
static void back(void)
{
	if (!nhist) return;
	char p[FPATH], name[FPATH] = "";
	strcpy(p, hist[--nhist]);
	int m = hmerged[nhist];
	size_t l = strlen(p);                   /* back to a parent: the folder we were in selected */
	if (!strncasecmp(cur, p, l) && cur[l] == '/') { const char *s = cur + l + 1, *e = strchr(s, '/'); size_t n = e ? (size_t)(e - s) : strlen(s); memcpy(name, s, n); name[n] = 0; }
	if (go_m(p, m, 0, name) < 0) go_say_m("/disk", 0, 0, 0);
}
/* a file opened (OS-API 61 ж): .mvx started; .lua / .bas / .sh / a text in the terminal (-hold: its window stays;
 * О11.5: .lua, .bas -quiet: hidden until the program writes, a program with windows has no terminal for nothing);
 * a picture: not yet (no viewer); a file with NUL bytes in its first 512: not a text */
static int32_t run(const char *const *av, const char *path)
{
	const char *wd = merged && cur2[0] && !exists(cur) ? cur2 : cur;   /* О34: a folder of the card's only: there */
	struct mv_exec x = { sizeof x, path, av, 0, wd, { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
/* О15.3: why a program does not start, from mv_exec's code */
static void say_nostart(const char *name, int32_t r)
{
	char what[FPATH + 128];
	const char *why = r == MV_ENOMEM ? T(137, "not enough memory. Close a program and try again.")
		: r == MV_ELIBBAD ? T(138, "a library it needs is missing or too old.")
		: r == MV_ENOEXEC ? T(139, "the program is damaged or stopped while loading.")
		: r == MV_ENOENT ? T(140, "the file is not found.") : 0;
	if (why) snprintf(what, sizeof what, T(141, "\"%s\" does not start: %s"), name, why);
	else snprintf(what, sizeof what, T(142, "\"%s\" does not start (error %d)."), name, (int)r);
	say_ok(T(0, "Files"), what);
}
static int32_t head(const char *p, uint8_t *b, uint32_t n)   /* the first n bytes: how many, MV_E* */
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), r = fd < 0 ? fd : mv_read(fd, b, n);
	if (fd >= 0) mv_close(fd);
	return r;
}
static int is_text(const char *p)
{
	uint8_t b[512];
	int32_t n = head(p, b, sizeof b);
	return n < 0 ? -1 : !memchr(b, 0, (size_t)n);
}
static const char *ext_of(const char *name)   /* after the last dot ("" none; ".profile": none) */
{
	const char *d = strrchr(name, '.');
	return d && d != name ? d + 1 : "";
}
static void open_with(int k, const char *p, const char *name)   /* OS-API 61 р: by program k, as it says */
{
	char what[FPATH + 64];
	const struct prog *g = prog_at(k);
	const char *v = prog_verb(k, ext_of(name));
	if (!g || !v) return;
	if (!strcmp(v, "show")) {               /* a text only */
		int t = is_text(p);
		if (t < 0) { say_ok(T(0, "Files"), T(57, "The file cannot be read.")); return; }
		if (!t) { snprintf(what, sizeof what, T(58, "\"%s\" is not a text: nothing to open it with."), name); say_ok(T(0, "Files"), what); return; }
	}
	int32_t r;
	if (!strcmp(v, "open")) r = mv_app_open(g->path, p);
	else { const char *av[] = { g->path, !strcmp(v, "show") ? "--show" : "--run", p, 0 }; r = run(av, g->path); }
	if (r < 0) say_nostart(g->name, r);
}
enum { Q_DELETE = 1, Q_EMPTY, Q_GOON, Q_BARE };
static int32_t q_id = -1;
static int q_kind;
static char q_bare[FPATH];
static void ask(int kind, const char *title, const char *text, const char *yes)
{
	const char *b[] = { yes, T(74, "Cancel") };
	q_kind = kind;
	q_id = mv_ui_alert(u, title, text, b, 2);
}
static void open_file(const char *p, int kind, const char *name)
{
	char what[FPATH + 256];
	if (kind != K_PROG && kind != K_DIR) {   /* OS-API 61 р: the program for its type */
		int k = prog_default(ext_of(name));
		if (k >= 0) { open_with(k, p, name); return; }
	}
	if (kind == K_PROG) {
		const char *av[] = { p, 0 };
		uint8_t m[4];                   /* the magic first: mv_exec of a big file that is not MVX2 reads it all (~3 s for 2 MB) */
		int32_t r = head(p, m, 4);
		if (r < 0 && r != MV_EIO) { say_nostart(name, r); return; }   /* О15.3: no memory / descriptors is not "not a program" */
		uint32_t magic = r == 4 ? (uint32_t)m[0] << 24 | (uint32_t)m[1] << 16 | (uint32_t)m[2] << 8 | m[3] : 0;
		if (magic == MVX1_MAGIC) {      /* correction 91: for the bare machine, instead of the system */
			if (q_id >= 0) return;
			strcpy(q_bare, p);
			snprintf(what, sizeof what, T(143, "\"%s\" takes the whole machine: Malvina closes, what is not saved is lost. F12 brings Malvina back."), name);
			ask(Q_BARE, T(0, "Files"), what, T(144, "Start"));
			return;
		}
		if (magic != MVX2_MAGIC) { snprintf(what, sizeof what, T(60, "\"%s\" does not start: it is not a Malvina program."), name); say_ok(T(0, "Files"), what); return; }
		if ((r = run(av, p)) < 0) say_nostart(name, r);
		return;
	}
	if (kind == K_IMG) { say_ok(T(0, "Files"), T(61, "Pictures cannot be opened yet.")); return; }
	size_t l = strlen(name);
	int sh = l > 3 && !strcasecmp(name + l - 3, ".sh"), cat = kind != K_LUA && !sh;
	int bas = l > 4 && !strcasecmp(name + l - 4, ".bas");
	const char *cmd = bas ? BIN "/basic.mvx" : kind == K_LUA ? BIN "/lua.mvx" : sh ? BIN "/sh.mvx" : BIN "/cat.mvx";
	if (cat) {                              /* a text only */
		int t = is_text(p);
		if (t < 0) { say_ok(T(0, "Files"), T(57, "The file cannot be read.")); return; }
		if (!t) { snprintf(what, sizeof what, T(58, "\"%s\" is not a text: nothing to open it with."), name); say_ok(T(0, "Files"), what); return; }
	}
	const char *av[] = { TERM, bas || kind == K_LUA ? "-quiet" : "-hold", cmd, p, 0 };   /* О11.5: hidden until it writes */
	if (run(av, TERM) < 0) say_ok(T(0, "Files"), T(62, "The Terminal does not start."));
}
static void open_sel(void)
{
	if (sel_rows() != 1) return;            /* several: Открыть is off (Enter too) */
	int32_t v = sel_v[0];
	const struct ent *e = &ents[order[v]];
	char p[FPATH];
	if (!join(p, merged && (e->dir || e->kind == K_PROG) ? cur : key_dir(key_of(v)), pool + e->name)) return;   /* О34: a program, a folder of the card's by the image's name (fs runs the card's); a file: its own path (saved there) */
	if (e->dir) { go_say(p, 1, 0); return; }
	open_file(p, e->kind, pool + e->name);
}
static void view(int as_icons)
{
	char name[FPATH] = "";
	int32_t v = mv_ui_get(u, icons_view ? grid : table), nk;
	if (v >= 0 && v < nshow) strcpy(name, key_of(v));
	char *kept = names_of_sel(&nk);
	icons_view = as_icons;
	mv_ui_show(u, table, !as_icons);
	mv_ui_show(u, grid, as_icons);
	mv_ui_rows(u, as_icons ? table : grid, 0, 0);   /* only the shown one filled */
	put_rows(sel_of(name));
	mark_names(kept, nk);
	free(kept);
	mv_ui_focus(u, as_icons ? grid : table);
	mv_win_menu_state(w, M_LIST, as_icons ? 0 : MV_MENU_CHECKED);
	mv_win_menu_state(w, M_ICONS, as_icons ? MV_MENU_CHECKED : 0);
	status_set();
}
static void columns(void)
{
	struct mv_ui_col c[3] = { { T(63, "Name"), 0, 0 }, { T(64, "Size"), 80, MV_UI_COL_RIGHT }, { T(65, "Modified"), 130, 0 } };
	c[sort_col].flags |= sort_down ? MV_UI_COL_DOWN : MV_UI_COL_UP;
	mv_ui_columns(u, table, c, 3);
}
static void resort(int col, int down)
{
	char name[FPATH] = "";
	int32_t v = mv_ui_get(u, icons_view ? grid : table), nk;
	if (v >= 0 && v < nshow) strcpy(name, key_of(v));
	char *kept = names_of_sel(&nk);
	sort_col = col; sort_down = down;
	columns();
	sort_show();
	put_rows(sel_of(name));
	mark_names(kept, nk);
	free(kept);
}

/* the path field: while it has the focus the plain keys are its (their menu items off), Esc / Tab back */
static void field_mode(int on)
{
	if (on == in_field) return;
	in_field = on;
	menu_states();
	if (on) mv_ui_focus(u, path_f);
	else { mv_ui_text(u, path_f, shown_path()); mv_ui_focus(u, icons_view ? grid : table); }
}

/* ---------------------------------------------------------------- slice 3: a name asked, the trash (sketch o6-files-dlg.png) */
static int sel_path(char *p)            /* the selected entry's path: 1, 0 none */
{
	return sel_rows() == 1 && join(p, key_dir(key_of(sel_v[0])), key_name(key_of(sel_v[0])));
}
static int sel_name(char *o)            /* the selected entry's name: 1, 0 none or several */
{
	if (sel_rows() != 1) return 0;
	strcpy(o, pool + ents[order[sel_v[0]]].name);
	return 1;
}
static void say_err(const char *what, const char *name, int32_t r)
{
	char b[FPATH + 96];
	const char *why = r == MV_ENOSPC ? T(66, "no room") : r == MV_EACCES || r == MV_EPERM ? T(67, "no access") : r == MV_ENOMEDIUM ? T(68, "the card is out")
	                : r == MV_ENOTEMPTY ? T(69, "the folder is not empty") : T(70, "an error");
	snprintf(b, sizeof b, T(71, "\"%s\" %s: %s."), name, what, why);
	say_ok(T(0, "Files"), b);
}
/* Новая папка / Переименовать: a dialog window 380 x 132 in the middle of Files' (A, B): a label, the name (all
 * selected; renaming: without its extension), Отмена and the action (Enter); a bad / taken name: an alert over it,
 * the dialog stays */
enum { DLG_NEW = 1, DLG_REN, DLG_WITH };
static struct {
	mv_win_t *w; mv_ui_t *u; int kind; int32_t field, ok, cancel; char old[FPATH], dir[FPATH];   /* dir: where (О34: cur or cur2) */
	int32_t check; int with[PROGS_MAX], nwith; char path[FPATH]; mv_surface_t *ics;   /* DLG_WITH: «Чем открыть» */
} D;
#define DW 378                          /* its content */
#define DH 106
static void dlg_close(void)
{
	if (!D.w) return;
	mv_ui_free(D.u);
	mv_win_close(D.w);
	if (D.ics) mv_surface_free(D.ics);
	D.w = 0; D.u = 0; D.ics = 0;
}
static void dlg_open(int kind, const char *dir, const char *name)
{
	if (D.w) return;
	mv_rect_t c;
	if (mv_win_rect(w, &c, 0) < 0) return;
	const char *title = kind == DLG_NEW ? T(12, "New folder") : T(13, "Rename");
	struct mv_win_new wn = { sizeof wn, title, (int16_t)(c.x + (c.w - DW) / 2), (int16_t)(c.y + (c.h - DH) / 2), DW, DH,
	                         MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW | MV_WIN_HIDDEN, MV_FMT_RGB565, 255, 0, 0 };
	if (!(D.w = mv_win_open(&wn))) return;
	if (!(D.u = mv_ui_new(D.w))) { mv_win_close(D.w); D.w = 0; return; }
	D.kind = kind;
	strcpy(D.old, name);
	strcpy(D.dir, dir);
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_LABEL, 0, 16, 11, 0, 16, 0, 0, 0, kind == DLG_NEW ? T(72, "Folder name:") : T(73, "New name:"), 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_FIELD, 0, 16, 34, DW - 32, 0, 0, 0, 0, name, 0, 0, 255, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_CANCEL, DW - 13 - 120 - 10 - 100, 67, 100, 0, 0, 0, 0, T(74, "Cancel"), 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT, DW - 13 - 120, 67, 120, 0, 0, 0, 0, kind == DLG_NEW ? T(75, "Create") : T(13, "Rename"), 0, 0, 0, 0 },
	};
	int32_t lab = mv_ui_add(D.u, &it[0]);
	(void)lab;
	D.field = mv_ui_add(D.u, &it[1]);
	D.cancel = mv_ui_add(D.u, &it[2]);
	D.ok = mv_ui_add(D.u, &it[3]);
	mv_ui_focus(D.u, D.field);              /* all selected */
	const char *dot = strrchr(name, '.');
	if (kind == DLG_REN && dot && dot != name) {   /* the extension left out of the selection: Shift+Left over it */
		struct mv_event k = { .size = sizeof k };
		struct mv_ui_act a = { .size = sizeof a };
		k.type = MV_EV_KEY_DOWN; k.win = D.w; k.key = 0x50; k.mods = MV_MOD_SHIFT;
		for (const char *p = dot; *p; p++) if (((uint8_t)*p & 0xC0) != 0x80) mv_ui_event(D.u, &k, &a);
	}
	mv_ui_draw(D.u);
	mv_win_show(D.w, 2);
}
#define WW 398                          /* «Чем открыть» (sketch o6-files-openwith.png): its content */
#define WH 236
static void with_open(const char *p, const char *name)   /* OS-API 61 р: the programs that say its type */
{
	if (D.w) return;
	const char *ext = ext_of(name);
	mv_rect_t c;
	if (!*ext || mv_win_rect(w, &c, 0) < 0) return;
	struct mv_win_new wn = { sizeof wn, T(76, "Choose a program"), (int16_t)(c.x + (c.w - WW) / 2), (int16_t)(c.y + (c.h - WH) / 2), WW, WH,
	                         MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW | MV_WIN_HIDDEN, MV_FMT_RGB565, 255, 0, 0 };
	if (!(D.w = mv_win_open(&wn))) return;
	if (!(D.u = mv_ui_new(D.w))) { mv_win_close(D.w); D.w = 0; return; }
	D.kind = DLG_WITH;
	strcpy(D.old, name);
	strcpy(D.path, p);
	D.nwith = progs_for(ext, D.with, PROGS_MAX);
	char lab[FPATH + 40], chk[64];
	snprintf(lab, sizeof lab, T(77, "Open \"%s\" with:"), name);
	snprintf(chk, sizeof chk, T(78, "Always open the .%s files so"), ext);
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_LABEL, 0, 16, 11, WW - 32, 16, 0, 0, 0, lab, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_LIST, 0, 16, 34, WW - 32, 104, 0, 0, 0, "", 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_CHECK, 0, 16, 150, 0, 0, 0, 0, 0, chk, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_CANCEL, WW - 13 - 120 - 10 - 100, WH - 39, 100, 0, 0, 0, 0, T(74, "Cancel"), 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT, WW - 13 - 120, WH - 39, 120, 0, 0, 0, 0, T(11, "Open"), 0, 0, 0, 0 },
	};
	mv_ui_add(D.u, &it[0]);
	D.field = mv_ui_add(D.u, &it[1]);
	D.check = mv_ui_add(D.u, &it[2]);
	D.cancel = mv_ui_add(D.u, &it[3]);
	D.ok = mv_ui_add(D.u, &it[4]);
	static struct mv_ui_row rows[PROGS_MAX];
	static char text[PROGS_MAX][80];
	if ((D.ics = mv_surface_new(256, 16 * ((PROGS_MAX + 15) / 16), MV_FMT_ARGB4444, MV_SURF_CLEAR))) mv_ui_icons(D.u, D.field, D.ics);
	for (int k = 0; k < D.nwith; k++) {
		const struct prog *g = prog_at(D.with[k]);
		const char *v = prog_verb(D.with[k], ext);
		snprintf(text[k], sizeof text[k], "%s — %s", g->name, !strcmp(v, "open") ? T(79, "open") : !strcmp(v, "show") ? T(80, "show") : T(81, "run"));
		if (D.ics) mv_put(D.ics, 16 * (k % 16), 16 * (k / 16), g->icon, 16, 16, 32, MV_FMT_ARGB4444);
		rows[k] = (struct mv_ui_row){ text[k], 0, D.ics ? k : -1, 0 };
	}
	mv_ui_rows(D.u, D.field, rows, (uint32_t)D.nwith);
	if (D.nwith) mv_ui_set(D.u, D.field, 0);
	else mv_ui_enable(D.u, D.ok, 0);
	mv_ui_focus(D.u, D.field);
	mv_ui_draw(D.u);
	mv_win_show(D.w, 2);
}
static void with_ok(void)
{
	int32_t v = mv_ui_get(D.u, D.field);
	if (v < 0 || v >= D.nwith) return;
	int k = D.with[v];
	char p[FPATH], name[FPATH];
	strcpy(p, D.path); strcpy(name, D.old);
	if (mv_ui_get(D.u, D.check) == 1) {
		int32_t r = open_cfg_set(ext_of(name), prog_at(k)->path);
		if (r < 0) { say_err(T(83, "is not remembered: open.cfg"), name, r); return; }
	}
	dlg_close();
	open_with(k, p, name);
}
static void dlg_ok(void)
{
	if (D.kind == DLG_WITH) { with_ok(); return; }
	char name[300], p[FPATH], o[FPATH], b[FPATH + 64];
	static const char *const ok[] = { "OK" };
	mv_ui_text_get(D.u, D.field, name, sizeof name);
	if (D.kind == DLG_REN && !strcmp(name, D.old)) { dlg_close(); return; }
	if (!name_ok(name)) { mv_ui_alert(D.u, T(0, "Files"), T(84, "Such a name is not allowed: no / \\ : * ? \" < > | in it."), ok, 1); return; }
	if (!join(p, D.dir, name)) { mv_ui_alert(D.u, T(0, "Files"), T(85, "The path is too long."), ok, 1); return; }
	if (exists(p) && !(D.kind == DLG_REN && !strcasecmp(name, D.old))) {   /* the same name in other letters: renamed */
		snprintf(b, sizeof b, T(86, "\"%s\" is there already."), name);
		mv_ui_alert(D.u, T(0, "Files"), b, ok, 1);
		return;
	}
	int32_t r = D.kind == DLG_NEW ? mv_mkdir(p, 0755) : join(o, D.dir, D.old) ? mv_rename(o, p) : MV_EINVAL;
	if (r < 0) { say_err(D.kind == DLG_NEW ? T(87, "is not created") : T(88, "is not renamed"), name, r); return; }
	dlg_close();
	char d[FPATH];
	strcpy(d, D.dir);
	go(cur, 0, key_in(d, name));
}
/* О34: where a new folder, a paste goes: in «Программы» the card's folder (made: it outlives the image), else cur */
static void mk_tree(char *p)            /* p's folders under /sd2/malvina made */
{
	for (char *s = p + sizeof SD2_HOME - 1; ; s = strchr(s + 1, '/')) {
		char c = s ? *s : 0;
		if (s) *s = 0;
		mv_mkdir(p, 0755);
		if (!s) break;
		*s = c;
	}
}
static const char *put_dir(void)
{
	if (!merged || !cur2[0] || !card_in()) return cur;
	mk_tree(cur2);
	return cur2;
}
static const char *new_name(const char *dir)   /* "Новая папка", "Новая папка 2"… not taken */
{
	static char n[40];
	char p[FPATH];
	snprintf(n, sizeof n, "New folder");    /* О15.5: names on the disk in English in any locale */
	for (int k = 2; join(p, dir, n) && exists(p) && k < 1000; k++) snprintf(n, sizeof n, "New folder %d", k);
	return n;
}

/* the questions: Delete for good (in a trash, on /ram), the trash emptied (D) */
/* OS-API 61 с: В корзину, Удалить навсегда, Восстановить for all the selected, one after another; an error: said, and
 * «Продолжить / Отмена» while more are left. At the end the folder again: after a delete the row where the first was
 * selected, after a restore the ones not restored. */
enum { B_TRASH = 1, B_DELETE, B_RESTORE };
static struct { int op; char *names, *at, *fail; int32_t n, k, first, nfail; uint32_t fail_n; } B;
static int batch_take(int op)            /* the selected names: 1, 0 none */
{
	free(B.names); free(B.fail);
	memset(&B, 0, sizeof B);
	B.names = names_of_sel(&B.n);
	if (!B.names || !B.n) { free(B.names); B.names = 0; return 0; }
	B.op = op; B.at = B.names; B.first = sel_v[0];
	uint32_t l = 0;
	for (int32_t k = 0; k < B.n; k++) l += (uint32_t)strlen(key_of(sel_v[k])) + 1;
	B.fail = malloc(l + 1);
	return 1;
}
static void batch_end(void)
{
	go(cur, 0, 0);
	if (B.op == B_RESTORE && B.nfail) { mv_ui_set(u, icons_view ? grid : table, -1); mark_names(B.fail, B.nfail); }
	else mv_ui_set(u, icons_view ? grid : table, B.first < nshow ? B.first : nshow - 1);   /* the next one selected */
	status_set();
	int del = B.op == B_DELETE;
	free(B.names); free(B.fail);
	memset(&B, 0, sizeof B);
	if (del) vol_read();                    /* the free space: deleted for good (the trash, a restore: the same volume) */
}
static void batch_run(void)
{
	char p[FPATH], got[FPATH], b[2 * FPATH + 96];
	while (B.k < B.n) {
		const char *key = B.at, *name = key_name(key), *dir = key_dir(key);
		B.at += strlen(B.at) + 1;
		B.k++;
		int32_t r = join(p, dir, name) ? 0 : MV_EINVAL;
		const char *what = "";
		b[0] = 0;
		if (r < 0) what = T(90, "is not found");
		else if (B.op == B_TRASH) { r = trash_put(p, got); what = T(91, "is not moved to the Trash"); }
		else if (B.op == B_DELETE) { r = rm_tree(p); what = T(92, "is not deleted"); if (r >= 0 && trash_top()) trash_forget(dir, name); }
		else {
			char old[FPATH];
			r = trash_restore(dir, name, old);
			what = T(93, "is not restored");
			if (r == MV_ENOENT) snprintf(b, sizeof b, T(94, "Where \"%s\" came from is not known: the Trash has no note of it."), name);
			else if (r == MV_EEXIST) snprintf(b, sizeof b, T(95, "Its old place has \"%s\" already."), old);
		}
		if (r >= 0) continue;
		if (B.fail) { strcpy(B.fail + B.fail_n, key); B.fail_n += (uint32_t)strlen(key) + 1; B.nfail++; }
		if (!b[0]) {
			const char *why = r == MV_ENOSPC ? T(66, "no room") : r == MV_EACCES || r == MV_EPERM ? T(67, "no access") : r == MV_ENOMEDIUM ? T(68, "the card is out")
			                : r == MV_ENOTEMPTY ? T(69, "the folder is not empty") : T(70, "an error");
			snprintf(b, sizeof b, "«%s»: %s — %s.", name, what, why);
		}
		if (B.k < B.n) {                /* more left: go on? */
			size_t l = strlen(b);
			snprintf(b + l, sizeof b - l, "%s", T(96, " Go on?"));
			ask(Q_GOON, T(0, "Files"), b, T(97, "Go on"));
			return;
		}
		say_ok(T(0, "Files"), b);
	}
	batch_end();
}
static const char *objects(int32_t n) { return P(42, n, "object", "objects"); }
static void to_trash(void)
{
	char b[FPATH + 140], a[24] = "";
	if (!batch_take(B_TRASH)) return;
	int ram = vol_of(cur) == 2;
	if (ram || in_a_trash(cur)) {           /* no trash there / already in it: for good, asked */
		B.op = B_DELETE;
		if (B.n == 1) snprintf(b, sizeof b, ram ? T(98, "Delete \"%s\" for good? The RAM disk has no Trash.") : T(99, "Delete \"%s\" for good?"), key_name(B.names));
		else {
			uint64_t by = 0;
			for (int32_t k = 0; k < B.n; k++) if (!ents[order[sel_v[k]]].dir) by += ents[order[sel_v[k]]].bytes;
			if (by) { a[0] = ' '; a[1] = '('; size_text(a + 2, sizeof a - 3, by); strcat(a, ")"); }
			snprintf(b, sizeof b, T(100, "Delete %ld %s%s for good?%s"), (long)B.n, objects(B.n), a, ram ? T(101, " The RAM disk has no Trash.") : "");
		}
		ask(Q_DELETE, T(102, "Deleting"), b, T(103, "Delete"));
		return;
	}
	batch_run();
}
static void restore(void)
{
	if (!trash_top() || !batch_take(B_RESTORE)) return;
	batch_run();
}
static int32_t trash_count(const char *t)   /* without .info; no trash, no card: 0 */
{
	char ip[FPATH];
	int32_t n = count_in(t);
	if (n > 0 && join(ip, t, ".info") && exists(ip)) n--;
	return n < 0 ? 0 : n;
}
static int32_t trash_empty_all(void)    /* both, also when one fails: its error; a card taken out: none of it */
{
	int32_t r = trash_empty(TRASH), r2 = trash_empty(TRASH2);
	return r < 0 ? r : r2 == MV_ENOMEDIUM ? 0 : r2;
}
static void empty_ask(void)
{
	char b[120];
	int32_t n = trash_count(TRASH) + trash_count(TRASH2), k;   /* О23.3: every volume's */
	if (n <= 0) { say_ok(T(33, "Trash"), T(104, "The Trash is empty.")); return; }
	k = n % 100;
	(void)k;
	snprintf(b, sizeof b, T(105, "Delete %ld %s from the Trash for good?"), (long)n, objects(n));
	ask(Q_EMPTY, T(33, "Trash"), b, T(103, "Delete"));
}
static void answered(int32_t button)
{
	int kind = q_kind;
	q_id = -1; q_kind = 0;
	if (kind == Q_DELETE || kind == Q_GOON) {   /* OS-API 61 с: the batch on (Отмена: what is done stays) */
		if (button == 0) batch_run();
		else if (B.k) batch_end();
		else { free(B.names); free(B.fail); memset(&B, 0, sizeof B); }   /* not asked to: nothing done */
		return;
	}
	if (button != 0) return;
	if (kind == Q_BARE) {                   /* does not come back, unless it cannot */
		const char *s = strrchr(q_bare, '/');
		say_nostart(s ? s + 1 : q_bare, mv_boot(q_bare));
		return;
	}
	if (kind == Q_EMPTY) {
		int32_t r = trash_empty_all();
		if (r < 0) say_err(T(106, "is not emptied"), T(33, "Trash"), r);
		if (in_a_trash(cur)) go(TRASH, 0, 0);
	}
	vol_read();                             /* the free space: deleted for good, moved */
}

/* ---------------------------------------------------------------- slice 4: copy / move (OS-API 61 з; sketch o6-files.png D, o6-files-dlg.png C)
 * Правка: Копировать / Вырезать put the selected path into the clipboard (type "files": "copy\n<path>" / "move\n<path>"),
 * Вставить takes it into the folder shown. A move on one volume: mv_rename; else copy.c in steps between events. The
 * window «Копирование» comes if it takes over 0.4 s; a taken name: Заменить / Пропустить / Отмена. */
#define PW 378                          /* the progress window's content (380 x 150 with its frame) */
#define PH 124
#define SHOW_US 400000
static struct { mv_win_t *w; mv_ui_t *u; int32_t what, name, bar, cancel; uint64_t t0, drawn; int move; char src[FPATH]; } P;
static int32_t c_id = -1;               /* the question "заменить?" */
static void clip_put(int move)          /* OS-API 61 с: all the selected, a path a line */
{
	int32_t ns = sel_rows();
	if (!ns) return;
	char *b = malloc(CLIP_BIG + 1);
	if (!b) return;
	uint32_t n = (uint32_t)snprintf(b, CLIP_BIG, "%s", move ? "move" : "copy");
	for (int32_t k = 0; k < ns && n <= CLIP_BIG; k++) n += (uint32_t)snprintf(b + n, CLIP_BIG + 1 - n, "\n%s/%s", key_dir(key_of(sel_v[k])), key_name(key_of(sel_v[k])));
	if (n > CLIP_BIG) say_ok(T(0, "Files"), T(107, "Too much for the clipboard."));
	else mv_clip_put(CLIP_FILES, b, n);
	free(b);
}
static const char *folder_name(const char *p)   /* how a folder is named in the texts: its last name, a volume's own */
{
	int v = vol_of(p);
	const char *s = strrchr(p, '/');
	if (v >= 0 && s == p) return v == 0 ? T(30, "Disk") : v == 1 ? "SD2" : "RAM";
	return s ? s + 1 : p;
}
static void prog_close(void)
{
	if (!P.w) return;
	mv_ui_free(P.u);
	mv_win_close(P.w);
	P.w = 0; P.u = 0;
}
static void prog_text(void)
{
	const struct cp_info *i = cp_info();
	char s[FPATH + 80], n[64];
	int32_t a = i->files % 100, b = i->files % 10;
	(void)a; (void)b;
	snprintf(s, sizeof s, T(108, "To %s: %ld of %ld %s"), cp_where(), (long)(i->at ? i->at : 1), (long)i->files, P(109, i->files, "file", "files"));
	mv_ui_text(P.u, P.what, s);
	const char *nm = i->name ? i->name : "";       /* a long name cut: 44 characters and "…" */
	int k = 0, c = 0;
	while (nm[k] && c < 45) { k++; while (((uint8_t)nm[k] & 0xC0) == 0x80) k++; c++; }
	if (nm[k] && k < (int)sizeof n - 4) { int j = 0, cc = 0; while (cc < 44) { j++; while (((uint8_t)nm[j] & 0xC0) == 0x80) j++; cc++; } memcpy(n, nm, (size_t)j); strcpy(n + j, "…"); }
	else snprintf(n, sizeof n, "%s", nm);
	mv_ui_text(P.u, P.name, n);
	mv_ui_set(P.u, P.bar, i->bytes ? (int32_t)(i->done * (uint64_t)(PW - 32 - 4) / i->bytes) : i->files ? (i->at - 1) * (PW - 36) / i->files : 0);
}
static void prog_open(void)
{
	mv_rect_t c;
	if (P.w || mv_win_rect(w, &c, 0) < 0) return;
	struct mv_win_new wn = { sizeof wn, P.move ? T(112, "Moving") : T(113, "Copying"), (int16_t)(c.x + (c.w - PW) / 2), (int16_t)(c.y + (c.h - PH) / 2), PW, PH,
	                         MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW | MV_WIN_HIDDEN, MV_FMT_RGB565, 255, 0, 0 };
	if (!(P.w = mv_win_open(&wn))) return;
	if (!(P.u = mv_ui_new(P.w))) { mv_win_close(P.w); P.w = 0; return; }
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_LABEL, 0, 16, 11, PW - 32, 16, 0, 0, 0, "", 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_LABEL, MV_UI_OFF, 16, 31, PW - 32, 16, 0, 0, 0, "", 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_PROGRESS, 0, 16, 57, PW - 32, 14, 0, 0, 0, "", 0, 0, PW - 36, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_CANCEL, PW - 16 - 100, 87, 100, 0, 0, 0, 0, T(74, "Cancel"), 0, 0, 0, 0 },
	};
	P.what = mv_ui_add(P.u, &it[0]);
	P.name = mv_ui_add(P.u, &it[1]);
	P.bar = mv_ui_add(P.u, &it[2]);
	P.cancel = mv_ui_add(P.u, &it[3]);
	prog_text();
	mv_ui_draw(P.u);
	mv_win_show(P.w, 2);
	P.drawn = mv_time_us();
}
static char *p_rest;                    /* О23.3: the paths of other folders of the clipboard (the Trash is two): pasted next */
static void paste_list(char *b, int move);
static void rest_drop(void) { free(p_rest); p_rest = 0; }
static void job_end(int32_t r)          /* done / stopped: the window gone, the folder read again (the copy selected) */
{
	char top[FPATH], where[FPATH], b[FPATH + 96];
	strcpy(top, cp_top()); strcpy(where, cp_where());
	prog_close();
	vol_read();                             /* the free space changed */
	int vs = vol_of(P.src), vd = vol_of(where);   /* a medium gone meanwhile: said so (fs gives an I/O error) */
	if (r < 0 && r != CP_EINTO && ((vs >= 0 && vknown[vs] && !(vinfo[vs].flags & MV_VOL_PRESENT)) || (vd >= 0 && vknown[vd] && !(vinfo[vd].flags & MV_VOL_PRESENT)))) r = MV_ENOMEDIUM;
	if (r < 0 && r != CP_EINTO) { const struct cp_info *i = cp_info(); say_err(P.move ? T(114, "is not moved") : T(115, "is not copied"), i->name ? i->name : top, r); }
	if (r == CP_EINTO) { snprintf(b, sizeof b, P.move ? T(116, "\"%s\" is not moved into itself.") : T(117, "\"%s\" is not copied into itself."), top); say_ok(T(0, "Files"), b); }
	int here = !strcasecmp(where, cur) || (cur2[0] && !strcasecmp(where, cur2));   /* О34: «Программы»: into the card's */
	if (here || r < 0) go(cur, 0, here ? key_in(where, top) : 0);
	if (here)                               /* OS-API 61 с: all that came selected */
		for (int k = 1; k < cp_tops(); k++) { int32_t s = sel_of(key_in(where, cp_top_at(k))); if (s >= 0) mv_ui_mark(u, icons_view ? grid : table, s, 1); }
	status_set();
	char *next = p_rest;
	p_rest = 0;
	if (next && r >= 0) paste_list(next, P.move);
	else free(next);
}
static void ask_taken(void)
{
	const char *b[] = { T(118, "Replace"), T(119, "Skip"), T(74, "Cancel") };
	char t[2 * FPATH + 64];
	snprintf(t, sizeof t, T(120, "\"%s\" has \"%s\" already. Replace it?"), folder_name(cp_info()->dir), cp_info()->name);
	if (cp_more_taken())                    /* sketch o6-files-over.png C: the same for the others (OS-API 61 н) */
		c_id = mv_ui_alert_check(u, P.move ? T(112, "Moving") : T(113, "Copying"), t, T(121, "The same for the other matches"), b, 3);
	else c_id = mv_ui_alert(u, P.move ? T(112, "Moving") : T(113, "Copying"), t, b, 3);
}
static void paste_to(const char *to)    /* OS-API 61 с: all the paths of the clipboard */
{
	if (strlen(to) >= sizeof pto) return;
	strcpy(pto, to);
	char *b = malloc(CLIP_BIG + 1), *nl;
	int32_t n = b ? mv_clip_get(CLIP_FILES, b, CLIP_BIG) : -1;
	if (n <= 0 || n > CLIP_BIG || !(nl = memchr(b, '\n', (size_t)n))) { free(b); return; }
	b[n] = 0;
	*nl = 0;
	int move = !strcmp(b, "move");
	memmove(b, nl + 1, strlen(nl + 1) + 1);
	paste_list(b, move);
}
static void paste_list(char *b, int move)   /* the paths, a line each (freed here) */
{
	const char **nm = 0;
	int32_t cnt = 0, lines = 0;
	uint32_t rn = 0;
	char *rest = malloc(strlen(b) + 2);
	for (char *p = b; p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : 0) lines++;
	char dir[FPATH] = "";
	if (!rest || !(nm = malloc(sizeof *nm * (size_t)lines))) { free(rest); free(b); return; }
	for (char *p = b, *e; p && *p; p = e ? e + 1 : 0) {   /* the paths: the first one's folder now, the others after it, the gone left out */
		if ((e = strchr(p, '\n'))) *e = 0;
		char *s = strrchr(p, '/');
		if (!s || (size_t)(s - p) >= sizeof dir || !exists(p)) continue;
		if (!dir[0]) { memcpy(dir, p, (size_t)(s - p)); dir[s - p] = 0; }
		else if ((size_t)(s - p) != strlen(dir) || strncmp(p, dir, (size_t)(s - p))) { rn += (uint32_t)sprintf(rest + rn, "%s%s", rn ? "\n" : "", p); continue; }
		nm[cnt++] = s + 1;
	}
	if (!rn) { free(rest); rest = 0; }
	if (!cnt) { say_ok(T(0, "Files"), T(122, "What was copied is gone.")); free(nm); free(b); return; }
	if (move && !strcasecmp(dir, pto)) { free(nm); free(b); if (rest) paste_list(rest, move); return; }   /* to where it is */
	p_rest = rest;
	P.move = move;
	snprintf(P.src, sizeof P.src, "%s/%s", dir, nm[0]);
	int32_t r = cp_start_many(dir, nm, cnt, pto, move);
	free(nm); free(b);
	if (r < 0) { job_end(r); return; }
	P.t0 = mv_time_us();
	if (move) mv_clip_put(CLIP_FILES, "", 0);   /* moved once */
}
static void job_step(void)              /* copy.c's turn: ~40 ms, then the events */
{
	int32_t r = cp_step(40000);
	uint64_t now = mv_time_us();
	if (r == CP_MORE || r == CP_ASK) {
		if (!P.w && now - P.t0 > SHOW_US) prog_open();
		else if (P.w && now - P.drawn > 100000) { prog_text(); P.drawn = now; }
		if (r == CP_ASK && c_id < 0) { if (P.w) prog_text(); ask_taken(); }
		return;
	}
	job_end(r);
}

/* OS-API 61 п, sketch o6-files-ctx.png: the right button (Menu, Shift+F10) on a file, a folder, the empty place, in
 * the trash; the items are the window menu's (the same ids), with their keys */
static void ctx_menu(int32_t row, int32_t x, int32_t y)
{
	struct mv_menu_item m[16 + PROGS_MAX];
	int n = 0, top = trash_top(), intr = in_a_trash(cur);
	char b[8];
	int clip = mv_clip_get(CLIP_FILES, b, sizeof b) > 0;
	int32_t ns = row >= 0 && row < nshow ? sel_rows() : 0;   /* OS-API 61 с: the right button on a selected row kept them all */
	static char tr[48], rs[40];
	snprintf(tr, sizeof tr, "%s (%ld)", top || intr ? T(123, "Delete for good") : T(14, "Move to Trash"), (long)ns);
	snprintf(rs, sizeof rs, T(124, "Restore (%ld)"), (long)ns);
#define IT(t, id, fl, k, md) (m[n++] = (struct mv_menu_item){ t, id, (uint16_t)(fl), 1, 0, k, md, 0, 0 })
#define SEP() (m[n++] = (struct mv_menu_item){ 0, (uint32_t)(90 + n), MV_MENU_SEP, 1, 0, 0, 0, 0, 0 })
	if (row >= 0 && row < nshow && top) {   /* D */
		IT(ns > 1 ? rs : T(15, "Restore"), M_RESTORE, 0, 0, 0);
		SEP();
		IT(T(20, "Copy"), M_COPY, 0, 0x06, MV_MOD_CTRL);
		SEP();
		IT(ns > 1 ? tr : T(123, "Delete for good"), M_TRASH, 0, K_DEL, 0);
		SEP();
		IT(T(16, "Empty Trash"), M_EMPTY, 0, 0, 0);
	} else if (row >= 0 && row < nshow && ns > 1) {   /* several (sketch o6-files-multi.png C): for one only off */
		IT(T(11, "Open"), M_OPEN, MV_MENU_OFF, K_ENTER, 0);
		m[n++] = (struct mv_menu_item){ T(128, "Open with"), 0, MV_MENU_SUB | MV_MENU_OFF, 1, 0, 0, 0, 0, 0 };
		m[n++] = (struct mv_menu_item){ T(129, "Choose the default…"), M_CHOOSE, MV_MENU_OFF, 2, 0, 0, 0, 0, 0 };
		SEP();
		IT(T(19, "Cut"), M_CUT, 0, 0x1B, MV_MOD_CTRL);
		IT(T(20, "Copy"), M_COPY, 0, 0x06, MV_MOD_CTRL);
		SEP();
		IT(T(13, "Rename"), M_RENAME, MV_MENU_OFF, K_F2, 0);
		IT(tr, M_TRASH, 0, K_DEL, 0);
		SEP();
		IT(T(125, "Properties"), M_PROPS, MV_MENU_OFF, 0, 0);
	} else if (row >= 0 && row < nshow) {   /* A, B */
		int dir = ents[order[row]].dir;
		IT(T(11, "Open"), M_OPEN, 0, K_ENTER, 0);
		if (dir) IT(T(126, "Open in a new window"), M_NEWWIN, 0, 0, 0);
		else {                          /* OS-API 61 р: the programs that say its type, the default first */
			static int with[PROGS_MAX];
			static char text[PROGS_MAX][80];
			const char *ext = ext_of(pool + ents[order[row]].name);
			int nw = ents[order[row]].kind == K_PROG ? 0 : progs_for(ext, with, PROGS_MAX);
			m[n++] = (struct mv_menu_item){ T(128, "Open with"), 0, (uint16_t)(MV_MENU_SUB | (*ext && ents[order[row]].kind != K_PROG ? 0 : MV_MENU_OFF)), 1, 0, 0, 0, 0, 0 };
			for (int k = 0; k < nw; k++) {
				const struct prog *g = prog_at(with[k]);
				const char *v = prog_verb(with[k], ext);
				snprintf(text[k], sizeof text[k], "%s — %s%s", g->name, !strcmp(v, "open") ? T(79, "open") : !strcmp(v, "show") ? T(80, "show") : T(81, "run"), k ? "" : T(82, " (default)"));
				m[n++] = (struct mv_menu_item){ text[k], (uint32_t)(M_WITH + with[k]), 0, 2, 0, 0, 0, g->icon, 0 };
			}
			if (nw) m[n++] = (struct mv_menu_item){ 0, 89, MV_MENU_SEP, 2, 0, 0, 0, 0, 0 };
			m[n++] = (struct mv_menu_item){ T(129, "Choose the default…"), M_CHOOSE, (uint16_t)(nw ? 0 : MV_MENU_OFF), 2, 0, 0, 0, 0, 0 };
		}
		SEP();
		IT(T(19, "Cut"), M_CUT, 0, 0x1B, MV_MOD_CTRL);
		IT(T(20, "Copy"), M_COPY, 0, 0x06, MV_MOD_CTRL);
		if (dir) IT(T(127, "Paste into the folder"), M_PASTEIN, clip && !intr ? 0 : MV_MENU_OFF, 0, 0);
		SEP();
		IT(T(13, "Rename"), M_RENAME, 0, K_F2, 0);
		IT(intr ? T(123, "Delete for good") : T(14, "Move to Trash"), M_TRASH, 0, K_DEL, 0);
		if (!dir) { SEP(); IT(T(125, "Properties"), M_PROPS, MV_MENU_OFF, 0, 0); }
	} else {                                /* C */
		if (top) IT(T(16, "Empty Trash"), M_EMPTY, nshow ? 0 : MV_MENU_OFF, 0, 0);
		else {
			IT(T(12, "New folder"), M_NEWDIR, 0, 0x11, MV_MOD_CTRL | MV_MOD_SHIFT);
			IT(T(21, "Paste"), M_PASTE, clip && !intr ? 0 : MV_MENU_OFF, 0x19, MV_MOD_CTRL);
		}
		SEP();
		IT(T(24, "As a list"), M_LIST, icons_view ? 0 : MV_MENU_CHECKED, 0x1E, MV_MOD_CTRL);
		IT(T(25, "As icons"), M_ICONS, icons_view ? MV_MENU_CHECKED : 0, 0x1F, MV_MOD_CTRL);
		SEP();
		IT(T(26, "Hidden files"), M_HIDDEN, hidden ? MV_MENU_CHECKED : 0, 0x0B, MV_MOD_CTRL);
	}
#undef IT
#undef SEP
	mv_menu_popup(w, m, (uint32_t)n, x, y);
}
static void open_req(const char *p)     /* MV_EV_OPEN */
{
	struct mv_stat st = { .size = sizeof st };
	if (!*p || cp_running() || D.w) return;
	if (mv_stat(p, &st) < 0) { go_say(p, 1, 0); return; }   /* it says what is wrong */
	if ((st.mode & MV_S_IFMT) == MV_S_IFDIR) { go_say(p, 1, 0); return; }
	const char *b = strrchr(p, '/');
	open_file(p, kind_of(b ? b + 1 : p, 0), b ? b + 1 : p);
}
int main(int argc, char **argv)
{
	grow(128);
	th_take();
	l10n_cat = mv_cat_open("files");
	menu_texts();
	struct mv_win_new n = { sizeof n, T(0, "Files"), 24, 40, CW0, CH0, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 480, 300 };
	ic16 = mv_surface_new(256, 16 * (1 + ICS / 16), MV_FMT_ARGB4444, MV_SURF_CLEAR);
	ic32 = mv_surface_new(512, 32 * (1 + ICS / 16), MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (!cap || !ic16 || !ic32 || !(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	for (int k = 0; k < FI_ALL; k++) mv_put(ic16, 16 * k, 0, ficon16[k], 16, 16, 32, MV_FMT_ARGB4444);
	for (int k = 0; k < FI_KINDS; k++) mv_put(ic32, 32 * k, 0, ficon32[k], 32, 32, 64, MV_FMT_ARGB4444);
	mv_win_menu(w, menu, sizeof menu / sizeof menu[0]);
	mv_win_opens(w, 1);
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_SIDE, MV_UI_TALL, 0, 0, SIDE_W, CH0 - 22, 0, 0, 0, "", 0, -1, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_OFF, SIDE_W + 10, 8, 26, 24, 0, 0, 0, "", T(130, "Back (Alt+Left)"), MV_UI_MARK_LEFT, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, 0, SIDE_W + 40, 8, 26, 24, 0, 0, 0, "", T(131, "Up (Alt+Up)"), MV_UI_MARK_UP, 0, 0 },
		{ sizeof it[0], MV_UI_FIELD, MV_UI_WIDE, SIDE_W + 74, 8, CW0 - SIDE_W - 84, 0, 0, 0, 0, "", 0, 0, FPATH - 1, 0 },
		{ sizeof it[0], MV_UI_TABLE, MV_UI_WIDE | MV_UI_TALL | MV_UI_MULTI, SIDE_W + 10, 40, CW0 - SIDE_W - 20, CH0 - 72, 0, 0, 0, "", T(132, "The folder is empty"), -1, 0, 0 },
		{ sizeof it[0], MV_UI_GRID, MV_UI_WIDE | MV_UI_TALL | MV_UI_HIDDEN | MV_UI_MULTI, SIDE_W + 10, 40, CW0 - SIDE_W - 20, CH0 - 72, 0, 0, 0, "", 0, -1, 0, 0 },
		{ sizeof it[0], MV_UI_LABEL, MV_UI_BOTTOM | MV_UI_WIDE, 8, CH0 - 18, CW0 - 16, 0, 0, 0, 0, "", 0, 0, 0, 0 },
	};
	int32_t *ids[] = { &side, &back_b, &up_b, &path_f, &table, &grid, &status };
	for (unsigned k = 0; k < sizeof it / sizeof it[0]; k++) if ((*ids[k] = mv_ui_add(u, &it[k])) < 0) return 1;
	mv_ui_icons(u, side, ic16);
	mv_ui_icons(u, table, ic16);
	mv_ui_icons(u, grid, ic32);
	columns();
	if ((watch = mv_port_create(0))) mv_volume_watch(watch, WATCH_TYPE);
	watch2 = mv_port_create(0);
	side_set();
	static char abs_arg[FPATH];             /* О11.5: a relative argv[1] (Files.mvx Documents/x.lua from the shell) made
	                                         * absolute: the scripts it opens get their full path */
	if (argc > 1 && argv[1][0] != '/' && getcwd(abs_arg, sizeof abs_arg)) {
		size_t l = strlen(abs_arg);
		if ((size_t)snprintf(abs_arg + l, sizeof abs_arg - l, "%s%s", l && abs_arg[l - 1] == '/' ? "" : "/", argv[1]) < sizeof abs_arg - l) argv[1] = abs_arg;
	}
	if (go_m(argc > 1 ? argv[1] : "/disk", argc > 1 && !strcasecmp(argv[1], PROGS), 0, 0) < 0) {   /* a file: its folder, it selected; О34: PROGS: the place */
		const char *s = argc > 1 ? strrchr(argv[1], '/') : 0;
		char d[FPATH];
		if (s && s > argv[1] && (size_t)(s - argv[1]) < sizeof d && exists(argv[1])) {
			memcpy(d, argv[1], (size_t)(s - argv[1])); d[s - argv[1]] = 0;
			if (go(d, 0, s + 1) < 0) go("/disk", 0, 0);
		} else go("/disk", 0, 0);
	}
	mv_ui_focus(u, table);
	mv_ui_draw(u);
	line();
	vol_read();                             /* the first frame is out: the free space now */
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int dirty = 0, dir_stale = 0, held = 0;
	for (;;) {
		if (dirty) line();              /* ui's redrawing may cover it (its elements' areas are 2 px wider) */
		if (cp_running() && c_id < 0) job_step();   /* a copy: its step, then the events without waiting */
		uint32_t to = mv_ui_timeout(u), t2 = D.u ? mv_ui_timeout(D.u) : MV_FOREVER;
		if (t2 < to) to = t2;
		if (P.u && (t2 = mv_ui_timeout(P.u)) < to) to = t2;
		if (cp_running() ? c_id < 0 : ic_work() || ic_new) to = 0;
		int got = mv_event(&e, to < 300000 ? to : 300000) == 1;   /* the watch port has no signal of its own: looked at often */
		if (th_new()) { line(); }
		struct mv_msg *m;
		int changed = 0;
		dirty = got;
		if (!got && !cp_running() && (ic_work() || ic_new)) dirty = ic_idle();
		while (watch && (m = mv_msg_get(watch))) { if (m->type == DIR_TYPE) dir_stale = 1; else changed = 1; mv_free(m); }
		while (watch2 && (m = mv_msg_get(watch2))) { dir_stale = 1; mv_free(m); }
		if (changed) {
			progs_forget();                 /* the programs may be others now (OS-API 61 р) */
			ic_forget();
			dirty = 1;
			vol_read();
			if (vol_of(cur) >= 0 && go(cur, 0, 0) < 0) { nhist = 0; go_say("/disk", 0, 0); }   /* its medium gone: to /disk */
			dir_stale = 0;
		}
		if (got && e.win == w && e.type == MV_EV_BUTTON_DOWN) held = 1;
		if (got && e.win == w && e.type == MV_EV_BUTTON_UP) held = 0;
		if (dir_stale && !D.w && !P.w && q_id < 0 && c_id < 0 && !in_field && !held && !cp_running()) {   /* nothing of the user's under way */
			dir_stale = 0;
			dirty = 1;
			refresh();
		}
		if (D.w && (!got || e.win != w)) {     /* the name's dialog and its alerts (the others: Files' ui below) */
			if (got && e.win == D.w && e.type == MV_EV_CLOSE) { dlg_close(); continue; }
			if (mv_ui_event(D.u, got ? &e : 0, &a) == 1) {
				if (a.what == MV_UI_PRESS && a.id == D.cancel) dlg_close();
				else if ((a.what == MV_UI_PRESS && a.id == D.ok) || (a.what == MV_UI_ENTER && a.id == D.field)) dlg_ok();
				continue;
			}
			if (got && e.win == D.w) continue;
		}
		if (P.u && !got) mv_ui_event(P.u, 0, &a);   /* its timers (a button's look) */
		if (P.w && got && e.win == P.w) {     /* the progress window: Отмена, Esc, its close */
			if (e.type == MV_EV_CLOSE || (mv_ui_event(P.u, &e, &a) == 1 && a.what == MV_UI_PRESS && a.id == P.cancel)) {
				cp_cancel();
				rest_drop();
				job_end(0);
			}
			continue;
		}
		if (got && e.win == w) {
			if (e.type == MV_EV_CLOSE) break;
			if (e.type == MV_EV_OPEN) { open_req(e.text); continue; }
			if (cp_running() && (e.type == MV_EV_MENU || e.type == MV_EV_KEY_DOWN || e.type == MV_EV_CHAR || e.type == MV_EV_BUTTON_DOWN)) continue;   /* the copy first */
			if (D.w && (e.type == MV_EV_MENU || e.type == MV_EV_KEY_DOWN || e.type == MV_EV_CHAR || e.type == MV_EV_BUTTON_DOWN)) continue;   /* the dialog first */
			if (e.type == MV_EV_RESIZE) { cw = e.w; ch = e.h; }
			if (e.type == MV_EV_BUTTON_DOWN) {   /* the field takes the keys only while it is clicked into */
				int32_t fx = SIDE_W + 74, fw = cw - SIDE_W - 84;
				field_mode(e.x >= fx && e.x < fx + fw && e.y >= 8 && e.y < 32);
			}
			if (e.type == MV_EV_KEY_DOWN && e.key == K_TAB && !(e.mods & (MV_MOD_CTRL | MV_MOD_ALT))) { field_mode(!in_field); continue; }
			if (e.type == MV_EV_KEY_DOWN && in_field && e.key == K_ESC) { field_mode(0); continue; }
			if (e.type == MV_EV_KEY_DOWN && !in_field && e.key == K_BKSP && !e.mods) { up(); continue; }
			if (e.type == MV_EV_MENU && e.key) {
				if (e.key >= M_WITH && e.key < M_WITH + PROGS_MAX) {   /* Открыть с помощью: that program */
					char p[FPATH], nm[FPATH];
					if (sel_name(nm) && sel_path(p)) open_with((int)(e.key - M_WITH), p, nm);
					continue;
				}
				switch (e.key) {
				case M_CLOSE: goto out;
				case M_OPEN: open_sel(); break;
				case M_NEWWIN: {        /* another Files on the folder (mv_app_open would send it to this one) */
					char p[FPATH];
					const char *av[] = { PROGS "/Files.mvx", p, 0 };
					if (sel_path(p) && run(av, av[0]) < 0) say_ok(T(0, "Files"), T(133, "The second window does not open."));
					break;
				}
				case M_CHOOSE: { char p[FPATH], nm[FPATH]; if (sel_name(nm) && sel_path(p)) with_open(p, nm); break; }
				case M_PASTEIN: {       /* О34: in «Программы» into the card's folder of that name (made) */
					char p[FPATH], nm[FPATH];
					if (q_id >= 0 || cp_running() || !sel_path(p)) break;
					if (put_dir() == cur2 && sel_name(nm) && join(p, cur2, nm)) mk_tree(p);
					paste_to(p);
					break;
				}
				case M_NEWDIR: { const char *d = put_dir(); dlg_open(DLG_NEW, d, new_name(d)); break; }
				case M_RENAME: { char nm[FPATH]; if (sel_name(nm)) dlg_open(DLG_REN, key_dir(key_of(sel_v[0])), nm); break; }
				case M_TRASH: if (q_id < 0) to_trash(); break;
				case M_RESTORE: restore(); break;
				case M_EMPTY: if (q_id < 0) empty_ask(); break;
				case M_CUT: case M_COPY: case M_PASTE:
					if (in_field) mv_ui_edit(u, e.key == M_CUT ? MV_UI_CUT : e.key == M_COPY ? MV_UI_COPY : MV_UI_PASTE);
					else if (e.key != M_PASTE) clip_put(e.key == M_CUT);
					else if (q_id < 0 && !cp_running()) paste_to(put_dir());
					break;
				case M_ALL:             /* the path field's text, else all the rows (OS-API 61 с) */
					if (in_field) mv_ui_edit(u, MV_UI_ALL);
					else { mv_ui_mark(u, icons_view ? grid : table, -1, 1); status_set(); }
					break;
				case M_LIST: case M_ICONS: view(e.key == M_ICONS); break;
				case M_REFRESH: vol_read(); side_set(); refresh(); break;
				case M_HIDDEN: hidden = !hidden; mv_win_menu_state(w, M_HIDDEN, hidden ? MV_MENU_CHECKED : 0); resort(sort_col, sort_down); status_set(); break;
				case M_BACK: back(); break;
				case M_UP: up(); break;
				case M_DISK: case M_SD2: case M_RAM: go_say(place[S_DISK + (int)(e.key - M_DISK)], 1, 0); break;
				case M_DOCS: go_say(mv_docs_dir(), 1, 0); break;
				case M_PROGS: go_say_m(PROGS, 1, 1, 0); break;
				case M_TRASHDIR: go_say(TRASH, 1, 0); break;
				case M_ABOUT: about(); break;
				}
				continue;
			}
		}
		int r = got ? mv_ui_event(u, &e, &a) : mv_ui_event(u, 0, &a);
		if (r != 1) continue;
		if (a.what == MV_UI_ANSWER && a.id == q_id) answered(a.value);
		else if (a.what == MV_UI_ANSWER && a.id == c_id) {
			c_id = -1;
			if ((a.value & 0xFF) > 1) rest_drop();   /* Отмена: nothing more */
			int32_t v = a.value & 0xFF, r = cp_answer(v == 0 ? CP_REPLACE : v == 1 ? CP_SKIP : CP_STOP, (a.value & MV_UI_CHECKED) != 0);
			if (!cp_running()) job_end(r);
		}
		else if (a.id == side && a.what == MV_UI_CHANGE && a.value > 0 && a.value <= S_TRASH && place[a.value]) go_say_m(place_at(a.value), a.value == S_PROGS, 1, 0);
		else if ((a.id == table || a.id == grid) && a.what == MV_UI_ENTER) open_sel();
		else if ((a.id == table || a.id == grid) && a.what == MV_UI_CHANGE) status_set();
		else if ((a.id == table || a.id == grid) && a.what == MV_UI_CONTEXT && !in_field) { status_set(); ctx_menu(a.value, a.x, a.y); }
		else if (a.id == table && a.what == MV_UI_SORT) resort(a.value & 0xFF, (a.value & 0x100) != 0);
		else if (a.id == back_b && a.what == MV_UI_PRESS) back();
		else if (a.id == up_b && a.what == MV_UI_PRESS) up();
		else if (a.id == path_f && a.what == MV_UI_ENTER) {
			char p[FPATH];
			mv_ui_text_get(u, path_f, p, sizeof p);
			field_mode(0);
			char pl[FPATH];
			if (p[0] == '/') go_say_m(p, 0, 1, 0);   /* О34: typed: that folder alone */
			else if (typed_place(p, pl)) go_say_m(pl, 1, 1, 0);
			else say_ok(T(0, "Files"), T(135, "A path begins with \"/\"."));
		}
	}
out:
	ic_end();
	if (cp_running()) cp_cancel();
	prog_close();
	dlg_close();
	mv_volume_watch(0, 0);
	if (watch) mv_dir_watch(watch, 0, 0);   /* Б1.2 */
	if (watch2) mv_dir_watch(watch2, 0, 0);
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
