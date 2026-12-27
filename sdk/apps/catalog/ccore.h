/* Malvina OS (О24): the core of Catalog.mvx, built on the PC too (tests/o24core): the signed catalogue, the packages'
 * states, the files' sums. No OS calls.
 *
 * catalog.txt (tools/mkcatalog.py), UTF-8:
 *   sig <base64 of RSA-2048 PKCS#1 v1.5 SHA-256 over everything after this line>
 *   malvina-catalog 1
 *   serial <N>                          grows: a catalogue older than the one kept is not taken
 *   icons <sha256> <bytes>              ARGB4444 big-endian: 32 x 32, then 48 x 48 of each, in the packages'
 *                                     order
 *   id .. ver .. show .. os .. kind .. name .. name.ru .. about .. news ..; file <sha256> <bytes> <place>;
 *     О34: then, newest first, the last versions for older systems: old <ver> <show> <os>; ofile <sha256> <bytes> <place> ..
 *     (a Catalogue before 1.5 passes these lines over); end
 *     О34: changes <sha256> <bytes>: its history (below), in the block before "old"
 *   changes <sha256> <bytes>            О34, outside the blocks: the system's releases (os/changes.txt)
 *   done
 * Every file: <base>/files/<sha256>. */
#ifndef CCORE_H
#define CCORE_H
#include <stdint.h>
#include <stddef.h>

#define CAT_MAX 128                     /* О69: 64 before 1.7, CAT_TEXT 48 KB, CHG_TEXT 32 KB (tools/mkcatalog.py has the same numbers) */
#define CAT_FILES 16
#define CAT_TEXT (96 * 1024)
#define CAT_ICON (2 * (32 * 32 + 48 * 48))

struct cat_file { uint8_t sum[32]; uint32_t bytes; const char *place; };
enum { CK_GAME = 0, CK_APP, CK_NET, CK_SYSTEM, CK_N };
struct cat_pkg {
	const char *id, *show, *name[3], *about[3], *news[3];   /* [0] English, [1] Russian ([0] when there is none), [2] Ukrainian ([1]) */
	int32_t ver, os, kind, nfiles, file0;                   /* files: file[file0 ..] */
	uint32_t bytes;
	const char *new_show;                   /* О34: an "old" taken for this system: the latest version, its OS (new_os); else 0 */
	uint8_t chg[32];                        /* О34: the history's file; chg_bytes 0: none */
	uint32_t chg_bytes;
	int32_t new_os, olds;                   /* olds: "old" lines read, the last taken: -1 */
};
struct cat {
	uint32_t serial, icons_bytes;
	uint8_t icons[32], chg[32];             /* chg: the system's releases, chg_bytes 0: none */
	uint32_t chg_bytes;
	int32_t n, nfiles;
	struct cat_pkg p[CAT_MAX + 1];          /* one more: the system (cstore.h) */
	struct cat_file file[CAT_MAX * 4];
};
/* О34: a history (packages/<id>/changes.txt, os/changes.txt as published; not signed, its sum is in the catalogue):
 *   = <show> <YYYY-MM-DD>     a version, the newest first
 *   <English>                 a change; then "ru <text>", "uk <text>" of it (none: the English); "#" and blank lines passed */
#define CHG_TEXT (64 * 1024)
#define CHG_VERS 160
#define CHG_ITEMS 1200
struct chg_ver { const char *show, *date; int32_t item0, n; };
struct chg { int32_t nv, ni; struct chg_ver v[CHG_VERS]; const char *item[CHG_ITEMS][3]; };
int chg_open(char *text, uint32_t n, struct chg *h);   /* CE_OK, CE_TEXT; text cut into strings, h points into it */

enum { CE_OK = 0, CE_SIG = -1, CE_TEXT = -2, CE_NEW = -3 };     /* CE_NEW: a later format: the program is too old for it */
int cat_open(char *text, uint32_t n, const uint8_t key[256], int32_t os, struct cat *c);    /* text (n bytes, text[n] = 0) is cut into strings, c points into
                                                                                         * it; os: this system's, the "old" for it taken */

/* О31: system.txt, a newer system (tools/mksystem.py), signed the same way:
 *   malvina-system 1; ver, show; news, news.ru, news.uk; file <sha256> <bytes> <place>: SYSD_KERNEL, SYSD_START, then the places as
 *   under /disk; base <ver> <n> <n> ..: over the image of that version only these files; done */
#define SYSD_FILES 200
#define SYSD_TEXT (40 * 1024)
#define SYSD_NEWS 2
enum { SYSD_KERNEL = 0, SYSD_START = 1 };       /* "kernel.mvx", "start.mvx": not of /disk */
struct sysd {
	uint32_t ver, bytes;                    /* bytes: of the wanted files */
	const char *show, *news[SYSD_NEWS][3];
	int32_t n, nnews;
	uint8_t want[SYSD_FILES];               /* to be on the card over the image "img" */
	struct cat_file file[SYSD_FILES];
};
int sysd_open(char *text, uint32_t n, const uint8_t key[256], uint32_t img, struct sysd *d);    /* as cat_open; an image it does not name: all its files */

/* a package here: img, sd: its versions in the image and on the card (0 none) */
enum { CS_NEW = 0, CS_HAVE, CS_UPDATE, CS_OLD_OS };     /* CS_OLD_OS: a new / newer one this OS does not run */
int cat_state(const struct cat_pkg *p, int32_t img, int32_t sd, int32_t os);
int cat_find(const struct cat_pkg *p, const char *q);   /* q in its names or texts, folded (Latin, Cyrillic) */
int cat_cmp(const char *a, const char *b);              /* two names, folded: < 0, 0, > 0 */
void cat_do_text(const struct cat *c, const struct cat_pkg *p, char *o, size_t n);     /* os/dos/pkg.h's .do */
void cat_url(const char *base, const uint8_t sum[32], char *o, size_t n);
int cat_hex(const char *s, uint8_t sum[32]);            /* 64 digits */
/* О32: a mirror's address as typed -> "http://host[:port][/folder]" (n bytes with the 0): spaces around, "/" and "/catalog.txt" at
 * the end dropped, http:// added */
enum { CA_OK = 0, CA_HTTPS = -1, CA_BAD = -2 };
int cat_addr(const char *in, char *o, size_t n);
void cat_host(const char *addr, char *o, size_t n);     /* its host, without the port */

/* an HTTP answer in pieces: h_feed gives the body to sink; 0 more, 1 whole, < 0 bad (or the sink's) */
struct chttp {
	int (*sink)(void *ctx, const uint8_t *b, uint32_t n);
	void *ctx;
	uint32_t max, got;
	int32_t len;                    /* Content-Length, -1 not told */
	int code, hn;
	int body;
	char line[256];
};
void h_start(struct chttp *h, uint32_t max, int (*sink)(void *, const uint8_t *, uint32_t), void *ctx);
int h_feed(struct chttp *h, const uint8_t *b, uint32_t n);
int h_end(const struct chttp *h);       /* the connection closed: 1 whole, < 0 cut */
#endif
