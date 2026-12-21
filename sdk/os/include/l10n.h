/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: a program's texts (OS-API 61, О6.3). The program's own are English; the other languages are its catalog
 * /disk/System/Locale/<lang>/<name>.cat (locale's mv_cat_open; "locale.h": the library's header). In the code:
 *   T(12, "Open")                    the text 12: the catalog's, else the English
 *   TS(13, "Close")                  the same for a static table (struct mv_tstr), shown by TT(x)
 *   P(14, n, "object", "objects")    a plural: 14 + the language's form (en: 2 forms, ru: 3 - 14, 15, 16)
 * The numbers: one English text each, 0 the program's name. tools/catcheck.py checks the catalogs against the code.
 * The catalog: the program's variable L10N_CAT (default: l10n_cat), opened by mv_cat_open("name") at its start. */
#ifndef OS_L10N_H
#define OS_L10N_H
#include "os/types.h"
#include "locale.h"

#ifndef L10N_CAT
#define L10N_CAT l10n_cat
#endif

struct mv_tstr {                        /* fixed: a text of a static table (TS) */
	uint32_t id;
	const char *s;
};

#define T(n, s)          mv_str(L10N_CAT, (n), (s))
#define TS(n, s)         { (n), (s) }
#define TT(x)            mv_str(L10N_CAT, (x).id, (x).s)
#define P(n, k, one, other) mv_plural(L10N_CAT, (n), (k), (one), (other))

/* the form of k: ru / uk / be, ol / zm (О33: the joke ones): 0 one (1, 21), 1 few (2-4, 22-24), 2 many (0, 5-20, 25); else 0 for 1, 1 for the rest.
 * No catalog: the English forms by the English rule. */
static inline const char *mv_plural(mv_catalog_t *c, uint32_t id, int32_t k, const char *one, const char *other)
{
	uint32_t a = k < 0 ? (uint32_t)-k : (uint32_t)k, f;
	const char *l = mv_lang();
	uint32_t slav = c && l && l[0] && l[1] && !l[2] &&
	           ((l[0] == 'r' && l[1] == 'u') || (l[0] == 'u' && l[1] == 'k') || (l[0] == 'b' && l[1] == 'e') ||
	            (l[0] == 'o' && l[1] == 'l') || (l[0] == 'z' && l[1] == 'm'));
	if (slav) f = a % 10 == 1 && a % 100 != 11 ? 0 : a % 10 >= 2 && a % 10 <= 4 && (a % 100 < 12 || a % 100 > 14) ? 1 : 2;
	else f = a == 1 ? 0 : 1;
	return mv_str(c, id + f, f ? other : one);
}

#endif
