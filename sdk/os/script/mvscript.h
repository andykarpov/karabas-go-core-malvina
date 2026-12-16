/* Malvina OS: mvscript (О10.3) - windows and ui elements for script languages, the same for every language: BASIC
 * (apps/basic) now, Lua (the module mv, lmv.c) in О11. A script holds handles, never pointers: a handle is a slot
 * and its generation, checked at every call - a closed window's or element's handle is an error, not a crash.
 * The events of all the windows come through one pump (ms_wait) as one structure. No OS call here: the machine
 * is under msb.h (msb_mv.c; the PC's tests have a fake), so the PC tests all of this file.
 * О11.2: its state is a context (ms_t) of the program, made by ms_new, given to every call: the library script
 * (OS-API 86) has no writable data; Lua keeps it in the state's registry (lmv.c). */
#ifndef OS_SCRIPT_MVSCRIPT_H
#define OS_SCRIPT_MVSCRIPT_H
#include <stdint.h>

typedef int32_t ms_h;                   /* a handle: generation << MS_SLOT_BITS | slot (1..); 0: none */
#define MS_SLOT_BITS 8
#define MS_OBJS 256                     /* windows and elements at once (slot 0 unused) */
#define MS_WINDOWS 8                    /* windows at once (the window server's) */

/* the kinds: a window, or ui's elements (the numbers of os/ui_types.h MV_UI_*) */
#define MS_WINDOW   0
#define MS_LABEL    1
#define MS_BUTTON   2
#define MS_FIELD    3
#define MS_CHECK    4
#define MS_RADIO    5
#define MS_LIST     6
#define MS_TABS     7
#define MS_DROP     9
#define MS_TABLE    10
#define MS_NUMBER   13
#define MS_PROGRESS 14
#define MS_SLIDER   15
#define MS_CANVAS   16                  /* MV_UI_OWN: the program's own place */

/* flags: an element's are ui's (MV_UI_*); a window's from bit 16 */
#define MS_RIGHT    0x0001
#define MS_BOTTOM   0x0002
#define MS_WIDE     0x0004
#define MS_TALL     0x0008
#define MS_OFF      0x0010
#define MS_DEFAULT  0x0020
#define MS_CANCEL   0x0040
#define MS_HIDDEN   0x0080
#define MS_MULTI    0x0200
#define MS_EL_FLAGS 0x02FF              /* the ones an element takes */
#define MS_RESIZE   0x10000             /* a window the user may resize */
#define MS_FIXED    0x20000             /* not (as without RESIZE) */

/* the events (ms_event.kind) */
#define MS_PRESSED  1                   /* a button */
#define MS_CHANGED  2                   /* a value changed by the user: value */
#define MS_EDITED   3                   /* a field's text */
#define MS_ENTERED  4                   /* Enter in a field; a double click / Enter on a row: value */
#define MS_SORTED   5                   /* a table's column title: value its number (+ 256: down) */
#define MS_CONTEXT  6                   /* the right button on a list / table: value the row, x, y */
#define MS_MENU     7                   /* source the window, value the item's number (1..), text the item */
#define MS_KEY      8                   /* a key to the focused canvas: text its letter or name ("LEFT"), value the mods */
#define MS_RESIZED  9                   /* source the window, x, y its new size */
#define MS_CLOSED   10                  /* the user asked to close the window (it stays open: the program decides) */
#define MS_TIMEOUT  11                  /* ms_wait's time passed */
#define MS_DRAGGED  12                  /* О10.4: the mouse moved with its button held on a canvas: x, y in it */
#define MS_RELEASED 13                  /* the button let go (MS_PRESSED on a canvas: pressed); value the button */
#define MS_MOD_SHIFT 1                  /* MS_KEY's value */
#define MS_MOD_CTRL  2
#define MS_MOD_ALT   4

/* errors (< 0) */
#define MS_EHANDLE  (-1)                /* no such window or element (closed, or never) */
#define MS_EKIND    (-2)                /* not for this kind */
#define MS_EFULL    (-3)                /* too many windows or elements */
#define MS_ENOMEM   (-4)
#define MS_ENOWIN   (-5)                /* the program has no windows */
#define MS_EBREAK   (-6)                /* Ctrl+C while waiting (taken) */
#define MS_EARG     (-7)
#define MS_EBUSY    (-8)                /* the window server said no (no room for a window, a dialog open) */
#define MS_EFILE    (-9)                /* a picture or a sound not read / written */

/* the properties (ms_get / ms_set) */
enum { MS_P_VALUE, MS_P_MIN, MS_P_MAX, MS_P_ENABLED, MS_P_VISIBLE, MS_P_COUNT, MS_P_W, MS_P_H };   /* О11.3: W, H the size
                                         * now (a window: its content; an element: as added, grown by WIDE / TALL) */

typedef struct ms ms_t;                 /* a program's windows, elements, pending events, its machine (msb.h) */
ms_t *ms_new(void);                     /* NULL: no memory */
void ms_delete(ms_t *S);                /* ms_free_all, then freed */

struct ms_item {                        /* an element's start */
	int32_t x, y, w, h;             /* in the window's content; h 0: the kind's own */
	uint32_t flags;                 /* MS_RIGHT .. */
	const char *text;               /* a label's, a button's ...; a list's, a drop-down's, tabs' rows by '|' */
	const char *hint;               /* a field's (grey while empty) */
	int32_t value, min, max;        /* a number's, a slider's; a progress bar: max */
};

struct ms_event {
	int32_t kind;                   /* MS_PRESSED .. */
	ms_h source;                    /* the element or the window (0: MS_TIMEOUT) */
	int32_t value, x, y;
	char text[64];                  /* MS_MENU: the item's text; MS_KEY: the key */
	int32_t item;                   /* О11.3 MS_MENU: the item's number in its menu (1.., as in ms_menu's list) */
};

ms_h ms_window(ms_t *S, const char *title, int32_t w, int32_t h, uint32_t flags);   /* or MS_E */
int ms_close(ms_t *S, ms_h win);                 /* the window and its elements */
ms_h ms_add(ms_t *S, ms_h win, int kind, const struct ms_item *it);
int ms_page(ms_t *S, ms_h tabs, int32_t page);  /* the elements added next to the window of tabs: on its page (1..); 0: on all */
int ms_get(ms_t *S, ms_h h, int prop, int32_t *v);
int ms_set(ms_t *S, ms_h h, int prop, int32_t v);   /* MS_P_VALUE, MS_P_ENABLED, MS_P_VISIBLE */
int ms_text(ms_t *S, ms_h h, char *buf, int32_t size);   /* its length (may be >= size: cut); a list's, a drop-down's: the
                                                 * chosen row ("" none); a window's: its title */
int ms_set_text(ms_t *S, ms_h h, const char *s);
int ms_row(ms_t *S, ms_h h, int32_t i, const char **s);  /* a list's, a table's (cells by '\t'), a drop-down's, tabs' row i (0..) */
int ms_add_row(ms_t *S, ms_h h, const char *s);
int ms_clear(ms_t *S, ms_h h);                   /* no rows */
int ms_column(ms_t *S, ms_h table, const char *title, int32_t width, uint32_t flags);   /* width 0: what the others leave; MS_RIGHT */
int ms_focus(ms_t *S, ms_h h);
int ms_menu(ms_t *S, ms_h win, const char *title, const char *const *items, int n);   /* a title in the top bar and its items:
                                                 * "text", "text|Ctrl+O" (a shortcut: Ctrl, Shift, Alt + a letter,
                                                 * a digit, F1..F12), "-" (a line) */
int ms_wait(ms_t *S, int32_t ms, struct ms_event *e);    /* ms < 0: no limit; 0, MS_ENOWIN (nothing to wait for), MS_EBREAK */
int ms_ask(ms_t *S, const char *title, const char *text, const char *const *buttons, int n);   /* the answer (1..n; the last:
                                                 * Esc, the window's close), or MS_E; over the current window */
int ms_file(ms_t *S, int save, const char *path, const char *types, char *out, int32_t size);  /* 1 chosen (out), 0 cancelled */
int ms_error_box(ms_t *S, const char *title, const char *text, const char *button);   /* 0 answered, MS_E: none shown */
/* О10.4: drawing on a canvas, kept by the program (shown at the pump, ms_sync); colours 0xRRGGBB; 1 pixel, no
 * smoothing; what falls outside the canvas: cut */
int ms_cls(ms_t *S, ms_h c, uint32_t rgb);       /* all of it; the colour of the place it gains when it grows */
int ms_pset(ms_t *S, ms_h c, int32_t x, int32_t y, uint32_t rgb);
int ms_line(ms_t *S, ms_h c, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t rgb);
int ms_box(ms_t *S, ms_h c, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgb, int fill);
int ms_circle(ms_t *S, ms_h c, int32_t x, int32_t y, int32_t r, uint32_t rgb, int fill);
int ms_draw_text(ms_t *S, ms_h c, int32_t x, int32_t y, const char *s, uint32_t rgb, int32_t px);   /* x, y the top-left; px 10..24,
                                                 * 0: 13 (the system font) */
int ms_image(ms_t *S, ms_h c, int32_t x, int32_t y, const char *path);   /* BMP / PNG / JPEG at x, y; MS_EFILE */
int ms_save_image(ms_t *S, ms_h c, const char *path);    /* the canvas as PNG; MS_EFILE */
/* О10.4: sound */
int ms_beep(ms_t *S, int32_t hz, int32_t ms);    /* a tone, waited for; MS_EBREAK (Ctrl+C), MS_EARG */
int ms_play(ms_t *S, const char *path);          /* WAV / MOD / MIDI in the background (the one before stopped); MS_EFILE */
void ms_play_stop(ms_t *S);
int ms_windows(ms_t *S);                   /* open */
void ms_sync(ms_t *S);                     /* what changed shown now (the pump does it; a program that only sleeps) */
int ms_kind_of(ms_t *S, ms_h h);                 /* MS_WINDOW .. or MS_EHANDLE */
void ms_free_all(ms_t *S);                 /* every window closed; the program's name its file's again */
const char *ms_error(int e);            /* English, for the languages to translate */
/* О11.3 */
uint32_t ms_ticks(ms_t *S);             /* ms, a clock */
int ms_sleep(ms_t *S, int32_t ms);      /* what changed shown, then ms; 0, MS_EBREAK */
struct msb *ms_machine(ms_t *S);        /* its machine (msb.h): the calls of the system for a language's module */
#endif
