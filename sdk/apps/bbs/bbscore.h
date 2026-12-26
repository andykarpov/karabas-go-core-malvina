/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О49: a BBS's terminal, no calls of the OS (built on the PC too: tests/o49bbs/bbhost.c): telnet, the code page, the screen of
 * ANSI.SYS, 80 x 25 characters of a PC with its 16 colours, and what has scrolled away. */
#ifndef BBSCORE_H
#define BBSCORE_H
#include <stdint.h>

#define BB_W 80
#define BB_H 25
#define BB_HIST 300                     /* lines kept above the screen */
#define BB_LINES (BB_H + BB_HIST)
enum { BB_CP437, BB_CP866, BB_KOI8, BB_UTF8, BB_PET40, BB_PET80, BB_ATA40, BB_ATA80, BB_CPS };  /* kept in the settings: new ones at the end */
#define BB_RETRO(cp) ((cp) >= BB_PET40) /* О63: not a code page: PETSCII, ATASCII, retro.h */

/* a character on the screen: its glyph, the byte it came as (0: by UTF-8), the colours, blinking */
#define BB_GLYPH(c) ((c) & 0x3FF)
#define BB_BYTE(c) ((c) >> 10 & 0xFF)
#define BB_FG(c) ((c) >> 18 & 15)
#define BB_BG(c) ((c) >> 22 & 15)
#define BB_BLINK (1u << 26)

struct bb {
	uint32_t *ring;                 /* BB_LINES x BB_W, the caller's */
	int top, hist;                  /* the ring's line of the screen's row 0; the lines above it */
	uint32_t total;                 /* the lines ever gone up */
	int x, y, cursor, wrap;
	int w, h;                       /* 80 x 25; 40 columns, 24 rows: retro.h */
	int st, sb;                     /* the region that scrolls */
	uint8_t fg, bg, bold, blink, inv, hide, ice;    /* ice: bright grounds instead of blinking (? 33 h) */
	int sx, sy;
	int cp;
	uint8_t low, esc, tabs[10];     /* retro.h: the Commodore's set (0, 128); the Atari's ESC, the tab stops */
	uint8_t raw;                    /* no telnet: 2 not known yet (retro.h's: its first bytes say), 3 the same after a 255 */
	/* the parser */
	int state, np, len;
	uint8_t priv, inter;
	int par[16];
	uint32_t u;
	int need;
	/* telnet */
	uint8_t iac, verb, sbn, sbb[2], us[4], him[4];
	uint8_t asked, cr;              /* our own questions about 8 bits not answered yet (1: his, 2: ours); a CR before: its NUL */
	/* its answers to the server */
	void (*send)(void *ctx, const uint8_t *b, uint32_t n);
	/* О52: ZMODEM's start seen: "**" ZDLE "B00" (files come: 0) or "B01" (one is waited for: 1); it is not on the screen, found()
	 * sets take: all that follows goes there (without telnet) until it takes fewer than it was given */
	uint8_t stars, zn;
	void (*found)(void *ctx, int waits);
	uint32_t (*take)(void *ctx, const uint8_t *b, uint32_t n);
	void (*pic)(void *ctx, const uint8_t *b, uint32_t n);   /* О53: set: what is for the screen goes there, bb_put() brings it here */
	void *ctx;
};

extern const uint8_t bb_font[][16];
extern const uint8_t rt_font[384][8];   /* the places' glyphs in retro.h's */
void bb_init(struct bb *b, uint32_t *ring, int cp);     /* send, ctx: set after it */
void bb_feed(struct bb *b, const uint8_t *s, uint32_t n);
void bb_put(struct bb *b, const uint8_t *s, uint32_t n);        /* on the screen, no telnet */
int bb_glyph(uint32_t c);                               /* of bb_font, -1: none */
int bb_byte(int cp, uint8_t c);                         /* a byte's glyph, not in UTF-8 */
void bb_binary(struct bb *b);                           /* 8 bits asked for, both ways */
void bb_send(const struct bb *b, const uint8_t *s, uint32_t n);  /* a file's bytes: 255 twice, CR NUL when it is not 8 bits */
void bb_cp(struct bb *b, int cp);                       /* another code page: what is on the screen read anew */
const uint32_t *bb_line(const struct bb *b, int r, int back);   /* the row r with the screen "back" lines up */
int bb_text(const struct bb *b, int back, char *out, int n);    /* the 25 rows as UTF-8, no spaces at the ends */
int bb_key(const struct bb *b, uint32_t c, uint8_t out[8]);     /* a character typed -> its bytes; 0: not in the code page */
int bb_utf8(int cp, const char *s, char *out, int n);   /* a line in the BBS's characters -> UTF-8; its length */
int bb_utf(const char **s, const char *end, uint32_t *c);       /* the next character of a UTF-8 text; 0: the end */
#endif
