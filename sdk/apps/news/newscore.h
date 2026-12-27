/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О65: «Новости» without the system: the FujiNews server's answers read, the texts laid out. Built on the PC too (tests/o65news). */
#ifndef NEWSCORE_H
#define NEWSCORE_H
#include <stddef.h>
#include <stdint.h>

#define NW_TOPICS 9
extern const char *const nw_topic[NW_TOPICS];   /* the server's names, in the side list's order */
enum { NW_OK, NW_E_SERVER = -1, NW_E_FORMAT = -2, NW_E_MEM = -3 };      /* SERVER: it says "ERROR: ..." */

struct nw_item { uint32_t id; const char *date, *title; };      /* date: "2026-12-26 18:40:00" */
struct nw_list { char *text; struct nw_item *it; int n; int64_t got; };         /* got: the time in the text's first line "@seconds", 0 */
int nw_list_read(struct nw_list *l, char *text);                /* text (malloc, zero-ended): the list's from now on, also after an error */
void nw_list_free(struct nw_list *l);

enum { NW_TEXT, NW_HEAD, NW_BULLET, NW_TITLE, NW_FROM };        /* the kinds of paragraphs, of rows */
struct nw_par { uint8_t kind; const char *s; };
struct nw_art { char *text; const char *title, *date, *source; struct nw_par *par; int n; };
int nw_art_read(struct nw_art *a, char *text);                  /* as nw_list_read */
void nw_art_free(struct nw_art *a);
int nw_art_text(const struct nw_art *a, char *b, int size);     /* the article as a plain text: its length (may be >= size: cut) */

int nw_date(const char *s, int d[5]);                           /* year, month 1.., day, hour, minute: 1; 0: not a date */
void nw_name(const char *title, char *b, int size);             /* a file's name of a title, without an extension */

typedef int32_t (*nw_width)(void *ctx, int kind, const char *s, int32_t n);
struct nw_row { const char *s; int32_t n; };
int nw_wrap(const char *s, int32_t w, nw_width f, void *ctx, int kind, struct nw_row *r, int max);      /* the rows; the last of max: all the rest */

struct nw_line { const char *s; int32_t n, y; uint8_t kind, first; };   /* y: the base line; first: of its paragraph; NW_FROM: s 0, the program's */
struct nw_look { int32_t w, title_h, h, indent; nw_width f; void *ctx; };
struct nw_page { struct nw_line *l; int n; int32_t h; };
int nw_lay(struct nw_page *p, const struct nw_art *a, const struct nw_look *k);
void nw_page_free(struct nw_page *p);

#define NW_MARKS 500
struct nw_marks { uint32_t id[NW_MARKS]; int n; };              /* what was read, the oldest first */
int nw_marked(const struct nw_marks *m, uint32_t id);
void nw_mark(struct nw_marks *m, uint32_t id);
#endif
