/* Malvina OS: «Норка» (Burrow, О59), the web's part built on the PC too (tests/o59web): an HTTP answer's head, charsets,
 * HTML to blocks of runs, the blocks laid out into rows of segments (links and bold inside a paragraph). No OS calls. */
#ifndef WEBCORE_H
#define WEBCORE_H
#include <stddef.h>
#include <stdint.h>

/* ---- HTTP */
struct bh_head {
	int status;                     /* 200 ... */
	char type[64];                  /* "text/html", small letters; "" not told */
	char charset[24];               /* "" not told */
	char location[1024];
	uint32_t length;                /* Content-Length; 0 not told */
	int chunked;                    /* some answer so to HTTP/1.0 too */
};
int bh_http(const char *b, uint32_t n, struct bh_head *h);      /* the head's length with its empty line; 0 not whole yet; -1 no HTTP */
int32_t bh_unchunk(char *b, uint32_t n);                        /* in place: the body's length (a cut one: what there is); -1 wrong */

/* ---- charsets */
enum { BC_UTF8, BC_1251, BC_KOI8, BC_1252, BC_NONE };
int bh_charset(const char *name);                               /* BC_NONE: not known */
int bh_sniff(const char *told, const char *b, uint32_t n);      /* a mark at the start, told (the header's), <meta>, then by the bytes */
char *bh_utf8(const char *b, uint32_t n, int cs, uint32_t *on); /* malloc'd, zero-ended (bad bytes: U+FFFD); 0 no memory */

/* ---- HTML */
enum { BB_P, BB_H1, BB_H2, BB_H3, BB_PRE, BB_RULE };            /* a block's kind */
enum { BR_TEXT, BR_BR, BR_OBJ, BR_GAP };                        /* a run's: text, a new line, an object, the space between cells */
enum { BS_TEXT, BS_BOLD, BS_MONO, BS_H1, BS_H2, BS_H3 };        /* a run's style = its font */
enum { BO_IMG, BO_FIELD, BO_PASS, BO_AREA, BO_CHECK, BO_RADIO, BO_SELECT, BO_SUBMIT, BO_HIDDEN };
struct bh_run { char *s; int32_t len; uint8_t kind, style; int16_t link, obj; };
struct bh_block {
	int32_t run, nrun;
	uint8_t kind, level, quote, center;     /* level: a list's depth */
	int16_t num;                    /* a list's point: -1 none, 0 a dot, else its number */
	uint8_t gap;                    /* a space above (a paragraph, not a mere new line) */
};
struct bh_obj {
	uint8_t kind, on;               /* on: checked */
	int16_t form;                   /* -1 none */
	int16_t w, h;                   /* as told, 0 not; bh_lay: in dw, dh */
	int16_t dw, dh;
	int16_t nopt, opt;              /* BO_SELECT: options, the one chosen */
	char *name, *value;             /* BO_SUBMIT: value is its text; BO_IMG: name = the address, value = alt */
	char *opts;                     /* value 0 label 0 ...; a value "\1": the label */
};
struct bh_form { char *action; int post; };
struct bh_doc {
	struct bh_block *bl; int32_t nbl, cbl;
	struct bh_run *run; int32_t nrun, crun;
	struct bh_obj *obj; int32_t nobj, cobj;
	struct bh_form *form; int32_t nform, cform;
	char **link; int32_t nlink, clink;      /* the addresses as written */
	char *title, *base;             /* "" none */
	int scripts;                    /* <script>s met */
	int32_t chars;                  /* letters shown: few with scripts = a page built by them */
	int cut;                        /* no memory (or too many): the page ends early */
	/* rows */
	struct bh_row *row; int32_t nrow, crow;
	struct bh_seg *seg; int32_t nseg, cseg;
	int32_t height;
};
int bh_parse(struct bh_doc *d, char *b, uint32_t n);            /* b: UTF-8, n bytes and room for one more; the doc points into it. 0, -1 no memory */
void bh_free(struct bh_doc *d);                                 /* not the text */
int bh_needs_scripts(const struct bh_doc *d);

/* the answers of a form as a GET's query ("a=1&b=2", in the page's charset cs): its length, -1 too long. submit: the button pressed, -1 none */
int bh_query(const struct bh_doc *d, int form, int submit, int cs, char *out, size_t n);
const char *bh_option(const struct bh_obj *o, int k, const char **value);      /* BO_SELECT: its label (value: what is sent), 0 none */

/* ---- GIF: the first picture, RGB565 (malloc'd), what it does not cover = bg. 0, -1 not a GIF, over a million pixels or no memory; a cut file: what there is */
int bh_gif(const uint8_t *b, uint32_t n, uint16_t bg, int *w, int *h, uint16_t **px);

/* ---- rows */
struct bh_seg { const char *s; int32_t len; int16_t x, w, link, obj; uint8_t style; };
struct bh_row { int32_t y, seg; int16_t nseg, h, indent, num; uint8_t kind, quote; };   /* num: of the block, at its first row; else -1 */
typedef int32_t (*bh_width_fn)(void *ctx, int style, const char *s, int32_t n);
int bh_lay(struct bh_doc *d, int32_t width, bh_width_fn wf, void *ctx);        /* 0, -1 no memory */
int32_t bh_row_at(const struct bh_doc *d, int32_t y);           /* the row there (the last one starting at y or above); -1 none */
const struct bh_seg *bh_seg_at(const struct bh_doc *d, int32_t x, int32_t y);  /* the segment there, 0 none */
#endif
