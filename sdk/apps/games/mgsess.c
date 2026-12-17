/* Malvina OS (О21): one game over MG1 (mgsess.h). */
#include <stdio.h>
#include <string.h>
#include "mgsess.h"

void mg_init(struct mg_sess *s, mg_get_fn get, void *ctx, const char *base)
{
	memset(s, 0, sizeof *s);
	s->get = get;
	s->ctx = ctx;
	snprintf(s->base, sizeof s->base, "%s", base ? base : MG_BASE);
}

/* the game's state from a reply about this session's game */
static void keep(struct mg_sess *s)
{
	if (!s->r.game_in || !s->code[0] || strcmp(s->r.code, s->code)) return;
	s->n = s->r.n;
	s->state = s->r.state;
	s->turn = s->r.turn;
	s->res = s->r.res;
	s->more = s->r.more;
}

/* one request: the reply into s->r; MG_S_NET / MG_S_LIMIT / MG_S_ERR (with the reply) / MG_S_POLLED */
static int ask(struct mg_sess *s, const char *url)
{
	int n = s->get(s->ctx, url, s->body, MG_BODY);
	if (n < 0) { s->fails++; s->r.status = MG_BAD; return MG_S_NET; }
	s->body[n] = 0;
	s->r.items = 0;
	s->r.max_items = 0;
	int st = mg_parse(s->body, n, &s->r);
	if (st == MG_BAD) { s->fails++; return MG_S_NET; }
	if (st == MG_LIMIT) { s->fails++; return MG_S_LIMIT; }      /* later, as a missed reply */
	s->fails = 0;
	keep(s);
	return st == MG_ERR ? MG_S_ERR : MG_S_POLLED;
}

static void take_game(struct mg_sess *s)
{
	if (!s->r.game_in) return;
	memcpy(s->code, s->r.code, sizeof s->code);
	s->side = s->r.side;
}

int mg_hello(struct mg_sess *s, const char *nick)
{
	char url[MG_URL], nk[MG_NICK + 1];
	mg_nick(nk, nick);
	if (!mg_url(url, sizeof url, s->base, "hello", "n", nk, s->token[0] ? "t" : 0, s->token, (char *)0)) return MG_S_ERR;
	int st = ask(s, url);
	if (st == MG_S_POLLED && s->r.token[0]) memcpy(s->token, s->r.token, sizeof s->token);
	return st;
}

int mg_new(struct mg_sess *s, const char *game, const char *rules, int deck, const char *prev)
{
	char url[MG_URL], d[12];
	snprintf(d, sizeof d, "%d", deck);
	if (!mg_url(url, sizeof url, s->base, "new", "t", s->token, "g", game, "r", rules ? rules : "", "d", deck ? d : "",
		    "prev", prev ? prev : "", (char *)0)) return MG_S_ERR;
	int st = ask(s, url);
	if (st == MG_S_POLLED) { take_game(s); s->known = 0; s->pend = 0; keep(s); }
	return st;
}

int mg_join(struct mg_sess *s, const char *code)
{
	char url[MG_URL];
	if (!mg_url(url, sizeof url, s->base, "join", "t", s->token, "c", code, (char *)0)) return MG_S_ERR;
	int st = ask(s, url);
	if (st == MG_S_POLLED) { take_game(s); s->known = 0; s->pend = 0; keep(s); }
	return st;
}

int mg_peek(struct mg_sess *s, const char *code)
{
	char url[MG_URL];
	if (!mg_url(url, sizeof url, s->base, "peek", "t", s->token, "c", code, (char *)0)) return MG_S_ERR;
	return ask(s, url);
}

int mg_list(struct mg_sess *s, struct mg_item *items, int max)
{
	char url[MG_URL];
	if (!mg_url(url, sizeof url, s->base, "list", "t", s->token, (char *)0)) return MG_S_ERR;
	int n = s->get(s->ctx, url, s->body, MG_BODY);
	if (n < 0) { s->fails++; return MG_S_NET; }
	s->body[n] = 0;
	s->r.items = items;
	s->r.max_items = max;
	int st = mg_parse(s->body, n, &s->r);
	s->r.items = 0;
	s->r.max_items = 0;
	if (st == MG_BAD) { s->fails++; return MG_S_NET; }
	if (st == MG_LIMIT) { s->fails++; return MG_S_LIMIT; }
	s->fails = 0;
	return st == MG_ERR ? MG_S_ERR : MG_S_POLLED;
}

int mg_bye(struct mg_sess *s)
{
	char url[MG_URL];
	if (!s->code[0] || !mg_url(url, sizeof url, s->base, "bye", "t", s->token, "c", s->code, (char *)0)) return MG_S_ERR;
	int st = ask(s, url);
	if (st == MG_S_POLLED) { s->code[0] = 0; s->pend = 0; s->n = 0; s->state = MG_WAIT; }
	return st;
}

int mg_note(struct mg_sess *s, const char *text)
{
	char url[MG_URL];
	if (!s->code[0] || !mg_url(url, sizeof url, s->base, "note", "t", s->token, "c", s->code, "b", text, (char *)0)) return MG_S_ERR;
	return ask(s, url);
}

int mg_write(struct mg_sess *s, const char *op, const char *arg, int cnt, int f, int pub, const char *w, const char *e)
{
	if (s->pend || !s->code[0] || s->known != s->n || s->more) return 0;
	if (strcmp(op, "move") && strcmp(op, "draw") && strcmp(op, "roll")) return 0;
	if (arg && strlen(arg) > MG_MOVE) return 0;
	snprintf(s->pop, sizeof s->pop, "%s", op);
	snprintf(s->parg, sizeof s->parg, "%s", arg ? arg : "");
	snprintf(s->pw, sizeof s->pw, "%s", w && w[0] ? w : "");
	snprintf(s->pe, sizeof s->pe, "%s", e && e[0] ? e : "");
	s->pcnt = cnt;
	s->pf = f;
	s->ppub = pub;
	s->pk = s->known;
	s->pend = 1;
	return 1;
}

void mg_took(struct mg_sess *s, int32_t i)
{
	if (i + 1 > s->known) s->known = i + 1;
}

int mg_step(struct mg_sess *s)
{
	char url[MG_URL], k[12], cnt[8], f[8];
	if (!s->code[0]) return MG_S_NONE;
	if (s->pend) {
		snprintf(k, sizeof k, "%ld", (long)s->pk);
		snprintf(cnt, sizeof cnt, "%d", s->pcnt);
		snprintf(f, sizeof f, "%d", s->pf);
		int ok;
		if (!strcmp(s->pop, "move"))
			ok = mg_url(url, sizeof url, s->base, "move", "t", s->token, "c", s->code, "k", k, "m", s->parg,
				    "w", s->pw, "e", s->pe, (char *)0);
		else if (!strcmp(s->pop, "draw"))
			ok = mg_url(url, sizeof url, s->base, "draw", "t", s->token, "c", s->code, "k", k, "cnt", cnt, "pub",
				    s->ppub ? "1" : "0", "w", s->pw, "e", s->pe, (char *)0);
		else
			ok = mg_url(url, sizeof url, s->base, "roll", "t", s->token, "c", s->code, "k", k, "cnt", cnt, "f", f,
				    "w", s->pw, "e", s->pe, (char *)0);
		if (!ok) { s->pend = 0; return MG_S_REFUSED; }
		int st = ask(s, url);
		if (st == MG_S_NET || st == MG_S_LIMIT) return st;
		if (st == MG_S_POLLED) { s->pend = 0; return MG_S_SENT; }
		s->pend = 0;
		return !strcmp(s->r.why, "stale") ? MG_S_STALE : MG_S_REFUSED;
	}
	snprintf(k, sizeof k, "%ld", (long)s->known);
	if (!mg_url(url, sizeof url, s->base, "poll", "t", s->token, "c", s->code, "k", k, (char *)0)) return MG_S_ERR;
	return ask(s, url);
}

int mg_wait_ms(const struct mg_sess *s)
{
	if (!s->code[0]) return -1;
	if (s->pend) {
		if (!s->fails) return 0;
		int ms = 1000 << (s->fails > 4 ? 4 : s->fails - 1);    /* 1, 2, 4, 8, 16 s */
		return ms > 15000 ? 15000 : ms;
	}
	if (s->fails) {
		int ms = 2000 << (s->fails > 4 ? 4 : s->fails - 1);
		return ms > 30000 ? 30000 : ms;
	}
	if (s->more) return 0;
	if (s->state == MG_END) return -1;
	if (s->state == MG_WAIT) return 5000;
	if (s->turn == s->side) return 15000;
	return s->open ? 2500 : 30000;
}
