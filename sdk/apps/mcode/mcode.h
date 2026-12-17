/* Malvina Code (О18): the shared part of code.c (the screen) and mtext.c (what it says). */
#ifndef MCODE_H
#define MCODE_H
#include <stdint.h>
#ifdef __MALVINA_OS
#include "locale.h"
#include "l10n.h"
extern mv_catalog_t *l10n_cat;
#else                                   /* the host test: the English texts */
#define T(n, s) (s)
struct mv_tstr { unsigned id; const char *s; };
#define TS(n, s) { (n), (s) }
#define TT(x) ((x).s)
#define P(n, k, one, other) ((k) == 1 ? (one) : (other))
#endif

#define MC_QMAX 1024                    /* bytes of a question looked at */
#define MC_QNET 120                     /* characters of a question sent to the server */
#define MC_RMAX 2048                    /* bytes of a server's reply */
#define MC_RLINES 24                    /* lines of it */
#define MC_SHOWS 4
#define MC_MODELS 3
#define MC_HELP 8

struct mc {
	uint32_t rng;
	int last;                       /* the answer given last (not given twice in a row) */
	int model;
	long tokens;                    /* in all */
	int asked;
};
struct mc_step { const char *tool, *arg; struct mv_tstr res; const char *diff[3]; };
struct mc_show { int n; struct mc_step step[2]; struct mv_tstr ans; };
struct mc_ans { const char *text; const struct mc_show *show; };   /* one of them */
struct mc_help { const char *cmd; struct mv_tstr what; };

enum { MC_SAY, MC_TOOL, MC_RES, MC_DEL, MC_ADD, MC_NOTE };
struct mc_reply { int limit, n; struct { char kind; char text[400]; } line[MC_RLINES]; };

extern const struct mc_show mc_shows[MC_SHOWS];
extern const struct mc_help mc_help[MC_HELP];
uint32_t mc_rand(struct mc *m);
void mc_answer(struct mc *m, const char *q, struct mc_ans *a);
const char *mc_verb(struct mc *m);
const char *mc_model(int k);
/* net.c (О18.2) */
int mc_net_ask(const char *base, const char *lang, int model, const char *sid, const char *q, int tmo_ms);
int mc_net_state(void);
const char *mc_net_body(int *n);
void mc_net_drop(void);
int mc_net_parse(const char *b, int n, struct mc_reply *r);
/* local.c (О19): its own little model */
int mc_local_load(const char *path);
int mc_local_ready(void);
long mc_local_params(void);
void mc_local_begin(const char *q, uint32_t seed, int temp_q8);
int mc_local_step(void);
int mc_local_tokens(void);
const char *mc_local_text(int *n);
void mc_local_reply(struct mc_reply *r);
#endif
