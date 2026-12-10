/* Malvina OS: the core of the text editors (О9.6): the console editor `edit` (F4 of Malvina Commander), later
 * Notepad and the editor of О12. No calls of the OS, no screen: a text as lines of UTF-8, a cursor, a selection,
 * the edits with their undo, a search; the program loads / saves and draws (columns: ed_col, tabs every 8).
 * The cursor and the selection's anchor are (line, byte) at a character's start. */
#ifndef EDCORE_H
#define EDCORE_H
#include <stdint.h>

#define ED_TAB 8
#define ED_UNDO_MAX 4000
struct ed_line { char *s; int32_t n, cap; };
struct ed_undo;
struct ed {
	struct ed_line *l;
	int32_t nl, cap;
	int32_t y, x;                   /* the cursor */
	int32_t want;                   /* the column Up / Down keep */
	int32_t ay, ax;                 /* the selection's other end; ay < 0: none */
	int32_t top, left;              /* the view: its first line, its first column (ed_view) */
	int crlf;                       /* the file had "\r\n": saved so */
	int changed;                    /* since loaded / saved (undo back to it: 0 again) */
	int32_t saved;                  /* Б1.2: the group on top of the undo list when loaded / saved (ed_saved): -1 none
	                                 * (the list empty), -2 out of reach (dropped) */
	struct ed_undo *u, *r;          /* the undo list, newest first; the redo list */
	int32_t nu, undo_max;           /* the undo list's length; its most (ED_UNDO_MAX, whole groups dropped) */
	int32_t gid;                    /* the group of the next change (Ctrl+Z undoes a group) */
	int typing;                     /* the last change was a character typed: the next one joins its group */
	int mark;                       /* F3: the moves select */
	int over;                       /* Ins: a character typed replaces the one at the cursor */
	int kept;                       /* F3 again: the block (ay, ax)..(by, bx) stays while the cursor goes */
	int32_t by, bx;
	char *clip;                     /* the editor's own clipboard */
	int32_t nclip;
	int oom;                        /* a change failed for memory: the text as before it */
};

int ed_init(struct ed *e);              /* one empty line; 0, -1 no memory */
void ed_free(struct ed *e);
int ed_load(struct ed *e, const char *t, int32_t n);   /* the text replaced ("\n" or "\r\n"); no undo; -1 no memory */
int32_t ed_size(const struct ed *e);   /* the bytes ed_save gives */
int32_t ed_save(const struct ed *e, char *o);         /* the text into o (ed_size bytes); its bytes */

int32_t ed_col(const struct ed *e, int32_t y, int32_t x);      /* the column of byte x of line y */
int32_t ed_x_at(const struct ed *e, int32_t y, int32_t col);   /* the byte at a column (or before it) */
int ed_sel(const struct ed *e, int32_t *y1, int32_t *x1, int32_t *y2, int32_t *x2);   /* ordered; 0: none */
int ed_selected(const struct ed *e, int32_t y, int32_t x);      /* byte x of line y is in the selection */

/* keys.h's keys: moves (with Shift: selecting; Ctrl+Left / Right by words, Ctrl+Home / End), characters, Enter (the
 * indent kept), Tab, BS, Del, Ctrl+A all, Ctrl+C / X / V, Ctrl+Z undo, Ctrl+Y redo; F3 the mark on / off (as mcedit),
 * Ins insert / replace, F5 the selection copied to the cursor, F6 moved there, F8 deleted (the block kept by F3 F3 stays as the cursor
 * moves; a change elsewhere unkeeps it). h: the view's lines (PgUp / PgDn).
 * 1: taken, 0: not the editor's key. */
int ed_key(struct ed *e, uint32_t k, int32_t h);
int ed_insert(struct ed *e, const char *t, int32_t n);   /* at the cursor (the selection replaced); -1 no memory */
void ed_saved(struct ed *e);            /* Б1.2: the text written: not changed; undo / redo back to here: not changed */
int ed_undo(struct ed *e);              /* 1 done, 0 nothing to undo */
int ed_redo(struct ed *e);
int ed_find(struct ed *e, const char *what, int fold);   /* from after the cursor, round the end; found: selected, 1 */
void ed_goto(struct ed *e, int32_t line);               /* from 1 */
void ed_view(struct ed *e, int32_t w, int32_t h);       /* top / left moved: the cursor in a w x h view */
/* Б1.2 (Notepad): w at byte x of line y (its end in *end): 1; the match before the selection's start (the cursor), round
 * the start: selected, 1 */
int ed_match(const struct ed *e, int32_t y, int32_t x, const char *w, int fold, int32_t *end);
int ed_find_back(struct ed *e, const char *w, int fold);
#endif
