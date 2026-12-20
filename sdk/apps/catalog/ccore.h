/* Malvina OS (О24): the core of Catalog.mvx, built on the PC too (tests/o24core): the signed catalogue, the packages'
 * states, the files' sums. No OS calls.
 *
 * catalog.txt (tools/mkcatalog.py), UTF-8:
 *   sig <base64 of RSA-2048 PKCS#1 v1.5 SHA-256 over everything after this line>
 *   malvina-catalog 1
 *   serial <N>                          grows: a catalogue older than the one kept is not taken
 *   icons <sha256> <bytes>              ARGB4444 big-endian: 32 x 32, then 48 x 48 of each, in the packages'
 *                                     order
 *   id .. ver .. show .. os .. kind .. name .. name.ru .. about .. news ..; file <sha256> <bytes> <place>; end
 *   done
 * Every file: <base>/files/<sha256>. */
#ifndef CCORE_H
#define CCORE_H
#include <stdint.h>
#include <stddef.h>

#define CAT_MAX 64
#define CAT_FILES 16
#define CAT_TEXT (48 * 1024)
#define CAT_ICON (2 * (32 * 32 + 48 * 48))

struct cat_file { uint8_t sum[32]; uint32_t bytes; const char *place; };
enum { CK_GAME = 0, CK_APP, CK_NET, CK_SYSTEM, CK_N };
struct cat_pkg {
	const char *id, *show, *name[2], *about[2], *news[2];   /* [0] English, [1] Russian ([0] when there is none) */
	int32_t ver, os, kind, nfiles, file0;                   /* files: file[file0 ..] */
	uint32_t bytes;
};
struct cat {
	uint32_t serial, icons_bytes;
	uint8_t icons[32];
	int32_t n, nfiles;
	struct cat_pkg p[CAT_MAX];
	struct cat_file file[CAT_MAX * 4];
};
enum { CE_OK = 0, CE_SIG = -1, CE_TEXT = -2, CE_NEW = -3 };     /* CE_NEW: a later format: the program is too old for it */
int cat_open(char *text, uint32_t n, const uint8_t key[256], struct cat *c);    /* text (n bytes, text[n] = 0) is cut into strings, c points into it */

/* a package here: img, sd: its versions in the image and on the card (0 none) */
enum { CS_NEW = 0, CS_HAVE, CS_UPDATE, CS_OLD_OS };     /* CS_OLD_OS: a new / newer one this OS does not run */
int cat_state(const struct cat_pkg *p, int32_t img, int32_t sd, int32_t os);
int cat_find(const struct cat_pkg *p, const char *q);   /* q in its names or texts, folded (Latin, Cyrillic) */
int cat_cmp(const char *a, const char *b);              /* two names, folded: < 0, 0, > 0 */
void cat_do_text(const struct cat *c, const struct cat_pkg *p, char *o, size_t n);     /* os/dos/pkg.h's .do */
void cat_url(const char *base, const uint8_t sum[32], char *o, size_t n);
int cat_hex(const char *s, uint8_t sum[32]);            /* 64 digits */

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
