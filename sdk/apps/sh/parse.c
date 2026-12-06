/* Malvina OS sh (О5.5): the text -> a tree. No OS calls (tests/o5sh/shhost.c runs it on the PC).
 *
 * Grammar (a part of POSIX sh):
 *   list     := and_or { (';' | '&' | NL) and_or }
 *   and_or   := pipeline { ('&&' | '||') NL* pipeline }
 *   pipeline := ['!'] command { '|' NL* command }
 *   command  := simple | if | while | for
 *   if       := 'if' list 'then' list { 'elif' list 'then' list } ['else' list] 'fi'
 *   while    := 'while' list 'do' list 'done'
 *   for      := 'for' NAME [NL*] ['in' word* (';' | NL)] NL* 'do' list 'done'
 * Words are kept as written (quotes, $, \): expand.c reads them when the command runs. Reserved words count
 * only unquoted and where a command starts. '#' at a word's start comments out the rest of the line; \ at a
 * line's end joins the next. The text ending where more must come (an open quote, after | && || \, inside an
 * if / while / for) is SH_MORE: the reader asks for another line. ( ) ` and $( ) are not in this sh. */
#include <stdlib.h>
#include <string.h>
#include "sh.h"

/* ---------------------------------------------------------------- the arena */
struct sh_chunk { struct sh_chunk *next; size_t used, size; };
#define ALIGN 4u

void *sh_alloc(struct sh_arena *a, size_t n)
{
	n = (n + ALIGN - 1) & ~(size_t)(ALIGN - 1);
	struct sh_chunk *c = a->head;
	if (!c || c->size - c->used < n) {
		size_t sz = n > 2048 ? n : 2048;
		c = malloc(sizeof *c + sz);
		if (!c) return 0;
		c->next = a->head;
		c->used = 0;
		c->size = sz;
		a->head = c;
	}
	void *p = (char *)(c + 1) + c->used;
	c->used += n;
	return p;
}
char *sh_strndup(struct sh_arena *a, const char *s, size_t n)
{
	char *p = sh_alloc(a, n + 1);
	if (!p) return 0;
	memcpy(p, s, n);
	p[n] = 0;
	return p;
}
size_t sh_arena_used(const struct sh_arena *a)
{
	size_t n = 0;
	for (const struct sh_chunk *c = a->head; c; c = c->next) n += sizeof *c + c->size;
	return n;
}
void sh_arena_free(struct sh_arena *a)
{
	while (a->head) {
		struct sh_chunk *c = a->head;
		a->head = c->next;
		free(c);
	}
}

int sh_is_name(const char *s, size_t n)
{
	if (!n || !((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z') || s[0] == '_')) return 0;
	for (size_t i = 1; i < n; i++)
		if (!((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '_')) return 0;
	return 1;
}

/* ---------------------------------------------------------------- the lexer */
enum { T_WORD, T_NL, T_EOF, T_SEMI, T_AMP, T_AND, T_OR, T_PIPE, T_REDIR, T_MORE, T_BAD };

struct tok {
	int type, line;
	const char *text;               /* T_WORD: raw (no \<newline>); T_BAD: the message */
	int fd, dup;                    /* T_REDIR */
	char op;
};

struct p {
	const char *s;
	size_t i;
	int line;
	struct sh_arena *ar;
	struct tok t;                   /* the token looked at */
	int have;
	int depth;
	int status;                     /* SH_OK, or the first SH_MORE / SH_ERR */
	char *w;                        /* a word being read (as long as the text: one malloc a parse) */
	const char **wv;                /* the words of one command being gathered (grown; not on the stack: a
	                                   command is nested in if / while / for, 16 deep) */
	int wcap;
	const char *err;
	int errline;
};

static int meta(char c) { return c == ' ' || c == '\t' || c == '\n' || c == ';' || c == '&' || c == '|' || c == '<' || c == '>' || c == '(' || c == ')' || !c; }

static void lex(struct p *P, struct tok *t)
{
	const char *s = P->s;
	size_t i = P->i;
	for (;;) {                      /* blanks, \<newline>, comments */
		if (s[i] == ' ' || s[i] == '\t') { i++; continue; }
		if (s[i] == '\\' && s[i + 1] == '\n') { i += 2; P->line++; continue; }
		if (s[i] == '#') { while (s[i] && s[i] != '\n') i++; continue; }
		break;
	}
	t->line = P->line;
	t->text = 0;
	char c = s[i];
	if (!c) { t->type = T_EOF; P->i = i; return; }
	if (c == '\\' && !s[i + 1]) { t->type = T_MORE; P->i = i; return; }
	if (c == '\n') { t->type = T_NL; P->i = i + 1; P->line++; return; }
	if (c == ';') { t->type = T_SEMI; P->i = i + 1; return; }
	if (c == '&') { t->type = s[i + 1] == '&' ? T_AND : T_AMP; P->i = i + (t->type == T_AND ? 2 : 1); return; }
	if (c == '|') { t->type = s[i + 1] == '|' ? T_OR : T_PIPE; P->i = i + (t->type == T_OR ? 2 : 1); return; }
	if (c == '(' || c == ')') { t->type = T_BAD; t->text = "( ) are not in this sh"; P->i = i + 1; return; }
	/* a redirection: [digits](< | > | >> | >&digits) */
	size_t j = i;
	int fd = -1;
	while (s[j] >= '0' && s[j] <= '9') j++;
	if (j > i && j - i < 3 && (s[j] == '<' || s[j] == '>')) { fd = atoi(s + i); i = j; c = s[i]; }
	if (c == '<' || c == '>') {
		t->type = T_REDIR;
		t->fd = fd >= 0 ? fd : c == '<' ? 0 : 1;
		t->op = c;
		i++;
		if (c == '>' && s[i] == '>') { t->op = 'A'; i++; }
		else if (s[i] == '&') {
			i++;
			size_t k = i;
			while (s[k] >= '0' && s[k] <= '9') k++;
			if (k == i || k - i > 2 || !meta(s[k])) { t->type = T_BAD; t->text = "&N after < or > wants a number"; P->i = k; return; }
			t->op = 'D';
			t->dup = atoi(s + i);
			i = k;
		}
		P->i = i;
		return;
	}
	/* a word, as written; \<newline> is dropped */
	char *w = P->w;
	size_t n = 0;
	while (!meta(s[i])) {
		if (s[i] == '\\') {
			if (!s[i + 1]) { t->type = T_MORE; P->i = i; return; }
			if (s[i + 1] == '\n') { i += 2; P->line++; continue; }
			w[n++] = s[i++];
			w[n++] = s[i++];
			continue;
		}
		if (s[i] == '\'' || s[i] == '"') {
			char q = s[i];
			w[n++] = s[i++];
			for (;;) {
				if (!s[i]) { t->type = T_MORE; P->i = i; return; }
				if (q == '"' && s[i] == '\\' && s[i + 1]) {
					if (s[i + 1] == '\n') { i += 2; P->line++; continue; }
					w[n++] = s[i++];
					w[n++] = s[i++];
					continue;
				}
				if (s[i] == '\n') P->line++;
				if (s[i] == q) break;
				w[n++] = s[i++];
			}
			w[n++] = s[i++];
			continue;
		}
		if (s[i] == '`') { t->type = T_BAD; t->text = "` ` is not in this sh"; P->i = i + 1; return; }
		if (s[i] == '$' && s[i + 1] == '(') { t->type = T_BAD; t->text = "$( ) is not in this sh"; P->i = i + 2; return; }
		w[n++] = s[i++];
	}
	t->type = T_WORD;
	t->text = sh_strndup(P->ar, w, n);
	if (!t->text) { t->type = T_BAD; t->text = "out of memory"; }
	P->i = i;
}

static struct tok *peek(struct p *P)
{
	if (!P->have) { lex(P, &P->t); P->have = 1; }
	return &P->t;
}
static void next(struct p *P) { P->have = 0; }

static void fail(struct p *P, int status, const char *msg, int line)
{
	if (P->status != SH_OK) return;
	P->status = status;
	P->err = msg;
	P->errline = line;
}

/* a token that cannot be here: SH_MORE at the end of the text, else a syntax error */
static void unexpected(struct p *P)
{
	struct tok *t = peek(P);
	if (t->type == T_EOF || t->type == T_MORE) { fail(P, SH_MORE, "the text ends too early", t->line); return; }
	if (t->type == T_BAD) { fail(P, SH_ERR, t->text, t->line); return; }
	static const char *const name[] = { "a word", "a new line", "", ";", "&", "&&", "||", "|", "a redirection" };
	static char msg[64];
	const char *what = t->type == T_WORD ? t->text : name[t->type];
	size_t k = strlen(what) > 40 ? 40 : strlen(what);
	memcpy(msg, "unexpected ", 11);
	memcpy(msg + 11, what, k);
	msg[11 + k] = 0;
	fail(P, SH_ERR, msg, t->line);
}

static int is_word(struct p *P, const char *w) { struct tok *t = peek(P); return t->type == T_WORD && !strcmp(t->text, w); }
static int reserved(const char *w)
{
	static const char *const r[] = { "if", "then", "elif", "else", "fi", "while", "do", "done", "for", "in", "!", 0 };
	for (int k = 0; r[k]; k++) if (!strcmp(r[k], w)) return 1;
	return 0;
}
/* the words that end a list: then elif else fi do done */
static int closes(struct p *P)
{
	struct tok *t = peek(P);
	if (t->type != T_WORD) return 0;
	static const char *const r[] = { "then", "elif", "else", "fi", "do", "done", 0 };
	for (int k = 0; r[k]; k++) if (!strcmp(r[k], t->text)) return 1;
	return 0;
}
static void blank_lines(struct p *P) { while (peek(P)->type == T_NL) next(P); }

static struct sh_node *node(struct p *P, int type, int line)
{
	static struct sh_node junk;             /* no memory: told, the tree is not used */
	struct sh_node *n = sh_alloc(P->ar, sizeof *n);
	if (!n) { fail(P, SH_ERR, "out of memory", line); n = &junk; }
	memset(n, 0, sizeof *n);
	n->type = type;
	n->line = line;
	return n;
}

static struct sh_node *list(struct p *P);
static int expect(struct p *P, const char *w)
{
	if (P->status) return 0;
	blank_lines(P);
	if (is_word(P, w)) { next(P); return 1; }
	unexpected(P);
	return 0;
}
static struct sh_node *body(struct p *P)        /* a list that must not be empty */
{
	struct sh_node *n = list(P);
	if (!n && !P->status) unexpected(P);
	return n;
}

/* words[n] = w; 0, or -1 told */
static int push_word(struct p *P, int n, const char *w, int line)
{
	if (n == SH_MAXARGS) { fail(P, SH_ERR, "too many words", line); return -1; }
	if (n == P->wcap) {
		int cap = P->wcap ? P->wcap * 2 : 16;
		const char **v = realloc(P->wv, sizeof *v * (size_t)cap);
		if (!v) { fail(P, SH_ERR, "out of memory", line); return -1; }
		P->wv = v;
		P->wcap = cap;
	}
	P->wv[n] = w;
	return 0;
}
static const char **words_copy(struct p *P, int n)
{
	static const char *junk[1];
	const char **v = sh_alloc(P->ar, sizeof *v * (size_t)(n + 1));
	if (!v) { fail(P, SH_ERR, "out of memory", 0); return junk; }
	if (n) memcpy(v, P->wv, sizeof *v * (size_t)n);
	v[n] = 0;
	return v;
}

static struct sh_node *simple(struct p *P)
{
	int line = peek(P)->line;
	int n = 0;
	struct sh_redir *first = 0, **tail = &first;
	for (;;) {
		struct tok *t = peek(P);
		if (t->type == T_WORD) {
			if (push_word(P, n, t->text, t->line)) return 0;
			n++;
			next(P);
		} else if (t->type == T_REDIR) {
			static struct sh_redir junk;
			struct sh_redir *r = sh_alloc(P->ar, sizeof *r);
			if (!r) { fail(P, SH_ERR, "out of memory", t->line); r = &junk; }
			memset(r, 0, sizeof *r);
			r->fd = t->fd;
			r->op = t->op;
			r->dup = t->dup;
			next(P);
			if (r->op != 'D') {
				if (peek(P)->type == T_MORE) { unexpected(P); return 0; }
				if (peek(P)->type != T_WORD) { fail(P, SH_ERR, "a redirection wants a file name", peek(P)->line); return 0; }
				r->word = peek(P)->text;
				next(P);
			}
			*tail = r;
			tail = &r->next;
		} else break;
	}
	if (!n && !first) { unexpected(P); return 0; }
	struct sh_node *c = node(P, N_CMD, line);
	c->argc = n;
	c->argv = words_copy(P, n);
	c->redir = first;
	return c;
}

static struct sh_node *if_rest(struct p *P, int line)   /* after 'if' or 'elif' */
{
	struct sh_node *n = node(P, N_IF, line);
	n->a = body(P);
	if (!expect(P, "then")) return 0;
	n->b = body(P);
	if (P->status) return 0;
	blank_lines(P);
	if (is_word(P, "elif")) {
		int l = peek(P)->line;
		next(P);
		if (++P->depth > SH_DEPTH) { fail(P, SH_ERR, "nested too deep", l); return 0; }
		n->c = if_rest(P, l);
		P->depth--;
		return P->status ? 0 : n;
	}
	if (is_word(P, "else")) { next(P); n->c = body(P); }
	if (!expect(P, "fi")) return 0;
	return n;
}

static struct sh_node *command(struct p *P)
{
	struct tok *t = peek(P);
	if (t->type != T_WORD) { unexpected(P); return 0; }
	int line = t->line;
	if (!strcmp(t->text, "if") || !strcmp(t->text, "while") || !strcmp(t->text, "for")) {
		if (++P->depth > SH_DEPTH) { fail(P, SH_ERR, "nested too deep", line); return 0; }
		struct sh_node *n = 0;
		char k = t->text[0];
		next(P);
		if (k == 'i') n = if_rest(P, line);
		else if (k == 'w') {
			n = node(P, N_WHILE, line);
			n->a = body(P);
			if (expect(P, "do")) { n->b = body(P); expect(P, "done"); }
		} else {
			n = node(P, N_FOR, line);
			struct tok *v = peek(P);
			if (v->type != T_WORD || !sh_is_name(v->text, strlen(v->text))) { unexpected(P); return 0; }
			n->var = v->text;
			next(P);
			blank_lines(P);
			if (is_word(P, "in")) {
				int c = 0;
				n->in = 1;
				next(P);
				while (peek(P)->type == T_WORD) {
					if (push_word(P, c, peek(P)->text, line)) return 0;
					c++;
					next(P);
				}
				if (peek(P)->type != T_SEMI && peek(P)->type != T_NL) { unexpected(P); return 0; }
				next(P);
				n->nwords = c;
				n->words = words_copy(P, c);
			} else if (peek(P)->type == T_SEMI) next(P);
			if (expect(P, "do")) { n->b = body(P); expect(P, "done"); }
		}
		P->depth--;
		if (P->status) return 0;
		t = peek(P);              /* a compound command ends here: no words or redirections after it */
		if (t->type == T_WORD || t->type == T_REDIR) { unexpected(P); return 0; }
		return n;
	}
	if (reserved(t->text)) { unexpected(P); return 0; }
	return simple(P);
}

static struct sh_node *pipeline(struct p *P)
{
	if (is_word(P, "!")) {
		int line = peek(P)->line;
		next(P);
		if (is_word(P, "!")) { unexpected(P); return 0; }
		struct sh_node *n = node(P, N_NOT, line);
		n->a = pipeline(P);
		return P->status ? 0 : n;
	}
	struct sh_node *first = command(P);
	if (P->status) return 0;
	if (peek(P)->type != T_PIPE) return first;
	if (first->type != N_CMD) { fail(P, SH_ERR, "if / while / for cannot be in a pipeline (no fork)", first->line); return 0; }
	struct sh_node *head = node(P, N_PIPE, first->line), *cur = head;
	head->a = first;
	while (peek(P)->type == T_PIPE) {
		next(P);
		blank_lines(P);
		struct sh_node *c = command(P);
		if (P->status) return 0;
		if (c->type != N_CMD) { fail(P, SH_ERR, "if / while / for cannot be in a pipeline (no fork)", c->line); return 0; }
		struct sh_node *n = node(P, N_PIPE, c->line);
		n->a = c;
		cur->b = n;
		cur = n;
	}
	return head;
}

static struct sh_node *and_or(struct p *P)
{
	struct sh_node *l = pipeline(P);
	while (!P->status && (peek(P)->type == T_AND || peek(P)->type == T_OR)) {
		int type = peek(P)->type == T_AND ? N_AND : N_OR, line = peek(P)->line;
		next(P);
		blank_lines(P);
		struct sh_node *r = pipeline(P);
		if (P->status) return 0;
		struct sh_node *n = node(P, type, line);
		n->a = l;
		n->b = r;
		l = n;
	}
	return P->status ? 0 : l;
}

/* and_or's to the end of the text or a closing word; NULL: none */
static struct sh_node *list(struct p *P)
{
	struct sh_node *first = 0, **slot = &first;
	for (;;) {
		blank_lines(P);
		struct tok *t = peek(P);
		if (t->type == T_EOF || closes(P)) break;
		if (t->type == T_MORE) { fail(P, SH_MORE, "the text ends too early", t->line); return 0; }
		struct sh_node *a = and_or(P);
		if (P->status) return 0;
		t = peek(P);
		if (t->type == T_AMP) {
			struct sh_node *b = node(P, N_BG, t->line);
			b->a = a;
			a = b;
		}
		struct sh_node *s = node(P, N_SEQ, a->line);
		s->a = a;
		*slot = s;
		slot = &s->b;
		if (t->type == T_AMP || t->type == T_SEMI || t->type == T_NL) { next(P); continue; }
		if (t->type == T_EOF || closes(P)) break;
		unexpected(P);
		return 0;
	}
	if (!first) return 0;
	/* a single and_or needs no SEQ around it */
	if (!first->b) return first->a;
	/* the last SEQ of a chain: its 'a' alone */
	struct sh_node *s = first;
	while (s->b && s->b->b) s = s->b;
	if (s->b) s->b = s->b->a;
	return first;
}

int sh_parse(const char *src, struct sh_arena *ar, struct sh_node **out, const char **err, int *line)
{
	struct p P;
	memset(&P, 0, sizeof P);
	P.s = src;
	P.line = 1;
	P.ar = ar;
	P.w = malloc(strlen(src) + 1);
	if (!P.w) { *out = 0; if (err) *err = "out of memory"; if (line) *line = 0; return SH_ERR; }
	struct sh_node *n = list(&P);
	if (!P.status && peek(&P)->type != T_EOF) unexpected(&P);   /* a closing word at the top */
	free(P.w);
	free(P.wv);
	*out = P.status ? 0 : n;
	if (err) *err = P.err;
	if (line) *line = P.errline;
	return P.status;
}
