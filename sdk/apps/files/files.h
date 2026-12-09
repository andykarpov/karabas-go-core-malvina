/* Malvina OS Files.mvx (О6.2): what its parts share */
#ifndef FILES_H
#define FILES_H
#include <stdint.h>
#include "fileops.h"                    /* О9.2: apps/common */

#define NHIST 32                        /* Назад: steps kept */
#define MAXENT 4096                     /* a folder's entries shown at most (mv_ui_rows' limit) */
#define DOCS "/disk/Documents"
#define TRASH "/disk/.Trash"
#define CLIP_FILES "files"              /* the clipboard: "copy\n<path>\n<path>…" / "move\n…" (Правка, slice 4; OS-API 61 с: a path a line) */
#define CLIP_BIG 65536                  /* the clipboard's record at most (wm's CLIP_MAX) */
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

#endif
