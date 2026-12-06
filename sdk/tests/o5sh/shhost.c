/* О5.5 o5sh: the shell's language on the PC (apps/sh/parse.c, expand.c, glob.c): trees as text, fields of
 * words, names by pattern in a directory made here. tests/o5sh/sh.sh builds it and runs mutants of the files.
 *   shhost <a temporary directory> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "sh.h"

static int bad, n_ok;
static void eqs(const char *what, const char *got, const char *want)
{
	if (got && want && !strcmp(got, want)) { n_ok++; return; }
	printf("WRONG %s\n   got  %s\n   want %s\n", what, got ? got : "(null)", want ? want : "(null)");
	bad++;
}
static void eqi(const char *what, long got, long want)
{
	if (got == want) { n_ok++; return; }
	printf("WRONG %s: got %ld want %ld\n", what, got, want);
	bad++;
}

/* ---------------------------------------------------------------- a tree as text */
static char out[4096];
static size_t on;
static void o(const char *s) { size_t k = strlen(s); if (on + k < sizeof out) { memcpy(out + on, s, k); on += k; out[on] = 0; } }
static void dump(const struct sh_node *n)
{
	char b[16];
	if (!n) { o("-"); return; }
	switch (n->type) {
	case N_CMD:
		o("[");
		for (int i = 0; i < n->argc; i++) { if (i) o(" "); o(n->argv[i]); }
		for (const struct sh_redir *r = n->redir; r; r = r->next) {
			snprintf(b, sizeof b, " %d", r->fd);
			o(b);
			if (r->op == 'D') { snprintf(b, sizeof b, ">&%d", r->dup); o(b); continue; }
			o(r->op == '<' ? "<" : r->op == '>' ? ">" : ">>");
			o(r->word);
		}
		o("]");
		break;
	case N_PIPE: dump(n->a); for (n = n->b; n; n = n->b) { o(" | "); dump(n->a); } break;
	case N_AND: o("("); dump(n->a); o(" && "); dump(n->b); o(")"); break;
	case N_OR: o("("); dump(n->a); o(" || "); dump(n->b); o(")"); break;
	case N_SEQ: o("("); dump(n->a); o(" ; "); dump(n->b); o(")"); break;
	case N_BG: o("("); dump(n->a); o(" &)"); break;
	case N_NOT: o("(! "); dump(n->a); o(")"); break;
	case N_IF: o("if{"); dump(n->a); o("}then{"); dump(n->b); o("}else{"); dump(n->c); o("}"); break;
	case N_WHILE: o("while{"); dump(n->a); o("}do{"); dump(n->b); o("}"); break;
	case N_FOR:
		o("for "); o(n->var);
		if (n->in) { o(" in"); for (int i = 0; i < n->nwords; i++) { o(" "); o(n->words[i]); } }
		o(" {"); dump(n->b); o("}");
		break;
	}
}
static const char *tree(const char *src)
{
	struct sh_arena ar = { 0 };
	struct sh_node *n;
	const char *err;
	int line;
	on = 0;
	out[0] = 0;
	int r = sh_parse(src, &ar, &n, &err, &line);
	if (r == SH_MORE) o("MORE");
	else if (r == SH_ERR) { char b[96]; snprintf(b, sizeof b, "ERR %d: %s", line, err); o(b); }
	else dump(n);
	sh_arena_free(&ar);
	return out;
}
static void parse(const char *src, const char *want) { eqs(src, tree(src), want); }

/* ---------------------------------------------------------------- no memory: malloc / realloc of apps/sh fail
 * after `budget` calls (linked with --wrap; libc's own, as opendir's, are not counted) */
void *__real_malloc(size_t n);
void *__real_realloc(void *p, size_t n);
static long budget = -1;
void *__wrap_malloc(size_t n) { if (!budget) return 0; if (budget > 0) budget--; return __real_malloc(n); }
void *__wrap_realloc(void *p, size_t n) { if (!budget) return 0; if (budget > 0) budget--; return __real_realloc(p, n); }

/* ---------------------------------------------------------------- expansion */
static const char *args3[] = { "one", "two words", "" };
static int nargs = 3;
static const char *get(void *ctx, const char *name)
{
	(void)ctx;
	static const char *const v[][2] = {
		{ "X", "hello" }, { "SP", " a  b " }, { "E", "" }, { "HOME", "/home/me" }, { "STAR", "*.c" },
		{ "?", "3" }, { "0", "sh" }, { "Q", "it's" }, { 0, 0 } };
	for (int i = 0; v[i][0]; i++) if (!strcmp(v[i][0], name)) return v[i][1];
	return 0;
}
static int args(void *ctx, const char *const **v) { (void)ctx; *v = args3; return nargs; }
static const struct sh_env ENV = { get, args, 0 };

/* the fields of a command line (parsed: its words), as <a><b> */
static const char *fields(const char *line)
{
	struct sh_arena ar = { 0 };
	struct sh_node *n;
	const char *err;
	int l;
	on = 0;
	out[0] = 0;
	if (sh_parse(line, &ar, &n, &err, &l) != SH_OK || !n || n->type != N_CMD) { o("PARSE"); sh_arena_free(&ar); return out; }
	char **v;
	int c = sh_expand(n->argv, n->argc, &ENV, &ar, &v, &err);
	if (c < 0) { o("ERR "); o(err); }
	else for (int i = 0; i < c; i++) { o("<"); o(v[i]); o(">"); }
	sh_arena_free(&ar);
	return out;
}
static void expand(const char *line, const char *want) { eqs(line, fields(line), want); }

static void touch(const char *dir, const char *name)
{
	char p[512];
	snprintf(p, sizeof p, "%s/%s", dir, name);
	FILE *f = fopen(p, "w");
	if (f) fclose(f);
}

int main(int argc, char **argv)
{
	if (argc < 2) return 2;
	/* ------------------------------------------------ parse */
	parse("", "-");
	parse("  # only a comment\n\n", "-");
	parse("ls -l /disk", "[ls -l /disk]");
	parse("echo 'a b' \"c d\" e\\ f", "[echo 'a b' \"c d\" e\\ f]");
	parse("a | b | c", "[a] | [b] | [c]");
	parse("a && b || c", "(([a] && [b]) || [c])");
	parse("a; b & c", "([a] ; (([b] &) ; [c]))");
	parse("a &", "([a] &)");
	parse("a\nb\n", "([a] ; [b])");
	parse("cat < in > out 2>> err", "[cat 0<in 1>out 2>>err]");
	parse("cmd 2>&1 >f", "[cmd 2>&1 1>f]");
	parse("echo x>y", "[echo x 1>y]");
	parse("! a | b", "(! [a] | [b])");
	parse("if a; then b; fi", "if{[a]}then{[b]}else{-}");
	parse("if a\nthen b\nelif c; then d\nelse e\nfi", "if{[a]}then{[b]}else{if{[c]}then{[d]}else{[e]}}");
	parse("while a; do b; c; done", "while{[a]}do{([b] ; [c])}");
	parse("for f in *.c 'x y'; do cc $f; done", "for f in *.c 'x y' {[cc $f]}");
	parse("for f\ndo echo $f\ndone", "for f {[echo $f]}");
	parse("for f; do echo $f; done", "for f {[echo $f]}");
	parse("echo if then fi", "[echo if then fi]");
	parse("a # comment | b", "[a]");
	parse("echo a#b", "[echo a#b]");
	parse("echo a\\\nb", "[echo ab]");
	parse("if a; then\n  if b; then c; fi\nfi", "if{[a]}then{if{[b]}then{[c]}else{-}}else{-}");
	parse("a &&\nb", "([a] && [b])");
	parse("a |\n\nb", "[a] | [b]");
	/* the text ends early: more lines wanted */
	parse("echo 'abc", "MORE");
	parse("echo \"abc", "MORE");
	parse("echo abc\\", "MORE");
	parse("a |", "MORE");
	parse("a &&", "MORE");
	parse("a ||\n", "MORE");
	parse("if a; then b", "MORE");
	parse("if a; then b; else", "MORE");
	parse("while true", "MORE");
	parse("while a; do", "MORE");
	parse("for x in a b; do echo", "MORE");
	parse("for x", "MORE");
	parse("echo 'multi\nline'", "[echo 'multi\nline']");
	/* errors */
	parse("fi", "ERR 1: unexpected fi");
	parse("then", "ERR 1: unexpected then");
	parse("a ;; b", "ERR 1: unexpected ;");
	parse("| a", "ERR 1: unexpected |");
	parse("a && && b", "ERR 1: unexpected &&");
	parse("echo >", "ERR 1: a redirection wants a file name");
	parse("echo > ;", "ERR 1: a redirection wants a file name");
	parse("if a; then; fi", "ERR 1: unexpected ;");
	parse("if a; then b; fi c", "ERR 1: unexpected c");
	parse("if a; fi", "ERR 1: unexpected fi");
	parse("while a; done", "ERR 1: unexpected done");
	parse("for 1x in a; do b; done", "ERR 1: unexpected 1x");
	parse("echo $(ls)", "ERR 1: $( ) is not in this sh");
	parse("echo `ls`", "ERR 1: ` ` is not in this sh");
	parse("(a)", "ERR 1: ( ) are not in this sh");
	parse("a | if b; then c; fi", "ERR 1: if / while / for cannot be in a pipeline (no fork)");
	parse("if a; then b; fi | c", "ERR 1: if / while / for cannot be in a pipeline (no fork)");
	parse("in a", "ERR 1: unexpected in");
	parse("a\nb\n)", "ERR 3: ( ) are not in this sh");
	parse("! ! a", "ERR 1: unexpected !");
	parse("cmd 2>&x", "ERR 1: &N after < or > wants a number");
	{
		char deep[400] = "";
		for (int i = 0; i < SH_DEPTH; i++) strcat(deep, "if a; then ");
		strcat(deep, "b");
		for (int i = 0; i < SH_DEPTH; i++) strcat(deep, "; fi");
		eqi("16 nested ifs: fine", (long)strncmp(tree(deep), "if{", 3), 0);
		char deeper[440] = "if a; then ";
		strcat(deeper, deep);
		strcat(deeper, "; fi");
		eqs("17 nested ifs: an error, not a deep stack", tree(deeper), "ERR 1: nested too deep");
	}
	/* a big script: the words take what they need, not the rest of the text each */
	{
		size_t n = 200000;
		char *s = malloc(n + 1);
		for (size_t i = 0; i < n; i += 10) memcpy(s + i, "echo abc\n\n", 10);
		s[n] = 0;
		struct sh_arena ar = { 0 };
		struct sh_node *t;
		const char *err;
		int line;
		eqi("a script of 20000 lines", sh_parse(s, &ar, &t, &err, &line), SH_OK);
		eqi("  its memory: linear, under 250 bytes a command", sh_arena_used(&ar) < 20000 * 250, 1);
		sh_arena_free(&ar);
		free(s);
	}

	/* ------------------------------------------------ expansion */
	expand("echo a b", "<echo><a><b>");
	expand("echo $X ${X}x $Xx", "<echo><hello><hellox>");
	expand("echo \"$X world\"", "<echo><hello world>");
	expand("echo '$X' \\$X", "<echo><$X><$X>");
	expand("echo $SP", "<echo><a><b>");
	expand("echo \"$SP\"", "<echo>< a  b >");
	expand("echo x$SP", "<echo><x><a><b>");
	expand("echo $E", "<echo>");
	expand("echo \"$E\" '' \"\"", "<echo><><><>");
	expand("echo a$E", "<echo><a>");
	expand("echo $NONE.", "<echo><.>");
	expand("echo $? $0 $# $1", "<echo><3><sh><3><one>");
	expand("echo $2", "<echo><two><words>");
	expand("echo \"$2\"", "<echo><two words>");
	expand("echo \"$@\"", "<echo><one><two words><>");
	expand("echo $@", "<echo><one><two><words>");
	expand("echo \"$*\"", "<echo><one two words >");
	expand("echo \"a$@b\"", "<echo><aone><two words><b>");
	expand("echo ~ ~/x a~ '~'", "<echo></home/me></home/me/x><a~><~>");
	expand("echo \"a\\\"b\" \"\\$\" \"\\x\"", "<echo><a\"b><$><\\x>");
	expand("echo $Q", "<echo><it's>");
	expand("echo $", "<echo><$>");
	expand("echo ${X", "ERR bad ${...}");
	expand("echo ${1x}", "ERR bad ${...}");
	expand("echo ${10}", "<echo>");
	expand("echo \"\"x", "<echo><x>");
	{
		nargs = 0;
		expand("echo \"$@\"", "<echo>");
		expand("echo \"$@\" ''", "<echo><>");
		nargs = 3;
	}

	/* ------------------------------------------------ names by pattern */
	const char *dir = argv[1];
	if (chdir(dir)) { printf("WRONG chdir %s\n", dir); return 1; }
	mkdir("sub", 0755);
	mkdir("sub2", 0755);
	touch(".", "a.c"); touch(".", "b.c"); touch(".", "c.h"); touch(".", ".hidden.c"); touch(".", "x*y");
	touch(".", "sub/one.c"); touch(".", "sub/two.txt"); touch(".", "sub2/three.c");
	expand("ls *.c", "<ls><a.c><b.c>");
	expand("ls ?.?", "<ls><a.c><b.c><c.h>");
	expand("ls [ab].c", "<ls><a.c><b.c>");
	expand("ls .*.c", "<ls><.hidden.c>");
	expand("ls *.zz", "<ls><*.zz>");
	expand("ls '*.c' \"*.c\" \\*.c", "<ls><*.c><*.c><*.c>");
	expand("ls x\\*y x*y", "<ls><x*y><x*y>");
	touch(".", "q*1"); touch(".", "q*2"); touch(".", "qx");
	expand("ls q'*'*", "<ls><q*1><q*2>");
	expand("ls */*.c", "<ls><sub/one.c><sub2/three.c>");
	expand("ls sub*/", "<ls><sub/><sub2/>");
	expand("ls sub/*", "<ls><sub/one.c><sub/two.txt>");
	expand("ls $STAR", "<ls><a.c><b.c>");
	expand("ls \"$STAR\"", "<ls><*.c>");
	expand("ls */Makefile", "<ls><*/Makefile>");
	{
		char p[300];
		snprintf(p, sizeof p, "ls %s/sub/*.txt", dir);
		char w[300];
		snprintf(w, sizeof w, "<ls><%s/sub/two.txt>", dir);
		expand(p, w);
	}

	/* no memory at each step in turn: "out of memory", never a crash, until it all fits */
	{
		static const char src[] = "for f in a b; do if x && y || ! z; then ls -l > /o 2>&1 < /i | wc; fi; done &\nwhile a; do b; done";
		static const char line[] = "ls $SP \"$@\" ~/x q* 'it''s' \"$X\"";
		char full[600], fullx[600];
		snprintf(full, sizeof full, "%s", tree(src));
		snprintf(fullx, sizeof fullx, "%s", fields(line));
		int steps = 0, wrongs = 0;
		for (long k = 0; k < 200; k++) {
			budget = k;
			const char *t = tree(src);
			budget = -1;
			if (!strcmp(t, full)) break;
			steps++;
			if (!strstr(t, "out of memory")) { if (!wrongs++) printf("no memory at %ld: '%s'\n", k, t); }
		}
		for (long k = 0; k < 200; k++) {
			budget = k;
			const char *t = fields(line);
			budget = -1;
			if (!strcmp(t, fullx)) break;
			steps++;
			if (strcmp(t, "ERR out of memory") && strcmp(t, "PARSE")) { if (!wrongs++) printf("no memory at %ld: '%s'\n", k, t); }
		}
		eqi("no memory at each step: told, no crash", wrongs, 0);
		eqi("  steps tried", steps > 5, 1);
	}

	printf("sh: %d checks ok, %d WRONG\n", n_ok, bad);
	return bad ? 1 : 0;
}
