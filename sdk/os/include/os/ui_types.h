/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: types of the ui library (OS-API 51): the elements of a window (sketches o4-toolkit.png B,
 * o4-ui.png). The library keeps the elements: a program adds them once, gives ui its window's events and
 * gets actions back ("button 7 pressed"). All the state is in mv_ui_t, in the program's memory; the code
 * is shared and has no static data. */
#ifndef OS_UI_TYPES_H
#define OS_UI_TYPES_H
#include "os/wm_types.h"

typedef struct mv_ui mv_ui_t;

#define MV_UI_LABEL     1               /* text */
#define MV_UI_BUTTON    2               /* MV_UI_DEFAULT: Enter presses it; MV_UI_CANCEL: Esc */
#define MV_UI_FIELD     3               /* a line of text; hint: grey while empty */
#define MV_UI_CHECK     4               /* value 0 / 1 */
#define MV_UI_RADIO     5               /* value 0 / 1; one of a group (group != 0) */
#define MV_UI_LIST      6               /* rows by mv_ui_items; value: the selected row, -1 none */
#define MV_UI_TABS      7               /* names by mv_ui_items; value: the active one (0..); elements with page k+1 on it */
#define MV_UI_SCROLL    8               /* value 0..max, page: the thumb's share; w > h: horizontal */
#define MV_UI_DROP      9               /* rows by mv_ui_items, opened by mv_menu_popup; value: the chosen row */
#define MV_UI_TABLE     10              /* OS-API 61: rows with columns (cells by '\t'), a header (mv_ui_columns); value: the selected
                                         * row, -1 none; a click on a column's title: MV_UI_SORT; hint: shown while there are no rows */
#define MV_UI_GRID      11              /* OS-API 61: icons, their names under them (rows by mv_ui_rows, icons by mv_ui_icons:
                                         * cells for 32 or 48, by their side); value: the selected one, -1 none; Enter / a double click: MV_UI_ENTER */
#define MV_UI_SIDE      12              /* OS-API 61: the side list: rows with a sub line, headings, grey rows not chosen; value: the chosen */
#define MV_UI_NUMBER    13              /* OS-API 61, О6.3: a number field with ▲▼: value in min..max (shown with zeros to max's digits) */
#define MV_UI_PROGRESS  14              /* OS-API 61: a progress bar: value of max */
#define MV_UI_SLIDER    15              /* OS-API 63: value min..max; w > h: horizontal, else vertical (min at the bottom);
                                         * the knob dragged or the groove clicked, the wheel and arrows ±1/20, Home / End */
#define MV_UI_OWN       16              /* OS-API 82: the program's own place: ui never draws it, no focus, no input (its
                                         * events the program's); mv_ui_draw keeps what the window has there, the elements over it */

#define MV_UI_MARK_UP    1              /* OS-API 61 (л): a button's value: a triangle in it, before its text */
#define MV_UI_MARK_DOWN  2
#define MV_UI_MARK_LEFT  3
#define MV_UI_MARK_RIGHT 4
#define MV_UI_MARK_PLAY  5              /* OS-API 63: signs (o7-media.png); without a text the sign alone in the middle */
#define MV_UI_MARK_PAUSE 6
#define MV_UI_MARK_STOP  7
#define MV_UI_MARK_PREV  8
#define MV_UI_MARK_NEXT  9
#define MV_UI_MARK_SPEAKER 10
#define MV_UI_MARK_MUTED 11
#define MV_UI_MARK_REW  12              /* OS-API 81: « 10 s back, » forward (n3-audius.png) */
#define MV_UI_MARK_FF   13
#define MV_UI_RIGHT     0x0001          /* follows the window's right edge (x from it) */
#define MV_UI_BOTTOM    0x0002          /* follows the bottom edge */
#define MV_UI_WIDE      0x0004          /* its width grows with the window */
#define MV_UI_TALL      0x0008          /* its height grows with the window */
#define MV_UI_OFF       0x0010          /* disabled: grey, no focus */
#define MV_UI_DEFAULT   0x0020          /* a button: blue, Enter */
#define MV_UI_CANCEL    0x0040          /* a button: Esc */
#define MV_UI_HIDDEN    0x0080          /* not drawn, no input (mv_ui_show) */
#define MV_UI_PLAIN     0x0100          /* OS-API 61: a grid on the window's page, no field of its own (no white, no frame) */
#define MV_UI_MULTI     0x0200          /* OS-API 61 с: a list / table / grid with several rows selected (Ctrl, Shift); value: the cursor row */
#define MV_UI_SECRET    0x0400          /* OS-API 78 (Н1.5): a field shows a • per character, no copy / cut (a password); mv_ui_secret */

struct mv_ui_item {
	uint32_t size;
	uint16_t kind;                  /* MV_UI_LABEL .. */
	uint16_t flags;                 /* MV_UI_RIGHT .. */
	int16_t x, y, w, h;             /* in the window's content; h 0: the kind's own height */
	uint8_t page;                   /* 0: always; k: on tab k (1..) of the tabs element 'tabs' */
	uint8_t group;                  /* radio buttons: one group */
	int16_t tabs;                   /* the tabs element's id (page != 0) */
	const char *text;               /* UTF-8, copied */
	const char *hint;               /* a field: shown grey while it is empty; a button: its tooltip (NULL: none) */
	int32_t value;                  /* the start value; a button: MV_UI_MARK_* (0: none) */
	int32_t max;                    /* a scroll bar: 0..max; a field: bytes at most (0: 255) */
	int32_t page_size;              /* a scroll bar: the thumb's share of max + page_size */
	int32_t min;                    /* OS-API 61, О6.3: a number field's least value (an older size without it: 0) */
};

struct mv_ui_row {                      /* fixed (an array): OS-API 61, a row of a list / a grid (mv_ui_rows, copied) */
	const char *text;               /* UTF-8 */
	const char *sub;                /* a second line, grey and smaller (the side list; NULL: none) */
	int32_t icon;                   /* its square in the element's icons (0..), -1: none */
	uint32_t flags;                 /* MV_UI_ROW_* */
};
#define MV_UI_ROW_HEAD  0x0001          /* a section's heading (the side list) */
#define MV_UI_ROW_OFF   0x0002          /* grey (the side list: not chosen; a grid, a table: still chosen) */
#define MV_UI_ROW_TAG   0x0004          /* О34: a table, a grid: sub is a short mark, framed, after the name (a grid: on the icon's corner) */

struct mv_ui_col {                      /* fixed (an array): OS-API 61, a table's column (mv_ui_columns, copied) */
	const char *title;              /* UTF-8 */
	int32_t width;                  /* pixels; 0: what the others leave */
	uint32_t flags;                 /* MV_UI_COL_* */
};
#define MV_UI_COL_RIGHT 0x0001          /* the cells at the right */
#define MV_UI_COL_UP    0x0002          /* sorted by it, up (the mark in its title; the program sorts) */
#define MV_UI_COL_DOWN  0x0004          /* sorted by it, down */
#define MV_UI_PRESS     1               /* a button pressed (by the mouse, Space, Enter, Esc) */
#define MV_UI_CHANGE    2               /* the value changed by the user: value */
#define MV_UI_EDIT      3               /* a field's text changed */
#define MV_UI_ENTER     4               /* Enter in a field, a double click / Enter on a list row: value */
#define MV_UI_ANSWER    5               /* an alert answered: id the alert's, value the button (the last: Esc, close) */
#define MV_UI_CHECKED   0x100           /* MV_UI_ANSWER of mv_ui_alert_check: + its check box ticked (OS-API 61 н) */
#define MV_UI_SORT      6               /* a table's column title clicked: value its number, + 0x100: down (it was up) */
#define MV_UI_CONTEXT   7               /* OS-API 61 п: the right button on a list / table / grid (its row selected, the
                                         * empty place: none, -1), or Menu / Shift+F10 on it: value the row, x, y */

struct mv_ui_act {                      /* size 16: an older program's, without x, y (OS-API 61 п) */
	uint32_t size;
	int32_t id;                     /* the element (or the alert) */
	uint32_t what;                  /* MV_UI_PRESS .. */
	int32_t value;
	int32_t x, y;                   /* MV_UI_CONTEXT: where to open the menu, in the content (OS-API 61 п) */
};

struct mv_ui_file {                     /* OS-API 70: mv_ui_file's question (a newer one may be longer: size) */
	uint32_t size;
	uint32_t flags;                 /* MV_UI_FILE_SAVE */
	const char *title;              /* NULL: «Открыть» / «Сохранить как» in the language */
	const char *path;               /* the folder shown first, or a file in it (selected; Save: its name); NULL: the last answer's folder, else /disk/Documents */
	const char *types;              /* lines "name<TAB>ext ext" ("Текст<TAB>txt md", "Все файлы<TAB>*"), the first chosen; Save adds its first ext to a bare name; NULL: all */
};
#define MV_UI_FILE_SAVE 0x0001          /* «Сохранить как»: a name field; an existing file asked over */

#define MV_UI_CUT       1               /* mv_ui_edit: to the element with the focus, through the clipboard */
#define MV_UI_COPY      2
#define MV_UI_PASTE     3
#define MV_UI_ALL       4               /* select all */
#define MV_UI_UNDO      5

#endif
