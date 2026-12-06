/* Malvina OS sh (О5.5): the line editor. Bytes of a terminal in raw mode in, VT100 to the terminal out; no OS
 * calls (tests/o5sh/edhost.c runs it against apps/term/vt.c on the PC). One screen row: a line longer than the
 * row scrolls sideways. UTF-8 characters count as one column each (as vt.c draws them). */
#ifndef EDIT_H
#define EDIT_H
#include <stddef.h>

#define ED_LINE 1024                    /* bytes of a line */
#define ED_HIST 64                      /* lines of history */
#define ED_CANDS 256                    /* names a Tab may offer */

enum { ED_NONE, ED_DONE, ED_EOF, ED_INT };   /* ed_key: more keys / Enter / Ctrl+D on an empty line / Ctrl+C */

struct ed {
	char line[ED_LINE + 1];
	int len, pos;                   /* bytes; pos: the cursor */
	int cols;                       /* the terminal's width */
	int off;                        /* the first column of the line shown (sideways scroll) */
	const char *prompt;
	int pcols;                      /* the prompt's columns */
	int esc, nparm;                 /* an escape sequence being read: 0 none, 1 ESC, 2 ESC [, 3 ESC O */
	int parm;
	char *hist[ED_HIST];            /* malloc'd, oldest first */
	int nhist, hpos;                /* hpos: the entry shown (nhist: the line being edited) */
	char *saved;                    /* the line being edited while the history is shown */
	int tabs;                       /* Tabs in a row */
	/* where the text goes */
	void (*out)(void *ctx, const char *s, size_t n);
	/* Tab: the names that start with word[0..n) (cmd: the word is a command's name) into cands; their count.
	 * A directory's name ends with '/' */
	int (*complete)(void *ctx, const char *word, size_t n, int cmd, char **cands, int max);
	void *ctx;
	char obuf[512];                 /* output gathered for one write */
	size_t on;
};

void ed_init(struct ed *e, int cols);
void ed_free(struct ed *e);
void ed_start(struct ed *e, const char *prompt);    /* a new line: the prompt shown */
int ed_key(struct ed *e, unsigned char c);           /* ED_*; ED_DONE: e->line holds the line (no \n) */
void ed_resize(struct ed *e, int cols);
void ed_history_add(struct ed *e, const char *line);
void ed_flush(struct ed *e);                         /* write what is gathered */
#endif
