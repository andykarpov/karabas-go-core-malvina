/* Malvina OS: the Calculator's core (Б1.1, sketch docs/sketches/b11-calc.png): keys in, the two display lines out.
 * No OS calls: built on the PC too (tests/b1calc/calchost.c). Three modes:
 *   CM_STD, CM_ENG  double, an expression with precedence and brackets: OR < XOR < AND < shifts < + − < × ÷ mod < xʸ ʸ√
 *                   (the power right to left); a function (sin, x², 1/x …) works on the number on screen at once;
 *   CM_PROG         integers of 8 / 16 / 32 bits, signed or not, in HEX / DEC / OCT / BIN.
 * An error (÷ 0, out of a function's domain, too big) shows the error until C, CE or a digit. */
#ifndef CALCCORE_H
#define CALCCORE_H
#include <stdint.h>

enum { CM_STD, CM_ENG, CM_PROG };
enum { ANG_DEG, ANG_RAD, ANG_GRAD };

enum {                                  /* the keys: 0..15 are the digits */
	K_POINT = 16, K_SIGN, K_BACK, K_CE, K_C, K_EQ, K_LP, K_RP,
	K_ADD, K_SUB, K_MUL, K_DIV, K_MOD, K_POW, K_ROOT, K_AND, K_OR, K_XOR, K_SHL, K_SHR,     /* binary */
	K_PCT, K_INV, K_SQR, K_CUBE, K_SQRT, K_CBRT, K_SIN, K_COS, K_TAN, K_FACT, K_ABS,        /* unary */
	K_EXP10, K_LOG, K_EXPE, K_LN, K_LOG2, K_INT, K_NOT,
	K_PI, K_E, K_EXP,                                                                       /* π, e, Exp (×10ⁿ) */
	K_2ND, K_MC, K_MR, K_MADD, K_MSUB, K_MS,
	K_COUNT
};

#define CALC_TOKS 48
#define CALC_TEXT 40

struct calc_tok {
	char kind;                      /* 'n' a number, 'o' an operator, '(' ')' */
	uint8_t op;                     /* K_ADD .. */
	double v;
	int64_t iv;
	char text[CALC_TEXT];           /* how it is shown in the expression line */
};

struct calc {
	int mode, angle, inv;           /* inv: 2nd */
	int base, bits, sign;           /* CM_PROG: 16 / 10 / 8 / 2; 8 / 16 / 32; signed */
	char dec, grp;                  /* the decimal point and the group separator ("," and ' ' in ru), ASCII; grp 0: none */
	/* the expression so far */
	struct calc_tok t[CALC_TOKS];
	int nt;
	/* the operand on screen */
	char entry[48];                 /* digits being typed (ASCII, '.' for the point, 'e' the exponent), "" none */
	double v;                       /* its value (typing: parsed) */
	int64_t iv;
	char vtext[CALC_TEXT];          /* how it goes into the expression: "30", "sin(30)"; "" = its value's own text */
	int have;                       /* an operand is there (typed, a result, a function's) */
	int done;                       /* the last key was =: the expression line shows "… =", a digit starts anew */
	int err;
	/* = again repeats the last operation */
	uint8_t last_op;
	double last_v;
	int64_t last_iv;
	/* memory */
	double mem;
	int64_t imem;
	int has_mem;
	/* the expression line as shown */
	char expr[200];
	/* the last = for the history */
	int hist;
	char hist_expr[200], hist_res[64];
	double hist_val;                /* the result as a number (the programmer's: its integer), any mode */
};

void calc_init(struct calc *c, int mode, char dec, char grp);
void calc_mode(struct calc *c, int mode);           /* the value on screen kept (to an integer / from one), the rest cleared */
void calc_base(struct calc *c, int base);
void calc_bits(struct calc *c, int bits, int sign);
void calc_key(struct calc *c, int key);
/* the result line: the value or the number being typed, grouped; err: "" (the program shows its text) */
void calc_result(const struct calc *c, char *buf, int size);
/* a value in a base (CM_PROG), grouped by 4 (HEX, BIN), 3 (OCT, DEC with grp) */
void calc_int_text(const struct calc *c, int64_t v, int base, char *buf, int size);
void calc_num_text(const struct calc *c, double v, char *buf, int size);
/* the bits of the value on screen (CM_PROG), and one toggled */
uint32_t calc_bits_value(const struct calc *c);
void calc_toggle_bit(struct calc *c, int bit);
/* history: the last = (its expression line, result and value), 0: none since the last call */
int calc_take_history(struct calc *c, char *expr, int esize, char *res, int rsize, double *val);
/* v as the number typed, in the current mode (the programmer's: its integer part, wrapped to the word) */
void calc_put(struct calc *c, double v);
/* the value on screen as a plain number (Ctrl+C: no groups, '.' as dec): its length */
int calc_copy(const struct calc *c, char *buf, int size);
/* a number pasted (Ctrl+V): 0 taken, -1 not a number */
int calc_paste(struct calc *c, const char *s);

#endif
