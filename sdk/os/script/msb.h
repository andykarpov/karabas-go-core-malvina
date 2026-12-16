/* Malvina OS: mvscript's machine (О10.3) - the few calls mvscript.c makes: a window with its set of ui elements,
 * the events, the dialogs. msb_mv.c on Malvina (wm, ui); tests/o10lang/msb_fake.c on the PC (a script of events,
 * a log of the calls). Numbers as mvscript.h's (kinds, flags: ui's). */
#ifndef OS_SCRIPT_MSB_H
#define OS_SCRIPT_MSB_H
#include <stdint.h>

typedef struct msb_win msb_win;
typedef struct msb msb;                 /* О11.2: the machine of one program (its windows, fonts, sound): no static state,
                                         * the library script has no writable data (OS-API 86) */
msb *msb_new(void);                     /* NULL: no memory */
void msb_free(msb *M);                  /* its sound stopped, its fonts closed (its windows: closed before) */

struct msb_item {
	int32_t kind;                   /* MS_LABEL .. (ui's MV_UI_*) */
	uint32_t flags;                 /* ui's MV_UI_* */
	int32_t x, y, w, h;
	int32_t page, tabs;             /* on page (1..) of tabs (ui's id); 0: always */
	int32_t group;                  /* radio buttons */
	const char *text, *hint;
	int32_t value, min, max;
};
struct msb_col { const char *title; int32_t width; uint32_t right; };
struct msb_menu { const char *text; uint32_t id; int32_t level, sep; uint32_t key, mods; };   /* level 0: a title */
#define MSB_CTRL  0x0002                /* mods: wm's MV_MOD_* */
#define MSB_SHIFT 0x0001
#define MSB_ALT   0x0004

/* an event of the pump */
enum { MSB_NONE, MSB_ACT, MSB_CLOSE, MSB_MENU, MSB_RESIZE, MSB_MOUSE, MSB_KEY };
#define MSB_ANSWER 5                    /* act.what: ui's MV_UI_ANSWER (an alert's, a file dialog's) */
struct msb_ev {
	int32_t type;                   /* MSB_ */
	msb_win *win;
	int32_t id, what, value, x, y;  /* MSB_ACT: ui's action (id, MV_UI_PRESS .., value, x, y); MSB_MENU: id the item;
	                                 * MSB_RESIZE: x, y the size; MSB_MOUSE: id a canvas, what 1 pressed 2 dragged
	                                 * 3 released, value the button, x, y in it; MSB_KEY: id a canvas, value the mods */
	char key[16];                   /* MSB_KEY: the letter (UTF-8) or the name */
};

msb_win *msb_open(msb *M, const char *title, int32_t w, int32_t h, int resize);   /* NULL: no room / memory */
void msb_close(msb_win *w);
int32_t msb_add(msb_win *w, const struct msb_item *it);   /* ui's id (1..), < 0: an error */
int msb_set(msb_win *w, int32_t id, int32_t v);
int32_t msb_get(msb_win *w, int32_t id);
int msb_text(msb_win *w, int32_t id, const char *s);
int32_t msb_text_get(msb_win *w, int32_t id, char *buf, int32_t size);
int msb_enable(msb_win *w, int32_t id, int on);
int msb_show(msb_win *w, int32_t id, int on);
int msb_focus(msb_win *w, int32_t id);
int msb_items(msb_win *w, int32_t id, const char *const *rows, int32_t n);
int msb_columns(msb_win *w, int32_t id, const struct msb_col *c, int32_t n);
int msb_title(msb_win *w, const char *s);
int msb_menu(msb_win *w, const struct msb_menu *m, int32_t n);
int32_t msb_alert(msb_win *w, const char *title, const char *text, const char *const *buttons, int32_t n);   /* its id; < 0 */
int32_t msb_file(msb_win *w, int save, const char *path, const char *types);   /* its id; < 0 */
int32_t msb_file_path(msb_win *w, char *buf, int32_t size);   /* its length, < 0: cancelled */
/* the next event: 1 (e filled, MSB_NONE: something taken that is nothing to the script), -1 Ctrl+C. ms: at most
 * (< 0 none). modal: a dialog of it is open: no input to the windows (only their close, their size), the events
 * of other windows to it */
int msb_wait(msb *M, struct msb_ev *e, int32_t ms, msb_win *modal);
/* О10.4: a canvas's picture (its id): kept by the machine, shown at msb_sync / msb_wait; 0xRRGGBB; 0 or MS_E */
int msb_cls(msb_win *w, int32_t id, uint32_t rgb);
int msb_fill(msb_win *w, int32_t id, int32_t x, int32_t y, int32_t fw, int32_t fh, uint32_t rgb);
int msb_plot(msb_win *w, int32_t id, int32_t x, int32_t y, uint32_t rgb);
int msb_line(msb_win *w, int32_t id, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t rgb);
int msb_print(msb_win *w, int32_t id, int32_t x, int32_t y, const char *s, uint32_t rgb, int32_t px);
int msb_image(msb_win *w, int32_t id, int32_t x, int32_t y, const char *path);
int msb_save(msb_win *w, int32_t id, const char *path);
int msb_canvas_focus(msb_win *w, int32_t id);   /* the keys to it (MSB_KEY) until a click elsewhere */
/* О10.4: sound */
int msb_beep(msb *M, int32_t hz, int32_t ms);   /* 0, -1 Ctrl+C, MS_ENOMEM */
int msb_play(msb *M, const char *path);       /* 0, MS_EFILE, MS_ENOMEM */
void msb_play_stop(msb *M);
void msb_sync(msb *M);                   /* the windows with new elements drawn now (shown the first time) */
uint32_t msb_ms(void);                  /* a clock, ms */
void msb_app_name(const char *name);    /* NULL: the file's again */
/* О11.3: the system for Lua's module (docs/LUA.md 6, 8, 9); msb_sys.c on Malvina */
int msb_sleep(msb *M, int32_t ms);      /* 0, -1 Ctrl+C */
int msb_inkey(msb *M, char *buf, int32_t size);   /* the bytes there (0 none), never waits; the terminal raw from the
                                         * first call until msb_cooked */
void msb_cooked(msb *M);                /* the terminal as before msb_inkey (a line read, a command, the end) */
void msb_termsize(int32_t *cols, int32_t *rows);
int32_t msb_clip_get(char *buf, int32_t size);  /* the clipboard's text: its length (may be >= size), < 0 none */
int msb_clip_put(const char *s, int32_t n);     /* 0, < 0 */
void msb_sound(int kind);               /* a system sound: 0 info, 1 warning, 2 error */
/* the body of an http(s):// gopher:// URL (malloc'd, *len bytes, a 0 after them; the caller frees it), 0; < 0 and why
 * (English): MS_EBREAK (Ctrl+C), others */
int msb_fetch(msb *M, const char *url, char **body, int32_t *len, const char **why);
#endif
