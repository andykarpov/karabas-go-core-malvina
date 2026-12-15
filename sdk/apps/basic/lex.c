/* Malvina OS BASIC: the tokens (docs/BASIC.md 1). No OS calls. */
#include <string.h>
#include "basic.h"

void lex_init(struct lex *x, const char *src)
{
	memset(x, 0, sizeof *x);
	x->src = x->p = src;
	x->line = x->nextline = 1;
	if (src[0] == '#' && src[1] == '!')             /* #!/disk/System/Bin/basic */
		while (*x->p && *x->p != '\n') x->p++;
}

static int alpha(const unsigned char *p)            /* bytes of a letter at p: Latin, _, Cyrillic; 0: not one */
{
	if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '_') return 1;
	if ((p[0] == 0xD0 && p[1] >= 0x80 && p[1] <= 0xBF) || (p[0] == 0xD1 && p[1] >= 0x80 && p[1] <= 0x9F)) return 2;
	return 0;
}

static void bad(struct lex *x, int id, const char *what)
{
	x->kind = TK_BAD;
	x->badid = id;
	x->bad = what;
}

/* the rest of the line is spaces or a comment */
static int line_ends(const char *p)
{
	while (*p == ' ' || *p == '\t' || *p == '\r') p++;
	return !*p || *p == '\n' || *p == '\'';
}

static void skip_comment(struct lex *x)
{
	while (*x->p && *x->p != '\n') x->p++;
}

void lex_next(struct lex *x)
{
again:
	while (*x->p == ' ' || *x->p == '\t' || *x->p == '\r') x->p++;
	x->line = x->nextline;
	x->s = x->p;
	x->len = 0;
	x->isfloat = 0;
	const unsigned char *p = (const unsigned char *)x->p;
	if (!*p) { x->kind = TK_EOF; return; }
	if (*p == '\n') {
		x->kind = TK_NL;
		x->p++;
		x->len = 1;
		x->nextline++;
		return;
	}
	if (*p == '\'') { skip_comment(x); goto again; }
	if ((*p >= '0' && *p <= '9') || (*p == '.' && p[1] >= '0' && p[1] <= '9')) {
		while (*p >= '0' && *p <= '9') p++;
		if (*p == '.') { x->isfloat = 1; p++; while (*p >= '0' && *p <= '9') p++; }
		if ((*p == 'e' || *p == 'E') && ((p[1] >= '0' && p[1] <= '9') ||
		    ((p[1] == '+' || p[1] == '-') && p[2] >= '0' && p[2] <= '9'))) {
			x->isfloat = 1;
			p += 2;
			while (*p >= '0' && *p <= '9') p++;
		}
		if (alpha(p)) { x->p = (const char *)p; bad(x, 57, "a number runs into a name"); return; }
		x->kind = TK_NUM;
		x->len = (int)((const char *)p - x->s);
		x->p = (const char *)p;
		return;
	}
	if (*p == '&' && (p[1] == 'h' || p[1] == 'H' || p[1] == 'b' || p[1] == 'B')) {
		int hex = p[1] == 'h' || p[1] == 'H';
		const unsigned char *q = p + 2;
		while ((*q >= '0' && *q <= '1') || (hex && ((*q >= '2' && *q <= '9') || (*q >= 'a' && *q <= 'f') || (*q >= 'A' && *q <= 'F')))) q++;
		if (q > p + 2) {
			if (alpha(q) || (*q >= '0' && *q <= '9')) { x->p = (const char *)q; bad(x, 58, "a bad digit in a number"); return; }
			x->kind = TK_NUM;
			x->len = (int)((const char *)q - x->s);
			x->p = (const char *)q;
			return;
		}
	}
	if (*p == '"') {
		p++;
		for (;;) {
			if (!*p || *p == '\n') { x->p = (const char *)p; bad(x, 59, "the string has no closing quote"); return; }
			if (*p == '"') {
				if (p[1] == '"') { p += 2; continue; }
				p++;
				break;
			}
			p++;
		}
		x->kind = TK_STR;
		x->len = (int)((const char *)p - x->s);
		x->p = (const char *)p;
		return;
	}
	if (alpha(p)) {
		int n = 0;
		for (;;) {
			int k = alpha(p);
			if (!k && *p >= '0' && *p <= '9') k = 1;
			if (!k) break;
			if (n + k >= (int)sizeof x->id - 2) { x->p = (const char *)p; bad(x, 60, "the name is too long"); return; }
			if (k == 1) x->id[n++] = (char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
			else {                                  /* Cyrillic: А-П -> а-п, Р-Я -> р-я, Ё -> ё */
				unsigned a = p[0], b = p[1];
				if (a == 0xD0 && b >= 0x90 && b <= 0x9F) b += 0x20;
				else if (a == 0xD0 && b >= 0xA0 && b <= 0xAF) { a = 0xD1; b -= 0x20; }
				else if (a == 0xD0 && b == 0x81) { a = 0xD1; b = 0x91; }
				x->id[n++] = (char)a;
				x->id[n++] = (char)b;
			}
			p += k;
		}
		if (*p == '$') { x->id[n++] = '$'; p++; }
		x->id[n] = 0;
		x->p = (const char *)p;
		x->len = (int)((const char *)p - x->s);
		if (!strcmp(x->id, "rem")) { skip_comment(x); goto again; }
		if (!strcmp(x->id, "_") && line_ends(x->p)) {  /* " _" at the end: the line goes on */
			skip_comment(x);
			if (*x->p == '\n') { x->p++; x->nextline++; }
			goto again;
		}
		x->kind = TK_ID;
		return;
	}
	x->kind = TK_OP;
	x->len = 1;
	x->op = *p;
	if (*p == '<' && p[1] == '=') { x->op = OP_LE; x->len = 2; }
	else if (*p == '>' && p[1] == '=') { x->op = OP_GE; x->len = 2; }
	else if (*p == '<' && p[1] == '>') { x->op = OP_NE; x->len = 2; }
	else if (!strchr("+-*/\\^&=<>(),;:.#", *p)) {
		x->p += (*p & 0xC0) == 0xC0 ? ((*p & 0xE0) == 0xC0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : 4) : 1;
		bad(x, 61, "a character out of place");
		return;
	}
	x->p += x->len;
}
