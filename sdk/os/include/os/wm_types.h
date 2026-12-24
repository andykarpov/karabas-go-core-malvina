/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: types of the wm library (windows, events, screen, sprites, clipboard). О0 specification.
 * The window server owns the hardware windows, sprites and the palette; programs ask it by calls that
 * become messages. Each window has its own surface, so moving or covering windows never asks the
 * program to redraw. The server keeps the active window and the one being dragged on hardware layers;
 * the others it bakes into the desktop (with their shadows) when they change (mv_win_update). */
#ifndef OS_WM_TYPES_H
#define OS_WM_TYPES_H
#include "os/gfx_types.h"

#define MV_WIN_DECOR      0x0001        /* title bar, frame, close / minimise by the server */
#define MV_WIN_RESIZE     0x0002        /* the user may resize it */
#define MV_WIN_SHADOW     0x0004        /* the soft shadow; О15.2: every MV_WIN_DECOR window has it anyway */
#define MV_WIN_TOPMOST    0x0008        /* above normal windows (panels, notifications) */
#define MV_WIN_NOFOCUS    0x0010        /* never takes the keyboard (tooltips, menus of the toolkit) */
#define MV_WIN_FULLSCREEN 0x0020        /* the whole screen, no desktop behind (games, players) */
#define MV_WIN_LAYER      0x0040        /* always on its own hardware layer (video): MV_EBUSY if none is free */
#define MV_WIN_HIDDEN     0x0080        /* opened hidden: mv_win_show later */
#define MV_WIN_VISIBILITY 0x0200        /* О55 (OS-API 102): it takes MV_EV_VISIBLE; an older system: never sent, take the window as seen */
#define MV_WIN_DIALOG     0x0100        /* with MV_WIN_DECOR: only "close" in the title, never minimised or maximised */

struct mv_win_new {
	uint32_t size;
	const char *title;              /* UTF-8 */
	int32_t x, y;                   /* MV_WIN_CENTER: centred */
	int32_t w, h;                   /* the content area */
	uint32_t flags;                 /* MV_WIN_* */
	uint32_t format;                /* of the content: MV_FMT_RGB565 (usual), MV_FMT_ARGB4444 (shaped), MV_FMT_CLUT8 */
	uint32_t alpha;                 /* 255 opaque */
	int32_t min_w, min_h;           /* MV_WIN_RESIZE limits */
};
#define MV_WIN_CENTER   (-32768)

#define MV_EV_KEY_DOWN    1             /* key: HID usage, mods; repeats come as more KEY_DOWN */
#define MV_EV_KEY_UP      2
#define MV_EV_CHAR        3             /* ch: a Unicode character from the current keymap */
#define MV_EV_MOUSE_MOVE  4             /* x, y in the content; buttons */
#define MV_EV_BUTTON_DOWN 5             /* button: 1 left, 2 right, 3 middle */
#define MV_EV_BUTTON_UP   6
#define MV_EV_WHEEL       7             /* dy (+ away from the user), dx */
#define MV_EV_ENTER       8
#define MV_EV_LEAVE       9
#define MV_EV_FOCUS_IN    10
#define MV_EV_FOCUS_OUT   11
#define MV_EV_CLOSE       12            /* the user asked to close it; the program decides */
#define MV_EV_RESIZE      13            /* w, h: the new size; mv_win_surface gives the new surface */
#define MV_EV_MOVE        14
#define MV_EV_DROP        15            /* text: a path dropped on the window */
#define MV_EV_SCREEN      16            /* the screen mode changed */
#define MV_EV_MENU        17            /* О4.7: key = the chosen item's id; 0: a context menu closed with no choice */
#define MV_EV_JOY         19            /* О25 (OS-API 93): a gamepad changed: key = the port (MV_JOY_PANEL: the buttons), buttons = MV_JOY_* now; no repeats */
#define MV_EV_LOOK        20            /* О27 (OS-API 95): the look changed (mv_look): draw everything again; only to programs that called mv_look */
#define MV_EV_VISIBLE     21            /* О55 (OS-API 102): key 0: nothing of the window is seen (minimised, wholly covered): no need to draw; 1: seen again: draw what changed; only to MV_WIN_VISIBILITY windows */
#define MV_EV_OPEN        18            /* О6.2 (OS-API 61 о): text = what to open (mv_app_open's arg); to the window of mv_win_opens */

#define MV_MOD_SHIFT  0x0001
#define MV_MOD_CTRL   0x0002
#define MV_MOD_ALT    0x0004
#define MV_MOD_GUI    0x0008
#define MV_MOD_CAPS   0x0010

struct mv_event {
	uint32_t size;
	uint32_t type;                  /* MV_EV_* */
	mv_win_t *win;
	uint32_t time_ms;               /* since boot */
	uint32_t mods;                  /* MV_MOD_* */
	int32_t x, y;
	int32_t dx, dy;
	int32_t w, h;
	uint32_t key;                   /* HID usage */
	uint32_t ch;                    /* Unicode */
	uint32_t button, buttons;
	char text[256];                 /* MV_EV_DROP, MV_EV_OPEN */
};

/* mv_joy(port), MV_EV_JOY: port 0, 1: the gamepads */
#define MV_JOY_ON     0x0001            /* connected */
#define MV_JOY_UP     0x0002
#define MV_JOY_DOWN   0x0004
#define MV_JOY_LEFT   0x0008
#define MV_JOY_RIGHT  0x0010
#define MV_JOY_START  0x0020
#define MV_JOY_A      0x0040
#define MV_JOY_B      0x0080
#define MV_JOY_C      0x0100
#define MV_JOY_X      0x0200
#define MV_JOY_Y      0x0400
#define MV_JOY_Z      0x0800
#define MV_JOY_MODE   0x1000
#define MV_JOY_PANEL  2                 /* this port: the buttons, bits 0, 1 on the board, 2..5 on the LED matrix */

/* mv_matrix's pixels */
#define MV_LED_OFF    0
#define MV_LED_RED    1
#define MV_LED_YELLOW 2
#define MV_LED_GREEN  3

#define MV_CURSOR_ARROW 0
#define MV_CURSOR_TEXT  1
#define MV_CURSOR_WAIT  2
#define MV_CURSOR_HAND  3
#define MV_CURSOR_MOVE  4
#define MV_CURSOR_SIZE_H 5
#define MV_CURSOR_SIZE_V 6
#define MV_CURSOR_SIZE_D1 7            /* О4.7: the diagonal from the top left to the bottom right */
#define MV_CURSOR_SIZE_D2 8            /* from the top right to the bottom left */
#define MV_CURSOR_BUSY  9               /* OS-API 99 (О38): the arrow with an hourglass: works, the window still answers (older: MV_EINVAL) */
#define MV_CURSOR_NONE  255

struct mv_screen_info {
	uint32_t size;
	uint32_t w, h;                  /* 800 x 600 or 640 x 480 */
	uint32_t hz;
	uint32_t layers, layers_free;   /* hardware windows: 8; windows get at most 6 of them (OS-API 49), layers_free of those */
	uint32_t sprites, sprites_free; /* 4; sprite 0 is the cursor */
	mv_rect_t work;                 /* the screen without the panel */
};

/* О27 (OS-API 95) the look of the system: mv_look, mv_look_set; MV_EV_LOOK when it changed */
#define MV_DOCK_BOTTOM 0
#define MV_DOCK_LEFT   1
#define MV_DOCK_RIGHT  2
struct mv_look {
	uint32_t size;
	uint32_t dark;                  /* 1: the dark theme */
	uint32_t small;                 /* 1: the small font (11 and 10 pixels for 13 and 12, a list's row 16 for 20) */
	uint32_t dock;                  /* MV_DOCK_* */
	uint32_t hide;                  /* 1: the Dock beyond its edge until the pointer comes there */
};

/* Б1.7 (OS-API 73) mv_screen_grab */
#define MV_GRAB_CURSOR  0x0001          /* the pointer too (else left out) */

/* О4.7 menus (OS-API 50): a window's menu shown in the top bar while it (or, having none, the last focused
 * window of its process with one) is focused; context menus by mv_menu_popup. The server copies them. */
#define MV_MENU_SEP     0x0001          /* a line (text ignored) */
#define MV_MENU_OFF     0x0002          /* shown grey, not chosen */
#define MV_MENU_CHECKED 0x0004          /* a check mark */
#define MV_MENU_SUB     0x0008          /* opens the level-2 items after it (in the menu's place) */
#define MV_MENU_ITEMS   64              /* at most, the titles included */
struct mv_menu_item {                   /* fixed: an array, the reserved fields for later */
	const char *text;               /* UTF-8, up to 63 bytes shown (cut at a whole character; OS-API 61 р: was 31) */
	uint32_t id;                    /* MV_EV_MENU's key; not 0 */
	uint16_t flags;                 /* MV_MENU_* */
	uint8_t level;                  /* 0: a title in the top bar, 1: an item, 2: an item of the submenu before it */
	uint8_t reserved;
	uint32_t key, mods;             /* a shortcut: a HID key with MV_MOD_*, 0: none (the server matches it) */
	const uint16_t *icon;           /* OS-API 61: 16 x 16 ARGB4444 before the text (copied), NULL: none */
	uint32_t reserved2;
};

/* О28 (OS-API 96) mv_close_all: the programs asked to close, before the machine is switched off */
#define MV_CLOSE_START 0
#define MV_CLOSE_POLL  1
#define MV_CLOSE_STOP  2
#define MV_CLOSING_WAIT    0            /* it has been asked, nothing seen yet */
#define MV_CLOSING_ASKS    1            /* it has opened a window since: its question ("Save the changes?") */
#define MV_CLOSING_REFUSED 2            /* the question is closed and the program goes on: "Cancel" */
struct mv_closing {
	uint32_t size;
	int32_t proc;                   /* the first program left (one with a question before the others), 0: none */
	uint32_t state;                 /* MV_CLOSING_* */
	char name[32];                  /* as in the top bar */
};
#endif
