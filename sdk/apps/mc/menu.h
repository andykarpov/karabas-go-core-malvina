/* Malvina Commander (О9.6, sketch o96-menu.png D1-D7): F9's menu bar and its drop-downs, F2's user menu (mc.menu)
 * and the settings (mc.cfg); no calls of the OS (tests/o9mc/menuhost.c runs it on the host).
 * The bar: on the top row only while a menu is open; a drop-down: A3's look (a single frame on light grey, the
 * chosen item white on blue, '•' what is on), clamped at the screen's right edge. */
#ifndef MENU_H
#define MENU_H
#include <stdint.h>
#include <stddef.h>
#include "scr.h"

struct mi {                             /* an item of a drop-down; t == 0: a separator */
	const char *t, *k;              /* the text, the key's name ("Ctrl+F3", "" none) */
	uint8_t on;                     /* '•' before the text */
	int id;                         /* what Enter does (the caller's) */
};
#define MENU_MAX 5
#define MI_MAX 12
struct menu {
	int n;                          /* menus on the bar */
	const char *name[MENU_MAX];
	struct mi it[MENU_MAX][MI_MAX];
	int ni[MENU_MAX];
	int open, cur;                  /* the menu open (-1: none), its chosen item */
};
enum { MENU_GOING = -1, MENU_CLOSED = -2 };
void menu_open(struct menu *m, int which);   /* its first item chosen */
int menu_key(struct menu *m, uint32_t k);   /* keys.h's key: an item's id (closed), MENU_CLOSED, MENU_GOING */
void menu_draw(struct scr *s, const struct menu *m);

/* F2: mc.menu. "# ..." comments; a line from its first column: an item (its key: the first character, then its
 * title); the lines indented below it: its commands for sh (joined by new lines). %f the file under the cursor, %s
 * the selected (or %f), %d the panel's folder, %D the other panel's folder, %% itself; what goes in is quoted for sh. */
#define UM_MAX 24
#define UM_TITLE 64
#define UM_CMD 384
struct um_ent { uint32_t key; char title[UM_TITLE]; char cmd[UM_CMD]; };
struct um { int n, cur, top; struct um_ent e[UM_MAX]; };
int um_parse(struct um *u, const char *text);          /* the items (those without commands left out) */
struct um_ctx { const char *f, *d, *D; const char *const *s; int ns; };
int um_expand(const char *cmd, const struct um_ctx *c, char *out, size_t n);   /* its length; -1 too long */
int um_quote(char *out, size_t n, const char *s);      /* 'it'\''s': its length; -1 too long */
int um_key(struct um *u, uint32_t k);  /* an item's index (chosen), MENU_CLOSED, MENU_GOING */
void um_draw(struct scr *s, struct um *u, const char *title, const char *hint);
/* the menu when there is no mc.menu: t[0] its comment (lines of "# ..."), t[1..UM_NDEF] the items' titles */
#define UM_NDEF 7
int um_default(char *out, size_t n, const char *const *t);   /* its length; -1 too long */

/* mc.cfg: "key = value" a line; unknown keys and bad values are skipped (the defaults stay) */
#define CFG_PATH 512
#define CFG_FTP 2                       /* О70.3: the last servers: "ftp.1 = name:password@host:port/folder", what is not a letter, a digit or
                                         * one of .-_~ as %XX; no password kept: "name@..." */
struct mcftp { char host[128], port[8], user[64], pass[64], dir[256]; };
struct mcfg { char path[2][CFG_PATH]; int sort[2], hidden, remember; struct mcftp ftp[CFG_FTP]; };
void cfg_ftp_first(struct mcfg *c, const struct mcftp *f);      /* used now: the first of them, once */
void cfg_defaults(struct mcfg *c);
void cfg_parse(struct mcfg *c, const char *text);
int cfg_format(const struct mcfg *c, char *out, size_t n);   /* its length; -1 too long */
#endif
