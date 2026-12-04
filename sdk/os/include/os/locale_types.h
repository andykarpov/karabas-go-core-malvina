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

#endif
