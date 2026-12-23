/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О53: what a RIPscrip button or query sends, no calls of the OS (tests/o53rip/riphost.c): ^M, $VARIABLES$, templates, pick lists.
 * What the user has to answer stops it: RIPC_ASK, the caller asks, ripc_answer() goes on. */
#ifndef RIPCMD_H
#define RIPCMD_H
#include "rip.h"

#define RIPC_OUT 4096
#define RIPC_TPL 8192                   /* the templates' texts, all of them */
#define RIPC_ITEMS 20
#define RIPC_ASKS 20                    /* questions one command may ask */
#define RIPC_LINE 100                   /* a line of a list, a variable's value */
#define RIPC_NAME 13

struct ripc_env {                       /* the values of the variables */
	int year, mon, day, h, m, s;    /* mon, day from 1 */
	int mx, my, mb;                 /* the mouse; 1 left, 2 middle, 4 right */
	int cells;                      /* mx, my are a character's place */
	int tw, font, x0, y0, x1, y1, cx, cy, cursor, bar;     /* the text window, on or not; font 1 .. 5; places from 0 */
};
enum { RIPC_LIST = 1, RIPC_VAR };
struct ripc_ask {
	int kind, must, width, save;    /* must: no empty answer; save: the BBS wants it kept */
	char q[RIPC_LINE], name[RIPC_NAME], def[RIPC_LINE];     /* q "": no question given; a variable's name and what it is now */
	int n;
	char val[RIPC_ITEMS][RIPC_LINE], text[RIPC_ITEMS][RIPC_LINE];
	uint8_t key[RIPC_ITEMS];
};
enum { RIPC_DONE, RIPC_ASK };
struct ripc {
	struct ripc_ask ask;            /* after RIPC_ASK */
	char out[RIPC_OUT];
	int n;                          /* to the BBS, after RIPC_DONE */
	/* the caller's */
	void (*env)(void *ctx, struct ripc_env *e);
	void (*act)(void *ctx, const char *name);       /* $RESET$, $BEEP$ .. in turn, before the rest is sent; ">FILE": a .rip of its own */
	int (*get)(void *ctx, const char *name, char *b, int size);     /* a variable the user has answered: its length, else -1 */
	void (*set)(void *ctx, const char *name, const char *value);
	void *ctx;
	/* inside */
	char cmd[RIP_CMD + 1], a[RIPC_OUT], b[RIPC_OUT], tpl[RIPC_TPL], acts[512], ans[RIPC_OUT];
	int ncmd, query, wait, def, clear;
	int asks, nacts, nans, at;            /* the answers of the lists, each with its 0; the one read now */
	uint16_t ta[36], tn[36];
	uint8_t has[36];
	int nt;
	struct ripc_env e;
};

void ripc_init(struct ripc *c);         /* the callbacks, ctx: set after it */
int ripc_query(struct ripc *c, const char *s, int n);           /* |1 ESC, its text */
int ripc_define(struct ripc *c, const char *s, int n);          /* |1D from its flags on */
int ripc_click(struct ripc *c, struct rip *r, int i);           /* the field i: a radio button, a box change their look too */
void ripc_chosen(struct ripc *c, struct rip *r, int i);         /* it came chosen: its templates, nothing is sent */
int ripc_answer(struct ripc *c, const char *s);                 /* 0: none (a list: nothing, a variable: empty) */
#endif
