/* Malvina OS locale (О5.7, OS-API 59; О6.3, OS-API 61): a built-in library of the kernel image.
 * Keymaps: EN (US) is built in (no disk: the keyboard works); the others are /disk/System/Keymaps/<name>.kmap (RU, UA…),
 * read by __mv_locale_load (wm's start, mv_locale_set). One keymap for the system; wm switches the ones on by the
 * chord of the setting (Ctrl+Shift, Alt+Shift, Caps Lock) and asks mv_key_char for each MV_EV_CHAR.
 * The settings: /disk/System/Settings/locale.cfg ("lang = ru": en without it, "tz = +03:00", "keysw = ctrl+shift", "keymaps = EN RU"),
 * written by mv_locale_set only; safe mode (MV_BOOT_SAFE, OS-API 96): the language, the time zone
 * and the clock's kind read, the keymaps on: EN and the language's; nothing written.
 * The time zone: a fixed offset (no summer time), dos's file times through __mv_tz_offset_fn; only with the board's clock
 * in UTC ("rtc = utc"): by default it runs in local time (the ZX cores set it so), shown as it is, the offset 0.
 * The texts (OS-API 61, the user 2026-12-07): the programs' own are English; the other languages are catalogs
 * /disk/System/Locale/<lang>/<program>.cat, read whole by mv_cat_open into the caller's memory: "<number> <text>" a line,
 * \n \t \\ \s (a space: leading / trailing ones) escaped, '#' first a remark; a bad line skipped, a number twice: the first.
 * A keymap's title: "title = " English, "title.<lang> = " the language's. */
#include <stdint.h>
#include <string.h>
#include "os/types.h"
#include "os/wm_types.h"
#include "os/dos_types.h"
#include "os/exec_types.h"
#include "locale.h"
#include "exec.h"
#include "dos.h"

#define NKEYS 53                        /* HID usages 0x04..0x38: a..z, 1..0, Enter, Esc, Backspace, Tab, Space, - = [ ] \ # ; ' ` , . / */
static const uint16_t en_lo[NKEYS] = { 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067, 0x0068, 0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F, 0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077, 0x0078, 0x0079, 0x007A, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037, 0x0038, 0x0039, 0x0030, 0x000A, 0x001B, 0x0008, 0x0009, 0x0020, 0x002D, 0x003D, 0x005B, 0x005D, 0x005C, 0x005C, 0x003B, 0x0027, 0x0060, 0x002C, 0x002E, 0x002F };
static const uint16_t en_hi[NKEYS] = { 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047, 0x0048, 0x0049, 0x004A, 0x004B, 0x004C, 0x004D, 0x004E, 0x004F, 0x0050, 0x0051, 0x0052, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057, 0x0058, 0x0059, 0x005A, 0x0021, 0x0040, 0x0023, 0x0024, 0x0025, 0x005E, 0x0026, 0x002A, 0x0028, 0x0029, 0x000A, 0x001B, 0x0008, 0x0009, 0x0020, 0x005F, 0x002B, 0x007B, 0x007D, 0x007C, 0x007C, 0x003A, 0x0022, 0x007E, 0x003C, 0x003E, 0x003F };

struct keymap {
	char name[8];                   /* "EN", "RU": [A-Z0-9_], the file's "name = " */
	char title[48];                 /* "Russian (JCUKEN)" */
	char ltitle[48];                /* in the language of locale.cfg's "lang" ("title.ru = "): empty none */
	uint16_t lo[NKEYS], hi[NKEYS];
	uint8_t caps[(NKEYS + 7) / 8];  /* Caps Lock turns this key's case */
};
static struct keymap maps[MV_KEYMAP_MAX], next[MV_KEYMAP_MAX];   /* next: read here, then copied under forbid */
static volatile int32_t nmaps = 1, cur;  /* words, written whole */
static struct mv_locale_cfg cfg = { sizeof cfg, "en", 0, MV_KEYSW_CTRL_SHIFT, 1, MV_RTC_LOCAL };
static int safe;                        /* safe mode: nothing written */

static void en_map(struct keymap *m)
{
	memset(m, 0, sizeof *m);
	strcpy(m->name, "EN");
	strcpy(m->title, "English (US)");
	memcpy(m->lo, en_lo, sizeof en_lo);
	memcpy(m->hi, en_hi, sizeof en_hi);
	for (int i = 0; i < 26; i++) m->caps[i >> 3] |= (uint8_t)(1u << (i & 7));   /* a..z */
}

int32_t mv_keymap_count(void) { return nmaps; }

static mv_err_t put(char *buf, uint32_t size, const char *s)
{
	uint32_t k = (uint32_t)strlen(s);
	if (!buf || size < k + 1) return MV_ERANGE;
	memcpy(buf, s, k + 1);
	return 0;
}

mv_err_t mv_keymap_name(uint32_t i, char *buf, uint32_t size)
{
	mv_forbid();
	char n[8];
	int ok = i < (uint32_t)nmaps;
	if (ok) memcpy(n, maps[i].name, sizeof n);
	mv_permit();
	return ok ? put(buf, size, n) : MV_EINVAL;
}

mv_err_t mv_keymap_title(uint32_t i, char *buf, uint32_t size)
{
	mv_forbid();
	char t[48];
	int ok = i < (uint32_t)nmaps;
	if (ok) memcpy(t, maps[i].ltitle[0] ? maps[i].ltitle : maps[i].title, sizeof t);
	mv_permit();
	return ok ? put(buf, size, t) : MV_EINVAL;
}

int32_t mv_keymap_current(void) { return cur; }

mv_err_t mv_keymap_select(uint32_t i)
{
	if (i >= (uint32_t)nmaps) return MV_EINVAL;
	cur = (int32_t)i;
	return 0;
}

/* Caps Lock turns the case of the map's letters (its caps bits) */
uint32_t mv_key_char(uint32_t key, uint32_t mods)
{
	if (mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI) || key < 0x04 || key > 0x38) return 0;
	uint32_t i = key - 0x04;
	mv_forbid();
	const struct keymap *m = &maps[cur < nmaps ? cur : 0];
	uint32_t lo = m->lo[i], hi = m->hi[i];
	int sh = (mods & MV_MOD_SHIFT) != 0;
	if ((mods & MV_MOD_CAPS) && (m->caps[i >> 3] >> (i & 7) & 1)) sh = !sh;
	mv_permit();
	return sh ? hi : lo;
}

const char *mv_lang(void) { return cfg.lang; }
int32_t mv_tz_offset(int64_t t) { (void)t; return cfg.rtc == MV_RTC_UTC ? cfg.tz : 0; }   /* local clock: no zone */
/* slots 10, 11: published empty (locale.lock, О6.5); written when a program needs them */
int32_t mv_fmt_time(char *buf, uint32_t size, int64_t t, uint32_t style) { (void)buf; (void)size; (void)t; (void)style; return MV_ENOSYS; }
int32_t mv_fmt_number(char *buf, uint32_t size, int64_t value, uint32_t decimals) { (void)buf; (void)size; (void)value; (void)decimals; return MV_ENOSYS; }

mv_err_t mv_locale_get(struct mv_locale_cfg *c)
{
	if (!c || c->size < sizeof *c) return MV_EINVAL;
	mv_forbid();
	*c = cfg;
	mv_permit();
	c->size = sizeof *c;
	return 0;
}

/* ---------------------------------------------------------------- the files */
#define KEYMAPS "/disk/System/Keymaps"
#define LOCALE_CFG "/disk/System/Settings/locale.cfg"
#define FILE_MAX 4096                   /* a .kmap / locale.cfg read at most */

static char *skip(char *p) { while (*p == ' ' || *p == '\t') p++; return p; }
static char *word(char **pp)            /* the next word (ends with blank / end), 0 none */
{
	char *p = skip(*pp);
	if (!*p) return 0;
	char *w = p;
	while (*p && *p != ' ' && *p != '\t') p++;
	if (*p) *p++ = 0;
	*pp = p;
	return w;
}
static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

/* one character: a single UTF-8 one, or U+XXXX (a space, a control); 0: bad */
static uint32_t one_char(const char *w)
{
	const uint8_t *s = (const uint8_t *)w;
	if (s[0] == 'U' && s[1] == '+' && s[2]) {
		uint32_t v = 0;
		int k = 2;
		for (; s[k]; k++) { int h = hexv(s[k]); if (h < 0 || k > 5) return 0; v = v * 16 + (uint32_t)h; }
		return v;
	}
	uint32_t c = s[0], n = 0;
	if (c < 0x80) n = 0;
	else if ((c & 0xE0) == 0xC0) { c &= 0x1F; n = 1; }
	else if ((c & 0xF0) == 0xE0) { c &= 0x0F; n = 2; }
	else return 0;
	for (uint32_t k = 1; k <= n; k++) { if ((s[k] & 0xC0) != 0x80) return 0; c = c << 6 | (s[k] & 0x3F); }
	return s[n + 1] || c < 0x20 ? 0 : c;
}

volatile uint32_t __mv_locale_gen;      /* +1 by each load (wm's start; mv_locale_set of a new language): wm reads its catalog again */

static int32_t slurp(const char *path, char *b, uint32_t size)
{
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) return fd;
	int32_t n = mv_read(fd, b, size - 1);
	mv_close(fd);
	if (n < 0) return n;
	b[n] = 0;
	return n;
}

/* the lines of b, '#' a remark: f(line) for each not empty one */
static void lines(char *b, void (*f)(char *, void *), void *arg)
{
	while (*b) {
		char *e = b;
		while (*e && *e != '\n') e++;
		char *nx = *e ? e + 1 : e;
		*e = 0;
		if (e > b && e[-1] == '\r') e[-1] = 0;
		for (char *h = b; *h; h++) if (*h == '#') { *h = 0; break; }
		char *l = skip(b);
		if (*l) f(l, arg);
		b = nx;
	}
}

/* "key = value": value (trailing blanks cut), 0 not that key */
static char *value_of(char *l, const char *key)
{
	size_t k = strlen(key);
	if (strncmp(l, key, k)) return 0;
	char *p = skip(l + k);
	if (*p != '=') return 0;
	p = skip(p + 1);
	char *e = p + strlen(p);
	while (e > p && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
	return p;
}

static int name_ok(const char *s)       /* a keymap's name: 1..7 of A-Z 0-9 _ */
{
	size_t n = strlen(s);
	if (!n || n > 7) return 0;
	for (; *s; s++) if (!((*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_')) return 0;
	return 1;
}

int32_t __mv_locale_bad;                /* the lines skipped by the last load (the tests) */
static const char *kmap_lang = "en";    /* the language the keymaps' titles are read for */
static void kmap_line(char *l, void *arg)
{
	struct keymap *m = arg;
	char *v;
	if ((v = value_of(l, "name"))) { if (name_ok(v)) strcpy(m->name, v); else __mv_locale_bad++; return; }
	if ((v = value_of(l, "title"))) { size_t n = strlen(v); if (n && n < sizeof m->title) memcpy(m->title, v, n + 1); else __mv_locale_bad++; return; }
	if (!strncmp(l, "title.", 6)) {         /* title.<lang>: only the current language's kept */
		char k[16] = "title.";
		size_t ln = strlen(kmap_lang);
		memcpy(k + 6, kmap_lang, ln + 1);
		if ((v = value_of(l, k))) { size_t n = strlen(v); if (n && n < sizeof m->ltitle) memcpy(m->ltitle, v, n + 1); else __mv_locale_bad++; }
		else { char *p = l + 6; while (*p >= 'a' && *p <= 'z') p++; if (p == l + 6 || p - l > 14 || (*p != ' ' && *p != '\t' && *p != '=')) __mv_locale_bad++; }
		return;
	}
	char *p = l, *kw = word(&p), *a = word(&p), *b = word(&p), *c = word(&p), *more = word(&p);
	int h1 = kw ? hexv(kw[0]) : -1, h2 = kw && kw[0] ? hexv(kw[1]) : -1;
	uint32_t key = h1 >= 0 && h2 >= 0 && !kw[2] ? (uint32_t)(h1 * 16 + h2) : 0;
	uint32_t lo = a ? one_char(a) : 0, hi = b ? one_char(b) : 0;
	if (key < 0x04 || key > 0x38 || !lo || !hi || lo > 0xFFFF || hi > 0xFFFF || more || (c && strcmp(c, "caps"))) { __mv_locale_bad++; return; }
	uint32_t i = key - 0x04;
	m->lo[i] = (uint16_t)lo;
	m->hi[i] = (uint16_t)hi;
	if (c) m->caps[i >> 3] |= (uint8_t)(1u << (i & 7)); else m->caps[i >> 3] &= (uint8_t)~(1u << (i & 7));
}

/* one .kmap into m (EN for the keys it does not give); 1: it has a name of its own */
static int kmap_read(const char *path, struct keymap *m, char *b)
{
	if (slurp(path, b, FILE_MAX) < 0) return 0;
	en_map(m);
	m->name[0] = 0;
	m->title[0] = 0;
	m->ltitle[0] = 0;
	lines(b, kmap_line, m);
	if (!m->name[0]) return 0;              /* EN: a second one, as any name twice (the caller) */
	if (!m->title[0]) strcpy(m->title, m->name);
	return 1;
}

struct cfg_read { struct mv_locale_cfg c; char on[MV_KEYMAP_MAX * 8 + 8]; };
static int tz_parse(const char *v, int32_t *tz)   /* "+03:00", "-05:30", "0" */
{
	if (!strcmp(v, "0")) { *tz = 0; return 1; }
	int s = v[0] == '+' ? 1 : v[0] == '-' ? -1 : 0;
	if (!s || strlen(v) != 6 || v[3] != ':') return 0;
	for (int k = 1; k < 6; k++) if (k != 3 && (v[k] < '0' || v[k] > '9')) return 0;
	int32_t h = (v[1] - '0') * 10 + v[2] - '0', m = (v[4] - '0') * 10 + v[5] - '0';
	int32_t t = s * (h * 3600 + m * 60);
	if (m > 59 || t < MV_TZ_MIN || t > MV_TZ_MAX) return 0;
	*tz = t;
	return 1;
}
static void cfg_line(char *l, void *arg)
{
	struct cfg_read *r = arg;
	char *v;
	if ((v = value_of(l, "lang"))) {
		size_t n = strlen(v);
		int ok = n >= 2 && n < sizeof r->c.lang;
		for (size_t k = 0; ok && k < n; k++) ok = v[k] >= 'a' && v[k] <= 'z';
		if (ok) memcpy(r->c.lang, v, n + 1); else __mv_locale_bad++;
	} else if ((v = value_of(l, "tz"))) {
		if (!tz_parse(v, &r->c.tz)) __mv_locale_bad++;
	} else if ((v = value_of(l, "keysw"))) {
		if (!strcmp(v, "ctrl+shift")) r->c.keysw = MV_KEYSW_CTRL_SHIFT;
		else if (!strcmp(v, "alt+shift")) r->c.keysw = MV_KEYSW_ALT_SHIFT;
		else if (!strcmp(v, "caps")) r->c.keysw = MV_KEYSW_CAPS;
		else __mv_locale_bad++;
	} else if ((v = value_of(l, "rtc"))) {
		if (!strcmp(v, "local")) r->c.rtc = MV_RTC_LOCAL;
		else if (!strcmp(v, "utc")) r->c.rtc = MV_RTC_UTC;
		else __mv_locale_bad++;
	} else if ((v = value_of(l, "keymaps"))) {
		if (strlen(v) < sizeof r->on) strcpy(r->on, v); else __mv_locale_bad++;
	} else __mv_locale_bad++;
}

static int by_name(const struct keymap *a, const struct keymap *b) { return strcmp(a->name, b->name); }

int32_t __mv_tz_offset_hook(int64_t t) { return mv_tz_offset(t); }
extern int32_t (*__mv_tz_offset_fn)(int64_t t);

/* the keymaps' files and locale.cfg read again (wm's start, the tests); the current keymap kept by its name */
int32_t __mv_locale_load(void)
{
	static char b[FILE_MAX];
	struct mv_os_info oi = { sizeof oi };
	mv_os_info(&oi);
	safe = (oi.boot_flags & MV_BOOT_SAFE) != 0;
	__mv_locale_bad = 0;
	int n = 1;
	en_map(&next[0]);
	struct cfg_read r = { { sizeof r.c, "en", 0, MV_KEYSW_CTRL_SHIFT, 0, MV_RTC_LOCAL }, "EN RU" };
	{
		if (slurp(LOCALE_CFG, b, FILE_MAX) >= 0) lines(b, cfg_line, &r);
		kmap_lang = r.c.lang;
		int32_t dd = mv_opendir(KEYMAPS);
		struct mv_dirent de = { .size = sizeof de };
		while (dd >= 0 && n < MV_KEYMAP_MAX && mv_readdir(dd, &de) == 0) {
			size_t l = strlen(de.name);
			if ((de.mode & MV_S_IFDIR) || l < 6 || strcmp(de.name + l - 5, ".kmap") || l + sizeof KEYMAPS + 1 > 300) continue;
			char p[300];
			memcpy(p, KEYMAPS "/", sizeof KEYMAPS);
			memcpy(p + sizeof KEYMAPS, de.name, l + 1);
			if (!kmap_read(p, &next[n], b)) { __mv_locale_bad++; continue; }
			int dup = 0;
			for (int k = 0; k < n; k++) dup |= !strcmp(next[k].name, next[n].name);
			if (dup) { __mv_locale_bad++; continue; }
			for (int k = n; k > 1 && by_name(&next[k], &next[k - 1]) < 0; k--) {   /* by name, after EN */
				struct keymap t = next[k]; next[k] = next[k - 1]; next[k - 1] = t;
			}
			n++;
		}
		if (dd >= 0) mv_close(dd);
		kmap_lang = "en";
	}
	if (safe) {
		r.c.keysw = MV_KEYSW_CTRL_SHIFT;
		strcpy(r.on, !strcmp(r.c.lang, "uk") || !strcmp(r.c.lang, "zm") ? "UA" : !strcmp(r.c.lang, "ru") || !strcmp(r.c.lang, "ol") ? "RU" : "EN");
	}
	uint32_t on = 1;                        /* EN always */
	char *p = r.on, *w;
	while ((w = word(&p)))
		for (int k = 0; k < n; k++) if (!strcmp(next[k].name, w)) on |= 1u << k;
	r.c.keymaps = on;
	mv_forbid();
	char was[8];
	memcpy(was, maps[cur].name, sizeof was);
	memcpy(maps, next, (size_t)n * sizeof maps[0]);
	nmaps = n;
	int c = 0;
	for (int k = 0; k < n; k++) if (!strcmp(maps[k].name, was) && (on >> k & 1)) c = k;
	cur = c;
	cfg = r.c;
	__mv_tz_offset_fn = __mv_tz_offset_hook;
	__mv_locale_gen++;
	mv_permit();
	return n;
}

static void put_s(char **o, const char *s) { size_t n = strlen(s); memcpy(*o, s, n); *o += n; }

mv_err_t mv_locale_set(const struct mv_locale_cfg *c)
{
	if (!c || c->size < sizeof *c) return MV_EINVAL;
	size_t ln = strnlen(c->lang, sizeof c->lang);
	int ok = ln >= 2 && ln < sizeof c->lang;
	for (size_t k = 0; ok && k < ln; k++) ok = c->lang[k] >= 'a' && c->lang[k] <= 'z';
	if (!ok || c->tz < MV_TZ_MIN || c->tz > MV_TZ_MAX || c->tz % 60 || c->keysw > MV_KEYSW_CAPS || c->rtc > MV_RTC_UTC
	    || (c->keymaps >> nmaps) || !(c->keymaps & 1))
		return MV_EINVAL;
	char t[160], *o = t;
	mv_forbid();
	int relang = strcmp(cfg.lang, c->lang) != 0;
	cfg.size = sizeof cfg;
	memcpy(cfg.lang, c->lang, ln + 1);
	cfg.tz = c->tz;
	cfg.keysw = c->keysw;
	cfg.keymaps = c->keymaps;
	cfg.rtc = c->rtc;
	if (!(cfg.keymaps >> cur & 1)) cur = 0;   /* the current one turned off: EN */
	put_s(&o, "# Malvina OS: the locale (written by mv_locale_set)\nlang = ");
	put_s(&o, cfg.lang);
	int32_t a = cfg.tz < 0 ? -cfg.tz : cfg.tz, h = a / 3600, m = a / 60 % 60;
	char z[8] = { cfg.tz < 0 ? '-' : '+', (char)('0' + h / 10), (char)('0' + h % 10), ':', (char)('0' + m / 10), (char)('0' + m % 10), 0 };
	put_s(&o, "\ntz = ");
	put_s(&o, z);
	put_s(&o, cfg.keysw == MV_KEYSW_ALT_SHIFT ? "\nkeysw = alt+shift" : cfg.keysw == MV_KEYSW_CAPS ? "\nkeysw = caps" : "\nkeysw = ctrl+shift");
	put_s(&o, cfg.rtc == MV_RTC_UTC ? "\nrtc = utc" : "\nrtc = local");
	put_s(&o, "\nkeymaps =");
	for (int k = 0; k < nmaps; k++) if (cfg.keymaps >> k & 1) { put_s(&o, " "); put_s(&o, maps[k].name); }
	put_s(&o, "\n");
	mv_permit();
	if (safe) return 0;
	mv_mkdir("/disk/System", 0755);
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(LOCALE_CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return fd;
	int32_t w = mv_write(fd, t, (uint32_t)(o - t));
	int32_t e = mv_close(fd);
	if (w < 0) return w;
	if (w != o - t) return MV_EIO;
	if (e < 0) return e;
	if (relang) __mv_locale_load();         /* the keymaps' titles in the new language (locale.cfg just written) */
	return 0;
}

/* ---------------------------------------------------------------- catalogs (slots 1-4) */
#define LOCALE_DIR "/disk/System/Locale/"
#define CAT_MAX (64 * 1024)                 /* a catalog's file at most */
struct mv_catalog { uint32_t n; struct cat_ent { uint32_t id; const char *s; } *e; char *text; };

static int cat_name_ok(const char *s)       /* the program's: 1..31 of a-z 0-9 _ - */
{
	size_t n = strlen(s);
	if (!n || n > 31) return 0;
	for (; *s; s++) if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_' || *s == '-')) return 0;
	return 1;
}

/* one line in place: "<number> <text>" -> id, the text unescaped; 0 bad */
static int cat_line(char *l, uint32_t *id, char **txt)
{
	char *p = l;
	uint32_t v = 0;
	if (*p < '0' || *p > '9') return 0;
	for (; *p >= '0' && *p <= '9'; p++) { v = v * 10 + (uint32_t)(*p - '0'); if (v > 9999999) return 0; }
	if (*p != ' ' && *p != '\t') return 0;
	p = skip(p);
	char *e = p + strlen(p);
	while (e > p && (e[-1] == ' ' || e[-1] == '\t')) e--;   /* trailing blanks: \s */
	if (e == p) return 0;
	char *o = p;
	for (char *q = p; q < e; q++) {
		if (*q != '\\') { *o++ = *q; continue; }
		if (++q == e) return 0;
		switch (*q) {
		case 'n': *o++ = '\n'; break;
		case 't': *o++ = '\t'; break;
		case 's': *o++ = ' '; break;
		case '\\': *o++ = '\\'; break;
		default: return 0;
		}
	}
	*o = 0;
	*id = v;
	*txt = p;
	return 1;
}

int32_t __mv_cat_bad;                       /* the lines skipped by the last mv_cat_open (the tests) */
mv_catalog_t *mv_cat_open(const char *name)
{
	if (!name || !cat_name_ok(name)) return 0;
	char lang[8];
	mv_forbid();
	memcpy(lang, cfg.lang, sizeof lang);
	mv_permit();
	char path[sizeof LOCALE_DIR + 8 + 32 + 4];
	char *o = path;
	put_s(&o, LOCALE_DIR);
	put_s(&o, lang);
	put_s(&o, "/");
	put_s(&o, name);
	put_s(&o, ".cat");
	*o = 0;
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) return 0;
	struct mv_stat st = { .size = sizeof st };
	int32_t sz = mv_fstat(fd, &st) < 0 || st.bytes > CAT_MAX ? -1 : (int32_t)st.bytes;
	char *t = sz >= 0 ? mv_alloc((uint32_t)sz + 1, MV_MEM_PROCESS) : 0;
	int32_t got = t ? mv_read(fd, t, (uint32_t)sz) : -1;
	mv_close(fd);
	if (sz < 0 || got != sz) { mv_free(t); return 0; }
	t[sz] = 0;
	uint32_t nl = 1;
	for (int32_t k = 0; k < sz; k++) nl += t[k] == '\n';
	mv_catalog_t *c = mv_alloc(sizeof *c + nl * sizeof c->e[0], MV_MEM_PROCESS);
	if (!c) { mv_free(t); return 0; }
	c->e = (struct cat_ent *)(c + 1);
	c->text = t;
	c->n = 0;
	__mv_cat_bad = 0;
	for (char *b = t; *b;) {
		char *e = b;
		while (*e && *e != '\n') e++;
		char *nx = *e ? e + 1 : e;
		*e = 0;
		if (e > b && e[-1] == '\r') e[-1] = 0;   /* CRLF */
		char *l = skip(b), *txt;
		uint32_t id;
		if (*l && *l != '#') {
			if (!cat_line(l, &id, &txt)) __mv_cat_bad++;
			else {                          /* sorted by id; a number twice: the first */
				uint32_t k = c->n;
				while (k && c->e[k - 1].id > id) k--;
				if (k && c->e[k - 1].id == id) __mv_cat_bad++;
				else {
					memmove(&c->e[k + 1], &c->e[k], (c->n - k) * sizeof c->e[0]);
					c->e[k].id = id;
					c->e[k].s = txt;
					c->n++;
				}
			}
		}
		b = nx;
	}
	return c;
}

void mv_cat_close(mv_catalog_t *c)
{
	if (!c) return;
	mv_free(c->text);
	mv_free(c);
}

const char *mv_str(mv_catalog_t *c, uint32_t id, const char *def)
{
	if (!c) return def;
	uint32_t lo = 0, hi = c->n;
	while (lo < hi) {
		uint32_t m = (lo + hi) / 2;
		if (c->e[m].id < id) lo = m + 1; else hi = m;
	}
	return lo < c->n && c->e[lo].id == id ? c->e[lo].s : def;
}
