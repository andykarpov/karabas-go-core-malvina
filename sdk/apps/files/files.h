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
#define CLIP_FILES "files"              /* the clipboard: "copy\n<path>" / "move\n<path>" (Правка, slice 4) */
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
int free_name(char *o, const char *dir, const char *name);   /* o = name, or "name (2).ext"… free in dir: 1, 0 */

/* copy.c: a copy / a move to another volume in steps (slice 4) */
enum { CP_DONE = 0, CP_MORE = 1, CP_ASK = 2 };          /* cp_step: or MV_E* (stopped, the half-copied file deleted) */
enum { CP_REPLACE = 0, CP_SKIP, CP_STOP };              /* cp_answer: the question's buttons in their order */
struct cp_info {
	int32_t files, at;              /* files in all, the one being copied (from 1) */
	uint64_t bytes, done;
	const char *name;               /* the item being done / asked about */
	const char *dir;                /* the folder it goes to */
};
#define CP_EINTO (-1000)                /* cp_start: a folder into itself / under itself */
int32_t cp_start(const char *path, const char *dst, int move);
int32_t cp_step(uint32_t budget_us);
int32_t cp_answer(int a, int all);      /* all: "Так же для остальных" ticked */
int cp_more_taken(void);                /* more names taken after the one asked about */
void cp_cancel(void);
int cp_running(void);
const struct cp_info *cp_info(void);
const char *cp_where(void);             /* the target folder */
const char *cp_top(void);               /* the source's name there */
#endif
