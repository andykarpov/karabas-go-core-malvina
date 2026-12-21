/* Malvina OS: the file operations shared by Files.mvx and Malvina Commander (О9.2; were apps/files, О6.2): which
 * programs open which files (opens.c), the trash and names (ops.c), a copy / a move in steps (copy.c). No windows. */
#ifndef FILEOPS_H
#define FILEOPS_H
#include <stdint.h>

#define FPATH 512                       /* a path, at most */
#define PROGS "/disk/Programs"

/* opens.c (OS-API 61 р): which programs open which files; open.cfg */
#define OPEN_CFG "/disk/System/Settings/open.cfg"
#define PROGS_MAX 24
struct prog { char path[64]; char name[48]; char opens[256]; uint16_t icon[256]; };
void progs_forget(void);                /* a medium changed: read again when asked */
int progs_n(void);
const struct prog *prog_at(int k);
const char *prog_verb(int k, const char *ext);   /* "open" / "show" / "run", 0 */
int prog_default(const char *ext);      /* open.cfg's, else the first that says ext; -1 none */
int progs_for(const char *ext, int *out, int max);   /* those that say ext, the default first */
int32_t open_cfg_set(const char *ext, const char *path);

/* ops.c: what is done to files (slice 3) */
int name_cmp(const char *a, const char *b);     /* folded: Latin, Cyrillic (ё after е) */
int name_ok(const char *s);             /* a name for a file / folder: not empty, not . / .., none of / \ : * ? " < > | */
int exists(const char *p);
int join(char *o, const char *dir, const char *name);   /* o (FPATH) = dir/name: 0 too long */
int32_t rm_tree(const char *p);         /* a file, or a folder with all in it */
int32_t count_in(const char *dir);      /* its entries, MV_E* */
int trash_of(char *t, const char *p);   /* t = "/<volume>/.Trash" of p */
int in_a_trash(const char *p);
int32_t trash_put(const char *p, char *got);   /* moved into its volume's trash (got: its name there), noted in .info */
int32_t trash_restore(const char *t, const char *name, char *old);
int32_t trash_info(const char *t, char **out);   /* О34: the .info text of the trash t (malloc, NULL none) */
int trash_note(char *b, const char *name, char *old);   /* О34: name's old path by that text: 1, 0 none */   /* back to old; MV_ENOENT not in .info, MV_EEXIST */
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
	const char *src;                /* the item's own path (О9.5: the question shows both) */
};
#define CP_EINTO (-1000)                /* cp_start: a folder into itself / under itself */
int32_t cp_start(const char *path, const char *dst, int move);
int32_t cp_start_many(const char *dir, const char *const *name, int32_t n, const char *dst, int move);   /* OS-API 61 с: items of dir */
int cp_tops(void);                      /* the items of the last start, their names there (kept after the end) */
const char *cp_top_at(int k);
int32_t cp_step(uint32_t budget_us);
int32_t cp_answer(int a, int all);      /* all: "Так же для остальных" ticked */
int cp_more_taken(void);                /* more names taken after the one asked about */
void cp_cancel(void);
int cp_running(void);
const struct cp_info *cp_info(void);
const char *cp_where(void);             /* the target folder */
const char *cp_top(void);               /* the source's name there */
#endif
