/* Н3.2 Audius: the streaming JSON scanner (aujson.h). karabas: karabas-audius 1863bce src/json.c, its states kept. */
#include <string.h>
#include "aujson.h"

enum { S_WS, S_STR, S_ESC, S_HEX, S_BARE, S_SKIP };

void aj_init(struct aj *j, aj_cb cb, aj_want want, void *user)
{
	memset(j, 0, sizeof *j);
	j->cb = cb;
	j->want = want;
	j->user = user;
	j->st = S_WS;
}

void aj_long(struct aj *j, char *buf, size_t max)
{
	j->lbuf = buf;
	j->lmax = max;
	if (buf) buf[0] = 0;
}

static void long_put(struct aj *j, uint8_t c)
{
	if (j->llen < j->lmax) j->lbuf[j->llen++] = (char)c;
	else j->lcut = 1;
}

/* a byte c that does not fit: the value is cut; when c continues a character, that character's head goes too */
static void overflow(struct aj *j, uint8_t c)
{
	size_t n = j->vlen;
	j->cut = 1;
	if ((c & 0xC0) != 0x80) return;
	while (n && ((uint8_t)j->dst[n - 1] & 0xC0) == 0x80) n--;
	if (n && ((uint8_t)j->dst[n - 1] & 0xC0) == 0xC0) n--;
	j->vlen = n;
}

static void put_byte(struct aj *j, uint8_t c)
{
	if (j->cut) return;
	if (j->vlen < j->dmax) j->dst[j->vlen++] = (char)c;
	else overflow(j, c);
}

static void put_cp(struct aj *j, uint32_t c)
{
	uint8_t b[4];
	size_t n;
	if (c < 0x80) { b[0] = (uint8_t)c; n = 1; }
	else if (c < 0x800) { b[0] = (uint8_t)(0xC0 | c >> 6); b[1] = (uint8_t)(0x80 | (c & 0x3F)); n = 2; }
	else if (c < 0x10000) {
		b[0] = (uint8_t)(0xE0 | c >> 12); b[1] = (uint8_t)(0x80 | (c >> 6 & 0x3F)); b[2] = (uint8_t)(0x80 | (c & 0x3F)); n = 3;
	} else {
		b[0] = (uint8_t)(0xF0 | c >> 18); b[1] = (uint8_t)(0x80 | (c >> 12 & 0x3F));
		b[2] = (uint8_t)(0x80 | (c >> 6 & 0x3F)); b[3] = (uint8_t)(0x80 | (c & 0x3F)); n = 4;
	}
	if (j->cut) return;
	if (n > j->dmax - j->vlen) { j->cut = 1; return; }   /* whole characters only */
	memcpy(j->dst + j->vlen, b, n);
	j->vlen += n;
}

static void open_c(struct aj *j, int arr)
{
	if (j->depth == AJ_DEPTH) { j->err = 1; return; }
	j->depth++;
	j->arr[j->depth] = (uint8_t)arr;
	j->cb(j, arr ? AJ_ARR_START : AJ_OBJ_START);
	j->want_key = !arr;
}

static void close_c(struct aj *j, int arr)
{
	if (!j->depth || j->arr[j->depth] != arr) { j->err = 1; return; }
	j->cb(j, arr ? AJ_ARR_END : AJ_OBJ_END);
	j->depth--;
	j->want_key = 0;
}

static void bare_done(struct aj *j)
{
	char *v = j->val;
	v[j->vlen] = 0;
	if (!strcmp(v, "true")) j->cb(j, AJ_TRUE);
	else if (!strcmp(v, "false")) j->cb(j, AJ_FALSE);
	else if (!strcmp(v, "null")) j->cb(j, AJ_NULL);
	else j->cb(j, AJ_NUMBER);
}

static void value_starts(struct aj *j)  /* an array item has no key */
{
	if (j->arr[j->depth]) j->key[j->depth + 1][0] = 0;
	j->vlen = 0;
	j->cut = 0;
}

static int hexv(uint8_t c)
{
	if (c >= '0' && c <= '9') return c - '0';
	c |= 0x20;
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	return -1;
}

/* the bytes of a string up to '"' or '\\': taken */
static size_t f_str(struct aj *j, const uint8_t *p, size_t n)
{
	size_t k = 0;
	if (j->long_mode) {
		for (; k < n && p[k] != '"' && p[k] != '\\'; k++) long_put(j, p[k]);
	} else {
		for (; k < n && p[k] != '"' && p[k] != '\\'; k++) put_byte(j, p[k]);
	}
	if (k == n) return k;
	if (p[k++] == '\\') { j->st = S_ESC; return k; }
	j->st = S_WS;
	if (j->long_mode) {
		j->lbuf[j->llen] = 0;
		j->long_mode = 0;
		j->cb(j, AJ_LONG);
		return k;
	}
	j->dst[j->vlen] = 0;
	if (j->in_key) {
		j->in_key = 0;
		j->want_key = 0;
		if (j->want) {
			int w = j->want(j);
			if (!w) { j->sk_depth = j->sk_str = j->sk_esc = 0; j->st = S_SKIP; }
			j->long_next = w == 2 && j->lbuf;
		}
	} else j->cb(j, AJ_STRING);
	return k;
}

/* a value skipped whole; the delimiter of the parent (, } ]) after a bare value is left for S_WS */
static size_t f_skip(struct aj *j, const uint8_t *p, size_t n)
{
	size_t k = 0;
	while (k < n) {
		uint8_t c = p[k];
		if (j->sk_str) {
			k++;
			if (j->sk_esc) j->sk_esc = 0;
			else if (c == '\\') j->sk_esc = 1;
			else if (c == '"') { j->sk_str = 0; if (!j->sk_depth) { j->st = S_WS; return k; } }
			continue;
		}
		if (c == '"') j->sk_str = 1;
		else if (c == '{' || c == '[') j->sk_depth++;
		else if (c == '}' || c == ']') {
			if (!j->sk_depth) { j->st = S_WS; return k; }
			if (!--j->sk_depth) { j->st = S_WS; return k + 1; }
		} else if (c == ',' && !j->sk_depth) { j->st = S_WS; return k; }
		k++;
	}
	return k;
}

static void f_ws(struct aj *j, uint8_t c)
{
	if (c <= ' ') return;
	if (c == '"') {
		j->in_key = j->want_key && j->depth < AJ_DEPTH;
		if (j->in_key) {
			j->dst = j->key[j->depth + 1];
			j->dmax = AJ_KEY - 1;
			j->vlen = 0;
			j->cut = 0;
		} else {
			value_starts(j);
			j->dst = j->val;
			j->dmax = AJ_VAL - 1;
			if (j->long_next) { j->long_mode = 1; j->llen = 0; j->lcut = 0; j->lbuf[0] = 0; }
		}
		j->long_next = 0;
		j->hi = 0;
		j->st = S_STR;
	} else if (c == ',') j->want_key = j->depth && !j->arr[j->depth];
	else if (c == ':') j->want_key = 0;
	else if (c == '{') { j->long_next = 0; value_starts(j); open_c(j, 0); }
	else if (c == '[') { j->long_next = 0; value_starts(j); open_c(j, 1); }
	else if (c == '}') close_c(j, 0);
	else if (c == ']') close_c(j, 1);
	else {
		j->long_next = 0;
		value_starts(j);
		j->val[j->vlen++] = (char)c;
		j->st = S_BARE;
	}
}

static void f_esc(struct aj *j, uint8_t c)
{
	j->st = S_STR;
	switch (c) {
	case 'n': c = '\n'; break;
	case 't': c = '\t'; break;
	case 'r': c = '\r'; break;
	case 'b': c = '\b'; break;
	case 'f': c = '\f'; break;
	case 'u': j->st = S_HEX; j->u = 0; j->ucount = 0; return;
	default: break;                       /* " \\ / and anything else: the character itself */
	}
	if (j->long_mode) long_put(j, c);
	else put_byte(j, c);
}

static void f_hex(struct aj *j, uint8_t c)
{
	int h = hexv(c);
	if (h < 0) { j->err = 1; j->st = S_STR; return; }
	j->u = j->u << 4 | (unsigned)h;
	if (++j->ucount < 4) return;
	j->st = S_STR;
	if (j->u >= 0xD800 && j->u < 0xDC00) { j->hi = j->u; return; }   /* the low half next */
	if (j->long_mode) { long_put(j, j->u < 0x80 ? (uint8_t)j->u : '?'); j->hi = 0; return; }   /* URLs: ASCII */
	if (j->u >= 0xDC00 && j->u < 0xE000) {
		if (!j->hi) { j->err = 1; return; }
		put_cp(j, 0x10000u + ((uint32_t)(j->hi - 0xD800) << 10) + (j->u - 0xDC00));
	} else put_cp(j, j->u);
	j->hi = 0;
}

void aj_feed(struct aj *j, const uint8_t *p, size_t n)
{
	while (n) {
		size_t k = 1;
		switch (j->st) {
		case S_STR: k = f_str(j, p, n); break;
		case S_SKIP: k = f_skip(j, p, n); break;
		case S_WS: f_ws(j, *p); break;
		case S_BARE: {
			uint8_t c = *p;
			if (c > ' ' && c != ',' && c != ']' && c != '}' && c != ':' && c != '"' && c != '[' && c != '{') {
				if (j->vlen < AJ_VAL - 1) j->val[j->vlen++] = (char)c;
			} else { bare_done(j); j->st = S_WS; k = 0; }   /* the delimiter again, in S_WS */
			break;
		}
		case S_ESC: f_esc(j, *p); break;
		case S_HEX: f_hex(j, *p); break;
		}
		p += k;
		n -= k;
	}
}

void aj_end(struct aj *j)
{
	if (j->st == S_BARE) { bare_done(j); j->st = S_WS; }
	if (j->depth || j->st != S_WS) j->err = 1;
}
