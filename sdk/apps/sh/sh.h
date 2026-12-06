/* Malvina OS sh (О5.5): the shell's language - a small POSIX-like sh without fork (docs/OS-PLAN.md О5.5).
 * parse.c: a text -> a tree (no OS calls); expand.c: the words of a command -> argv (variables, quotes, field
 * splitting, names by pattern through glob.c). The runtime (sh.c) runs the tree with mv_exec and pipes. */
#ifndef SH_H
#define SH_H
#include <stddef.h>

#define SH_DEPTH 16                     /* nesting of if / while / for / ! in one text (the stack: no MMU) */
#define SH_MAXARGS 512                  /* the fields of one command after expansion */

enum { SH_OK = 0, SH_MORE = 1, SH_ERR = 2 };   /* SH_MORE: the text ends inside a quote / after | && || \ / in an if ... */

/* the memory of one parse (and of its expansions): freed at once */
struct sh_chunk;
struct sh_arena { struct sh_chunk *head; };
void *sh_alloc(struct sh_arena *a, size_t n);
char *sh_strndup(struct sh_arena *a, const char *s, size_t n);
void sh_arena_free(struct sh_arena *a);
size_t sh_arena_used(const struct sh_arena *a);     /* bytes taken from malloc */

/* a redirection: fd op word; op '<' '>' 'A' (>>) or 'D' (fd>&dup, word unused) */
struct sh_redir {
	struct sh_redir *next;
	int fd, dup;
	char op;
	const char *word;               /* raw: expanded when run */
};

enum { N_CMD, N_PIPE, N_AND, N_OR, N_SEQ, N_BG, N_NOT, N_IF, N_WHILE, N_FOR };
struct sh_node {
	int type, line;
	struct sh_node *a, *b, *c;      /* PIPE a | b (b: the rest); AND / OR / SEQ a op b; BG a &; NOT ! a;
	                                 * IF a then b else c (an elif: c is an IF); WHILE a do b; FOR do b */
	int argc;                       /* CMD: the raw words (quotes, $, \ as written) */
	const char **argv;
	struct sh_redir *redir;
	const char *var;                /* FOR: the name; words (raw), in: 0 = "$@" */
	int nwords, in;
	const char **words;
};

/* src: the whole text (lines joined by \n). SH_OK: *out the tree (NULL: nothing but blanks / comments);
 * SH_ERR: *err the message, *line its line */
int sh_parse(const char *src, struct sh_arena *ar, struct sh_node **out, const char **err, int *line);

/* expansion: what the shell knows */
struct sh_env {
	const char *(*get)(void *ctx, const char *name);       /* a variable or "?" "#" "$" "0".."9"; NULL: unset */
	int (*args)(void *ctx, const char *const **argv);       /* the positional parameters $1 ... */
	void *ctx;
};
/* words -> fields (NULL-terminated in *out); the count or -1 (*err: a message) */
int sh_expand(const char *const *words, int n, const struct sh_env *env, struct sh_arena *ar, char ***out, const char **err);
/* one word -> one string (a redirection's target, for's words use sh_expand): no splitting, no patterns */
char *sh_expand1(const char *word, const struct sh_env *env, struct sh_arena *ar, const char **err);

/* names of files by a pattern (\ quotes the next character): the matches, sorted, into out (up to max);
 * their count (0: none) */
int sh_glob(const char *pattern, struct sh_arena *ar, char **out, int max);

int sh_is_name(const char *s, size_t n);   /* [A-Za-z_][A-Za-z0-9_]* */
#endif
