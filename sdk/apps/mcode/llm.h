/* Malvina Code's own little language model (О19): integer inference, the same bytes on the PC and the 68000.
 * The model file (sdk/llm/export.py, big-endian): header, tokenizer, tables, int8 weights with a power-of-two scale
 * per row. No float anywhere: activations int16 blocks with a shared exponent, the residual stream int32 Q16,
 * accumulators int32 (the host build checks every one against int64). */
#ifndef LLM_H
#define LLM_H
#include <stdint.h>

#define LLM_TAG_Q 1
#define LLM_TAG_SAY 2
#define LLM_TAG_END 8
#define LLM_MAXL 8

struct llm_mat { const int8_t *w; const int8_t *sh; int rows, n; };
struct llm_layer { const int16_t *g1, *g2; struct llm_mat wq, wk, wv, wo, w1, w3, w2; int ek, ev; };

typedef struct llm {
	int dim, layers, heads, hidden, ctx, vocab, nbase, nmerge;
	const uint8_t *data;                    /* the whole file */
	const uint8_t **piece;                  /* id -> UTF-8 bytes, length in plen */
	uint8_t *plen;
	const uint8_t *merge;                   /* nmerge x (a16, b16, new16) */
	const int16_t *rcos, *rsin, *texp, *tsilu;
	struct llm_mat emb;
	const int16_t *gf;
	struct llm_layer L[LLM_MAXL];
	int16_t *kc, *vc;                       /* the cache: layer x ctx x dim */
	int32_t *x, *a32, *b32, *logit;        /* work */
	int16_t *v16, *b16, *q16;
	int32_t *att;
	int pos;
	int nown, bad;
	const uint8_t *end;                     /* the file's end (llm_init checks every piece against it) */
	int16_t *own[64];                       /* native copies of the int16 tables */
} llm_t;

/* data = the file's bytes (kept by the caller); returns 0 or a negative error */
int llm_init(llm_t *m, const uint8_t *data, long n);
void llm_free(llm_t *m);
int llm_encode(const llm_t *m, const char *s, uint16_t *ids, int max);
const char *llm_piece(const llm_t *m, int id, int *len);
void llm_reset(llm_t *m);
/* feeds token at m->pos (pos++), leaves the next token's logits (Q8) in m->logit */
void llm_step(llm_t *m, int token);
/* temp_q8 0 = greedy; else top-k of the logits divided by temp_q8 / 256 */
int llm_pick(const llm_t *m, int temp_q8, int topk, uint32_t *rng);
#endif
