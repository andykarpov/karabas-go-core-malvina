/* О6.3 o6locale: the locale library's files (OS-API 61): the keymaps of /disk/System/Keymaps/<name>.kmap (RU, UA and
 * broken ones), /disk/System/Settings/locale.cfg (good and broken lines), mv_locale_get / set (the file it writes,
 * the refused ones), the time zone hook of dos, the switch of the setting in wm (Ctrl+Shift, Alt+Shift, Caps Lock:
 * only the keymaps on); the catalogs /disk/System/Locale/<lang>/<name>.cat (mv_cat_open / mv_str: good and broken lines,
 * no file, a bad name, the language switched), the keymaps' titles by the language. The emulator: --disk font.img with /kmaps/RU.kmap, UA.kmap (tests/o6locale/run.sh). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "locale.h"
#include "../kernel/kernel.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_locale_load(void);
int32_t __mv_wm_start(void);
mv_err_t __mv_wm_quit(int32_t keep);
extern int32_t __mv_locale_bad, __mv_cat_bad;
extern volatile uint32_t __mv_locale_gen;
extern int32_t (*__mv_tz_offset_fn)(int64_t t);
extern int __mv_wm_no_cursor;
static int bad;
static void say(const char *f, ...)
{
	char b[400];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-72s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-60s %s  %s\n", what, ok ? "ok" : "WRONG", ok ? "" : got);
	if (!ok) { say("  want: %s\n", want); bad++; }
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(250); }
static void put_file(const char *p, const char *s)
{
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, s, (uint32_t)strlen(s)); mv_close(fd); }
}
static const char *slurp(const char *p)
{
	static char b[1024];
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n = fd >= 0 ? mv_read(fd, b, sizeof b - 1) : -1;
	if (fd >= 0) mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	return b;
}
static void copy(const char *from, const char *to) { put_file(to, slurp(from)); }
static const char *name(int i) { static char b[16]; return mv_keymap_name((uint32_t)i, b, sizeof b) == 0 ? b : "?"; }
static const char *title(int i) { static char b[64]; return mv_keymap_title((uint32_t)i, b, sizeof b) == 0 ? b : "?"; }
static int find(const char *n) { for (int i = 0; i < mv_keymap_count(); i++) if (!strcmp(name(i), n)) return i; return -1; }
static long ch(uint32_t key, uint32_t mods) { return (long)mv_key_char(key, mods); }
static struct mv_locale_cfg get(void) { struct mv_locale_cfg c = { sizeof c }; mv_locale_get(&c); return c; }
static uint32_t rtc_mode = MV_RTC_UTC;   /* set() with it */
static long set(const char *lang, int32_t tz, uint32_t sw, uint32_t on)
{
	struct mv_locale_cfg c = { sizeof c, "", tz, sw, on, rtc_mode };
	strncpy(c.lang, lang, sizeof c.lang);
	return mv_locale_set(&c);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	mv_unlink("/disk/System/Settings/locale.cfg");
	__mv_wm_no_cursor = 1;
	check("the wm task starts (it loads the locale: none there)", __mv_wm_start(), 0);
	check("no keymap files: EN only", mv_keymap_count(), 1);
	check_s("  EN's title", title(0), "English (US)");
	struct mv_locale_cfg c = get();
	check_s("  defaults: lang en", c.lang, "en");
	check("  no catalog: NULL (the program's English)", mv_cat_open("files") == 0, 1);
	check_s("  mv_str of NULL: the default", mv_str(0, 1, "Open"), "Open");
	check("  tz 0, Ctrl+Shift, EN on, the clock local", c.tz * 100 + (long)c.keysw * 10 + (long)c.keymaps + (long)c.rtc * 1000, 1);
	check("  get with a short size: refused", mv_locale_get(&(struct mv_locale_cfg){ 8 }), MV_EINVAL);
	check("  dos's time zone hook set", __mv_tz_offset_fn != 0, 1);

	/* the real RU and UA */
	mv_mkdir("/disk/System", 0755);
	mv_mkdir("/disk/System/Keymaps", 0755);
	copy("/disk/kmaps/UA.kmap", "/disk/System/Keymaps/UA.kmap");   /* UA first in the folder: sorted after RU */
	copy("/disk/kmaps/RU.kmap", "/disk/System/Keymaps/RU.kmap");
	check("RU.kmap, UA.kmap: 3 keymaps", __mv_locale_load(), 3);
	check("  no line skipped", __mv_locale_bad, 0);
	check_s("  by name after EN: 1 RU", name(1), "RU");
	check_s("  2 UA", name(2), "UA");
	check_s("  RU's title (en)", title(1), "Russian (ЙЦУКЕН)");
	check_s("  UA's title (en)", title(2), "Ukrainian (ЙЦУКЕН)");
	check("  no locale.cfg: EN and RU on", (long)get().keymaps, 3);
	check("  a name too short for the buffer", mv_keymap_name(1, (char[2]){ 0 }, 2), MV_ERANGE);
	check("  a title past the end", mv_keymap_title(3, (char[8]){ 0 }, 8), MV_EINVAL);
	mv_keymap_select(1);
	check("RU: a is ф", ch(0x04, 0), 0x444);
	check("  Shift: Ф", ch(0x04, MV_MOD_SHIFT), 0x424);
	check("  Caps: Ф", ch(0x04, MV_MOD_CAPS), 0x424);
	check("  Caps + Shift: ф", ch(0x04, MV_MOD_CAPS | MV_MOD_SHIFT), 0x444);
	check("  Shift+3: №", ch(0x20, MV_MOD_SHIFT), 0x2116);
	check("  Caps on 3: 3 (not a letter)", ch(0x20, MV_MOD_CAPS), '3');
	check("  / is .", ch(0x38, 0), '.');
	check("  ` is ё", ch(0x35, 0), 0x451);
	check("  Enter as EN (not in the file)", ch(0x28, 0), '\n');
	check("  Space", ch(0x2C, 0), ' ');
	check("  Ctrl+a: none", ch(0x04, MV_MOD_CTRL), 0);
	mv_keymap_select(2);
	check("UA: s is і", ch(0x16, 0), 0x456);
	check("  ] is ї, Shift: Ї", ch(0x30, 0) * 0x10000 + ch(0x30, MV_MOD_SHIFT), 0x457L * 0x10000 + 0x407);
	check("  ' is є", ch(0x34, 0), 0x454);
	check("  \\ is ґ, Caps: Ґ", ch(0x31, 0) * 0x10000 + ch(0x31, MV_MOD_CAPS), 0x491L * 0x10000 + 0x490);
	check("  a is ф (as RU)", ch(0x04, 0), 0x444);
	check("the current one kept by name through a load", __mv_locale_load() == 3 && mv_keymap_current() == 2, 0);   /* UA is off */
	check("  (UA off: back to EN)", mv_keymap_current(), 0);
	mv_keymap_select(1);
	check("  RU current (on): kept through a load", __mv_locale_load() == 3 && mv_keymap_current() == 1, 1);

	/* broken files */
	put_file("/disk/System/Keymaps/a_noname.kmap", "title = нет имени\n04 x X\n");
	put_file("/disk/System/Keymaps/dup.kmap", "name = RU\ntitle = второй RU\n");
	put_file("/disk/System/Keymaps/en.kmap", "name = EN\n");
	put_file("/disk/System/Keymaps/note.txt", "name = TXT\n");
	put_file("/disk/System/Keymaps/zz.kmap",
	         "# a remark\n\nname = ZZ\ntitle = проба   \n"
	         "04 ж Ж caps\n"          /* good */
	         "05 x\n"                 /* no Shift char */
	         "39 a A\n"               /* Caps Lock: not a char key */
	         "03 a A\n"               /* below */
	         "4 a A\n"                /* one digit */
	         "06 ab AB\n"             /* two chars */
	         "07 \xD0" "A X\n"        /* a broken UTF-8 */
	         "08 a A caps more\n"     /* a word too many */
	         "09 a A cap\n"           /* not "caps" */
	         "0A U+0041 U+0042\n"     /* U+: A B */
	         "0B U+00041 x\n"         /* 5 hex digits: at most 4 */
	         "0C U+20 U+20\r\n"       /* CRLF, a space */
	         "name = z!\n"            /* a bad name: the old one stays */
	         "foo = bar\n");          /* no such key */
	check("broken files: EN RU UA ZZ (no name, RU twice, EN, .txt: not taken)", __mv_locale_load(), 4);
	check("  the bad lines and files skipped", __mv_locale_bad, 3 + 10 + 1);
	int z = find("ZZ");
	check_s("  ZZ's title, its blanks cut", title(z), "проба");
	mv_keymap_select((uint32_t)z);
	check("  04: ж, Caps: Ж", ch(0x04, 0) * 0x10000 + ch(0x04, MV_MOD_CAPS), 0x436L * 0x10000 + 0x416);
	check("  05 (bad): as EN", ch(0x05, 0), 'b');
	check("  0A by U+: A, B; not a letter (no caps word)", ch(0x0A, 0) * 0x100 + ch(0x0A, MV_MOD_CAPS), 'A' * 0x100 + 'A');
	check("  0C: a space", ch(0x0C, MV_MOD_SHIFT), ' ');
	check("  07 (a broken UTF-8): as EN", ch(0x07, 0), 'd');
	check("  06 (bad): as EN, and EN's Caps", ch(0x06, MV_MOD_CAPS), 'C');
	mv_unlink("/disk/System/Keymaps/a_noname.kmap"); mv_unlink("/disk/System/Keymaps/dup.kmap");
	mv_unlink("/disk/System/Keymaps/en.kmap"); mv_unlink("/disk/System/Keymaps/note.txt"); mv_unlink("/disk/System/Keymaps/zz.kmap");

	/* locale.cfg */
	mv_mkdir("/disk/System/Settings", 0755);
	put_file("/disk/System/Settings/locale.cfg", "# x\nlang = en\ntz = +05:30\nkeysw = alt+shift\nrtc = utc\nkeymaps = UA XX\n");
	check("locale.cfg read: 3 keymaps", __mv_locale_load(), 3);
	check("  no bad line", __mv_locale_bad, 0);
	c = get();
	check_s("  lang en", c.lang, "en");
	check("  tz +05:30", c.tz, 5 * 3600 + 30 * 60);
	check("  Alt+Shift", (long)c.keysw, MV_KEYSW_ALT_SHIFT);
	check("  EN (always) and UA on (XX: no such)", (long)c.keymaps, 5);
	check("  rtc = utc", (long)c.rtc, MV_RTC_UTC);
	check("  mv_tz_offset", mv_tz_offset(0), 19800);
	check("  dos's hook: the same", __mv_tz_offset_fn ? __mv_tz_offset_fn(0) : -1, 19800);
	check_s("  mv_lang", mv_lang(), "en");
	put_file("/disk/System/Settings/locale.cfg", "lang = E1\nlang = x\ntz = +15:00\ntz = 3\ntz = +03:60\nkeysw = foo\ncolor = red\nrtc = gmt\nlang=ua\ntz=-12:00\n");
	__mv_locale_load();
	c = get();
	check("bad lines: 8 skipped", __mv_locale_bad, 8);
	check_s("  lang=ua (no blanks) taken", c.lang, "ua");
	check("  tz=-12:00 taken", c.tz, -12 * 3600);
	check("  the defaults: Ctrl+Shift, EN RU, local", (long)c.keysw * 10 + (long)c.keymaps + (long)c.rtc * 100, 3);
	check("  the clock local: no zone (tz -12:00 kept, not used)", mv_tz_offset(0), 0);
	check("  dos's hook: 0 too", __mv_tz_offset_fn ? __mv_tz_offset_fn(0) : -1, 0);

	/* catalogs */
	mv_mkdir("/disk/System/Locale", 0755);
	mv_mkdir("/disk/System/Locale/ru", 0755);
	put_file("/disk/System/Locale/ru/demo.cat",
	         "# Malvina: a test catalog\n"
	         "# Open\n"
	         "1 Открыть\n"
	         "  # a remark after blanks\n"
	         "\n"
	         "12\tКопия #2 \\\\ всё\r\n"     /* a tab between; '#' and \\ in the text; CRLF */
	         "3 Две\\nстроки\\tи таб\n"
	         "4 \\sпробел\\s   \n"        /* \\s: kept blanks; the real ones cut */
	         "1 второй раз\n"                /* a number twice: the first */
	         "x5 нет номера\n"
	         "6\n"                           /* no text */
	         "7 плохой \\q\n"                 /* an unknown escape */
	         "8 хвост \\\n"                   /* a backslash at the end */
	         "9Без пробела\n"
	         "99999999 большой\n"            /* past 9 999 999 */
	         "2 Сохранить");                 /* the last line without \n */
	check("catalog of lang en: none (the file is in ru)", mv_cat_open("demo") == 0, 1);
	check("set ru", set("ru", 0, MV_KEYSW_CTRL_SHIFT, 3), 0);
	check_s("  RU's title in ru", title(1), "русская (ЙЦУКЕН)");
	check_s("  UA's title in ru", title(2), "українська (ЙЦУКЕН)");
	check_s("  EN's title in ru: English (no file)", title(0), "English (US)");
	mv_catalog_t *cat = mv_cat_open("demo");
	check("ru/demo.cat opened", cat != 0, 1);
	check("  bad lines: 7", __mv_cat_bad, 7);
	check_s("  1", mv_str(cat, 1, "Open"), "Открыть");
	check_s("  2 (no \\n at the end)", mv_str(cat, 2, "Save"), "Сохранить");
	check_s("  12: tab, '#', \\\\, CR cut", mv_str(cat, 12, "?"), "Копия #2 \\ всё");
	check_s("  3: \\n \\t", mv_str(cat, 3, "?"), "Две\nстроки\tи таб");
	check_s("  4: \\s", mv_str(cat, 4, "?"), " пробел ");
	check_s("  0 (none): the default", mv_str(cat, 0, "Demo"), "Demo");
	check_s("  6 (no text): the default", mv_str(cat, 6, "six"), "six");
	check_s("  7 (bad escape): the default", mv_str(cat, 7, "seven"), "seven");
	check_s("  13 (none, past the last): the default", mv_str(cat, 13, "x"), "x");
	mv_cat_close(cat);
	mv_cat_close(0);
	check("a name with '/': refused", mv_cat_open("../ru/demo") == 0, 1);
	check("  '.': refused", mv_cat_open("demo.cat") == 0, 1);
	check("  capitals: refused", mv_cat_open("Demo") == 0, 1);
	check("  empty: refused", mv_cat_open("") == 0, 1);
	check("  NULL: refused", mv_cat_open(0) == 0, 1);
	check("  no such program: none", mv_cat_open("nosuch") == 0, 1);
	put_file("/disk/System/Locale/ru/demo2.cat", "5 пять");
	mv_catalog_t *c2 = mv_cat_open("demo2");
	check_s("  another catalog: its own", mv_str(c2, 5, "five"), "пять");
	mv_cat_close(c2);
	{
		static char big[66 * 1024];
		memset(big, '#', sizeof big - 1);
		big[sizeof big - 1] = 0;
		put_file("/disk/System/Locale/ru/huge.cat", big);
		struct mv_stat hs = { .size = sizeof hs };
		check("  (66 KB written)", mv_stat("/disk/System/Locale/ru/huge.cat", &hs) == 0 ? (long)hs.bytes : -1, (long)sizeof big - 1);
		check("  a file past 64 KB: none", mv_cat_open("huge") == 0, 1);
		mv_unlink("/disk/System/Locale/ru/huge.cat");
	}
	uint32_t g = __mv_locale_gen;
	check("set en", set("en", 0, MV_KEYSW_CTRL_SHIFT, 3), 0);
	check("  the language generation moved (wm reads its catalog)", __mv_locale_gen != g, 1);
	check("  lang en: demo none", mv_cat_open("demo") == 0, 1);
	check_s("  RU's title in en", title(1), "Russian (ЙЦУКЕН)");
	mv_unlink("/disk/System/Locale/ru/demo.cat");
	mv_unlink("/disk/System/Locale/ru/demo2.cat");

	/* mv_locale_set */
	check("set ru, -03:30, Caps, EN RU", set("ru", -3 * 3600 - 30 * 60, MV_KEYSW_CAPS, 3), 0);
	check_s("  locale.cfg written", slurp("/disk/System/Settings/locale.cfg"),
	        "# Malvina OS: the locale (written by mv_locale_set)\nlang = ru\ntz = -03:30\nkeysw = caps\nrtc = utc\nkeymaps = EN RU\n");
	check("  read back the same", __mv_locale_load() == 3 && get().tz == -3 * 3600 - 30 * 60 && get().keysw == MV_KEYSW_CAPS && get().keymaps == 3, 1);
	check("  tz +14:00: ok", set("ru", 14 * 3600, 0, 3), 0);
	check("  tz +14:01: refused", set("ru", 14 * 3600 + 60, 0, 3), MV_EINVAL);
	check("  tz -12:01: refused", set("ru", -12 * 3600 - 60, 0, 3), MV_EINVAL);
	check("  tz 30 s: refused (whole minutes)", set("ru", 30, 0, 3), MV_EINVAL);
	check("  keysw 3: refused", set("ru", 0, 3, 3), MV_EINVAL);
	rtc_mode = 2;
	check("  rtc 2: refused", set("ru", 0, 0, 3), MV_EINVAL);
	rtc_mode = MV_RTC_UTC;
	check("  no EN: refused", set("ru", 0, 0, 2), MV_EINVAL);
	check("  a keymap past the count: refused", set("ru", 0, 0, 9), MV_EINVAL);
	check("  lang \"x\": refused", set("x", 0, 0, 3), MV_EINVAL);
	check("  lang \"Ru\": refused", set("Ru", 0, 0, 3), MV_EINVAL);
	check("  a short size: refused", mv_locale_set(&(struct mv_locale_cfg){ 8 }), MV_EINVAL);
	check("  the refused ones changed nothing", get().tz, 14 * 3600);
	rtc_mode = MV_RTC_LOCAL;
	check("set the clock local, tz +03:00", set("ru", 3 * 3600, 0, 3), 0);
	check("  the offset 0, the setting kept", mv_tz_offset(0) * 100000L + get().tz, 3 * 3600);
	check_s("  rtc = local in the file", strstr(slurp("/disk/System/Settings/locale.cfg"), "\nrtc = local\n") ? "yes" : "no", "yes");
	rtc_mode = MV_RTC_UTC;
	mv_keymap_select(2);
	check("  UA current, turned off: EN", set("ru", 0, 0, 3) == 0 && mv_keymap_current() == 0, 1);

	/* wm's switch: only the ones on */
	check("set EN RU UA, Ctrl+Shift", set("ru", 0, MV_KEYSW_CTRL_SHIFT, 7), 0);
	keys("224 225 225u 224u");
	check("Ctrl+Shift: RU", mv_keymap_current(), 1);
	keys("224 225 225u 224u");
	check("  again: UA", mv_keymap_current(), 2);
	keys("224 225 6 6u 225u 224u");
	check("  Ctrl+Shift+C: not switched", mv_keymap_current(), 2);
	keys("224 225 225u 224u");
	check("  again: EN", mv_keymap_current(), 0);
	keys("226 225 225u 226u");
	check("  Alt+Shift with Ctrl+Shift set: not switched", mv_keymap_current(), 0);
	check("set EN UA, Alt+Shift", set("ru", 0, MV_KEYSW_ALT_SHIFT, 5), 0);
	keys("226 225 225u 226u");
	check("Alt+Shift: UA (RU off: skipped)", mv_keymap_current(), 2);
	keys("224 225 225u 224u");
	check("  Ctrl+Shift with Alt+Shift set: not switched", mv_keymap_current(), 2);
	keys("226 225 225u 226u");
	check("  Alt+Shift: EN", mv_keymap_current(), 0);
	check("set Caps Lock", set("ru", 0, MV_KEYSW_CAPS, 3), 0);
	keys("57 57u");
	check("Caps Lock: RU", mv_keymap_current(), 1);
	keys("57 57u");
	check("  again: EN", mv_keymap_current(), 0);
	set("ru", 0, MV_KEYSW_CTRL_SHIFT, 3);
	mv_unlink("/disk/System/Settings/locale.cfg");

	say("O6LOCALE END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
