/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: types of the locale library (language, message catalogs, keymaps, formats). О0.
 * UI languages: en (built in), ru; others by adding catalogs. Catalogs: /disk/System/Locale/<lang>/<name>.cat;
 * keymaps: /disk/System/Keymaps/<name>.kmap (EN, RU first), switched by Ctrl+Shift (a setting). */
#ifndef OS_LOCALE_TYPES_H
#define OS_LOCALE_TYPES_H
#include "os/types.h"

#define MV_TIME_DATE      0x0001        /* 04.12.2026 / 12/04/2026 */
#define MV_TIME_TIME      0x0002        /* 13:05 */
#define MV_TIME_SECONDS   0x0004
#define MV_TIME_LONG      0x0008        /* 4 декабря 2026 / December 4, 2026 */
#define MV_TIME_LOCAL     0x0010        /* t is UTC, shown in the local time zone */

/* OS-API 61, О6.3: the system's locale settings (locale.cfg, written by mv_locale_set) */
#define MV_KEYSW_CTRL_SHIFT 0           /* the keymaps switched by Ctrl+Shift (the default) */
#define MV_KEYSW_ALT_SHIFT  1
#define MV_KEYSW_CAPS       2           /* Caps Lock: then it is no Caps Lock */
#define MV_RTC_LOCAL        0           /* the board's clock in local time (as the ZX cores set it): shown as it is, no zone */
#define MV_RTC_UTC          1           /* the clock in UTC: local = UTC + tz */
#define MV_KEYMAP_MAX       8           /* EN (built in) and up to 7 .kmap files */
#define MV_TZ_MIN           (-12 * 3600)
#define MV_TZ_MAX           (14 * 3600)
struct mv_locale_cfg {
	uint32_t size;
	char lang[8];                   /* "en" (the programs' own texts), "ru", "uk", "ol", "zm" (catalogs) */
	int32_t tz;                     /* seconds east of UTC, MV_TZ_MIN..MV_TZ_MAX, whole minutes; no summer time */
	uint32_t keysw;                 /* MV_KEYSW_* */
	uint32_t keymaps;               /* the keymaps on (bit i: mv_keymap_name(i)); EN always */
	uint32_t rtc;                   /* MV_RTC_*: how the board's clock runs (shared by all the cores) */
};

#endif
