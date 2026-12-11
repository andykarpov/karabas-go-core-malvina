/* Malvina OS: «Таблица символов» (Б1.6) - its core, no OS calls (built on the PC too: tests/b1chars). */
#ifndef CHARCORE_H
#define CHARCORE_H
#include <stdint.h>

#define CC_MAX 1024                     /* characters of a font at most */
#define CC_FACES 64                     /* font files at most */
#define CC_GROUPS 8
enum { CC_G_ALL, CC_G_LATIN, CC_G_LATIN1, CC_G_LATINA, CC_G_CYR, CC_G_SIGNS, CC_G_MATH, CC_G_BOX };

/* ---- the font files: /disk/System/Fonts/<Family>[-Bold|-Italic|-BoldItalic]-<px>.mvf */
struct cc_face { char file[40]; char family[32]; uint32_t bytes; uint8_t style; uint8_t px; };   /* style: 1 bold, 2 italic */
struct cc_faces { struct cc_face f[CC_FACES]; int n; };
int cc_face_parse(const char *file, struct cc_face *f);                 /* 1: a font file's name */
void cc_faces_add(struct cc_faces *s, const char *file, uint32_t bytes);   /* kept by family, style, size */
void cc_faces_drop(struct cc_faces *s, int k);                         /* a damaged one out */
int cc_families(const struct cc_faces *s, const char **out, int max);  /* the families, each once */
int cc_styles(const struct cc_faces *s, const char *fam, int *out);    /* its styles (0..3), ascending */
int cc_sizes(const struct cc_faces *s, const char *fam, int style, int *out, int max);
int cc_find(const struct cc_faces *s, const char *fam, int style, int px);   /* the face: that family (else the first),
                                                                           the style (else its first), the nearest size; -1: none */
int cc_loupe(const struct cc_faces *s, int face, int *scale);          /* the loupe's face (the largest size of that
                                                                           family and style) and its scale into 96 x 96 */

/* ---- a font file's glyph table */
int cc_mvf_need(const uint8_t *head, uint32_t fsize);                  /* bytes of the header and table, < 0: not a font
                                                                           or cut (the atlas past the file's end) */
int cc_mvf(const uint8_t *b, uint32_t len, uint32_t *cps, int max);   /* its code points (ascending), < 0: broken (codes
                                                                           out of order, a glyph outside the atlas) */

/* ---- groups */
int cc_group_of(uint32_t cp);                                           /* CC_G_LATIN .. CC_G_BOX */
int cc_group(const uint32_t *cps, int n, int g, uint16_t *idx);        /* the indexes of group g (CC_G_ALL: all) */

/* ---- UTF-8, codes, names */
int cc_utf8(uint32_t cp, char *b);                                      /* its bytes (1..4), not 0-ended */
uint32_t cc_utf8_next(const char **p);                                  /* a bad byte: U+FFFD, one byte on */
int cc_chars(const char *s);                                            /* characters in s */
int cc_hex(uint32_t cp, char *b, int size);                             /* "D0 96": the UTF-8 bytes */
int cc_name(uint32_t cp, char *b, int size);                            /* the Unicode name, its length; 0: none */
int cc_goto(const char *s, const uint32_t *cps, int n);                 /* "2192", "U+2192", "0x2192", "&#8594;" or the
                                                                           character itself: its index in cps, -1: none */
int cc_append(char *line, int size, uint32_t cp);                       /* 1: added; 0: no room */

/* ---- the grid */
enum { CC_LEFT, CC_RIGHT, CC_UP, CC_DOWN, CC_PGUP, CC_PGDN, CC_HOME, CC_END };
int cc_move(int sel, int n, int cols, int rows, int key);              /* the selection after a key */
int cc_maxtop(int n, int cols, int rows);                              /* the last first row */
int cc_top(int sel, int top, int n, int cols, int rows);               /* the first row shown: sel kept on the screen */

/* ---- the settings (/disk/System/Settings/charmap.cfg) */
struct cc_cfg { char family[32]; int style, px, group; uint32_t cp; char line[256]; };
void cc_cfg_default(struct cc_cfg *c);
void cc_cfg_read(struct cc_cfg *c, const char *text);
int cc_cfg_write(const struct cc_cfg *c, char *b, int size);
#endif
