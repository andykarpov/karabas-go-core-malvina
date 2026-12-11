/* Malvina OS: the Calculator's core (Б1.1). See calccore.h. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "calccore.h"

#define PI 3.14159265358979323846

/* ---------------------------------------------------------------- integers of the word */
static uint64_t mask_of(const struct calc *c) { return c->bits >= 64 ? ~0ull : (1ull << c->bits) - 1; }
static int64_t wrap(const struct calc *c, int64_t x)
{
	uint64_t u = (uint64_t)x & mask_of(c);
	if (c->sign && c->bits < 64 && (u >> (c->bits - 1)) & 1) u |= ~mask_of(c);
	return (int64_t)u;
}

/* ---------------------------------------------------------------- texts */
/* src into dst[size], cut at a whole UTF-8 character */
static void cpy(char *dst, int size, const char *src)
{
	int n = (int)strlen(src);
	if (n > size - 1) {
		n = size - 1;
		while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) n--;
	}
	memcpy(dst, src, (size_t)n);
	dst[n] = 0;
}

static void group(char *out, int size, const char *digits, int every, char sep)
{
	int n = (int)strlen(digits), o = 0;
	for (int i = 0; i < n && o < size - 2; i++) {
		out[o++] = digits[i];
		if (sep && (n - 1 - i) % every == 0 && i != n - 1 && o < size - 2) out[o++] = sep;
	}
	out[o] = 0;
}

/* "-1234.5e+20" (ASCII) -> grouped, c->dec */
static void decorate(const struct calc *c, const char *s, char *buf, int size)
{
	char head[64], ip[48];
	int o = 0;
	if (*s == '-') { head[o++] = '-'; s++; }
	int k = 0;
	while (*s >= '0' && *s <= '9' && k < (int)sizeof ip - 1) ip[k++] = *s++;
	ip[k] = 0;
	group(head + o, (int)sizeof head - o, ip, 3, c->grp);
	o = (int)strlen(head);
	for (; *s && o < (int)sizeof head - 1; s++) head[o++] = *s == '.' ? c->dec : *s;
	head[o] = 0;
	snprintf(buf, (size_t)size, "%s", head);
}

void calc_num_text(const struct calc *c, double v, char *buf, int size)
{
	char s[48];
	if (v == 0) v = 0;              /* no "-0" */
	snprintf(s, sizeof s, "%.15g", v);
	decorate(c, s, buf, size);
}

void calc_int_text(const struct calc *c, int64_t v, int base, char *buf, int size)
{
	uint64_t u = (uint64_t)v & mask_of(c);
	char d[72];
	int n = 0, neg = 0;
	if (base == 10 && c->sign && v < 0) { neg = 1; u = (uint64_t)(-v); }
	do { int k = (int)(u % (unsigned)base); d[n++] = (char)(k < 10 ? '0' + k : 'A' + k - 10); u /= (unsigned)base; } while (u && n < 70);
	char r[72];
	for (int i = 0; i < n; i++) r[i] = d[n - 1 - i];
	r[n] = 0;
	char g[100];
	if (base == 16 || base == 2) group(g, sizeof g, r, 4, ' ');
	else if (base == 8) group(g, sizeof g, r, 3, ' ');
	else group(g, sizeof g, r, 3, c->grp);
	snprintf(buf, (size_t)size, "%s%s", neg ? "-" : "", g);
}

static void value_text(const struct calc *c, double v, int64_t iv, char *buf, int size)
{
	if (c->mode == CM_PROG) calc_int_text(c, iv, c->base, buf, size);
	else calc_num_text(c, v, buf, size);
}

static const char *op_name(int op)
{
	switch (op) {
	case K_ADD: return "+";
	case K_SUB: return "\xe2\x88\x92";              /* − */
	case K_MUL: return "\xc3\x97";                  /* × */
	case K_DIV: return "\xc3\xb7";                  /* ÷ */
	case K_MOD: return "mod";
	case K_POW: return "^";
	case K_ROOT: return "\xca\xb8\xe2\x88\x9a";     /* ʸ√ */
	case K_AND: return "AND";
	case K_OR: return "OR";
	case K_XOR: return "XOR";
	case K_SHL: return "<<";
	case K_SHR: return ">>";
	}
	return "?";
}

static int prec(int op)
{
	switch (op) {
	case K_OR: return 1;
	case K_XOR: return 2;
	case K_AND: return 3;
	case K_SHL: case K_SHR: return 4;
	case K_ADD: case K_SUB: return 5;
	case K_MUL: case K_DIV: case K_MOD: return 6;
	case K_POW: case K_ROOT: return 7;
	}
	return 0;
}
static int right_assoc(int op) { return op == K_POW || op == K_ROOT; }

/* ---------------------------------------------------------------- arithmetic */
static int fapply(int op, double a, double b, double *r)
{
	switch (op) {
	case K_ADD: *r = a + b; break;
	case K_SUB: *r = a - b; break;
	case K_MUL: *r = a * b; break;
	case K_DIV: if (b == 0) return -1; *r = a / b; break;
	case K_MOD: if (b == 0) return -1; *r = fmod(a, b); break;
	case K_POW:
		if (a == 0 && b < 0) return -1;
		*r = pow(a, b);
		break;
	case K_ROOT:                                    /* a ʸ√ b: the b-th root of a */
		if (b == 0) return -1;
		if (a < 0) {
			double bi = trunc(b);
			if (bi != b || fmod(bi, 2) == 0) return -1;
			*r = -pow(-a, 1 / b);
		} else *r = pow(a, 1 / b);
		break;
	default: return -1;
	}
	return isfinite(*r) ? 0 : -1;
}

static int iapply(const struct calc *c, int op, int64_t a, int64_t b, int64_t *r)
{
	uint64_t m = mask_of(c), ua = (uint64_t)a & m, ub = (uint64_t)b & m;
	switch (op) {
	case K_ADD: *r = (int64_t)(ua + ub); break;
	case K_SUB: *r = (int64_t)(ua - ub); break;
	case K_MUL: *r = (int64_t)(ua * ub); break;
	case K_DIV: case K_MOD:
		if (!ub) return -1;
		if (c->sign) {
			if (b == -1) *r = op == K_DIV ? -a : 0;         /* no trap on INT_MIN / -1: it wraps */
			else *r = op == K_DIV ? a / b : a % b;
		} else *r = (int64_t)(op == K_DIV ? ua / ub : ua % ub);
		break;
	case K_AND: *r = (int64_t)(ua & ub); break;
	case K_OR: *r = (int64_t)(ua | ub); break;
	case K_XOR: *r = (int64_t)(ua ^ ub); break;
	case K_SHL: *r = ub >= (uint64_t)c->bits ? 0 : (int64_t)(ua << ub); break;
	case K_SHR:
		if (c->sign) *r = ub >= (uint64_t)c->bits ? (a < 0 ? -1 : 0) : a >> ub;
		else *r = ub >= (uint64_t)c->bits ? 0 : (int64_t)(ua >> ub);
		break;
	default: return -1;
	}
	*r = wrap(c, *r);
	return 0;
}

/* the shunting yard over t[0..n): final - everything reduced (open brackets closed); else as far as precedence
 * allows. The top value -> *v / *iv; -1: an error */
static int run(const struct calc *c, int n, int final, double *v, int64_t *iv)
{
	double vs[CALC_TOKS + 1];
	int64_t is[CALC_TOKS + 1];
	uint8_t os[CALC_TOKS + 1];
	int nv = 0, no = 0;
	int ip = c->mode == CM_PROG;
#define REDUCE() do { \
		if (nv < 2) return -1; \
		int op_ = os[--no]; \
		if (ip) { int64_t r_; if (iapply(c, op_, is[nv - 2], is[nv - 1], &r_)) return -1; is[nv - 2] = r_; } \
		else { double r_; if (fapply(op_, vs[nv - 2], vs[nv - 1], &r_)) return -1; vs[nv - 2] = r_; } \
		nv--; \
	} while (0)
	for (int i = 0; i < n; i++) {
		const struct calc_tok *t = &c->t[i];
		if (t->kind == 'n') { vs[nv] = t->v; is[nv] = t->iv; nv++; }
		else if (t->kind == '(') os[no++] = 0;
		else if (t->kind == ')') {
			while (no && os[no - 1]) REDUCE();
			if (no) no--;
		} else {
			while (no && os[no - 1] && (prec(os[no - 1]) > prec(t->op) || (prec(os[no - 1]) == prec(t->op) && !right_assoc(t->op))))
				REDUCE();
			os[no++] = t->op;
		}
	}
	if (final) {
		while (no) { if (os[no - 1]) REDUCE(); else no--; }
	}
#undef REDUCE
	if (!nv) return -1;
	*v = vs[nv - 1];
	*iv = is[nv - 1];
	return 0;
}

/* ---------------------------------------------------------------- the state */
static int typing(const struct calc *c) { return c->entry[0] != 0; }
static struct calc_tok *last(struct calc *c) { return c->nt ? &c->t[c->nt - 1] : 0; }
static int depth(const struct calc *c)
{
	int d = 0;
	for (int i = 0; i < c->nt; i++) d += c->t[i].kind == '(' ? 1 : c->t[i].kind == ')' ? -1 : 0;
	return d;
}

static void operand_text(const struct calc *c, char *buf, int size)
{
	if (c->vtext[0]) snprintf(buf, (size_t)size, "%s", c->vtext);
	else value_text(c, c->v, c->iv, buf, size);
}

static void make_expr(struct calc *c)
{
	int o = 0;
	c->expr[0] = 0;
	for (int i = 0; i < c->nt; i++) {
		const struct calc_tok *t = &c->t[i];
		const char *s = t->kind == 'o' ? op_name(t->op) : t->text;
		int sp = o && c->expr[o - 1] != '(' && t->kind != ')';
		o += snprintf(c->expr + o, sizeof c->expr - (size_t)o, "%s%s", sp ? " " : "", s);
		if (o >= (int)sizeof c->expr) o = (int)sizeof c->expr - 1;
	}
	if (c->have && c->vtext[0] && !c->done) {
		int sp = o && c->expr[o - 1] != '(';
		o += snprintf(c->expr + o, sizeof c->expr - (size_t)o, "%s%s", sp ? " " : "", c->vtext);
		if (o >= (int)sizeof c->expr) o = (int)sizeof c->expr - 1;
	}
	if (c->done) snprintf(c->expr + o, sizeof c->expr - (size_t)o, " =");
}

static void clear_operand(struct calc *c)
{
	c->entry[0] = 0;
	c->vtext[0] = 0;
	c->have = 0;
}

static void clear_all(struct calc *c)
{
	c->nt = 0;
	clear_operand(c);
	c->v = 0;
	c->iv = 0;
	c->done = 0;
	c->err = 0;
	c->last_op = 0;
}

void calc_init(struct calc *c, int mode, char dec, char grp)
{
	memset(c, 0, sizeof *c);
	c->mode = mode;
	c->dec = dec ? dec : '.';
	c->grp = grp;
	c->base = 10;
	c->bits = 32;
	c->sign = 1;
	make_expr(c);
}

void calc_mode(struct calc *c, int mode)
{
	if (mode == c->mode) return;
	double v = c->err ? 0 : c->v;
	int64_t iv = c->err ? 0 : c->iv;
	int was = c->mode;
	clear_all(c);
	c->mode = mode;
	if (mode == CM_PROG && was != CM_PROG) {
		double t = trunc(v);
		c->iv = wrap(c, fabs(t) < 9.2e18 ? (int64_t)t : 0);
		c->v = 0;
	} else if (mode != CM_PROG && was == CM_PROG) c->v = (double)iv;
	else c->v = v;
	c->have = c->v != 0 || c->iv != 0;
	make_expr(c);
}

void calc_base(struct calc *c, int base)
{
	c->base = base;
	c->entry[0] = 0;               /* the number stays, shown in the new base */
	make_expr(c);
}

void calc_bits(struct calc *c, int bits, int sign)
{
	c->bits = bits;
	c->sign = sign;
	c->iv = wrap(c, c->iv);
	for (int i = 0; i < c->nt; i++) c->t[i].iv = wrap(c, c->t[i].iv);
	c->entry[0] = 0;
	make_expr(c);
}

static void parse_entry(struct calc *c)
{
	if (c->mode == CM_PROG) return;
	char s[48];
	snprintf(s, sizeof s, "%s", c->entry);
	size_t n = strlen(s);
	if (n && (s[n - 1] == 'e' || s[n - 1] == '-')) s[n - (s[n - 1] == '-' && n > 1 && s[n - 2] == 'e' ? 2 : 1)] = 0;
	c->v = strtod(s, 0);
	if (!isfinite(c->v)) c->err = 1;
}

static void start_operand(struct calc *c)
{
	if (c->done) { c->nt = 0; c->done = 0; }
	if (c->err) clear_all(c);
}

static void push_tok(struct calc *c, char kind, int op, double v, int64_t iv, const char *text)
{
	if (c->nt >= CALC_TOKS) return;
	struct calc_tok *t = &c->t[c->nt++];
	t->kind = kind;
	t->op = (uint8_t)op;
	t->v = v;
	t->iv = iv;
	snprintf(t->text, sizeof t->text, "%s", text ? text : "");
}

static void push_operand(struct calc *c)
{
	char s[CALC_TEXT];
	operand_text(c, s, sizeof s);
	push_tok(c, 'n', 0, c->v, c->iv, s);
	clear_operand(c);
}

/* the shown value after an operator or a bracket: as far as the expression reduces */
static void show_partial(struct calc *c)
{
	double v;
	int64_t iv;
	if (run(c, c->nt, 0, &v, &iv) == 0) { c->v = v; c->iv = iv; }
}

static void digit(struct calc *c, int d)
{
	if (c->mode == CM_PROG ? d >= c->base : d > 9) return;
	struct calc_tok *t = last(c);
	if (!c->done && !c->err && t && t->kind == ')' && !c->have) return;     /* an operator first */
	start_operand(c);
	if (!typing(c)) { clear_operand(c); c->v = 0; c->iv = 0; }
	if (c->mode == CM_PROG) {
		uint64_t u = (uint64_t)c->iv & mask_of(c);
		uint64_t nu = u * (uint64_t)c->base + (uint64_t)d;
		if (typing(c) && (nu > mask_of(c) || nu / (uint64_t)c->base != u)) return;
		c->iv = wrap(c, (int64_t)nu);
		size_t n = strlen(c->entry);
		if (n < sizeof c->entry - 1) { c->entry[n] = (char)(d < 10 ? '0' + d : 'A' + d - 10); c->entry[n + 1] = 0; }
	} else {
		size_t n = strlen(c->entry);
		int digits = 0;
		const char *e = strchr(c->entry, 'e');
		for (const char *p = c->entry; *p && (!e || p < e); p++) digits += *p >= '0' && *p <= '9';
		if (e) { if (strlen(e) >= 4) return; }                  /* e-308 .. e+308: 3 digits */
		else if (digits >= 15) return;
		if (!strcmp(c->entry, "0")) n = 0;
		else if (!strcmp(c->entry, "-0")) n = 1;
		if (n >= sizeof c->entry - 1) return;
		c->entry[n] = (char)('0' + d);
		c->entry[n + 1] = 0;
		parse_entry(c);
	}
	c->have = 1;
	c->vtext[0] = 0;
}

static void point(struct calc *c)
{
	if (c->mode == CM_PROG) return;
	struct calc_tok *t = last(c);
	if (!c->done && !c->err && t && t->kind == ')' && !c->have) return;
	start_operand(c);
	if (!typing(c)) { clear_operand(c); snprintf(c->entry, sizeof c->entry, "0"); c->v = 0; }
	if (strchr(c->entry, '.') || strchr(c->entry, 'e')) return;
	strcat(c->entry, ".");
	c->have = 1;
}

static void exp_key(struct calc *c)
{
	if (c->mode == CM_PROG || c->err) return;
	if (!typing(c)) {
		if (c->done || !c->have) return;
		char s[48];
		snprintf(s, sizeof s, "%.15g", c->v);
		if (strchr(s, 'e')) return;
		start_operand(c);
		snprintf(c->entry, sizeof c->entry, "%s", s);
	}
	if (strchr(c->entry, 'e')) return;
	strcat(c->entry, "e");
	c->have = 1;
}

static void back(struct calc *c)
{
	if (c->err) { clear_all(c); return; }
	if (c->done) { c->nt = 0; c->done = 0; return; }      /* the expression line cleared, the result stays */
	if (!typing(c)) return;
	size_t n = strlen(c->entry);
	if (c->mode == CM_PROG) {
		uint64_t u = (uint64_t)c->iv & mask_of(c);
		c->iv = wrap(c, (int64_t)(u / (uint64_t)c->base));
		c->entry[n - 1] = 0;
		if (!c->entry[0]) snprintf(c->entry, sizeof c->entry, "0");
		return;
	}
	c->entry[--n] = 0;
	if (n && c->entry[n - 1] == '-' && n >= 2 && c->entry[n - 2] == 'e') c->entry[--n] = 0;
	if (!n || !strcmp(c->entry, "-")) snprintf(c->entry, sizeof c->entry, "0");
	parse_entry(c);
}

static void sign(struct calc *c)
{
	if (c->err) return;
	if (typing(c)) {
		char *e = strchr(c->entry, 'e');
		if (c->mode == CM_PROG) { c->iv = wrap(c, -c->iv); return; }
		if (e) {
			if (e[1] == '-') memmove(e + 1, e + 2, strlen(e + 2) + 1);
			else if (strlen(c->entry) < sizeof c->entry - 1) { memmove(e + 2, e + 1, strlen(e + 1) + 1); e[1] = '-'; }
		} else if (c->entry[0] == '-') memmove(c->entry, c->entry + 1, strlen(c->entry));
		else if (strlen(c->entry) < sizeof c->entry - 1) { memmove(c->entry + 1, c->entry, strlen(c->entry) + 1); c->entry[0] = '-'; }
		parse_entry(c);
		return;
	}
	if (c->done) { c->nt = 0; c->done = 0; }
	char s[CALC_TEXT];
	operand_text(c, s, sizeof s);
	if (c->mode == CM_PROG) c->iv = wrap(c, -c->iv);
	else c->v = -c->v;
	if (c->have && c->vtext[0]) {
		char n[CALC_TEXT + 8];
		snprintf(n, sizeof n, "neg(%s)", s);
		cpy(c->vtext, sizeof c->vtext, n);
	} else c->vtext[0] = 0;
	c->have = 1;
}

static void binary(struct calc *c, int op)
{
	if (c->err) return;
	int ip = c->mode == CM_PROG;
	int bitop = op == K_AND || op == K_OR || op == K_XOR || op == K_SHL || op == K_SHR;
	if (ip ? op == K_POW || op == K_ROOT : bitop) return;
	if (c->done) { c->nt = 0; c->done = 0; c->have = 1; c->vtext[0] = 0; }
	if (c->nt >= CALC_TOKS - 2) return;
	struct calc_tok *t = last(c);
	if (c->have) push_operand(c);
	else if (t && t->kind == 'o') { t->op = (uint8_t)op; make_expr(c); return; }
	else if (t && t->kind == '(') return;
	else if (!t || t->kind != ')') push_operand(c);         /* nothing yet: the value on screen (0) */
	push_tok(c, 'o', op, 0, 0, 0);
	show_partial(c);
}

static void lparen(struct calc *c)
{
	if (c->err) return;
	if (c->done) { c->nt = 0; c->done = 0; clear_operand(c); }
	struct calc_tok *t = last(c);
	if (c->have && (!t || t->kind == 'o' || t->kind == '(')) {
		if (typing(c) || c->vtext[0]) return;          /* "5 (": an operator first */
		clear_operand(c);                               /* the value shown was not typed: "(" begins anew */
	}
	if (t && (t->kind == 'n' || t->kind == ')')) return;
	if (c->nt >= CALC_TOKS - 4 || depth(c) >= 16) return;
	push_tok(c, '(', 0, 0, 0, "(");
	c->v = 0;
	c->iv = 0;
}

static void rparen(struct calc *c)
{
	if (c->err || c->done || depth(c) <= 0) return;
	struct calc_tok *t = last(c);
	if (c->have) push_operand(c);
	else if (t && t->kind == 'o') push_operand(c);          /* "(2 + )": the value shown */
	else if (t && t->kind == '(') return;
	push_tok(c, ')', 0, 0, 0, ")");
	show_partial(c);
}

/* the bracket group at the end as one operand (a function after ")") */
static void collapse(struct calc *c)
{
	int d = 0, j = c->nt - 1;
	for (; j >= 0; j--) {
		if (c->t[j].kind == ')') d++;
		else if (c->t[j].kind == '(' && --d == 0) break;
	}
	if (j < 0) return;
	char txt[CALC_TEXT];
	int o = 0;
	txt[0] = 0;
	for (int i = j; i < c->nt && o < (int)sizeof txt - 1; i++) {
		const struct calc_tok *t = &c->t[i];
		const char *s = t->kind == 'o' ? op_name(t->op) : t->text;
		int sp = o && txt[o - 1] != '(' && t->kind != ')';
		o += snprintf(txt + o, sizeof txt - (size_t)o, "%s%s", sp ? " " : "", s);
	}
	if (o >= (int)sizeof txt) o = (int)sizeof txt - 1;
	double v;
	int64_t iv;
	struct calc sub = *c;
	sub.nt = c->nt - j;
	memmove(sub.t, c->t + j, sizeof(struct calc_tok) * (size_t)sub.nt);
	if (run(&sub, sub.nt, 1, &v, &iv)) { c->err = 1; return; }
	c->nt = j;
	c->v = v;
	c->iv = iv;
	snprintf(c->vtext, sizeof c->vtext, "%s", txt);
	c->have = 1;
	c->entry[0] = 0;
}

static double to_rad(const struct calc *c, double x)
{
	return c->angle == ANG_DEG ? x * PI / 180 : c->angle == ANG_GRAD ? x * PI / 200 : x;
}
static double from_rad(const struct calc *c, double x)
{
	return c->angle == ANG_DEG ? x * 180 / PI : c->angle == ANG_GRAD ? x * 200 / PI : x;
}

/* sin / cos / tan with the right angles exact in degrees and grads */
static int trig(const struct calc *c, int k, double x, double *r)
{
	if (c->angle != ANG_RAD) {
		double full = c->angle == ANG_DEG ? 360 : 400;
		double a = fmod(x, full);
		if (a < 0) a += full;
		double q = a / (full / 4);
		if (q == trunc(q)) {
			static const double s[4] = { 0, 1, 0, -1 }, co[4] = { 1, 0, -1, 0 };
			int i = (int)q & 3;
			if (k == K_SIN) *r = s[i];
			else if (k == K_COS) *r = co[i];
			else { if (co[i] == 0) return -1; *r = 0; }
			return 0;
		}
	}
	double rad = to_rad(c, x);
	*r = k == K_SIN ? sin(rad) : k == K_COS ? cos(rad) : tan(rad);
	return 0;
}

static void unary(struct calc *c, int k)
{
	if (c->err) return;
	int ip = c->mode == CM_PROG;
	if (ip ? k != K_NOT : k == K_NOT) return;
	if (c->inv && !ip) {
		switch (k) {
		case K_SQR: k = K_SQRT; break;
		case K_CUBE: k = K_CBRT; break;
		case K_LN: k = K_EXPE; break;
		case K_LOG: k = K_EXP10; break;
		}
	}
	struct calc_tok *t = last(c);
	if (c->done) { c->nt = 0; c->done = 0; c->have = 1; c->vtext[0] = 0; }
	else if (!c->have) {
		if (t && t->kind == ')') collapse(c);
		else { c->have = 1; c->vtext[0] = 0; }          /* the value on screen */
		if (c->err) return;
	}
	char s[CALC_TEXT], n[CALC_TEXT + 16];
	operand_text(c, s, sizeof s);
	double x = c->v, r = 0;
	const char *f = 0;
	int bad = 0, inv = c->inv;
	if (ip) {
		c->iv = wrap(c, ~c->iv);
		f = "NOT";
	} else switch (k) {
	case K_PCT: {
		struct calc_tok *o = last(c);
		if (o && o->kind == 'o' && (o->op == K_ADD || o->op == K_SUB) && c->nt >= 2 && c->t[c->nt - 2].kind == 'n')
			r = c->t[c->nt - 2].v * x / 100;
		else r = x / 100;
		f = "";
		break;
	}
	case K_INV: if (x == 0) bad = 1; else r = 1 / x; f = "1/"; break;
	case K_SQR: r = x * x; f = "sqr"; break;
	case K_CUBE: r = x * x * x; f = "cube"; break;
	case K_SQRT: if (x < 0) bad = 1; else r = sqrt(x); f = "\xe2\x88\x9a"; break;
	case K_CBRT: r = cbrt(x); f = "cbrt"; break;
	case K_SIN: case K_COS: case K_TAN:
		if (inv) {
			if (k != K_TAN && (x < -1 || x > 1)) bad = 1;
			else r = from_rad(c, k == K_SIN ? asin(x) : k == K_COS ? acos(x) : atan(x));
			f = k == K_SIN ? "asin" : k == K_COS ? "acos" : "atan";
		} else {
			bad = trig(c, k, x, &r);
			f = k == K_SIN ? "sin" : k == K_COS ? "cos" : "tan";
		}
		break;
	case K_FACT:
		if (x < 0 || x != trunc(x) || x > 170) bad = 1;
		else { r = 1; for (int i = 2; i <= (int)x; i++) r *= i; }
		f = "fact";
		break;
	case K_ABS: r = fabs(x); f = "abs"; break;
	case K_EXP10: r = pow(10, x); f = "10^"; break;
	case K_LOG: if (x <= 0) bad = 1; else r = log10(x); f = "log"; break;
	case K_EXPE: r = exp(x); f = "e^"; break;
	case K_LN: if (x <= 0) bad = 1; else r = log(x); f = "ln"; break;
	case K_LOG2: if (x <= 0) bad = 1; else r = log2(x); f = "log\xe2\x82\x82"; break;
	case K_INT: r = trunc(x); f = "int"; break;
	default: return;
	}
	if (!ip) {
		if (bad || !isfinite(r)) { c->err = 1; c->entry[0] = 0; make_expr(c); return; }
		c->v = r;
	}
	if (k == K_PCT) value_text(c, c->v, c->iv, n, sizeof n);
	else snprintf(n, sizeof n, "%s(%s)", f, s);
	cpy(c->vtext, sizeof c->vtext, n);
	c->entry[0] = 0;
	c->have = 1;
}

static void constant(struct calc *c, double v, const char *name)
{
	if (c->mode == CM_PROG) return;
	struct calc_tok *t = last(c);
	if (!c->done && !c->err && t && t->kind == ')' && !c->have) return;
	start_operand(c);
	clear_operand(c);
	c->v = v;
	c->have = 1;
	if (name) snprintf(c->vtext, sizeof c->vtext, "%s", name);
}

static void equals(struct calc *c)
{
	if (c->err) return;
	double v;
	int64_t iv;
	if (c->done) {
		if (!c->last_op) return;
		char a[CALC_TEXT], b[CALC_TEXT];
		value_text(c, c->v, c->iv, a, sizeof a);
		value_text(c, c->last_v, c->last_iv, b, sizeof b);
		c->nt = 0;
		push_tok(c, 'n', 0, c->v, c->iv, a);
		push_tok(c, 'o', c->last_op, 0, 0, 0);
		push_tok(c, 'n', 0, c->last_v, c->last_iv, b);
	} else {
		struct calc_tok *t = last(c);
		if (c->have || !t || t->kind == 'o' || t->kind == '(') push_operand(c);
		while (depth(c) > 0 && c->nt < CALC_TOKS) push_tok(c, ')', 0, 0, 0, ")");
		c->last_op = 0;
		if (c->nt >= 3 && c->t[c->nt - 1].kind == 'n' && c->t[c->nt - 2].kind == 'o') {
			c->last_op = c->t[c->nt - 2].op;
			c->last_v = c->t[c->nt - 1].v;
			c->last_iv = c->t[c->nt - 1].iv;
		}
	}
	clear_operand(c);
	c->done = 1;
	if (run(c, c->nt, 1, &v, &iv)) { c->err = 1; make_expr(c); return; }
	c->v = v;
	c->iv = iv;
	c->have = 1;
	make_expr(c);
	snprintf(c->hist_expr, sizeof c->hist_expr, "%s", c->expr);
	calc_result(c, c->hist_res, sizeof c->hist_res);
	c->hist_val = c->mode == CM_PROG ? (double)c->iv : c->v;
	c->hist = 1;
}

static void memory(struct calc *c, int k)
{
	if (c->err) return;
	int ip = c->mode == CM_PROG;
	switch (k) {
	case K_MC: c->mem = 0; c->imem = 0; c->has_mem = 0; break;
	case K_MR:
		if (!c->has_mem) break;
		if (ip) { struct calc_tok *t = last(c); if (!c->done && t && t->kind == ')' && !c->have) break;
			start_operand(c); clear_operand(c); c->iv = c->imem; c->have = 1; }
		else constant(c, c->mem, 0);
		break;
	case K_MADD: case K_MSUB: case K_MS:
		if (ip) {
			int64_t r = c->iv;
			if (k != K_MS) iapply(c, k == K_MADD ? K_ADD : K_SUB, c->imem, c->iv, &r);
			c->imem = r;
		} else {
			double r = k == K_MS ? c->v : k == K_MADD ? c->mem + c->v : c->mem - c->v;
			if (!isfinite(r)) { c->err = 1; break; }
			c->mem = r;
		}
		c->has_mem = 1;
		c->entry[0] = 0;               /* the number typed is taken: a digit begins a new one */
		c->have = 1;
		break;
	}
}

void calc_key(struct calc *c, int key)
{
	if (key >= 0 && key < 16) { if (c->err) clear_all(c); digit(c, key); }
	else switch (key) {
	case K_POINT: if (c->err) clear_all(c); point(c); break;
	case K_EXP: exp_key(c); break;
	case K_SIGN: sign(c); break;
	case K_BACK: back(c); break;
	case K_CE:
		if (c->err) { clear_all(c); break; }
		if (c->done) { c->nt = 0; c->done = 0; }
		clear_operand(c);
		c->v = 0;
		c->iv = 0;
		break;
	case K_C: clear_all(c); break;
	case K_EQ: equals(c); break;
	case K_LP: lparen(c); break;
	case K_RP: rparen(c); break;
	case K_ADD: case K_SUB: case K_MUL: case K_DIV: case K_MOD: case K_POW: case K_ROOT:
	case K_AND: case K_OR: case K_XOR: case K_SHL: case K_SHR:
		binary(c, key == K_POW && c->inv ? K_ROOT : key);
		break;
	case K_PI: constant(c, PI, "\xcf\x80"); break;
	case K_E: constant(c, 2.71828182845904523536, "e"); break;
	case K_2ND: c->inv ^= 1; break;
	case K_MC: case K_MR: case K_MADD: case K_MSUB: case K_MS: memory(c, key); break;
	default:
		if (key >= K_PCT && key <= K_NOT) unary(c, key);
		break;
	}
	make_expr(c);
}

void calc_result(const struct calc *c, char *buf, int size)
{
	if (c->err) { buf[0] = 0; return; }
	if (c->mode != CM_PROG && typing(c)) { decorate(c, c->entry, buf, size); return; }
	value_text(c, c->v, c->iv, buf, size);
}

uint32_t calc_bits_value(const struct calc *c) { return (uint32_t)((uint64_t)c->iv & mask_of(c)); }

void calc_toggle_bit(struct calc *c, int bit)
{
	if (c->mode != CM_PROG || bit < 0 || bit >= c->bits || c->err) return;
	struct calc_tok *t = last(c);
	if (!c->done && t && t->kind == ')' && !c->have) return;
	if (c->done) { c->nt = 0; c->done = 0; }
	c->iv = wrap(c, c->iv ^ (int64_t)(1ull << bit));
	c->vtext[0] = 0;
	c->have = 1;
	c->entry[0] = 0;
	make_expr(c);
}

int calc_take_history(struct calc *c, char *expr, int esize, char *res, int rsize, double *val)
{
	if (!c->hist) return 0;
	c->hist = 0;
	*val = c->hist_val;
	snprintf(expr, (size_t)esize, "%s", c->hist_expr);
	snprintf(res, (size_t)rsize, "%s", c->hist_res);
	return 1;
}

int calc_copy(const struct calc *c, char *buf, int size)
{
	if (c->err) { buf[0] = 0; return 0; }
	if (c->mode == CM_PROG) {
		char s[100];
		calc_int_text(c, c->iv, c->base, s, sizeof s);
		int o = 0;
		for (const char *p = s; *p && o < size - 1; p++) if (*p != ' ' && *p != c->grp) buf[o++] = *p;
		buf[o] = 0;
		return o;
	}
	double v = c->v;
	if (v == 0) v = 0;
	return snprintf(buf, (size_t)size, "%.15g", v);
}

int calc_paste(struct calc *c, const char *s)
{
	char t[64];
	int o = 0;
	for (; *s && o < (int)sizeof t - 1; s++) {
		if (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r' || (c->grp && *s == c->grp && *s != c->dec)) continue;
		if ((unsigned char)*s == 0xC2 && (unsigned char)s[1] == 0xA0) { s++; continue; }   /* no-break space */
		t[o++] = *s == c->dec ? '.' : *s;
	}
	t[o] = 0;
	if (!o) return -1;
	char *end;
	if (c->mode == CM_PROG) {
		const char *p = t;
		int neg = 0;
		if (*p == '-') { neg = 1; p++; }
		int base = c->base;
		if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { p += 2; base = 16; }
		if (!*p) return -1;
		unsigned long long u = strtoull(p, &end, base);
		if (*end) return -1;
		start_operand(c);
		clear_operand(c);
		c->iv = wrap(c, neg ? -(int64_t)u : (int64_t)u);
	} else {
		double v = strtod(t, &end);
		if (*end || !isfinite(v)) return -1;
		start_operand(c);
		clear_operand(c);
		c->v = v;
	}
	c->have = 1;
	make_expr(c);
	return 0;
}

void calc_put(struct calc *c, double v)
{
	if (!isfinite(v)) return;
	start_operand(c);
	clear_operand(c);
	if (c->mode == CM_PROG) {
		double t = trunc(v);
		c->iv = wrap(c, t >= 9.2e18 ? INT64_MAX : t <= -9.2e18 ? INT64_MIN : (int64_t)t);
	} else c->v = v;
	c->have = 1;
	make_expr(c);
}
