/* Malvina OS (О21): the game's net task (mgnet.h). */
#include <stdio.h>
#include <string.h>
#include "mgnet.h"
#include "mghttp.h"
#ifdef __MALVINA_OS
#include "exec.h"
#else
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#endif

static int get(const int *p) { return __atomic_load_n(p, __ATOMIC_SEQ_CST); }
static void set(int *p, int v) { __atomic_store_n(p, v, __ATOMIC_SEQ_CST); }
static int32_t get32(const int32_t *p) { return __atomic_load_n(p, __ATOMIC_SEQ_CST); }
static void set32(int32_t *p, int32_t v) { __atomic_store_n(p, v, __ATOMIC_SEQ_CST); }

static void nap(int ms)
{
#ifdef __MALVINA_OS
	mv_sleep_us((uint32_t)ms * 1000);
#else
	usleep((useconds_t)ms * 1000);
#endif
}
static int64_t now_ms(void)
{
#ifdef __MALVINA_OS
	return (int64_t)(mv_time_us() / 1000);
#else
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

static struct mg_sess S;
static struct mg_http_ctx H = { 10000, 0 };
static int stop, running, open_, kick, leave;

/* the call: posted by the window (call = op), run by the task, taken by the window (done) */
static int call, done;
static char ca[MG_NOTE + 1], cb[MG_NOTE + 1], cp[8];
static int cx;
static struct mn_result R;
static int ab, commit;                  /* the window gives the call up / the task is past the point where it may */
static struct mg_sess was;              /* the session before a call that may be given up */

/* the write */
static int wr;                          /* 1 posted (wm / ww / we), 2 handed to the session */
static char wm[MG_MOVE + 1], ww[2], we[2];
static int wcnt, wpub, wface;           /* wcnt > 0: a draw; with wface a roll */
static int opened;                      /* the ended game's log read again from 0 */

/* the status: written by the task under a sequence number (odd while it writes) */
static int seq;
static struct mn_status ST;
static int dropped;
static char drop_why[16];

/* the log: texts in the arena, then its length published */
static char arena[MN_ARENA];
static int32_t off[MN_LOG];
static int8_t sidev[MN_LOG];
static int32_t nlog, used;

static void status_put(void)
{
	set(&seq, get(&seq) + 1);
	snprintf(ST.code, sizeof ST.code, "%s", S.code);
	ST.side = S.side;
	ST.state = S.state;
	ST.turn = S.turn;
	ST.res = S.res;
	ST.net = S.fails;
	ST.writing = get(&wr) != 0;
	ST.moves = get32(&nlog);
	ST.opened = opened == 2;
	ST.dropped = dropped;
	snprintf(ST.why, sizeof ST.why, "%s", drop_why);
	if (S.r.game_in && !strcmp(S.r.code, S.code)) {
		snprintf(ST.game, sizeof ST.game, "%s", S.r.game);
		snprintf(ST.rules, sizeof ST.rules, "%s", S.r.rules);
		snprintf(ST.opp, sizeof ST.opp, "%s", S.r.opp);
		snprintf(ST.opp_id, sizeof ST.opp_id, "%s", S.r.opp_id);
		snprintf(ST.note, sizeof ST.note, "%s", S.r.note);
		snprintf(ST.next, sizeof ST.next, "%s", S.r.next);
	}
	set(&seq, get(&seq) + 1);
}
void mn_status(struct mn_status *st)
{
	for (int k = 0; k < 1000; k++) {
		int a = get(&seq);
		if (a & 1) { nap(1); continue; }
		*st = ST;
		if (get(&seq) == a) return;
	}
	*st = ST;
}

static void log_reset(void)
{
	set32(&nlog, 0);
	used = 0;
	opened = 0;
}
static void take(void)                  /* the reply's events after the log's end into the log, taken */
{
	for (int i = 0; i < S.r.nev; i++) {
		const struct mg_ev *e = &S.r.ev[i];
		int32_t n = get32(&nlog);
		if (e->i < n && opened == 1) {  /* read again after the end: a draw's cards now open */
			int len = (int)strlen(e->x);
			if (strcmp(arena + off[e->i], e->x) && used + len + 1 <= MN_ARENA) {
				memcpy(arena + used, e->x, (size_t)len + 1);   /* the old text stays: a reader may hold it */
				set32(&off[e->i], used);
				used += len + 1;
			}
			mg_took(&S, e->i);
			continue;
		}
		if (e->i != n) continue;        /* known already, or a gap (asked again from known) */
		int len = (int)strlen(e->x);
		if (n >= MN_LOG || used + len + 1 > MN_ARENA) break;   /* full: the game is too long to follow */
		memcpy(arena + used, e->x, (size_t)len + 1);
		off[n] = used;
		sidev[n] = (int8_t)e->side;
		used += len + 1;
		set32(&nlog, n + 1);
		mg_took(&S, e->i);
	}
}
int32_t mn_moves(void) { return get32(&nlog); }
const char *mn_move(int32_t i, int *side)
{
	if (i < 0 || i >= get32(&nlog)) return 0;
	if (side) *side = sidev[i];
	return arena + off[i];
}

/* after the reply: 1 the call was given up. Both write their flag, then read the other's: never both go on */
static int given_up(void) { set(&commit, 1); return get(&ab); }
static void back(void)                  /* the session as it was before the call (a token got meanwhile kept) */
{
	memcpy(was.token, S.token, sizeof was.token);
	S = was;
}
static int run_call(int op)             /* 0: given up, no result */
{
	memset(&R.r, 0, sizeof R.r);
	R.op = op;
	switch (op) {
	case MN_HELLO: R.st = mg_hello(&S, ca); break;
	case MN_NEW:
	case MN_JOIN: {
		was = S;
		R.st = op == MN_NEW ? mg_new(&S, ca, cb, cx, cp[0] ? cp : 0) : mg_join(&S, ca);
		if (given_up()) {               /* made for nobody: removed from the server; a joined one stays in the list */
			if (op == MN_NEW && R.st == MG_S_POLLED && S.state == MG_WAIT)
				for (int k = 0; k < 3 && mg_bye(&S) != MG_S_POLLED && !get(&stop); k++) nap(500);
			back();
			return 0;
		}
		if (R.st == MG_S_POLLED) {
			log_reset();
			set(&wr, 0);
			set(&leave, 0);
			take();
		}
		break;
	}
	case MN_PEEK: R.st = mg_peek(&S, ca); break;
	case MN_LIST: R.st = mg_list(&S, R.items, MN_ITEMS); break;
	case MN_BYE: R.st = mg_bye(&S); if (R.st == MG_S_POLLED) log_reset(); break;
	case MN_DROP:                       /* another game than the task's left: this one stays */
		was = S;
		snprintf(S.code, sizeof S.code, "%.7s", ca);
		R.st = mg_bye(&S);
		R.r = S.r;
		back();
		return !given_up();
	case MN_NOTE: R.st = mg_note(&S, ca); break;
	default: R.st = MG_S_ERR; break;
	}
	if (op != MN_NEW && op != MN_JOIN && given_up()) return 0;
	R.r = S.r;
	R.r.items = 0;
	status_put();
	return 1;
}

static int32_t task(void *arg)
{
	(void)arg;
	int64_t next = 0;
	while (!get(&stop)) {
		int op = get(&call);
		if (op && !get(&done)) {
			if (run_call(op)) set(&done, 1);        /* (before call: "not busy, no result" = given up) */
			set(&call, 0);
			next = 0;
			continue;
		}
		if (get(&leave) && S.code[0]) { S.code[0] = 0; log_reset(); set(&wr, 0); status_put(); }
		S.open = get(&open_);
		if (get(&wr) == 1 && S.code[0] && !S.pend) {
			if (wface ? mg_write(&S, "roll", 0, wcnt, wface, 0, ww, we) : wcnt ? mg_write(&S, "draw", 0, wcnt, 0, wpub, ww, we) : mg_write(&S, "move", wm, 0, 0, 0, ww, we)) { set(&wr, 2); next = 0; }
			else { snprintf(drop_why, sizeof drop_why, "local"); dropped++; set(&wr, 0); status_put(); }
		}
		if (get(&kick)) { set(&kick, 0); next = 0; }
		int64_t t = now_ms();
		if (S.code[0] && S.state == MG_END && !opened && !S.pend && !get(&wr) && !S.more && t >= next) {
			opened = 1;                 /* the whole log again: the server opens every draw after the end */
			int32_t was = S.known;
			S.known = 0;
			int st = MG_S_NONE;
			for (int k = 0; k < 64; k++) {
				st = mg_step(&S);
				if (st != MG_S_POLLED) break;
				take();
				if (!S.more) break;
			}
			if (st == MG_S_POLLED && !S.more && S.known >= was) opened = 2;
			else { opened = 0; S.known = was > S.known ? was : S.known; }
			status_put();
			next = now_ms() + (opened != 2 ? 3000 : get(&open_) ? 5000 : 3600000);
			continue;
		}
		if (S.code[0] && t >= next) {
			int st = mg_step(&S);
			if (st == MG_S_POLLED || st == MG_S_SENT || st == MG_S_STALE || st == MG_S_REFUSED) take();
			if (st == MG_S_SENT) set(&wr, 0);
			if ((st == MG_S_STALE || st == MG_S_REFUSED) && get(&wr)) {
				snprintf(drop_why, sizeof drop_why, "%s", S.r.why);
				dropped++;
				set(&wr, 0);
			}
			status_put();
			int w = mg_wait_ms(&S);
			if (w < 0 && S.state == MG_END)     /* over: read again at once, then (the window open) a rematch looked for */
				w = !opened ? 200 : get(&open_) ? 5000 : -1;
			next = w < 0 ? t + 3600000 : now_ms() + w;
			continue;
		}
		nap(20);
	}
	set(&running, 0);
	return 0;
}

int mn_start(const char *base, const char *token)
{
	if (get(&running)) return 1;
	mg_init(&S, mg_http, &H, base);
	snprintf(S.token, sizeof S.token, "%s", token ? token : "");
	H.stop = &stop;
	set(&stop, 0);
	set(&call, 0);
	set(&done, 0);
	set(&wr, 0);
	log_reset();
	status_put();
	set(&running, 1);
#ifdef __MALVINA_OS
	struct mv_spawn sp = { sizeof sp, task, 0, 12288, MV_PRI_NORMAL, { 0 }, "games net" };
	if (mv_task_spawn(&sp) <= 0) { set(&running, 0); return 0; }
#else
	pthread_t th;
	if (pthread_create(&th, 0, (void *(*)(void *))(void *)task, 0)) { set(&running, 0); return 0; }
	pthread_detach(th);
#endif
	return 1;
}
void mn_stop(void)
{
	set(&stop, 1);
	for (int k = 0; k < 300 && get(&running); k++) nap(10);
}
static int call_(int op, const char *a, const char *b, int x)
{
	if (get(&call) || get(&done)) return 0;
	snprintf(ca, sizeof ca, "%s", a ? a : "");
	snprintf(cb, sizeof cb, "%s", b ? b : "");
	cx = x;
	set(&ab, 0);
	set(&commit, 0);
	set(&call, op);
	return 1;
}
int mn_call(int op, const char *a, const char *b, int x)
{
	if (op == MN_NEW && !get(&call) && !get(&done)) cp[0] = 0;
	return call_(op, a, b, x);
}
int mn_abort(void) { set(&ab, 1); return !get(&commit); }
int mn_busy(void) { return get(&call) != 0; }
int mn_result(struct mn_result *out)
{
	if (!get(&done)) return 0;
	*out = R;
	if (out->op == MN_LIST) out->r.items = out->items;
	set(&done, 0);
	return 1;
}
const char *mn_token(void) { return S.token; }
int mn_write(const char *move, const char *w, const char *e)
{
	if (get(&wr) || strlen(move) > MG_MOVE) return 0;
	wcnt = wface = 0;
	snprintf(wm, sizeof wm, "%s", move);
	snprintf(ww, sizeof ww, "%s", w ? w : "");
	snprintf(we, sizeof we, "%s", e ? e : "");
	set(&wr, 1);
	return 1;
}
int mn_draw(int cnt, int pub, const char *w, const char *e)
{
	if (get(&wr) || cnt < 1 || cnt > 36) return 0;
	wcnt = cnt;
	wface = 0;
	wpub = pub != 0;
	wm[0] = 0;
	snprintf(ww, sizeof ww, "%s", w ? w : "");
	snprintf(we, sizeof we, "%s", e ? e : "");
	set(&wr, 1);
	return 1;
}
int mn_roll(int cnt, int f, const char *w)
{
	if (get(&wr) || cnt < 1 || cnt > 36 || f < 2 || f > 100) return 0;
	wcnt = cnt;
	wface = f;
	wm[0] = we[0] = 0;
	snprintf(ww, sizeof ww, "%s", w ? w : "");
	set(&wr, 1);
	return 1;
}
int mn_new(const char *game, const char *rules, int deck, const char *prev)
{
	if (get(&call) || get(&done)) return 0;
	snprintf(cp, sizeof cp, "%s", prev ? prev : "");
	return call_(MN_NEW, game, rules, deck);
}
void mn_open(int o) { set(&open_, o); }
void mn_kick(void) { set(&kick, 1); }
void mn_leave(void) { set(&leave, 1); }
