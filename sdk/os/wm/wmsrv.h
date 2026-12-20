/* Malvina OS wm (О4.2): the requests the wm slots send to the window server task (os/wm/wm.c).
 * As dos's fs (os/dos/fs.h): a request lives on the caller's stack, the caller waits for MV_SIG_WM until
 * done is set; the server reads the caller's data and writes its answers only inside mv_forbid and only
 * while the caller is alive. */
#ifndef OS_WM_WMSRV_H
#define OS_WM_WMSRV_H
#include "exec.h"
#include "wm.h"
#define MV_SIG_WM (1u << 6)             /* a wm request is done (as MV_SIG_DOS for dos) */
enum {
	WM_OPEN = 1, WM_CLOSE, WM_SURFACE, WM_UPDATE, WM_MOVE, WM_RESIZE, WM_SHOW, WM_TITLE, WM_RECT,
	WM_ALPHA, WM_PALETTE, WM_SCREEN, WM_QUIT, WM_CURSOR, WM_CURSOR_IMG, WM_SPR_GET, WM_SPR_FREE, WM_SPR_SET,
	WM_DESK, WM_MENU, WM_MENU_STATE, WM_POPUP, WM_CLIP_PUT, WM_CLIP_GET, WM_OPENS, WM_APP_OPEN, WM_BOOT,
	WM_GRAB, WM_WIN_AT,             /* Б1.7 (OS-API 73) */
	WM_FULL,                        /* Н3.0 (OS-API 80) */
	WM_APP_NAME,                    /* О10.3 (OS-API 84) */
	WM_LOOK,                        /* О27 (OS-API 95): a: dark | small << 8, b: dock | hide << 8 */
	WM_CLOSE_ALL,                   /* О28 (OS-API 96): a: MV_CLOSE_*, out: struct mv_closing */
	WM_DOWN,                        /* О28: a: the last screen on / off (dos mv_shutdown) */
};
struct wm_req {
	struct mv_msg m;                /* type = WM_* */
	volatile int32_t done;
	int32_t result;                 /* >= 0, a handle / a pointer, or MV_E* */
	uint32_t win;                   /* the window's handle */
	int32_t a, b;                   /* MOVE: x, y; RESIZE: w, h; SHOW: show; ALPHA: alpha; PALETTE: first, n;
	                                 * CURSOR: shape; CURSOR_IMG: hot x, y; SPR_*: id, SPR_SET: x, y */
	int32_t c, d;                   /* SPR_SET: show */
	const void *p;                  /* OPEN: struct mv_win_new; TITLE: the title; PALETTE: the colours;
	                                 * CURSOR_IMG, SPR_SET: the surface */
	void *out, *out2;               /* RECT: content, outer; SCREEN: struct mv_screen_info; GRAB: -, the rectangle;
	                                 * WIN_AT: the rectangle, the name (c: its size); APP_NAME: p the name (NULL: none) */
};
int32_t __mv_wm_start(void);            /* the window server task; 0 or MV_E* */
mv_err_t __mv_wm_quit(int32_t keep);
mv_err_t __mv_wm_boot(int32_t step);    /* О8: the boot screen's step (WM_BOOT_*), until the desktop; no screen: nothing */
enum { WM_BOOT_SOUND = 1, WM_BOOT_DESKTOP };
int32_t __mv_wm_autostart(void);        /* О26: the programs of autostart.cfg started, one after another (not in safe mode); the number */
mv_err_t __mv_wm_desktop(int32_t on);   /* О4.7: the desktop (background, top bar, Dock) on / off; the system's start, the tests */    /* the tests: the server closes every window and ends; keep: leaves the screen as it is */
#endif
