/* Malvina OS Files.mvx (О6.2): what its parts share */
#ifndef FILES_H
#define FILES_H
#include <stdint.h>

#define FPATH 512                       /* a path, at most */
#define NHIST 32                        /* Назад: steps kept */
#define MAXENT 4096                     /* a folder's entries shown at most (mv_ui_rows' limit) */
#define DOCS "/disk/Documents"
#define PROGS "/disk/Programs"
#define TRASH "/disk/.Trash"
#define TERM "/disk/Programs/Terminal.mvx"
#define BIN "/disk/System/Bin"

enum { K_DIR, K_PROG, K_LUA, K_IMG, K_DOC, K_DISK, K_SD, K_RAM, K_TRASHV };   /* ficons.h's order */

struct ent {
	uint32_t name;                  /* in the names' pool */
	uint32_t attr;
	uint8_t dir, kind;
	uint64_t bytes;
	int64_t mtime;
};

int name_cmp(const char *a, const char *b);     /* folded: Latin, Cyrillic (ё after е) */
int kind_of(const char *name, int dir);
void size_text(char *b, uint32_t n, uint64_t v);

/* ops.c: what is done to files (slice 3) */
int name_ok(const char *s);             /* a name for a file / folder: not empty, not . / .., none of / \ : * ? " < > | */
int exists(const char *p);
int join(char *o, const char *dir, const char *name);   /* o (FPATH) = dir/name: 0 too long */
int32_t rm_tree(const char *p);         /* a file, or a folder with all in it */
int32_t count_in(const char *dir);      /* its entries, MV_E* */
int trash_of(char *t, const char *p);   /* t = "/<volume>/.Trash" of p */
int in_a_trash(const char *p);
int32_t trash_put(const char *p, char *got);   /* moved into its volume's trash (got: its name there), noted in .info */
int32_t trash_restore(const char *t, const char *name, char *old);   /* back to old; MV_ENOENT not in .info, MV_EEXIST */
int32_t trash_forget(const char *t, const char *name);
int32_t trash_empty(const char *t);
#endif
