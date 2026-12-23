/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О53: RIPscrip 1.54, no calls of the OS (built on the PC too: tests/o53rip/riphost.c): the commands in what a BBS sends, the
 * picture they draw, 640 x 350 dots of 16 colours. RIPscrip is a trademark of TeleGrafix Communications, Inc. */
#ifndef RIP_H
#define RIP_H
#include <stdint.h>

#define RIP_W 640
#define RIP_H_ 350
#define RIP_CMD 2200                    /* the longest command kept: a polygon of 512 corners */

struct rip {
	uint8_t *pic;                   /* RIP_W x RIP_H_, a byte a dot (0 .. 15), the caller's, at an address divisible by 4 */
	uint8_t pal[16], newpal;        /* the colours: EGA's 64 (rgbRGB); newpal: they changed, the caller clears it */
	int dx0, dy0, dx1, dy1;         /* what was drawn since rip_seen(): dx1 < dx0: nothing */
	/* the state of the drawing */
	int von, vx0, vy0, vx1, vy1;    /* the viewport, on the screen; von 0: nothing is drawn */
	int color, xor, thick, x, y;
	uint16_t lpat;
	uint8_t fpat[8], fcol;
	int font, dir, size;
	/* the parser */
	uint8_t off, bol, st, esc, cont;        /* off: ESC [ 1 !; bol: at a line's start */
	int len, over;
	char cmd[RIP_CMD + 1];
	/* the caller's: what is no RIPscrip (the text window's), a command not drawn here, a rest during a long command */
	void (*text)(void *ctx, const uint8_t *b, uint32_t n);
	void (*other)(void *ctx, const char *cmd, int n);
	void (*rest)(void *ctx);
	void *ctx;
	uint32_t work;
};

void rip_init(struct rip *r, uint8_t *pic);     /* text, other, rest, ctx: set after it */
void rip_feed(struct rip *r, const uint8_t *b, uint32_t n);
void rip_reset(struct rip *r);                  /* RIP_RESET_WINDOWS */
void rip_seen(struct rip *r);
int rip_num(const char *s, int n, int at, int w);       /* w digits of base 36 at "at"; what is not there: 0 */
int rip_width(const struct rip *r, const char *s, int n);       /* the text's width in the font set, dots */
void rip_text(struct rip *r, const char *s, int n);     /* at x, y; they move behind it */
uint32_t rip_rgb(int ega);                      /* one of the 64 colours: 0xRRGGBB */
#endif
