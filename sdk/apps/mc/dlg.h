/* Malvina Commander (О9.5): a line being edited and the dialogs over the panels (sketches o9-mc.png A4-A7,
 * o95-ops.png C1-C6), drawn into scr.c's cells; no calls of the OS (tests/o9mc/schost.c runs it on the host).
 * A dialog: a title on its double frame, rows (text, the input line, a check box, a progress bar), a line, buttons;
 * a light grey box with a shadow. The focus: the input, the check box, the buttons (Tab / Shift+Tab, Left / Right on
 * the buttons); Enter: the focused button, from the input or the check box the default one; Esc: cancelled. */
#ifndef DLG_H
#define DLG_H
#include <stdint.h>
#include "scr.h"

#define LE_MAX 512                      /* a path (FPATH) */
struct le {                             /* a line being edited, UTF-8 */
	char s[LE_MAX];
	int n, c;                       /* bytes, the caret (bytes) */
	int all;                        /* all of it selected: a character typed replaces it, a move unselects */
};
void le_set(struct le *l, const char *s, int all);
int le_key(struct le *l, uint32_t k);   /* keys.h's key: 1 taken (a character, Left Right Home End BS Del) */
int le_draw(struct scr *s, int x, int y, int w, const struct le *l, int fg, int bg);   /* the caret's column */

enum { DR_TEXT, DR_INPUT, DR_CHECK, DR_BAR };
#define DLG_ROWS 8
struct dlg_row { uint8_t kind, fg, attr; char t[160]; };
struct dlg {
	const char *title;
	int w;                          /* columns inside the frame's both sides */
	struct dlg_row row[DLG_ROWS];
	int nrows;
	struct le in;                   /* DR_INPUT */
	int check;                      /* DR_CHECK: ticked */
	int bar;                        /* DR_BAR: 0..1000 */
	const char *btn[3];
	int nb, def;                    /* the buttons, the default (Enter from the input / the check box) */
	int focus;                      /* a stop: 0 the input or the check box if there, then the buttons */
};
enum { DLG_GOING = -1, DLG_CANCEL = -2 };
void dlg_init(struct dlg *d, const char *title, int w);
void dlg_text(struct dlg *d, const char *t, int fg, int attr);
void dlg_input(struct dlg *d, const char *t, int all);
void dlg_check(struct dlg *d, const char *t, int on);
void dlg_bar(struct dlg *d);
void dlg_buttons(struct dlg *d, const char *a, const char *b, const char *c, int def);   /* the focus on def */
int dlg_key(struct dlg *d, uint32_t k); /* a button's index (chosen), DLG_CANCEL, DLG_GOING */
int dlg_on_button(const struct dlg *d); /* the focused button, -1 */
void dlg_draw(struct scr *s, const struct dlg *d);   /* in the middle of the screen; the cursor in the input */
#endif
