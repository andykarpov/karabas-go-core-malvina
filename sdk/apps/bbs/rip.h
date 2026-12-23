/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О53: RIPscrip 1.54, no calls of the OS (built on the PC too: tests/o53rip/riphost.c): the commands in what a BBS sends, the
 * picture they draw, 640 x 350 dots of 16 colours. RIPscrip is a trademark of TeleGrafix Communications, Inc. */
#ifndef RIP_H
#define RIP_H
#include <stdint.h>

#define RIP_W 640
#define RIP_H_ 350
#define RIP_CMD 2200                    /* the longest command kept: a polygon of 512 corners */

#define RIP_FIELDS 128                  /* places to click at */
#define RIP_POOL 16384                  /* their commands */
enum { RIP_BUTTON = 1, RIP_INVERT = 2, RIP_CLEAR = 4, RIP_DOWN = 8, RIP_DEFAULT = 16, RIP_RADIO = 32, RIP_CHECK = 64,
	RIP_SHADOW = 128, RIP_ULINE = 256, RIP_HILITE = 512, RIP_HOT = 1024, RIP_HOTON = 2048 };
struct rip_field {                      /* on the screen, the edges with it; the last one is on top */
	int16_t x0, y0, x1, y1;
	uint16_t at, n;                 /* its command: pool + at */
	uint8_t key, group;
	uint16_t how;                   /* RIP_BUTTON .. */
	int16_t lx, ly;                 /* a button's text beside it (nl letters behind the command's 0): its place, font, colours */
	uint16_t nl;
	uint8_t font, size, fore, back, uline;
	uint8_t ni;                     /* RIP_HOT: its picture's name behind the text, where it stands */
	int16_t ix, iy;
};
struct rip_style { int w, h, orient, flags, size, fore, back, bright, dark, surface, group, flags2, uline, corner; };

struct rip_aside { uint8_t st, bol, esc, cont, ansi, held, hold[3], local; int len, over; char cmd[RIP_CMD + 1]; };

struct rip {
	uint8_t *pic;                   /* RIP_W x RIP_H_, a byte a dot (0 .. 15), the caller's, at an address divisible by 4; 0: none yet,
	                                 * before() gives it, empty, or sets over */
	uint8_t pal[16], newpal;        /* the colours: EGA's 64 (rgbRGB); newpal: they changed, the caller clears it */
	int dx0, dy0, dx1, dy1;         /* what was drawn since rip_seen(): dx1 < dx0: nothing */
	/* the state of the drawing */
	int von, vx0, vy0, vx1, vy1;    /* the viewport, on the screen; von 0: nothing is drawn */
	int color, xor, thick, x, y;
	uint16_t lpat;
	uint8_t fpat[8], fcol;
	int font, dir, size;
	/* level 1: buttons, the clipboard, the text region */
	struct rip_style sty;
	struct rip_field f[RIP_FIELDS];
	char pool[RIP_POOL];
	int nf, npool;
	uint8_t *clip;                  /* RIP_W x RIP_H_ bytes, the caller's; 0: no clipboard */
	int cw, ch, cx, cy;             /* what is on it, where it was */
	int ton, tx0, tx1, ty, ty1;
	/* the parser */
	uint8_t off, bol, st, esc, cont;        /* off: ESC [ 1 !; bol: at a line's start */
	uint8_t ansi, held, hold[3];        /* ESC [ 1 not given on yet */
	uint8_t local;                  /* a file of the user's is played: the BBS is not answered */
	int len, over;
	char cmd[RIP_CMD + 1];
	/* the caller's: what is no RIPscrip (the text window's), a command not drawn here, a rest during a long command */
	void (*text)(void *ctx, const uint8_t *b, uint32_t n);
	void (*other)(void *ctx, const char *cmd, int n);
	void (*rest)(void *ctx);
	void (*before)(void *ctx);      /* a command comes: the text before it goes into the picture first */
	void (*query)(void *ctx);       /* ESC [ !: the BBS asks for "RIPSCRIP015400" */
	void (*field)(void *ctx, int i);        /* a radio button or a box came chosen */
	int (*icon)(void *ctx, const char *name, int n, int x, int y, int hot, int *x1, int *y1);       /* a button's picture drawn: 1; x1, y1: behind it; hot: as it looks pressed, 0: there is none */
	void *ctx;
	uint32_t work;
};

void rip_init(struct rip *r, uint8_t *pic);     /* text, other, rest, ctx: set after it */
void rip_feed(struct rip *r, const uint8_t *b, uint32_t n);
void rip_do(struct rip *r, const char *s, int n);       /* one command, without its |: from a callback of other() too */
void rip_aside(struct rip *r, struct rip_aside *a);     /* the bytes of a file come now, from a line's start; what was begun waits */
void rip_back(struct rip *r, const struct rip_aside *a);        /* the file ended, as with a line's end */
void rip_blit(struct rip *r, int x, int y, const uint8_t *s, int w, int mode); /* a row of dots on the screen as 1P has it; the caller: rip_touch */
void rip_missing(struct rip *r, int x, int y, const char *what);        /* the box "<what> / not available" */
void rip_reset(struct rip *r);                  /* RIP_RESET_WINDOWS */
void rip_seen(struct rip *r);
void rip_touch(struct rip *r, int x0, int y0, int x1, int y1);  /* the caller has drawn there */
int rip_num(const char *s, int n, int at, int w);       /* w digits of base 36 at "at"; what is not there: 0 */
int rip_width(const struct rip *r, const char *s, int n);       /* the text's width in the font set, dots */
void rip_text(struct rip *r, const char *s, int n);     /* at x, y; they move behind it */
int rip_hit(const struct rip *r, int x, int y); /* the field at the dot, -1: none */
int rip_key(const struct rip *r, int c);        /* the button of a key (13: the default one too), -1: none */
void rip_press(struct rip *r, int i, int on);   /* the field looks pressed or not */
void rip_paste(struct rip *r, int x, int y, int mode);  /* the clipboard, on the screen */
uint32_t rip_rgb(int ega);                      /* one of the 64 colours: 0xRRGGBB */
#endif
