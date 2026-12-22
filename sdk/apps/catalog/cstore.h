/* Malvina OS (О24): what Catalog.mvx does with the network and the card, by a task of its own (cstore.c): the window
 * never waits. Orders one at a time (cs_order), their course in cs_view. */
#ifndef CSTORE_H
#define CSTORE_H
#include <stdint.h>
#include "ccore.h"
#include "csys.h"
#include "../../os/dos/pkg.h"

struct cs_here { int32_t img, sd; char img_show[PKG_SHOW + 1], sd_show[PKG_SHOW + 1]; };
struct cs_sys { struct sysd d; struct sys_now now; char text[SYSD_TEXT + 1]; };
#define SYS_ID "malvina"                /* its row's id: no package has it (tools/mkcatalog.py) */
struct cs_set {                         /* a catalogue read: the window's once taken */
	struct cat c;                   /* О31: the last of c.p may be the system: sysk */
	struct cs_here here[CAT_MAX + 1];
	struct cs_sys *sys;             /* NULL: none told, a test build */
	int sysk;                       /* its row, -1 */
	char text[CAT_TEXT + 1];
	uint8_t *icons;                 /* CAT_ICON each; NULL: not read */
};
enum { CO_NONE = 0, CO_LOAD, CO_CHECK, CO_INSTALL, CO_REMOVE, CO_TRY, CO_CHANGES };        /* CO_TRY: CO_CHECK of another address (cs_try);
                                                                                         * CO_CHANGES: a history (cs_changes) */
enum { CSE_OK = 0, CSE_NET = -1, CSE_SIG = -2, CSE_SUM = -3, CSE_CARD = -4, CSE_FULL = -5, CSE_DISK = -6, CSE_BUSY = -7, CSE_STOP = -8, CSE_NEW = -9,
	CSE_NONE = -10 };               /* the server answers, the file is not there (a mirror that lags; no catalogue at that address) */
struct cs_view {
	int op;                         /* the order being done, CO_NONE: none */
	int ended, err;                 /* ended: +1 by each order done, err: how (CSE_*) */
	uint32_t done, total;           /* an install: bytes */
	uint64_t room;                  /* free on the card, 0: no card */
	char id[PKG_ID + 1], file[40];
};
#define CS_ADDR 120
#define CS_CDN "http://dl.karabas.uk/store/malvina"     /* Cloudflare: 10 times the ESP8266's speed from the server itself */
#define CS_DIRECT "http://karabas.uk/store/malvina"     /* О32: past it */
struct cs_cfg { int daily; char server[CS_ADDR], own[CS_ADDR]; };       /* own: the address typed last, kept while another is chosen; "" none */
extern struct cs_cfg cs_cfg;
void cs_cfg_read(void);
void cs_cfg_write(void);

int cs_start(void);                     /* the task; 0 no */
void cs_quit(void);                     /* waits for it (a stop told: about a second at most) */
int cs_order(int op, const struct cs_set *s, int k);    /* CO_INSTALL: package k of s; CO_REMOVE: too; 0: busy */
int cs_try(const char *server);          /* the catalogue asked there, cs_cfg as it is; cs_stop: nothing is given; 0: busy */
void cs_stop(void);
int cs_changes(const struct cs_set *s, int k);  /* О34: package k's history (the system's row: the catalogue's); 0: busy, or none */
char *cs_changes_take(uint32_t *n, int *kept);  /* what CO_CHANGES got (the caller frees it), NULL none; kept: the card's of an older
                                                 * version (no connection) */
void cs_look(struct cs_view *v);
struct cs_set *cs_take(void);           /* a new catalogue, once; NULL none */
void cs_free(struct cs_set *s);
void cs_here(struct cs_set *s);         /* the versions in the image and on the card, read again */
int64_t cs_checked(void);               /* when the catalogue was asked last (UTC), 0 never */
void cs_updates_put(const struct cs_set *s, int64_t when, int ru);   /* updates.txt: for the top bar (os/wm/wm.c); when 0: as it was */
int cs_daily(int ru);                   /* Catalog.mvx -check (started by wm, no window): the program's end code */
#endif
