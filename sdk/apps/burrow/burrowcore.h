/* Malvina OS: «Норка» (Burrow, О37), the part built on the PC too (tests/o37burrow): addresses, a Gopher menu, a Gemini
 * answer's header and its gemtext, the page laid out into rows (words wrapped by the program's font widths). No OS calls. */
#ifndef BURROWCORE_H
#define BURROWCORE_H
#include <stddef.h>
#include <stdint.h>

#define BU_URL 1024
enum { BU_START = 1, BU_GOPHER, BU_GEMINI, BU_HTTP, BU_HTTPS, BU_OTHER };
struct bu_url {
	int scheme;                     /* BU_* */
	char host[128];
	int port;                       /* 70, 1965, 80, 443 unless given */
	char type;                      /* Gopher: the item's type ('1' when none) */
	char path[BU_URL];              /* Gopher: the selector (decoded); Gemini: the path ("/" when none), without ?query */
	char query[BU_URL];              /* Gopher: after %09 (a search's words); Gemini: after ? (as written) */
};
int bu_parse(const char *s, struct bu_url *u);                  /* 0, -1: not an address. "host/..." alone: Gopher */
void bu_format(const struct bu_url *u, char *out, size_t n);    /* back to text (ports by default left out) */
int bu_resolve(const char *base, const char *ref, char *out, size_t n);   /* a link of a page at base: absolute; 0, -1 */
/* a web gateway's address (О59.3) */
int bu_gate(const char *s, char *out, size_t n);                /* as typed ("192.168.1.5"): "http://192.168.1.5:8059"; "" for none; 0, -1: not an address */
int bu_home(const char *url);                                   /* it is in the home network: passwords may go there (that way is not enciphered) */
int bu_request(const struct bu_url *u, char *out, size_t n);    /* what is sent: Gopher selector[TAB query] CRLF, Gemini the URL CRLF */

/* Gopher: a menu's lines, in place (the text cut at tabs); "." alone ends it; a line without tabs: an info line */
struct bu_item { char type; char *text, *sel, *host; int port; };
int bu_menu(char *b, uint32_t n, struct bu_item *it, int max);  /* the items' number */
int bu_item_url(const struct bu_item *it, char *out, size_t n); /* 0; -1: info, error (no link). "URL:x" selectors: x */

/* Gemini: "<2 digits> <meta>CRLF" at the start of the answer */
int bu_gem_header(const char *b, uint32_t n, int *status, char *meta, size_t mn);   /* its length with CRLF; 0 not whole yet; -1 wrong */
/* a file to download, not a page (О48) */
int bu_file_type(char t);                                       /* a Gopher item's type is one */
int bu_file_meta(const char *meta);                             /* a Gemini answer's: neither text/ nor image/ */
uint32_t bu_meta_size(const char *meta);                        /* its "; size=N", which some servers add; 0 none */
void bu_file_name(const struct bu_url *u, char *out, size_t n); /* the name to save it as: the path's last part, safe on FAT */
enum { G_TEXT, G_LINK, G_H1, G_H2, G_H3, G_ITEM, G_QUOTE, G_PRE };
struct bu_gline { uint8_t kind; char *text, *url; };            /* G_LINK: url, text (the label or the url) */
int bu_gemtext(char *b, uint32_t n, struct bu_gline *l, int max);   /* in place; the ``` lines are not kept */

/* the page as rows to draw */
enum { S_TEXT, S_MONO, S_INFO, S_LINK, S_MLINK, S_H1, S_H2, S_H3, S_QUOTE, S_ITEM };
struct bu_row {
	const char *s;                  /* its bytes (in the page's text) */
	uint16_t len;
	uint8_t style;                  /* S_* */
	char icon;                      /* the sign at its left: a Gopher type, '>' a Gemini link, '*' a list's point; 0 none (a row
	                                 * that goes on) */
	int16_t link;                   /* the link's number in the page, -1 none */
	int16_t indent;                 /* pixels */
};
typedef int32_t (*bu_width_fn)(void *ctx, int style, const char *s, int32_t n);   /* pixels */
enum { BU_P_MENU = 1, BU_P_TEXT, BU_P_GEMTEXT };
struct bu_page {
	int kind;                       /* BU_P_* */
	char *text;                     /* the answer's body, parsed in place */
	int nitem;                      /* BU_P_MENU: it; BU_P_GEMTEXT: gl */
	struct bu_item *it;
	struct bu_gline *gl;
	struct bu_row *row;             /* bu_lay */
	int nrow, cap;
	int nlink;
};
/* the rows for a page width (pixels, the indent of the signs included); 0, -1 no memory. Long Gopher lines and preformatted
 * lines: cut (mono: wrapped by characters for a text) */
int bu_lay(struct bu_page *p, int32_t width, bu_width_fn wf, void *ctx);
int bu_link_url(const struct bu_page *p, const char *base, int link, char *out, size_t n);   /* 0, -1 */
#endif
