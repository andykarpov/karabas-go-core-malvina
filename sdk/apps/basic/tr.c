/* Malvina OS BASIC: the translation of a program into Lua (docs/BASIC.md). No OS calls (tested on the PC).
 *
 * Two passes over the tokens. The first finds the SUBs and FUNCTIONs (their parameters), the names of the main
 * program (shared: every name it mentions) and each subprogram's own names (the rest of its names, its LOCAL ones,
 * its FOR counters). The second writes Lua:
 *   local R = ...                         the runtime (rt.c), the chunk's argument
 *   local b_len, r_pr = R["len"], R.pr    the builtins the program uses
 *   local v_x, v_s_S = 0, ""              the names of the main program (more than LOCALS_MAX: fields of G)
 *   local f_plural, f_bars                the subprograms (callable before their text)
 *   f_plural = function(v_n) local v_m = 0 ... end
 *   ... the main program
 * Each Lua line remembers its BASIC line (tr_out.lines): the runtime turns Lua's errors into BASIC ones. */
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "basic.h"
#include "mvscript.h"                  /* the numbers of windows' flags and events */

#define LOCALS_MAX 150                  /* the main program's names as Lua locals up to this (Lua: 200 a function) */
#define SUB_LOCALS_MAX 180
#define DEPTH_MAX 48                    /* nested blocks; expressions: EXPR_MAX */
#define EXPR_MAX 40
#define ARGS_MAX 32

/* --- builtins (docs/BASIC.md 5-7): kind, arguments, the kind of the result */
enum { BF, BS, BC, BL };                /* a function (parentheses, or none with 0 arguments), a statement, a constant,
                                         * a literal (its val written in the Lua: windows' flags and events, О10.3) */
enum { K_ANY, K_NUM, K_STR, K_BOOL };
struct bi {
	const char *name, *key;         /* the BASIC name (lower case), its key in R (NULL: the name) */
	uint8_t kind, min, max, res;
	int32_t val;                    /* BL: its value; a function's / statement's: the literal it is without "(" (RIGHT
	                                 * a flag, RIGHT(s, n) the function; MENU the event, MENU w, ... the statement) */
};
#define VA 255
static const struct bi BI[] = {         /* sorted by name (strcmp): bi_find is a binary search */
	{ "abs", 0, BF, 1, 1, K_NUM, 0 }, { "addrow", 0, BS, 2, VA, 0, 0 }, { "appendfile", 0, BS, 2, 2, 0, 0 },
	{ "argc", 0, BF, 0, 0, K_NUM, 0 }, { "argv$", 0, BF, 1, 1, K_STR, 0 }, { "asc", 0, BF, 1, 1, K_NUM, 0 },
	{ "ask", 0, BF, 3, 5, K_NUM, 0 }, { "atn", 0, BF, 1, 1, K_NUM, 0 }, { "atn2", 0, BF, 2, 2, K_NUM, 0 },
	{ "band", 0, BF, 2, VA, K_NUM, 0 }, { "beep", 0, BS, 2, 2, 0, 0 }, { "bin$", 0, BF, 1, 2, K_STR, 0 }, { "bnot", 0, BF, 1, 1, K_NUM, 0 },
	{ "bor", 0, BF, 2, VA, K_NUM, 0 }, { "bottom", 0, BL, 0, 0, K_NUM, MS_BOTTOM }, { "box", 0, BS, 5, 7, 0, 0 }, { "button", 0, BF, 5, 7, K_ANY, 0 },
	{ "bxor", 0, BF, 2, VA, K_NUM, 0 }, { "cancel", 0, BL, 0, 0, K_NUM, MS_CANCEL },
	{ "canvas", 0, BF, 5, 6, K_ANY, 0 }, { "changed", 0, BL, 0, 0, K_NUM, MS_CHANGED }, { "chdir", 0, BS, 1, 1, 0, 0 },
	{ "check", 0, BF, 5, 7, K_ANY, 0 }, { "chr", "chr$", BF, 1, 1, K_STR, 0 }, { "chr$", 0, BF, 1, 1, K_STR, 0 }, { "circle", 0, BS, 4, 6, 0, 0 },
	{ "clear", 0, BS, 1, 1, 0, 0 }, { "closed", 0, BL, 0, 0, K_NUM, MS_CLOSED }, { "cls", 0, BS, 0, 2, 0, 0 },
	{ "color", 0, BS, 1, 2, 0, 0 }, { "column", 0, BS, 2, 4, 0, 0 }, { "context", 0, BL, 0, 0, K_NUM, MS_CONTEXT },
	{ "copy", 0, BF, 1, 1, K_ANY, 0 }, { "cos", 0, BF, 1, 1, K_NUM, 0 }, { "curdir", "curdir$", BF, 0, 0, K_STR, 0 },
	{ "curdir$", 0, BF, 0, 0, K_STR, 0 }, { "date$", 0, BF, 0, 0, K_STR, 0 },
	{ "default", 0, BL, 0, 0, K_NUM, MS_DEFAULT }, { "dir", 0, BF, 0, 1, K_ANY, 0 }, { "dragged", 0, BL, 0, 0, K_NUM, MS_DRAGGED }, { "drop", 0, BF, 6, 7, K_ANY, 0 },
	{ "edited", 0, BL, 0, 0, K_NUM, MS_EDITED }, { "entered", 0, BL, 0, 0, K_NUM, MS_ENTERED },
	{ "env", "env$", BF, 1, 1, K_STR, 0 }, { "env$", 0, BF, 1, 1, K_STR, 0 }, { "eof", 0, BF, 1, 1, K_BOOL, 0 },
	{ "erl", 0, BF, 0, 0, K_NUM, 0 }, { "err", 0, BF, 0, 0, K_NUM, 0 }, { "exists", 0, BF, 1, 1, K_BOOL, 0 },
	{ "exp", 0, BF, 1, 1, K_NUM, 0 }, { "field", 0, BF, 5, 8, K_ANY, 0 }, { "filelen", 0, BF, 1, 1, K_NUM, 0 },
	{ "fix", 0, BF, 1, 1, K_NUM, 0 }, { "fixed", 0, BL, 0, 0, K_NUM, MS_FIXED }, { "focus", 0, BS, 1, 1, 0, 0 },
	{ "freefile", 0, BF, 0, 0, K_NUM, 0 }, { "haskey", 0, BF, 2, 2, K_BOOL, 0 }, { "height", 0, BF, 0, 0, K_NUM, 0 },
	{ "hex$", 0, BF, 1, 2, K_STR, 0 }, { "hidden", 0, BL, 0, 0, K_NUM, MS_HIDDEN }, { "hsv", 0, BF, 3, 3, K_NUM, 0 }, { "iif", 0, BF, 3, 3, K_ANY, 0 }, { "image", 0, BS, 4, 4, 0, 0 },
	{ "inkey$", 0, BF, 0, 0, K_STR, 0 }, { "instr", 0, BF, 2, 3, K_NUM, 0 }, { "int", 0, BF, 1, 1, K_NUM, 0 },
	{ "isdir", 0, BF, 1, 1, K_BOOL, 0 }, { "join", "join$", BF, 1, 2, K_STR, 0 }, { "join$", 0, BF, 1, 2, K_STR, 0 },
	{ "key", 0, BL, 0, 0, K_NUM, MS_KEY }, { "keys", 0, BF, 1, 1, K_ANY, 0 }, { "kill", 0, BS, 1, 1, 0, 0 },
	{ "label", 0, BF, 5, 7, K_ANY, 0 }, { "lbound", 0, BF, 1, 2, K_NUM, 0 }, { "lcase", "lcase$", BF, 1, 1, K_STR, 0 },
	{ "lcase$", 0, BF, 1, 1, K_STR, 0 }, { "left", "left$", BF, 2, 2, K_STR, 0 }, { "left$", 0, BF, 2, 2, K_STR, 0 },
	{ "len", 0, BF, 1, 1, K_NUM, 0 }, { "line", 0, BS, 5, 6, 0, 0 }, { "list", 0, BF, 5, 7, K_ANY, 0 }, { "locate", 0, BS, 2, 2, 0, 0 },
	{ "log", 0, BF, 1, 1, K_NUM, 0 }, { "log10", 0, BF, 1, 1, K_NUM, 0 }, { "ltrim", "ltrim$", BF, 1, 1, K_STR, 0 },
	{ "ltrim$", 0, BF, 1, 1, K_STR, 0 }, { "map", 0, BF, 0, 1, K_ANY, 0 }, { "max", 0, BF, 1, VA, K_NUM, 0 },
	{ "menu", 0, BS, 3, VA, 0, MS_MENU }, { "mid", "mid$", BF, 2, 3, K_STR, 0 }, { "mid$", 0, BF, 2, 3, K_STR, 0 },
	{ "min", 0, BF, 1, VA, K_NUM, 0 }, { "mkdir", 0, BS, 1, 1, 0, 0 }, { "msgbox", 0, BS, 2, 2, 0, 0 },
	{ "multi", 0, BL, 0, 0, K_NUM, MS_MULTI }, { "number", 0, BF, 8, 9, K_ANY, 0 }, { "oct$", 0, BF, 1, 2, K_STR, 0 },
	{ "off", 0, BL, 0, 0, K_NUM, MS_OFF }, { "openfile", "openfile$", BF, 0, 2, K_STR, 0 },
	{ "openfile$", 0, BF, 0, 2, K_STR, 0 }, { "pad", "pad$", BF, 2, 2, K_STR, 0 }, { "pad$", 0, BF, 2, 2, K_STR, 0 },
	{ "page", 0, BS, 1, 2, 0, 0 }, { "pi", 0, BC, 0, 0, K_NUM, 0 }, { "play", 0, BS, 1, 1, 0, 0 }, { "pressed", 0, BL, 0, 0, K_NUM, MS_PRESSED },
	{ "progress", 0, BF, 6, 7, K_ANY, 0 }, { "pset", 0, BS, 3, 4, 0, 0 }, { "radio", 0, BF, 5, 7, K_ANY, 0 }, { "randomize", 0, BS, 0, 1, 0, 0 },
	{ "readfile$", 0, BF, 1, 1, K_STR, 0 }, { "released", 0, BL, 0, 0, K_NUM, MS_RELEASED }, { "remove", 0, BS, 2, 2, 0, 0 },
	{ "replace", "replace$", BF, 3, 3, K_STR, 0 }, { "replace$", 0, BF, 3, 3, K_STR, 0 },
	{ "resize", 0, BL, 0, 0, K_NUM, MS_RESIZE }, { "resized", 0, BL, 0, 0, K_NUM, MS_RESIZED }, { "rgb", 0, BF, 3, 3, K_NUM, 0 },
	{ "right", "right$", BF, 2, 2, K_STR, MS_RIGHT }, { "right$", 0, BF, 2, 2, K_STR, 0 },
	{ "rmdir", 0, BS, 1, 1, 0, 0 }, { "rnd", 0, BF, 0, 1, K_NUM, 0 }, { "round", 0, BF, 1, 2, K_NUM, 0 },
	{ "rtrim", "rtrim$", BF, 1, 1, K_STR, 0 }, { "rtrim$", 0, BF, 1, 1, K_STR, 0 },
	{ "savefile", "savefile$", BF, 0, 2, K_STR, 0 }, { "savefile$", 0, BF, 0, 2, K_STR, 0 }, { "saveimage", 0, BS, 2, 2, 0, 0 },
	{ "sgn", 0, BF, 1, 1, K_NUM, 0 }, { "shell", 0, BF, 1, 1, K_NUM, 0 }, { "shl", 0, BF, 2, 2, K_NUM, 0 },
	{ "shr", 0, BF, 2, 2, K_NUM, 0 }, { "sin", 0, BF, 1, 1, K_NUM, 0 }, { "sleep", 0, BS, 1, 1, 0, 0 },
	{ "slider", 0, BF, 8, 9, K_ANY, 0 }, { "sort", 0, BS, 1, 2, 0, 0 }, { "sorted", 0, BL, 0, 0, K_NUM, MS_SORTED },
	{ "sortkeys", 0, BF, 1, 2, K_ANY, 0 }, { "space$", 0, BF, 1, 1, K_STR, 0 }, { "split", 0, BF, 1, 2, K_ANY, 0 },
	{ "sqr", 0, BF, 1, 1, K_NUM, 0 }, { "str$", 0, BF, 1, 1, K_STR, 0 }, { "string$", 0, BF, 2, 2, K_STR, 0 },
	{ "table", 0, BF, 5, 6, K_ANY, 0 }, { "tabs", 0, BF, 6, 7, K_ANY, 0 }, { "tall", 0, BL, 0, 0, K_NUM, MS_TALL },
	{ "tan", 0, BF, 1, 1, K_NUM, 0 }, { "text", 0, BS, 4, 6, 0, 0 }, { "ticks", 0, BF, 0, 0, K_NUM, 0 }, { "time$", 0, BF, 0, 0, K_STR, 0 },
	{ "timeout", 0, BL, 0, 0, K_NUM, MS_TIMEOUT }, { "timer", 0, BF, 0, 0, K_NUM, 0 },
	{ "trim", "trim$", BF, 1, 1, K_STR, 0 }, { "trim$", 0, BF, 1, 1, K_STR, 0 }, { "ubound", 0, BF, 1, 2, K_NUM, 0 },
	{ "ucase", "ucase$", BF, 1, 1, K_STR, 0 }, { "ucase$", 0, BF, 1, 1, K_STR, 0 },
	{ "using$", 0, BF, 1, VA, K_STR, 0 }, { "val", 0, BF, 1, 1, K_NUM, 0 }, { "wide", 0, BL, 0, 0, K_NUM, MS_WIDE },
	{ "width", 0, BF, 0, 0, K_NUM, 0 }, { "window", 0, BF, 3, 4, K_ANY, 0 }, { "writefile", 0, BS, 2, 2, 0, 0 },
};
#define NBI ((int)(sizeof BI / sizeof BI[0]))

static const char *const KW[] = {       /* reserved words, sorted */
	"and", "append", "as", "binary", "call", "case", "catch", "close", "const", "continue", "dim", "do", "each",
	"else", "elseif", "end", "error", "event", "exit", "false", "finally", "for", "function", "if", "in", "input",
	"is", "let", "line", "local", "loop", "mod", "name", "next", "not", "open", "option", "or", "output",
	"preserve", "print", "redim", "return", "select", "step", "strict", "sub", "then", "to", "true", "try",
	"until", "using", "wait", "wend", "while", "xor",
};
#define NKW ((int)(sizeof KW / sizeof KW[0]))

static int find(const char *const *tab, int n, size_t stride, const char *s)
{
	int lo = 0, hi = n - 1;
	while (lo <= hi) {
		int m = (lo + hi) / 2;
		int c = strcmp(*(const char *const *)((const char *)tab + (size_t)m * stride), s);
		if (!c) return m;
		if (c < 0) lo = m + 1; else hi = m - 1;
	}
	return -1;
}
static int is_kw(const char *s) { return find(KW, NKW, sizeof KW[0], s) >= 0; }
static int bi_find(const char *s) { return find((const char *const *)&BI[0].name, NBI, sizeof BI[0], s); }

/* --- names */
enum { N_GLOBAL = 1, N_SUB, N_FUNC, N_LOCAL };
#define NF_CONST 1
#define NF_SET 2                        /* gets a value somewhere (OPTION STRICT) */
#define NF_FORCED 4                     /* a subprogram's: LOCAL or a FOR counter */
#define NF_PARAM 8
struct name {
	struct name *next;              /* in its table's chain */
	char id[64];
	uint8_t kind, flags;
	int16_t nparams;                /* a subprogram's */
	int line;
	struct tab *own;                /* a subprogram's names (the first pass: every name it mentions) */
};
#define HASH 64
struct tab { struct name *h[HASH]; int n; };

/* --- output: a growing text with the BASIC line of each of its lines */
struct buf {
	char *p;
	size_t n, cap;
	int *lines;                     /* lines[k]: the BASIC line of Lua line k + 1 of this buffer */
	int nl, capl;
	int cur;                        /* the BASIC line of its last Lua line */
};

/* the blocks open in the second pass */
enum { B_IF, B_FOR, B_WHILE, B_DO, B_SELECT, B_SUB, B_TRY, B_CATCH };
struct jump { int code, target, cont; };  /* a TRY's control transfer out of its closure */
struct block {
	int kind, line, label;          /* label: the number of its exit / continue labels */
	int used_exit, used_cont;       /* goto __xN / __cN written */
	int closure;                    /* B_TRY / B_CATCH: the statements are in a function (pcall) */
	char forvar[64];                /* FOR: its counter */
	struct jump jumps[8];
	int njumps;
	int sub_func;                   /* B_SUB: a FUNCTION; the $ of its name */
	int sub_str;
};

struct tr {
	struct lex x;
	jmp_buf fail;
	struct tr_out *o;
	struct tab globals, subs;
	struct name *cur_sub;           /* the subprogram being translated */
	struct buf head, defs, main, *out;
	char used[NBI];                 /* the builtins used */
	int spill;                      /* the main program's names are fields of G */
	int strict;
	int labels;
	struct block blk[DEPTH_MAX];
	int depth;
	char *arena;                    /* expression texts (ARENA bytes), reset each statement */
	size_t ap;
	int edepth;
	int repl;
	int stmt_line;                  /* the first line of the statement being written (0: the token's) */
	int rt_used[16];
};

static const char *const RT[] = {       /* the runtime's own functions, cached as locals r_<name> when used */
	"t", "cat", "pr", "fpr", "inp", "finp", "linp", "flinp", "fopen", "fclose", "dim", "redim", "each", "try",
	"rethrow", "finish",
};
enum { R_T, R_CAT, R_PR, R_FPR, R_INP, R_FINP, R_LINP, R_FLINP, R_FOPEN, R_FCLOSE, R_DIM, R_REDIM, R_EACH, R_TRY,
       R_RETHROW, R_FINISH, R_N };

/* the texts (catalog ids 100 + n) */
#define T(id, en) basic_text(id, en)
__attribute__((noreturn))         /* the formats are the catalog's: no format check */
static void fail(struct tr *t, int line, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(t->o->err, sizeof t->o->err, fmt, ap);
	va_end(ap);
	t->o->err_line = line;
	longjmp(t->fail, 1);
}
#define OOM(t) fail(t, (t)->x.line, T(100, "out of memory"))

static void *xalloc(struct tr *t, size_t n)
{
	void *p = calloc(1, n);
	if (!p) OOM(t);
	return p;
}

static unsigned hash(const char *s)
{
	unsigned h = 5381;
	while (*s) h = h * 33 + (unsigned char)*s++;
	return h % HASH;
}
static struct name *tab_get(struct tab *b, const char *id)
{
	for (struct name *n = b->h[hash(id)]; n; n = n->next)
		if (!strcmp(n->id, id)) return n;
	return NULL;
}
static struct name *tab_add(struct tr *t, struct tab *b, const char *id, int kind)
{
	struct name *n = tab_get(b, id);
	if (n) return n;
	n = xalloc(t, sizeof *n);
	strcpy(n->id, id);
	n->kind = (uint8_t)kind;
	unsigned h = hash(id);
	n->next = b->h[h];
	b->h[h] = n;
	b->n++;
	return n;
}

static void tab_free(struct tab *b)
{
	for (int i = 0; i < HASH; i++)
		for (struct name *n = b->h[i], *nx; n; n = nx) {
			nx = n->next;
			if (n->own) { tab_free(n->own); free(n->own); }
			free(n);
		}
	memset(b, 0, sizeof *b);
}

/* --- output */
static void b_grow(struct tr *t, struct buf *b, size_t more)
{
	if (b->n + more + 1 <= b->cap) return;
	size_t c = b->cap ? b->cap : 1024;
	while (c < b->n + more + 1) c *= 2;
	char *p = realloc(b->p, c);
	if (!p) OOM(t);
	b->p = p;
	b->cap = c;
}
static void b_line(struct tr *t, struct buf *b, int line)   /* a new Lua line for BASIC line `line` */
{
	if (b->nl == b->capl) {
		int c = b->capl ? b->capl * 2 : 64;
		int *p = realloc(b->lines, (size_t)c * sizeof *p);
		if (!p) OOM(t);
		b->lines = p;
		b->capl = c;
	}
	if (b->nl) { b_grow(t, b, 1); b->p[b->n++] = '\n'; b->p[b->n] = 0; }
	b->lines[b->nl++] = line;
	b->cur = line;
}
static void put(struct tr *t, const char *s)
{
	struct buf *b = t->out;
	int line = t->stmt_line ? t->stmt_line : t->x.line;     /* a statement's text: on its first line */
	if (!b->nl || b->cur != line) b_line(t, b, line);
	size_t n = strlen(s);
	b_grow(t, b, n + 1);
	memcpy(b->p + b->n, s, n);
	b->n += n;
	b->p[b->n++] = ' ';
	b->p[b->n] = 0;
}
static void putf(struct tr *t, const char *fmt, ...)
{
	char s[256];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(s, sizeof s, fmt, ap);
	va_end(ap);
	put(t, s);
}

/* --- expression texts: an arena reset at each statement */
#define ARENA 49152
static char *a_dup(struct tr *t, const char *s, size_t n)
{
	if (t->ap + n + 1 > ARENA) fail(t, t->x.line, T(101, "the statement is too long"));
	char *r = t->arena + t->ap;
	memmove(r, s, n);
	r[n] = 0;
	t->ap += n + 1;
	return r;
}
static char *a_fmt(struct tr *t, const char *fmt, ...)
{
	char s[1024];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(s, sizeof s, fmt, ap);
	va_end(ap);
	if (n < 0 || n >= (int)sizeof s) {     /* long: build it in the arena by parts */
		va_start(ap, fmt);
		size_t need = (size_t)vsnprintf(NULL, 0, fmt, ap) + 1;
		va_end(ap);
		char *tmp = malloc(need);
		if (!tmp) OOM(t);
		va_start(ap, fmt);
		vsnprintf(tmp, need, fmt, ap);
		va_end(ap);
		if (t->ap + need > ARENA) { free(tmp); fail(t, t->x.line, T(101, "the statement is too long")); }
		char *r = a_dup(t, tmp, need - 1);
		free(tmp);
		return r;
	}
	return a_dup(t, s, (size_t)n);
}

/* --- Lua names */
static void mangle(char *out, const char *pre, const char *id)    /* out: 3 + 4 * 63 + 1 */
{
	char *o = out;
	while (*pre) *o++ = *pre++;
	for (const unsigned char *p = (const unsigned char *)id; *p; p++) {
		if (*p == '$') { *o++ = '_'; *o++ = 'S'; }
		else if (*p >= 0x80) { sprintf(o, "_X%02X", *p); o += 4; }
		else *o++ = (char)*p;
	}
	*o = 0;
}
static const char *rt(struct tr *t, int k)
{
	t->rt_used[k] = 1;
	static char s[R_N][16];
	snprintf(s[k], sizeof s[k], "r_%s", RT[k]);
	return s[k];
}
static const char *bi_lua(struct tr *t, int i)
{
	static char s[8][300];
	static int k;
	t->used[i] = 1;
	char *r = s[k++ & 7];
	mangle(r, "b_", BI[i].key ? BI[i].key : BI[i].name);
	if (BI[i].key) {                        /* an alias: its own name is used too (both are cached) */
		int j = bi_find(BI[i].key);
		if (j >= 0) t->used[j] = 1;
	}
	return r;
}

/* ====================================================================================================== pass 1 */
static int tok_is(struct lex *x, const char *id) { return x->kind == TK_ID && !strcmp(x->id, id); }

static void pass1(struct tr *t, const char *src, const char *known)
{
	struct lex x;
	lex_init(&x, src);
	struct name *sub = NULL;
	int start = 1, prev_dot = 0;
	char prev[64] = "";
	struct tab cand;
	memset(&cand, 0, sizeof cand);
	while (known && *known) {               /* the dialogue's names: the main program's already */
		while (*known == ' ') known++;
		size_t n = strcspn(known, " ");
		if (n && n < 64) {
			char id[64];
			memcpy(id, known, n);
			id[n] = 0;
			tab_add(t, &cand, id, N_GLOBAL)->flags |= NF_SET;
		}
		known += n;
	}
	int assign_ctx = 0;                     /* names of this statement get a value (DIM, INPUT, FOR, ...) */
	for (;;) {
		lex_next(&x);
		if (x.kind == TK_EOF) break;
		if (x.kind == TK_BAD) continue;     /* pass 2 says it */
		if (x.kind == TK_NL || (x.kind == TK_OP && x.op == ':')) {
			start = 1; prev_dot = 0; prev[0] = 0; assign_ctx = 0;
			continue;
		}
		if (x.kind != TK_ID) {
			prev_dot = x.kind == TK_OP && x.op == '.';
			if (!(x.kind == TK_OP && (x.op == '(' || x.op == ',' || x.op == ')' || x.op == '#'))) {
				if (x.kind == TK_OP && x.op == '=' && assign_ctx == 2) assign_ctx = 0;
			}
			start = 0;
			prev[0] = 0;
			continue;
		}
		if (prev_dot) { prev_dot = 0; start = 0; strcpy(prev, ""); continue; }
		const char *id = x.id;
		if (is_kw(id)) {
			if ((!strcmp(id, "sub") || !strcmp(id, "function")) && strcmp(prev, "end") && strcmp(prev, "exit")) {
				int func = id[0] == 'f';
				lex_next(&x);
				if (x.kind == TK_ID && !is_kw(x.id) && bi_find(x.id) < 0) {
					struct name *s = tab_add(t, &t->subs, x.id, func ? N_FUNC : N_SUB);
					s->line = x.line;
					if (!s->own) s->own = xalloc(t, sizeof *s->own);
					sub = s;
					s->nparams = 0;
					lex_next(&x);
					if (x.kind == TK_OP && x.op == '(') {
						for (;;) {
							lex_next(&x);
							if (x.kind == TK_ID) {
								struct name *p = tab_add(t, s->own, x.id, N_LOCAL);
								p->flags |= NF_PARAM | NF_SET;
								s->nparams++;
								lex_next(&x);
							}
							if (!(x.kind == TK_OP && x.op == ',')) break;
						}
					}
					if (x.kind == TK_NL) { start = 1; prev[0] = 0; assign_ctx = 0; continue; }
				}
				start = 0;
				prev[0] = 0;
				continue;
			}
			if (!strcmp(id, "sub") || !strcmp(id, "function")) {
				if (!strcmp(prev, "end")) sub = NULL;
			} else if (!strcmp(id, "option")) {
				lex_next(&x);
				if (tok_is(&x, "strict")) t->strict = 1;
			} else if (!strcmp(id, "for") || !strcmp(id, "dim") || !strcmp(id, "redim") || !strcmp(id, "const")
			           || !strcmp(id, "local") || !strcmp(id, "input") || !strcmp(id, "catch") || !strcmp(id, "each")
			           || !strcmp(id, "event")) {
				assign_ctx = !strcmp(id, "for") ? 2 : 1;
				if (!strcmp(id, "for") || !strcmp(id, "each") || !strcmp(id, "local")) assign_ctx = 3 + !strcmp(id, "local");
			}
			strcpy(prev, id);
			start = !strcmp(id, "then") || !strcmp(id, "else");
			continue;
		}
		int b = bi_find(id);
		if (b >= 0) { t->used[b] = 1; start = 0; prev[0] = 0; continue; }
		struct tab *where = sub ? sub->own : &cand;
		struct name *n = tab_get(where, id);
		if (!n) n = tab_add(t, where, id, sub ? N_LOCAL : N_GLOBAL);
		if (assign_ctx) n->flags |= NF_SET;
		if (sub && (assign_ctx == 3 || assign_ctx == 4)) n->flags |= NF_FORCED;   /* FOR counter, LOCAL */
		if (assign_ctx == 3) assign_ctx = 0;
		if (!strcmp(prev, "const")) n->flags |= NF_CONST;
		if (start) {                         /* x = , x(...) = , x.p = : maybe an assignment */
			const char *q = x.p;
			while (*q == ' ' || *q == '\t') q++;
			if (*q == '=' || *q == '(' || *q == '.') n->flags |= NF_SET;
		}
		start = 0;
		prev[0] = 0;
	}
	/* the main program's names: its candidates that are not subprograms */
	for (int i = 0; i < HASH; i++)
		for (struct name *n = cand.h[i]; n; n = n->next) {
			if (tab_get(&t->subs, n->id)) continue;
			struct name *g = tab_add(t, &t->globals, n->id, N_GLOBAL);
			g->flags |= n->flags;
		}
	tab_free(&cand);
	/* a subprogram's own names: the rest; a name both set in a subprogram and in the main program is shared */
	for (int i = 0; i < HASH; i++)
		for (struct name *s = t->subs.h[i]; s; s = s->next) {
			if (!s->own) continue;
			for (int k = 0; k < HASH; k++)
				for (struct name *n = s->own->h[k]; n; n = n->next) {
					if (n->flags & (NF_PARAM | NF_FORCED)) continue;
					struct name *g = tab_get(&t->globals, n->id);
					if (g) { g->flags |= n->flags & NF_SET; n->kind = N_GLOBAL; }
					else if (tab_get(&t->subs, n->id)) n->kind = N_SUB;
				}
		}
}

/* ====================================================================================================== pass 2 */
static void next(struct tr *t)
{
	lex_next(&t->x);
	if (t->x.kind != TK_BAD) return;
	switch (t->x.badid) {                   /* each text by itself: the catalog has them */
	case 57: fail(t, t->x.line, T(157, "a number runs into a name"));
	case 58: fail(t, t->x.line, T(158, "a bad digit in a number"));
	case 59: fail(t, t->x.line, T(159, "the string has no closing quote"));
	case 60: fail(t, t->x.line, T(160, "the name is too long"));
	default: fail(t, t->x.line, T(161, "a character out of place"));
	}
}
static int is_op(struct tr *t, int op) { return t->x.kind == TK_OP && t->x.op == op; }
static int is_id(struct tr *t, const char *id) { return t->x.kind == TK_ID && !strcmp(t->x.id, id); }
static int stmt_end(struct tr *t) { return t->x.kind == TK_NL || t->x.kind == TK_EOF || is_op(t, ':') || is_id(t, "else"); }

/* a keyword as the texts show it: upper case */
static const char *up(const char *id)
{
	static char s[4][64];
	static int k;
	char *o = s[k++ & 3];
	size_t i = 0;
	int kw = is_kw(id) || bi_find(id) >= 0;
	for (; id[i] && i < 63; i++) o[i] = kw && id[i] >= 'a' && id[i] <= 'z' ? (char)(id[i] - 32) : id[i];
	o[i] = 0;
	return o;
}
static const char *tokname(struct tr *t)
{
	static char s[80];
	switch (t->x.kind) {
	case TK_EOF: return T(162, "the end of the text");
	case TK_NL: return T(163, "the end of the line");
	case TK_ID: snprintf(s, sizeof s, "%s", up(t->x.id)); return s;
	default: snprintf(s, sizeof s, "%.*s", t->x.len > 40 ? 40 : t->x.len, t->x.s); return s;
	}
}
static void expect_op(struct tr *t, int op)
{
	if (!is_op(t, op)) fail(t, t->x.line, T(103, "\"%c\" expected, not \"%s\""), op, tokname(t));
	next(t);
}
static void expect_id(struct tr *t, const char *id, const char *upper)
{
	if (!is_id(t, id)) fail(t, t->x.line, T(104, "%s expected, not \"%s\""), upper, tokname(t));
	next(t);
}

/* a name of the program: its Lua text */
static struct name *lookup(struct tr *t, const char *id)
{
	if (t->cur_sub) {
		struct name *n = tab_get(t->cur_sub->own, id);
		if (n && n->kind == N_LOCAL) return n;
	}
	return tab_get(&t->globals, id);
}
static const char *var_lua(struct tr *t, const char *id, struct name **np)
{
	struct name *n = lookup(t, id);
	if (!n) fail(t, t->x.line, T(105, "unknown name %s"), id);   /* cannot happen: pass 1 saw every name */
	if (np) *np = n;
	char m[300];
	mangle(m, "v_", id);
	if (n->kind == N_GLOBAL && (t->spill || t->repl)) return a_fmt(t, "G.%s", m);
	return a_fmt(t, "%s", m);
}

struct ex { const char *s; int k; };
static struct ex expr(struct tr *t);

static const char *truth(struct tr *t, struct ex e)
{
	return e.k == K_BOOL ? e.s : a_fmt(t, "%s(%s)", rt(t, R_T), e.s);
}

/* a builtin called with a wrong number of arguments */
__attribute__((noreturn)) static void arg_count(struct tr *t, const struct bi *f, int n, int line)
{
	if (f->max == VA) fail(t, line, T(164, "%s takes %d or more arguments, not %d"), up(f->name), f->min, n);
	if (f->min == f->max) fail(t, line, T(115, "%s takes %d arguments, not %d"), up(f->name), f->min, n);
	fail(t, line, T(110, "%s takes %d..%d arguments, not %d"), up(f->name), f->min, f->max, n);
}

static const char *lua_string(struct tr *t, const char *s, int len)   /* a BASIC "..." as a Lua string */
{
	char *o = malloc((size_t)len * 4 + 3);
	if (!o) OOM(t);
	int n = 0;
	o[n++] = '"';
	for (int i = 1; i < len - 1; i++) {
		char c = s[i];
		if (c == '"') { o[n++] = '\\'; o[n++] = '"'; i++; continue; }   /* "" */
		if (c == '\\') { o[n++] = '\\'; o[n++] = '\\'; continue; }
		if ((unsigned char)c < 0x20) { n += sprintf(o + n, "\\%03d", (unsigned char)c); continue; }
		o[n++] = c;
	}
	o[n++] = '"';
	if (t->ap + n + 1 > ARENA) { free(o); fail(t, t->x.line, T(101, "the statement is too long")); }
	char *r = a_dup(t, o, (size_t)n);
	free(o);
	return r;
}

static const char *number(struct tr *t)
{
	const char *s = t->x.s;
	int len = t->x.len;
	if (s[0] == '&') {
		uint64_t v = 0;
		int hex = s[1] == 'h' || s[1] == 'H';
		for (int i = 2; i < len; i++) {
			int c = s[i], d = c <= '9' ? c - '0' : (c | 32) - 'a' + 10;
			v = v * (hex ? 16 : 2) + (uint64_t)d;
			if (v > 0xFFFFFFFFu) fail(t, t->x.line, T(106, "the number is too big for 32 bits"));
		}
		return a_fmt(t, "%ld", (long)(int32_t)(uint32_t)v);
	}
	if (!t->x.isfloat) {                    /* an integer too big for 32 bits is a float */
		int big = len > 10 || (len == 10 && strncmp(s, "2147483647", 10) > 0);
		if (big) return a_fmt(t, "%.*s.0", len, s);
	}
	return a_dup(t, s, (size_t)len);
}

/* arguments in parentheses (the "(" is current): their texts joined by ", ", their count */
static int args(struct tr *t, const char **out, struct ex *first)
{
	expect_op(t, '(');
	int n = 0;
	char *joined = a_dup(t, "", 0);
	if (!is_op(t, ')'))
		for (;;) {
			struct ex e = expr(t);
			if (n == 0 && first) *first = e;
			if (n >= ARGS_MAX) fail(t, t->x.line, T(107, "too many arguments"));
			joined = n ? a_fmt(t, "%s, %s", joined, e.s) : (char *)e.s;
			n++;
			if (!is_op(t, ',')) break;
			next(t);
		}
	expect_op(t, ')');
	*out = joined;
	return n;
}

static struct ex call_builtin(struct tr *t, int b)
{
	const struct bi *f = &BI[b];
	int line = t->x.line;
	next(t);
	struct ex r = { NULL, f->res };
	if (f->kind == BL || (f->val && !is_op(t, '('))) { r.s = a_fmt(t, "%ld", (long)f->val); r.k = K_NUM; return r; }
	if (f->kind == BC) { r.s = bi_lua(t, b); return r; }
	if (f->kind == BS) fail(t, line, T(108, "%s is a statement, not a function"), up(f->name));
	const char *a = "";
	int n = 0;
	if (!strcmp(f->name, "iif")) {           /* IIF(c, a, b): only the branch needed */
		expect_op(t, '(');
		struct ex c = expr(t);
		expect_op(t, ',');
		struct ex x = expr(t);
		expect_op(t, ',');
		struct ex y = expr(t);
		expect_op(t, ')');
		r.k = x.k == y.k ? x.k : K_ANY;
		if (x.k == K_NUM || x.k == K_STR) r.s = a_fmt(t, "(%s and %s or %s)", truth(t, c), x.s, y.s);
		else r.s = a_fmt(t, "(function() if %s then return %s end return %s end)()", truth(t, c), x.s, y.s);
		return r;
	}
	if (!strcmp(f->name, "err") || !strcmp(f->name, "erl")) { r.s = a_fmt(t, "R.%s", f->name); return r; }
	if (is_op(t, '(')) n = args(t, &a, NULL);
	else if (f->min) fail(t, line, T(109, "%s needs its arguments in parentheses"), f->name);
	if (n < f->min || (f->max != VA && n > f->max))
		arg_count(t, f, n, line);
	r.s = a_fmt(t, "%s(%s)", bi_lua(t, b), a);
	return r;
}

/* a name with its indexes and fields: x, x(i, j), x.f, x.f(i), x(i).f ... */
static const char *postfix(struct tr *t, const char *base)
{
	for (;;) {
		if (is_op(t, '(')) {
			next(t);
			for (;;) {
				struct ex i = expr(t);
				base = a_fmt(t, "%s[%s]", base, i.s);
				if (!is_op(t, ',')) break;
				next(t);
			}
			expect_op(t, ')');
		} else if (is_op(t, '.')) {
			next(t);
			if (t->x.kind != TK_ID) fail(t, t->x.line, T(111, "a name expected after \".\""));
			char m[300];
			mangle(m, "", t->x.id);
			base = a_fmt(t, "%s[\"%s\"]", base, m);
			next(t);
		} else return base;
	}
}

static struct ex primary(struct tr *t)
{
	struct ex r = { NULL, K_ANY };
	if (++t->edepth > EXPR_MAX) fail(t, t->x.line, T(112, "the expression is nested too deep"));
	if (t->x.kind == TK_NUM) { r.s = number(t); r.k = K_NUM; next(t); }
	else if (t->x.kind == TK_STR) { r.s = lua_string(t, t->x.s, t->x.len); r.k = K_STR; next(t); }
	else if (is_op(t, '(')) {
		next(t);
		r = expr(t);
		r.s = a_fmt(t, "(%s)", r.s);
		expect_op(t, ')');
	} else if (t->x.kind == TK_ID) {
		const char *id = t->x.id;
		if (!strcmp(id, "true") || !strcmp(id, "false")) { r.s = id[0] == 't' ? "true" : "false"; r.k = K_BOOL; next(t); }
		else if (is_kw(id)) fail(t, t->x.line, T(113, "%s cannot stand in an expression"), id);
		else {
			int b = bi_find(id);
			if (b >= 0) r = call_builtin(t, b);
			else {
				struct name *s = tab_get(&t->subs, id);
				if (s) {
					int line = t->x.line;
					if (s->kind == N_SUB) fail(t, line, T(114, "%s is a SUB: it has no value"), id);
					char m[300];
					mangle(m, "f_", id);
					next(t);
					const char *a = "";
					int n = 0;
					if (is_op(t, '(')) n = args(t, &a, NULL);
					if (n != s->nparams) fail(t, line, T(115, "%s takes %d arguments, not %d"), id, s->nparams, n);
					const char *f = t->repl ? a_fmt(t, "G.%s", m) : a_fmt(t, "%s", m);
					r.s = a_fmt(t, "%s(%s)", f, a);
					r.k = id[strlen(id) - 1] == '$' ? K_STR : K_ANY;
				} else {
					struct name *n;
					int line = t->x.line;
					const char *v = var_lua(t, id, &n);
					if (t->strict && !(n->flags & NF_SET)) fail(t, line, T(116, "%s never gets a value (OPTION STRICT)"), id);
					next(t);
					r.s = postfix(t, v);
				}
			}
		}
	} else if (t->x.kind == TK_NL || t->x.kind == TK_EOF) fail(t, t->x.line, T(117, "the line ends in the middle of an expression"));
	else fail(t, t->x.line, T(118, "\"%s\" cannot stand here"), tokname(t));
	t->edepth--;
	return r;
}

/* precedence, from the strongest: ^ ; unary - ; * / \ MOD ; + - ; & ; comparisons ; NOT ; AND ; OR XOR */
static struct ex unary(struct tr *t);
static struct ex power(struct tr *t)
{
	struct ex a = primary(t);
	if (is_op(t, '^')) {
		next(t);
		struct ex b = unary(t);                 /* 2 ^ -1; right to left: 2 ^ 3 ^ 2 = 2 ^ 9 */
		a.s = a_fmt(t, "(%s ^ %s)", a.s, b.s);
		a.k = K_NUM;
	}
	return a;
}
static struct ex unary(struct tr *t)
{
	if (is_op(t, '-')) {
		next(t);
		if (++t->edepth > EXPR_MAX) fail(t, t->x.line, T(112, "the expression is nested too deep"));
		struct ex a = unary(t);
		t->edepth--;
		a.s = a_fmt(t, "(- %s)", a.s);
		a.k = K_NUM;
		return a;
	}
	if (is_op(t, '+')) { next(t); return unary(t); }
	return power(t);
}
static struct ex term(struct tr *t)
{
	struct ex a = unary(t);
	for (;;) {
		const char *op;
		if (is_op(t, '*')) op = "*";
		else if (is_op(t, '/')) op = "/";
		else if (is_op(t, '\\')) op = "//";
		else if (is_id(t, "mod")) op = "%";
		else return a;
		next(t);
		struct ex b = unary(t);
		a.s = a_fmt(t, "(%s %s %s)", a.s, op, b.s);
		a.k = K_NUM;
	}
}
static struct ex sum(struct tr *t)
{
	struct ex a = term(t);
	for (;;) {
		int plus = is_op(t, '+');
		if (!plus && !is_op(t, '-')) return a;
		next(t);
		struct ex b = term(t);
		if (plus && a.k == K_STR && b.k == K_STR) { a.s = a_fmt(t, "(%s .. %s)", a.s, b.s); continue; }
		a.s = a_fmt(t, "(%s %s %s)", a.s, plus ? "+" : "-", b.s);
		a.k = a.k == K_NUM && b.k == K_NUM ? K_NUM : K_ANY;
	}
}
static struct ex concat(struct tr *t)
{
	struct ex a = sum(t);
	if (!is_op(t, '&')) return a;
	const char *list = a.s;
	int all_str = a.k == K_STR;
	while (is_op(t, '&')) {
		next(t);
		struct ex b = sum(t);
		all_str &= b.k == K_STR;
		list = a_fmt(t, "%s, %s", list, b.s);
	}
	struct ex r = { NULL, K_STR };
	(void)all_str;
	r.s = a_fmt(t, "%s(%s)", rt(t, R_CAT), list);
	return r;
}
static struct ex compare(struct tr *t)
{
	struct ex a = concat(t);
	for (;;) {
		const char *op;
		if (is_op(t, '=')) op = "==";
		else if (t->x.kind == TK_OP && t->x.op == OP_NE) op = "~=";
		else if (is_op(t, '<')) op = "<";
		else if (is_op(t, '>')) op = ">";
		else if (t->x.kind == TK_OP && t->x.op == OP_LE) op = "<=";
		else if (t->x.kind == TK_OP && t->x.op == OP_GE) op = ">=";
		else return a;
		next(t);
		struct ex b = concat(t);
		a.s = a_fmt(t, "(%s %s %s)", a.s, op, b.s);
		a.k = K_BOOL;
	}
}
static struct ex lnot(struct tr *t)
{
	if (is_id(t, "not")) {
		next(t);
		if (++t->edepth > EXPR_MAX) fail(t, t->x.line, T(112, "the expression is nested too deep"));
		struct ex a = lnot(t);
		t->edepth--;
		a.s = a_fmt(t, "(not %s)", truth(t, a));
		a.k = K_BOOL;
		return a;
	}
	return compare(t);
}
static struct ex land(struct tr *t)
{
	struct ex a = lnot(t);
	while (is_id(t, "and")) {
		next(t);
		struct ex b = lnot(t);
		a.s = a_fmt(t, "(%s and %s)", truth(t, a), truth(t, b));
		a.k = K_BOOL;
	}
	return a;
}
static struct ex expr(struct tr *t)
{
	struct ex a = land(t);
	for (;;) {
		int x = is_id(t, "xor");
		if (!x && !is_id(t, "or")) return a;
		next(t);
		struct ex b = land(t);
		a.s = x ? a_fmt(t, "(%s ~= %s)", truth(t, a), truth(t, b)) : a_fmt(t, "(%s or %s)", truth(t, a), truth(t, b));
		a.k = K_BOOL;
	}
}

/* ------------------------------------------------------------------------------------------------ statements */
static void block(struct tr *t, int kind);
static void statement(struct tr *t);

static struct block *push(struct tr *t, int kind)
{
	if (t->depth >= DEPTH_MAX) fail(t, t->x.line, T(119, "blocks are nested too deep"));
	struct block *b = &t->blk[t->depth++];
	memset(b, 0, sizeof *b);
	b->kind = kind;
	b->line = t->x.line;
	b->label = ++t->labels;
	return b;
}

/* a lvalue: a name with indexes / fields; NULL when the name is not a variable */
static const char *lvalue(struct tr *t, int line)
{
	if (t->x.kind != TK_ID || is_kw(t->x.id)) fail(t, line, T(120, "a name expected, not \"%s\""), tokname(t));
	if (bi_find(t->x.id) >= 0) fail(t, line, T(121, "%s is the name of a builtin"), up(t->x.id));
	if (tab_get(&t->subs, t->x.id)) fail(t, line, T(122, "%s is a subprogram, not a variable"), t->x.id);
	struct name *n;
	const char *v = var_lua(t, t->x.id, &n);
	next(t);
	if ((n->flags & NF_CONST) && !is_op(t, '(') && !is_op(t, '.')) fail(t, line, T(123, "%s is a constant"), n->id);
	return postfix(t, v);
}

static const char *init_of(const char *id) { return id[strlen(id) - 1] == '$' ? "\"\"" : "0"; }

/* jumps: EXIT / CONTINUE of the block `target` (an index into blk) from here */
static void jump(struct tr *t, int target, int cont)
{
	/* a closure (TRY) between here and the target: return a code from it, the TRY goes on from its end */
	for (int i = t->depth - 1; i > target; i--)
		if (t->blk[i].closure) {
			struct block *c = &t->blk[i];
			int k;
			for (k = 0; k < c->njumps; k++)
				if (c->jumps[k].target == target && c->jumps[k].cont == cont) break;
			if (k == c->njumps) {
				if (c->njumps == (int)(sizeof c->jumps / sizeof c->jumps[0])) fail(t, t->x.line, T(124, "too many jumps out of a TRY"));
				c->jumps[k].target = target;
				c->jumps[k].cont = cont;
				c->jumps[k].code = 10 + k;
				c->njumps++;
			}
			putf(t, "do return %d end", c->jumps[k].code);
			return;
		}
	struct block *b = &t->blk[target];
	int inner = 1;                          /* the target is the innermost loop: break */
	for (int i = t->depth - 1; i > target; i--)
		if (t->blk[i].kind == B_FOR || t->blk[i].kind == B_WHILE || t->blk[i].kind == B_DO) inner = 0;
	if (!cont && inner) { put(t, "do break end"); return; }
	if (cont) { b->used_cont = 1; putf(t, "goto __c%d", b->label); }
	else { b->used_exit = 1; putf(t, "goto __x%d", b->label); }
}

static int find_block(struct tr *t, int kind)
{
	for (int i = t->depth - 1; i >= 0; i--) {
		if (t->blk[i].kind == kind) return i;
		if (t->blk[i].kind == B_SUB) break;
	}
	return -1;
}

/* RETURN / EXIT SUB: out of the subprogram (through TRY closures: code 1 and the value) */
static void sub_return(struct tr *t, const char *val)
{
	int closure = 0;
	for (int i = t->depth - 1; i >= 0 && t->blk[i].kind != B_SUB; i--)
		if (t->blk[i].closure) closure = 1;
	if (closure) putf(t, "do return 1, %s end", val ? val : "nil");
	else if (val) putf(t, "do return %s end", val);
	else put(t, "do return end");
}

static void st_print(struct tr *t, int file)
{
	char pat[ARGS_MAX + 2];
	int n = 0;
	const char *list = "";
	const char *fn = NULL;
	if (file) {
		struct ex f = expr(t);
		fn = f.s;
		if (!is_op(t, ',')) { pat[0] = 'n'; pat[1] = 0; putf(t, "%s(%s, \"n\")", rt(t, R_FPR), fn); return; }
		next(t);
	}
	if (is_id(t, "using")) {                /* PRINT USING f; a, b: USING$(f, a, b) */
		next(t);
		struct ex f = expr(t);
		if (!is_op(t, ';') && !is_op(t, ',')) fail(t, t->x.line, T(125, "\";\" expected after the format of USING"));
		next(t);
		const char *a = f.s;
		while (!stmt_end(t)) {
			struct ex e = expr(t);
			a = a_fmt(t, "%s, %s", a, e.s);
			if (!is_op(t, ';') && !is_op(t, ',')) break;
			next(t);
		}
		int b = bi_find("using$");
		list = a_fmt(t, "%s(%s)", bi_lua(t, b), a);
		strcpy(pat, ";n");
		goto out;
	}
	while (!stmt_end(t)) {
		if (n >= ARGS_MAX) fail(t, t->x.line, T(107, "too many arguments"));
		struct ex e = { "\"\"", K_STR };
		if (!is_op(t, ',') && !is_op(t, ';')) e = expr(t);
		list = n ? a_fmt(t, "%s, %s", list, e.s) : e.s;
		if (is_op(t, ';')) { pat[n++] = ';'; next(t); }
		else if (is_op(t, ',')) { pat[n++] = ','; next(t); }
		else { pat[n++] = ';'; pat[n++] = 'n'; break; }
		if (stmt_end(t)) break;
	}
	if (!n || (pat[n - 1] != 'n' && !(pat[n - 1] == ';' || pat[n - 1] == ','))) pat[n++] = 'n';
	pat[n] = 0;
	if (n == 1 && pat[0] == 'n' && !list[0]) list = NULL;
out:
	if (file) putf(t, "%s(%s, \"%s\"%s%s)", rt(t, R_FPR), fn, pat, list ? ", " : "", list ? list : "");
	else putf(t, "%s(\"%s\"%s%s)", rt(t, R_PR), pat, list ? ", " : "", list ? list : "");
}

static void st_input(struct tr *t, int line_input, int line)
{
	const char *src = NULL, *prompt = "nil";
	int semi = 0;
	if (is_op(t, '#')) {
		next(t);
		src = expr(t).s;
		expect_op(t, ',');
	} else if (t->x.kind == TK_STR) {
		prompt = lua_string(t, t->x.s, t->x.len);
		next(t);
		if (is_op(t, ';')) semi = 1;
		else if (!is_op(t, ',')) fail(t, t->x.line, T(126, "\",\" or \";\" expected after the prompt"));
		next(t);
	}
	char kinds[ARGS_MAX + 1];
	const char *targets = "";
	int n = 0;
	for (;;) {
		if (n >= ARGS_MAX) fail(t, line, T(107, "too many arguments"));
		int str = t->x.kind == TK_ID && t->x.id[strlen(t->x.id) - 1] == '$';
		const char *v = lvalue(t, line);
		kinds[n] = str ? 's' : 'n';
		targets = n ? a_fmt(t, "%s, %s", targets, v) : v;
		n++;
		if (line_input || !is_op(t, ',')) break;
		next(t);
	}
	kinds[n] = 0;
	if (line_input) {
		if (src) putf(t, "%s = %s(%s)", targets, rt(t, R_FLINP), src);
		else putf(t, "%s = %s(%s)", targets, rt(t, R_LINP), prompt);
	} else if (src) putf(t, "%s = %s(%s, \"%s\")", targets, rt(t, R_FINP), src, kinds);
	else putf(t, "%s = %s(%s, %s, \"%s\")", targets, rt(t, R_INP), prompt, semi ? "true" : "false", kinds);
}

/* DIM: parsed by hand (the bounds are not indexes) */
static void st_dim2(struct tr *t, int redim, int line)
{
	int preserve = 0;
	if (redim && is_id(t, "preserve")) { preserve = 1; next(t); }
	for (;;) {
		if (t->x.kind != TK_ID || is_kw(t->x.id)) fail(t, line, T(120, "a name expected, not \"%s\""), tokname(t));
		if (bi_find(t->x.id) >= 0) fail(t, line, T(121, "%s is the name of a builtin"), up(t->x.id));
		if (tab_get(&t->subs, t->x.id)) fail(t, line, T(122, "%s is a subprogram, not a variable"), t->x.id);
		char id[64];
		strcpy(id, t->x.id);
		struct name *n;
		const char *v = var_lua(t, id, &n);
		next(t);
		if (is_op(t, '(')) {
			next(t);
			const char *bounds = "";
			int dims = 0;
			for (;;) {
				struct ex a = expr(t);
				const char *lo = "0", *hi = a.s;
				if (is_id(t, "to")) { next(t); lo = a.s; hi = expr(t).s; }
				bounds = a_fmt(t, "%s, %s, %s", bounds, lo, hi);
				if (++dims > 8) fail(t, line, T(128, "more than 8 dimensions"));
				if (!is_op(t, ',')) break;
				next(t);
			}
			expect_op(t, ')');
			if (redim) putf(t, "%s = %s(%s, %s, %s%s)", v, rt(t, R_REDIM), v, preserve ? "true" : "false", init_of(id), bounds);
			else putf(t, "%s = %s(%s%s)", v, rt(t, R_DIM), init_of(id), bounds);
		} else if (is_op(t, '=') && !redim) {
			next(t);
			putf(t, "%s = %s", v, expr(t).s);
		} else if (!redim) putf(t, "%s = %s", v, init_of(id));
		else fail(t, line, T(129, "REDIM needs the bounds"));
		if (!is_op(t, ',')) break;
		next(t);
	}
}

static void st_if(struct tr *t, int line)
{
	struct ex c = expr(t);
	expect_id(t, "then", "THEN");
	if (t->x.kind != TK_NL && t->x.kind != TK_EOF) {        /* IF c THEN a: b ELSE d: e (one line) */
		putf(t, "if %s then", truth(t, c));
		for (;;) {
			statement(t);
			t->stmt_line = 0;
			if (is_op(t, ':')) { next(t); if (t->x.kind == TK_NL || t->x.kind == TK_EOF) break; continue; }
			break;
		}
		if (is_id(t, "else")) {
			next(t);
			put(t, "else");
			for (;;) {
				statement(t);
				t->stmt_line = 0;
				if (is_op(t, ':')) { next(t); if (t->x.kind == TK_NL || t->x.kind == TK_EOF) break; continue; }
				break;
			}
		}
		put(t, "end");
		return;
	}
	struct block *b = push(t, B_IF);
	(void)b;
	putf(t, "if %s then", truth(t, c));
	for (;;) {
		block(t, B_IF);
		if (is_id(t, "elseif")) {
			next(t);
			struct ex e = expr(t);
			expect_id(t, "then", "THEN");
			putf(t, "elseif %s then", truth(t, e));
			continue;
		}
		if (is_id(t, "else")) { next(t); put(t, "else"); continue; }
		break;                                  /* END IF */
	}
	(void)line;
	t->depth--;
	put(t, "end");
}

/* the end of a loop body: its continue label; after it, its exit label */
static void loop_cont(struct tr *t, struct block *b) { if (b->used_cont) putf(t, "::__c%d::", b->label); }
static void loop_exit(struct tr *t, struct block *b) { if (b->used_exit) putf(t, "::__x%d::", b->label); }

static void st_for(struct tr *t, int line)
{
	if (is_id(t, "each")) {
		next(t);
		int str = t->x.kind == TK_ID && t->x.id[strlen(t->x.id) - 1] == '$';
		(void)str;
		char id[64];
		strcpy(id, t->x.kind == TK_ID ? t->x.id : "");
		const char *v = lvalue(t, line);
		expect_id(t, "in", "IN");
		struct ex e = expr(t);
		struct block *b = push(t, B_FOR);
		strcpy(b->forvar, id);
		putf(t, "for _, __e%d in %s(%s) do %s = __e%d", b->label, rt(t, R_EACH), e.s, v, b->label);
		block(t, B_FOR);
		expect_id(t, "next", "NEXT");
		if (t->x.kind == TK_ID && !is_kw(t->x.id)) {
			if (strcmp(t->x.id, id)) fail(t, t->x.line, T(130, "NEXT %s does not close FOR %s"), t->x.id, id);
			next(t);
		}
		b = &t->blk[t->depth - 1];
		loop_cont(t, b);
		put(t, "end");
		t->depth--;
		loop_exit(t, b);
		return;
	}
	if (t->x.kind != TK_ID) fail(t, line, T(120, "a name expected, not \"%s\""), tokname(t));
	char id[64];
	strcpy(id, t->x.id);
	const char *v = lvalue(t, line);
	expect_op(t, '=');
	struct ex a = expr(t);
	expect_id(t, "to", "TO");
	struct ex z = expr(t);
	const char *step = "1";
	if (is_id(t, "step")) { next(t); step = expr(t).s; }
	struct block *b = push(t, B_FOR);
	strcpy(b->forvar, id);
	putf(t, "for __f%d = %s, %s, %s do %s = __f%d", b->label, a.s, z.s, step, v, b->label);
	block(t, B_FOR);
	expect_id(t, "next", "NEXT");
	if (t->x.kind == TK_ID && !is_kw(t->x.id)) {
		if (strcmp(t->x.id, id)) fail(t, t->x.line, T(130, "NEXT %s does not close FOR %s"), t->x.id, id);
		next(t);
	}
	b = &t->blk[t->depth - 1];
	loop_cont(t, b);
	put(t, "end");
	t->depth--;
	loop_exit(t, b);
}

static void st_while(struct tr *t)
{
	struct ex c = expr(t);
	struct block *b = push(t, B_WHILE);
	putf(t, "while %s do", truth(t, c));
	block(t, B_WHILE);
	expect_id(t, "wend", "WEND");
	b = &t->blk[t->depth - 1];
	loop_cont(t, b);
	put(t, "end");
	t->depth--;
	loop_exit(t, b);
}

static void st_do(struct tr *t)
{
	const char *pre = NULL;
	if (is_id(t, "while") || is_id(t, "until")) {
		int until = is_id(t, "until");
		next(t);
		struct ex c = expr(t);
		pre = until ? a_fmt(t, "not %s", truth(t, c)) : truth(t, c);
	}
	struct block *b = push(t, B_DO);
	if (pre) putf(t, "while %s do", pre);
	else put(t, "repeat");
	block(t, B_DO);
	expect_id(t, "loop", "LOOP");
	b = &t->blk[t->depth - 1];
	loop_cont(t, b);
	if (is_id(t, "while") || is_id(t, "until")) {
		if (pre) fail(t, t->x.line, T(131, "a DO with a condition at both ends"));
		int until = is_id(t, "until");
		next(t);
		struct ex c = expr(t);
		putf(t, "until %s", until ? truth(t, c) : a_fmt(t, "not %s", truth(t, c)));
	} else if (pre) put(t, "end");
	else put(t, "until false");
	t->depth--;
	loop_exit(t, b);
}

static void st_select(struct tr *t, int line)
{
	expect_id(t, "case", "CASE");
	struct ex e = expr(t);
	struct block *b = push(t, B_SELECT);
	putf(t, "do local __s%d = %s", b->label, e.s);
	int lab = b->label, any = 0, other = 0;
	/* to the first CASE: only empty lines */
	while (t->x.kind == TK_NL || is_op(t, ':')) next(t);
	for (;;) {
		if (is_id(t, "end")) break;
		if (!is_id(t, "case")) fail(t, t->x.line, T(132, "CASE expected in SELECT, not \"%s\""), tokname(t));
		next(t);
		if (other) fail(t, t->x.line, T(133, "a CASE after CASE ELSE"));
		if (is_id(t, "else")) {
			next(t);
			put(t, any ? "else" : "do");
			other = 1;
		} else {
			const char *cond = "";
			for (;;) {
				const char *c;
				if (is_id(t, "is")) {
					next(t);
					const char *op;
					if (is_op(t, '=')) op = "==";
					else if (t->x.kind == TK_OP && t->x.op == OP_NE) op = "~=";
					else if (is_op(t, '<')) op = "<";
					else if (is_op(t, '>')) op = ">";
					else if (t->x.kind == TK_OP && t->x.op == OP_LE) op = "<=";
					else if (t->x.kind == TK_OP && t->x.op == OP_GE) op = ">=";
					else fail(t, t->x.line, T(134, "a comparison expected after IS"));
					next(t);
					c = a_fmt(t, "__s%d %s %s", lab, op, concat(t).s);
				} else {
					struct ex a = concat(t);
					if (is_id(t, "to")) {
						next(t);
						struct ex z = concat(t);
						c = a_fmt(t, "(__s%d >= %s and __s%d <= %s)", lab, a.s, lab, z.s);
					} else c = a_fmt(t, "__s%d == %s", lab, a.s);
				}
				cond = cond[0] ? a_fmt(t, "%s or %s", cond, c) : c;
				if (!is_op(t, ',')) break;
				next(t);
			}
			putf(t, "%s %s then", any ? "elseif" : "if", cond);
			any = 1;
		}
		block(t, B_SELECT);
	}
	expect_id(t, "end", "END");
	expect_id(t, "select", "SELECT");
	if (any || other) put(t, "end");
	put(t, "end");
	t->depth--;
	(void)line;
}

static void st_sub(struct tr *t, int func, int line)
{
	if (t->depth) fail(t, line, T(135, "a %s inside a block"), func ? "FUNCTION" : "SUB");
	if (t->x.kind != TK_ID) fail(t, line, T(120, "a name expected, not \"%s\""), tokname(t));
	struct name *s = tab_get(&t->subs, t->x.id);
	if (!s || s->line != t->x.line) fail(t, line, T(137, "%s is made twice"), t->x.id);
	if ((s->kind == N_FUNC) != func) fail(t, line, T(137, "%s is made twice"), t->x.id);
	struct buf *outer = t->out;
	t->out = &t->defs;
	t->cur_sub = s;
	char m[300];
	mangle(m, "f_", s->id);
	next(t);
	const char *params = "";
	if (is_op(t, '(')) {
		next(t);
		int n = 0;
		while (t->x.kind == TK_ID) {
			if (is_kw(t->x.id) || bi_find(t->x.id) >= 0) fail(t, line, T(121, "%s is the name of a builtin"), up(t->x.id));
			char p[300];
			mangle(p, "v_", t->x.id);
			params = n++ ? a_fmt(t, "%s, %s", params, p) : a_fmt(t, "%s", p);
			next(t);
			if (!is_op(t, ',')) break;
			next(t);
		}
		expect_op(t, ')');
	}
	putf(t, "%s%s = function(%s)", t->repl ? "G." : "", m, params);
	/* its own names */
	const char *names = "", *inits = "";
	int k = 0;
	for (int i = 0; i < HASH; i++)
		for (struct name *n = s->own->h[i]; n; n = n->next) {
			if (n->kind != N_LOCAL || (n->flags & NF_PARAM)) continue;
			char v[300];
			mangle(v, "v_", n->id);
			names = k ? a_fmt(t, "%s, %s", names, v) : a_fmt(t, "%s", v);
			inits = k ? a_fmt(t, "%s, %s", inits, init_of(n->id)) : a_fmt(t, "%s", init_of(n->id));
			if (++k > SUB_LOCALS_MAX) fail(t, line, T(138, "%s has too many names"), s->id);
		}
	if (k) putf(t, "local %s = %s", names, inits);
	struct block *b = push(t, B_SUB);
	b->sub_func = func;
	b->sub_str = s->id[strlen(s->id) - 1] == '$';
	block(t, B_SUB);
	expect_id(t, "end", "END");
	if (!is_id(t, func ? "function" : "sub")) fail(t, t->x.line, T(104, "%s expected, not \"%s\""), func ? "FUNCTION" : "SUB", tokname(t));
	next(t);
	if (func) putf(t, "return %s", b->sub_str ? "\"\"" : "0");
	put(t, "end");
	t->depth--;
	t->cur_sub = NULL;
	t->out = outer;
}

static void st_try(struct tr *t)
{
	struct block *b = push(t, B_TRY);
	int lab = b->label;
	b->closure = 1;
	putf(t, "do local __o%d, __c%d, __v%d = %s(function()", lab, lab, lab, rt(t, R_TRY));
	block(t, B_TRY);
	put(t, "end)");
	b = &t->blk[t->depth - 1];
	char evar[300] = "";
	if (is_id(t, "catch")) {
		next(t);
		if (t->x.kind == TK_ID && !is_kw(t->x.id)) {
			int line = t->x.line;
			const char *v = lvalue(t, line);
			snprintf(evar, sizeof evar, "%s", v);
		}
		putf(t, "if not __o%d then R.caught(__c%d)", lab, lab);
		if (evar[0]) putf(t, "%s = __c%d.text", evar, lab);
		/* the CATCH body: a closure too (a FINALLY runs after its RETURN, EXIT or error) */
		putf(t, "__o%d, __c%d, __v%d = %s(function()", lab, lab, lab, rt(t, R_TRY));
		b->kind = B_CATCH;
		block(t, B_CATCH);
		b = &t->blk[t->depth - 1];
		put(t, "end) end");
	}
	if (is_id(t, "finally")) {
		next(t);
		b->kind = B_TRY;
		b->closure = 0;
		block(t, B_TRY);
		b = &t->blk[t->depth - 1];
	}
	expect_id(t, "end", "END");
	expect_id(t, "try", "TRY");
	t->depth--;
	putf(t, "if not __o%d then %s(__c%d) end", lab, rt(t, R_RETHROW), lab);
	/* the jumps out of the TRY body: RETURN (code 1) and EXIT / CONTINUE (10..) */
	int in_sub = 0;
	for (int i = 0; i < t->depth; i++) if (t->blk[i].kind == B_SUB) in_sub = 1;
	if (in_sub) {
		putf(t, "if __c%d == 1 then", lab);
		int closure = 0;
		for (int i = t->depth - 1; i >= 0 && t->blk[i].kind != B_SUB; i--) if (t->blk[i].closure) closure = 1;
		if (closure) putf(t, "do return 1, __v%d end", lab); else putf(t, "do return __v%d end", lab);
		put(t, "end");
	}
	struct block saved = *b;
	for (int k = 0; k < saved.njumps; k++) {
		putf(t, "if __c%d == %d then", lab, saved.jumps[k].code);
		jump(t, saved.jumps[k].target, saved.jumps[k].cont);
		put(t, "end");
	}
	put(t, "end");
}

static void st_exit(struct tr *t, int cont, int line)
{
	int kind;
	if (is_id(t, "for")) kind = B_FOR;
	else if (is_id(t, "do")) kind = B_DO;
	else if (is_id(t, "while")) kind = B_WHILE;
	else if (!cont && (is_id(t, "sub") || is_id(t, "function"))) {
		int func = is_id(t, "function");
		next(t);
		int s = find_block(t, B_SUB);
		if (s < 0 || t->blk[s].sub_func != func) fail(t, line, T(139, "EXIT %s outside a %s"), func ? "FUNCTION" : "SUB", func ? "FUNCTION" : "SUB");
		sub_return(t, func ? (t->blk[s].sub_str ? "\"\"" : "0") : NULL);
		return;
	} else fail(t, line, T(140, "FOR, DO or WHILE expected after %s"), cont ? "CONTINUE" : "EXIT");
	next(t);
	int b = find_block(t, kind);
	if (b < 0) fail(t, line, T(141, "%s %s outside its loop"), cont ? "CONTINUE" : "EXIT", kind == B_FOR ? "FOR" : kind == B_DO ? "DO" : "WHILE");
	jump(t, b, cont);
}

static void st_call(struct tr *t, struct name *s, int line)
{
	char m[300];
	mangle(m, "f_", s->id);
	next(t);
	const char *a = "";
	int n = 0;
	if (is_op(t, '(')) n = args(t, &a, NULL);
	else
		while (!stmt_end(t)) {
			struct ex e = expr(t);
			a = n++ ? a_fmt(t, "%s, %s", a, e.s) : e.s;
			if (!is_op(t, ',')) break;
			next(t);
		}
	if (n != s->nparams) fail(t, line, T(115, "%s takes %d arguments, not %d"), s->id, s->nparams, n);
	putf(t, "%s%s(%s)", t->repl ? "G." : "", m, a);
}

static void st_builtin_args(struct tr *t, int b, int line);
static void st_builtin(struct tr *t, int b, int line)
{
	const struct bi *f = &BI[b];
	if (f->kind == BC || f->kind == BL) fail(t, line, T(142, "%s is a constant"), up(f->name));
	next(t);
	if (!strcmp(f->name, "play") && is_id(t, "stop")) { next(t); putf(t, "R.play_stop()"); return; }   /* О10.4 */
	st_builtin_args(t, b, line);
}
static void st_builtin_args(struct tr *t, int b, int line)   /* the arguments after the name */
{
	const struct bi *f = &BI[b];
	const char *a = "";
	int n = 0;
	if (is_op(t, '(') && f->kind == BF) n = args(t, &a, NULL);
	else
		while (!stmt_end(t)) {
			int shape = !strcmp(f->name, "box") || !strcmp(f->name, "circle");
			if (shape && n >= 4 && is_id(t, "fill")) {   /* О10.4: BOX / CIRCLE ..., FILL: a word there only */
				next(t);
				a = a_fmt(t, "%s, true", a);
				n++;
				if (!stmt_end(t)) fail(t, line, T(166, "FILL ends %s"), up(f->name));
				break;
			}
			struct ex e = expr(t);
			a = n++ ? a_fmt(t, "%s, %s", a, e.s) : e.s;
			if (!is_op(t, ',')) break;
			next(t);
		}
	if (n < f->min || (f->max != VA && n > f->max))
		arg_count(t, f, n, line);
	putf(t, "%s(%s)", bi_lua(t, b), a);
}

static void statement(struct tr *t)
{
	t->ap = 0;
	t->edepth = 0;
	int line = t->x.line;
	t->stmt_line = line;
	if (t->x.kind != TK_ID) fail(t, line, T(143, "a statement expected, not \"%s\""), tokname(t));
	const char *id = t->x.id;
	if (!is_kw(id)) {
		int b = bi_find(id);
		if (b >= 0) {
			const char *q = t->x.p;
			while (*q == ' ' || *q == '\t') q++;
			if (*q == '=') {
				if (BI[b].kind == BS) fail(t, line, T(165, "%s is a statement, not a variable"), up(id));
				fail(t, line, T(121, "%s is the name of a builtin"), up(id));
			}
			st_builtin(t, b, line);
			return;
		}
		struct name *s = tab_get(&t->subs, id);
		if (s) {
			const char *q = t->x.p;
			while (*q == ' ' || *q == '\t') q++;
			if (*q == '=') fail(t, line, T(122, "%s is a subprogram, not a variable"), id);
			st_call(t, s, line);              /* a FUNCTION's value thrown away */
			return;
		}
		const char *v = lvalue(t, line);
		expect_op(t, '=');
		putf(t, "%s = %s", v, expr(t).s);
		return;
	}
	char k[64];
	snprintf(k, sizeof k, "%s", id);
	next(t);
	if (!strcmp(k, "let")) {
		const char *v = lvalue(t, line);
		expect_op(t, '=');
		putf(t, "%s = %s", v, expr(t).s);
	} else if (!strcmp(k, "print")) {
		int file = is_op(t, '#');
		if (file) next(t);
		st_print(t, file);
	} else if (!strcmp(k, "input")) st_input(t, 0, line);
	else if (!strcmp(k, "line")) {
		if (is_id(t, "input")) { next(t); st_input(t, 1, line); }
		else st_builtin_args(t, bi_find("line"), line);   /* О10.4: LINE c, x1, y1, x2, y2 [, colour] */
	} else if (!strcmp(k, "dim")) st_dim2(t, 0, line);
	else if (!strcmp(k, "redim")) st_dim2(t, 1, line);
	else if (!strcmp(k, "const")) {
		const char *v;
		if (t->x.kind != TK_ID) fail(t, line, T(120, "a name expected, not \"%s\""), tokname(t));
		struct name *n;
		v = var_lua(t, t->x.id, &n);
		next(t);
		expect_op(t, '=');
		putf(t, "%s = %s", v, expr(t).s);
	} else if (!strcmp(k, "local")) {
		if (!t->cur_sub) fail(t, line, T(144, "LOCAL outside a subprogram"));
		for (;;) {                              /* made at the subprogram's start: nothing here */
			if (t->x.kind != TK_ID) fail(t, line, T(120, "a name expected, not \"%s\""), tokname(t));
			next(t);
			if (!is_op(t, ',')) break;
			next(t);
		}
	} else if (!strcmp(k, "if")) st_if(t, line);
	else if (!strcmp(k, "for")) st_for(t, line);
	else if (!strcmp(k, "while")) st_while(t);
	else if (!strcmp(k, "do")) st_do(t);
	else if (!strcmp(k, "select")) st_select(t, line);
	else if (!strcmp(k, "sub") || !strcmp(k, "function")) st_sub(t, k[0] == 'f', line);
	else if (!strcmp(k, "try")) st_try(t);
	else if (!strcmp(k, "exit")) st_exit(t, 0, line);
	else if (!strcmp(k, "continue")) st_exit(t, 1, line);
	else if (!strcmp(k, "call")) {
		struct name *s = t->x.kind == TK_ID ? tab_get(&t->subs, t->x.id) : NULL;
		if (!s) fail(t, line, T(145, "CALL of \"%s\": no such SUB or FUNCTION"), tokname(t));
		st_call(t, s, line);
	} else if (!strcmp(k, "return")) {
		int s = find_block(t, B_SUB);
		if (s < 0) fail(t, line, T(146, "RETURN outside a subprogram"));
		if (t->blk[s].sub_func) {
			if (stmt_end(t)) fail(t, line, T(147, "RETURN of a FUNCTION needs its value"));
			sub_return(t, expr(t).s);
		} else {
			if (!stmt_end(t)) fail(t, line, T(148, "RETURN of a SUB has no value"));
			sub_return(t, NULL);
		}
	} else if (!strcmp(k, "error")) {
		struct ex n = expr(t);
		const char *msg = "nil";
		if (is_op(t, ',')) { next(t); msg = expr(t).s; }
		putf(t, "R.raise(%s, %s)", n.s, msg);
	} else if (!strcmp(k, "end")) {
		if (is_id(t, "if") || is_id(t, "sub") || is_id(t, "function") || is_id(t, "select") || is_id(t, "try"))
			fail(t, line, T(149, "END %s without its start"), up(t->x.id));
		const char *code = stmt_end(t) ? "0" : expr(t).s;
		putf(t, "%s(%s)", rt(t, R_FINISH), code);
	} else if (!strcmp(k, "open")) {
		struct ex p = expr(t);
		expect_id(t, "for", "FOR");
		const char *mode;
		if (is_id(t, "input")) mode = "r";
		else if (is_id(t, "output")) mode = "w";
		else if (is_id(t, "append")) mode = "a";
		else if (is_id(t, "binary")) mode = "b";
		else fail(t, t->x.line, T(150, "INPUT, OUTPUT, APPEND or BINARY expected after FOR"));
		next(t);
		expect_id(t, "as", "AS");
		if (is_op(t, '#')) next(t);
		putf(t, "%s(%s, \"%s\", %s)", rt(t, R_FOPEN), p.s, mode, expr(t).s);
	} else if (!strcmp(k, "close") && is_id(t, "window")) {   /* CLOSE WINDOW w */
		next(t);
		putf(t, "R.close_window(%s)", expr(t).s);
	} else if (!strcmp(k, "close")) {
		const char *a = "";
		int n = 0;
		while (!stmt_end(t)) {
			if (is_op(t, '#')) next(t);
			struct ex e = expr(t);
			a = n++ ? a_fmt(t, "%s, %s", a, e.s) : e.s;
			if (!is_op(t, ',')) break;
			next(t);
		}
		putf(t, "%s(%s)", rt(t, R_FCLOSE), a);
	} else if (!strcmp(k, "name")) {
		struct ex a = expr(t);
		expect_id(t, "as", "AS");
		struct ex b = expr(t);
		putf(t, "R.rename(%s, %s)", a.s, b.s);
	} else if (!strcmp(k, "option")) {
		expect_id(t, "strict", "STRICT");
	} else if (!strcmp(k, "wait")) {
		expect_id(t, "event", "EVENT");
		const char *v = lvalue(t, line);
		const char *ms = "nil";
		if (is_op(t, ',')) { next(t); ms = expr(t).s; }
		putf(t, "%s = R.wait_event(%s)", v, ms);
	} else fail(t, line, T(151, "%s cannot start a statement here"), k);
}

/* statements up to a word that ends the block `kind` (left current) */
static int ends_block(struct tr *t, int kind)
{
	if (t->x.kind == TK_EOF) return 1;
	if (t->x.kind != TK_ID) return 0;
	const char *id = t->x.id;
	switch (kind) {
	case B_IF: return !strcmp(id, "elseif") || !strcmp(id, "else") || !strcmp(id, "end");
	case B_FOR: return !strcmp(id, "next");
	case B_WHILE: return !strcmp(id, "wend");
	case B_DO: return !strcmp(id, "loop");
	case B_SELECT: return !strcmp(id, "case") || !strcmp(id, "end");
	case B_SUB: return !strcmp(id, "end");
	case B_TRY: return !strcmp(id, "catch") || !strcmp(id, "finally") || !strcmp(id, "end");
	case B_CATCH: return !strcmp(id, "finally") || !strcmp(id, "end");
	}
	return 0;
}

static const char *block_name(int kind)
{
	static const char *const n[] = { "IF", "FOR", "WHILE", "DO", "SELECT", "SUB", "TRY", "TRY" };
	return n[kind];
}

static void block(struct tr *t, int kind)
{
	int line = t->blk[t->depth - 1].line;
	for (;;) {
		while (t->x.kind == TK_NL || is_op(t, ':')) next(t);
		if (t->x.kind == TK_EOF) t->o->incomplete = 1;
		if (t->x.kind == TK_EOF) fail(t, line, T(152, "%s of line %d is not closed"), block_name(kind), line);
		if (is_id(t, "end") && !ends_block(t, kind)) {      /* END IF in a FOR ... */
			const char *q = t->x.p;
			while (*q == ' ' || *q == '\t') q++;
			if (!strncasecmp(q, "if", 2) || !strncasecmp(q, "sub", 3) || !strncasecmp(q, "function", 8) ||
			    !strncasecmp(q, "select", 6) || !strncasecmp(q, "try", 3))
				fail(t, t->x.line, T(153, "END %.*s does not close %s of line %d"), (int)strcspn(q, " \t\r\n:'"), q, block_name(kind), line);
		}
		if (ends_block(t, kind)) {
			/* END must be END <this block>; a bare END is a statement */
			if (is_id(t, "end")) {
				const char *q = t->x.p;
				while (*q == ' ' || *q == '\t') q++;
				if (!strncasecmp(q, "if", 2) || !strncasecmp(q, "sub", 3) || !strncasecmp(q, "function", 8) ||
				    !strncasecmp(q, "select", 6) || !strncasecmp(q, "try", 3)) {
					const char *w = kind == B_IF ? "if" : kind == B_SELECT ? "select" : kind == B_TRY || kind == B_CATCH ? "try" :
					                kind == B_SUB ? (t->blk[t->depth - 1].sub_func ? "function" : "sub") : "";
					if (!*w || strncasecmp(q, w, strlen(w))) fail(t, t->x.line, T(153, "END %.*s does not close %s of line %d"),
					        (int)strcspn(q, " \t\r\n:'"), q, block_name(kind), line);
					if (kind == B_IF) { next(t); next(t); }   /* END IF taken here */
					return;
				}
				/* END alone: the statement */
			} else return;
		}
		if (t->x.kind == TK_ID && (!strcmp(t->x.id, "next") || !strcmp(t->x.id, "wend") || !strcmp(t->x.id, "loop") ||
		    !strcmp(t->x.id, "elseif") || !strcmp(t->x.id, "case") || !strcmp(t->x.id, "catch") || !strcmp(t->x.id, "finally") ||
		    (!strcmp(t->x.id, "else") && kind != B_IF)))
			fail(t, t->x.line, T(154, "%s out of place (in %s of line %d)"), up(t->x.id), block_name(kind), line);
		statement(t);
		t->stmt_line = 0;
		if (!stmt_end(t) || is_id(t, "else"))
			fail(t, t->x.line, T(155, "the statement goes on: \"%s\""), tokname(t));
	}
}

static void program(struct tr *t)
{
	next(t);
	for (;;) {
		while (t->x.kind == TK_NL || is_op(t, ':')) next(t);
		if (t->x.kind == TK_EOF) break;
		if (t->x.kind == TK_ID && (!strcmp(t->x.id, "next") || !strcmp(t->x.id, "wend") || !strcmp(t->x.id, "loop") ||
		    !strcmp(t->x.id, "elseif") || !strcmp(t->x.id, "else") || !strcmp(t->x.id, "case") ||
		    !strcmp(t->x.id, "catch") || !strcmp(t->x.id, "finally")))
			fail(t, t->x.line, T(156, "%s without its start"), up(t->x.id));
		if (is_id(t, "end")) {
			const char *q = t->x.p;
			while (*q == ' ' || *q == '\t') q++;
			if (!strncasecmp(q, "if", 2) || !strncasecmp(q, "sub", 3) || !strncasecmp(q, "function", 8) ||
			    !strncasecmp(q, "select", 6) || !strncasecmp(q, "try", 3)) {
				next(t);
				fail(t, t->x.line, T(149, "END %s without its start"), up(t->x.id));
			}
		}
		statement(t);
		t->stmt_line = 0;
		if (!stmt_end(t) || is_id(t, "else")) fail(t, t->x.line, T(155, "the statement goes on: \"%s\""), tokname(t));
	}
}

/* the head: the runtime, the builtins, the names */
static void head(struct tr *t)
{
	t->out = &t->head;
	t->x.line = 0;
	put(t, "local R = ...");
	for (int i = 0; i < NBI; i++)
		if (t->used[i] && !BI[i].key) {
			char m[300];
			mangle(m, "b_", BI[i].name);
			putf(t, "local %s = R[\"%s\"]", m, BI[i].name);
		}
	for (int i = 0; i < R_N; i++)
		if (t->rt_used[i]) putf(t, "local r_%s = R.%s", RT[i], RT[i]);
	if (t->spill || t->repl) put(t, "local G = R.g");
	else {
		const char *names = NULL;
		int k = 0;
		for (int i = 0; i < HASH; i++)
			for (struct name *n = t->globals.h[i]; n; n = n->next) {
				char v[300];
				mangle(v, "v_", n->id);
				putf(t, "local %s = %s", v, init_of(n->id));
				k++;
			}
		(void)names;
	}
	if (t->spill || t->repl)
		for (int i = 0; i < HASH; i++)
			for (struct name *n = t->globals.h[i]; n; n = n->next) {
				char v[300];
				mangle(v, "v_", n->id);
				putf(t, "if G.%s == nil then G.%s = %s end", v, v, init_of(n->id));
			}
	for (int i = 0; i < HASH; i++)
		for (struct name *n = t->subs.h[i]; n; n = n->next) {
			char v[300];
			mangle(v, "f_", n->id);
			if (!t->repl) putf(t, "local %s", v);
		}
}

static void join(struct tr *t, struct buf **parts, int n)
{
	struct tr_out *o = t->o;
	size_t len = 0;
	int lines = 0;
	for (int i = 0; i < n; i++) { len += parts[i]->n + 1; lines += parts[i]->nl; }
	o->lua = malloc(len + 1);
	o->lines = malloc(((size_t)lines + 1) * sizeof *o->lines);
	if (!o->lua || !o->lines) OOM(t);
	size_t p = 0;
	int l = 1;
	for (int i = 0; i < n; i++) {
		if (!parts[i]->nl) continue;
		memcpy(o->lua + p, parts[i]->p, parts[i]->n);
		p += parts[i]->n;
		o->lua[p++] = '\n';
		for (int k = 0; k < parts[i]->nl; k++) o->lines[l++] = parts[i]->lines[k];
	}
	o->lua[p] = 0;
	o->len = p;
	o->lines[0] = 0;
	o->nlines = l - 1;
}

int tr_translate(const char *src, int flags, const char *names, struct tr_out *o)
{
	struct tr *t = calloc(1, sizeof *t);
	memset(o, 0, sizeof *o);
	if (!t) { snprintf(o->err, sizeof o->err, "%s", T(100, "out of memory")); return -1; }
	t->o = o;
	t->repl = (flags & TR_REPL) != 0;
	t->arena = malloc(ARENA);
	if (!t->arena) { free(t); snprintf(o->err, sizeof o->err, "%s", T(100, "out of memory")); return -1; }
	int r = 0;
	if (setjmp(t->fail)) {
		free(o->lua);
		free(o->lines);
		free(o->names);
		o->lua = NULL;
		o->lines = NULL;
		o->names = NULL;
		r = -1;
		goto out;
	}
	pass1(t, src, names);
	size_t nl = 1;
	for (int i = 0; i < HASH; i++)
		for (struct name *n = t->globals.h[i]; n; n = n->next) nl += strlen(n->id) + 1;
	o->names = malloc(nl);
	if (!o->names) OOM(t);
	o->names[0] = 0;
	for (int i = 0; i < HASH; i++)
		for (struct name *n = t->globals.h[i]; n; n = n->next) { strcat(o->names, n->id); strcat(o->names, " "); }
	int count = t->globals.n + t->subs.n + 2 + R_N;
	for (int i = 0; i < NBI; i++) count += t->used[i];
	t->spill = count > LOCALS_MAX;
	memset(t->used, 0, sizeof t->used);
	lex_init(&t->x, src);
	t->out = &t->main;
	program(t);
	head(t);
	struct buf *parts[] = { &t->head, &t->defs, &t->main };
	join(t, parts, 3);
out:
	tab_free(&t->globals);
	tab_free(&t->subs);
	free(t->head.p); free(t->head.lines);
	free(t->defs.p); free(t->defs.lines);
	free(t->main.p); free(t->main.lines);
	free(t->arena);
	free(t);
	return r;
}

void tr_free(struct tr_out *o)
{
	free(o->lua);
	free(o->lines);
	free(o->names);
	o->lua = NULL;
	o->lines = NULL;
	o->names = NULL;
}
