/* Н3.2 Audius: a streaming JSON scanner. Bytes in pieces of any size, a callback for every container and every
 * scalar with the keys that lead to it; no allocation, no recursion, one struct per scan (reentrant).
 * karabas: from karabas-audius 1863bce src/json.c (MIT, the same author), widened for the 68000 (sizes, a struct
 * instead of the Z80's globals, no asm helpers).
 * Strings are decoded (escapes, \uXXXX with surrogate pairs -> UTF-8) and cut to AJ_VAL - 1 bytes where a character
 * starts; keys are cut to AJ_KEY - 1 bytes. */
#ifndef AUJSON_H
#define AUJSON_H
#include <stddef.h>
#include <stdint.h>

#define AJ_DEPTH 12
#define AJ_KEY   32
#define AJ_VAL   512

enum { AJ_OBJ_START = 1, AJ_OBJ_END, AJ_ARR_START, AJ_ARR_END, AJ_STRING, AJ_NUMBER, AJ_TRUE, AJ_FALSE, AJ_NULL,
       AJ_LONG };

struct aj;
/* depth = the open containers: at AJ_*_START / _END it counts the container itself (its key is key[depth]), at a
 * scalar those around it (its key is key[depth + 1]); key[d] = the key container d was entered by, "" for array
 * items and the root */
typedef void (*aj_cb)(struct aj *j, int ev);
/* asked when a key has been read (key[depth + 1]): 0 skip its value whole without events, 1 wanted, 2 wanted and a
 * string goes into the long buffer (event AJ_LONG); NULL: everything wanted */
typedef int (*aj_want)(struct aj *j);

struct aj {
	int depth;
	uint8_t arr[AJ_DEPTH + 2];            /* 1: level d is an array */
	char key[AJ_DEPTH + 2][AJ_KEY];
	char val[AJ_VAL];                     /* the scalar of AJ_STRING / AJ_NUMBER, 0-terminated */
	size_t vlen;
	int cut;                              /* the value was cut */
	int err;                              /* malformed input seen (the scan goes on) */
	char *lbuf;                           /* the long buffer (aj_long): its string, its length, cut */
	size_t lmax, llen;
	int lcut;
	void *user;
	/* the scanner's own */
	aj_cb cb;
	aj_want want;
	int st, want_key, in_key, long_next, long_mode, ucount;
	unsigned u, hi;
	char *dst;
	size_t dmax;
	int sk_depth, sk_str, sk_esc;
};

void aj_init(struct aj *j, aj_cb cb, aj_want want, void *user);
void aj_long(struct aj *j, char *buf, size_t max);   /* up to max bytes + the 0 */
void aj_feed(struct aj *j, const uint8_t *p, size_t n);
void aj_end(struct aj *j);                           /* a bare number at the very end; unclosed containers: err */
#endif
