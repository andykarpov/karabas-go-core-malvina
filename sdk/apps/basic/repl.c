/* Malvina OS: BASIC's dialogue (О10.2, docs/BASIC.md 9): basic without a file. A line runs at once; a block (IF,
 * FOR, SUB ...) or a line ending in " _" reads on ("... ") until it is whole. The session keeps its names (R.g)
 * and its subprograms: their texts are put before every piece (translated again: they are short), so a piece may
 * call them and they see the names said before them. EXIT or the end of the input (Ctrl+D) ends it; END n too,
 * with its code; RUN "file.bas" runs a program in a Lua of its own and comes back. No OS calls here: the same
 * file is tested on the PC (tests/o10lang). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "lua.h"
#include "lauxlib.h"
#include "basic.h"

#define T(id, en) basic_text(id, en)
#define LINE 512

struct text { char *p; size_t n, cap; };
static int add(struct text *t, const char *s, size_t n)
{
	if (t->n + n + 1 > t->cap) {
		size_t c = t->cap ? t->cap * 2 : 1024;
		while (c < t->n + n + 1) c *= 2;
		char *q = realloc(t->p, c);
		if (!q) return -1;
		t->p = q;
		t->cap = c;
	}
	memcpy(t->p + t->n, s, n);
	t->n += n;
	t->p[t->n] = 0;
	return 0;
}

/* the subprograms said so far: each one's name (lower case) and text */
#define SUBS 64
static struct sub { char name[64]; char *text; } subs[SUBS];
static int nsubs;

/* the first word of a piece, lower case, and the next one (SUB name) */
static const char *word(const char *s, char *w, size_t n)
{
	while (*s == ' ' || *s == '\t') s++;
	size_t k = 0;
	while (*s && *s != ' ' && *s != '\t' && *s != '(' && *s != '\n' && *s != '\r' && *s != ':') {
		if (k + 1 < n) w[k++] = (char)(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
		s++;
	}
	w[k] = 0;
	return s;
}
static int lines_of(const char *s)
{
	int n = 0;
	for (; *s; s++) n += *s == '\n';
	return n;
}
static int ends_continued(const char *s)       /* the last line ends in " _" */
{
	size_t n = strlen(s);
	while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) n--;
	return n >= 2 && s[n - 1] == '_' && (s[n - 2] == ' ' || s[n - 2] == '\t');
}

/* RUN "file": the program in a Lua of its own */
static int run_file(const char *line)
{
	const char *a = strchr(line, '"'), *b = a ? strchr(a + 1, '"') : NULL;
	if (!a || !b) { fprintf(stderr, "%s\n", T(40, "RUN \"file.bas\"")); return 1; }
	char path[256];
	snprintf(path, sizeof path, "%.*s", (int)(b - a - 1), a + 1);
	FILE *f = fopen(path, "rb");
	if (!f) { fprintf(stderr, T(15, "no file \"%s\""), path); fputc('\n', stderr); return 1; }
	struct text src = { 0 };
	char buf[512];
	size_t n;
	int bad = 0;
	while ((n = fread(buf, 1, sizeof buf, f)) > 0) if (add(&src, buf, n) < 0) bad = 1;
	fclose(f);
	if (bad || !src.p) { free(src.p); fprintf(stderr, "%s\n", T(6, "out of memory")); return 1; }
	lua_State *L = bsys_newstate();
	if (!L) { free(src.p); fprintf(stderr, "%s\n", T(6, "out of memory")); return 1; }
	char *argv[] = { path, NULL };
	int code = bas_run(L, path, src.p, 1, argv);
	bsys_close(L);
	free(src.p);
	return code;
}

int bas_repl(lua_State *L)
{
	char *argv[] = { "basic", NULL };
	bas_open(L, 1, argv);
	struct text names = { 0 }, piece = { 0 }, all = { 0 };
	char line[LINE];
	int code = 0;
	add(&names, "", 0);
	for (;;) {
		int r = bsys_readline(line, sizeof line, piece.n ? "... " : "> ");
		if (r < 0) { piece.n = 0; continue; }       /* Ctrl+C: the piece is dropped */
		if (r == 0) { if (piece.n) fputc('\n', stdout); break; }
		char w[64], w2[64];
		const char *rest = word(line, w, sizeof w);
		if (!piece.n) {
			word(rest, w2, sizeof w2);
			if (!strcmp(w, "exit") && !w2[0]) break;
			if (!strcmp(w, "run") && strchr(rest, '"')) { run_file(rest); continue; }
			if (!w[0] && !strchr(line, '\'')) continue;
		}
		if (add(&piece, line, strlen(line)) < 0) { fprintf(stderr, "%s\n", T(6, "out of memory")); piece.n = 0; continue; }
		if (piece.n && piece.p[piece.n - 1] != '\n') add(&piece, "\n", 1);
		if (ends_continued(piece.p)) continue;
		/* the subprograms before the piece (a SUB said again: without its old text) */
		const char *q = word(piece.p, w, sizeof w);
		int def = !strcmp(w, "sub") || !strcmp(w, "function");
		w2[0] = 0;
		if (def) word(q, w2, sizeof w2);
		all.n = 0;
		add(&all, "", 0);
		for (int i = 0; i < nsubs; i++) if (strcmp(subs[i].name, w2)) add(&all, subs[i].text, strlen(subs[i].text));
		int line0 = lines_of(all.p);
		add(&all, piece.p, piece.n);
		struct tr_out o;
		if (tr_translate(all.p, TR_REPL, names.p, &o) < 0) {
			if (o.incomplete) continue;              /* a block not closed yet */
			if (o.err_line > line0 && lines_of(piece.p) > 1) fprintf(stderr, "%d: %s\n", o.err_line - line0, o.err);
			else fprintf(stderr, "%s\n", o.err);
			piece.n = 0;
			continue;
		}
		names.n = 0;
		add(&names, o.names, strlen(o.names));
		/* a SUB / FUNCTION: kept (said again: the new text) */
		if (def) {
			int i = 0;
			while (i < nsubs && strcmp(subs[i].name, w2)) i++;
			if (i == SUBS) fprintf(stderr, "%s\n", T(41, "too many subprograms"));
			else {
				char *t = malloc(piece.n + 1);
				if (t) {
					memcpy(t, piece.p, piece.n + 1);
					if (i == nsubs) nsubs++;
					else free(subs[i].text);
					snprintf(subs[i].name, sizeof subs[i].name, "%s", w2);
					subs[i].text = t;
				}
			}
		}
		int ended;
		int c = bas_exec(L, NULL, &o, lines_of(piece.p) > 1 ? line0 : 1 << 30, &ended);   /* one line: no number */
		tr_free(&o);
		piece.n = 0;
		if (ended) { code = c; break; }
	}
	for (int i = 0; i < nsubs; i++) free(subs[i].text);
	nsubs = 0;
	free(names.p);
	free(piece.p);
	free(all.p);
	return code;
}
