/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О53: ripcmd.h. As RIPterm 1.54 answers (docs/PLAN.md О53), where it is not a plain fault of it. */
#include <stdio.h>
#include <string.h>
#include "ripcmd.h"

struct sink { char *b; int n; };        /* RIPC_OUT */
static void put(struct sink *o, const char *s, int n)
{
	if (n > RIPC_OUT - 1 - o->n) n = RIPC_OUT - 1 - o->n;
	memcpy(o->b + o->n, s, (size_t)n);
	o->n += n;
	o->b[o->n] = 0;
}
static char up(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
static int tid(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : -1; }
static int ctrl(const char *s, int n, char *c)          /* ^M or `M at s: 1 */
{
	if (n < 2 || (*s != '^' && *s != '`')) return 0;
	char k = up(s[1]);
	if (s[1] == *s) *c = *s;
	else if (k >= '@' && k <= '_') *c = (char)(k & 31);
	else return 0;
	return 1;
}
static void plain(struct sink *o, const char *s, int n) /* the control characters alone */
{
	while (n > 0) {
		char c;
		int k = ctrl(s, n, &c) ? 2 : 1;
		put(o, k == 2 ? &c : s, 1);
		s += k;
		n -= k;
	}
}

/* ---------------------------------------------------------------- the variables */
static const char *const DAYS[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char *const MONTHS[12] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
static int value(const struct ripc_env *e, const char *n, char *b, size_t z)    /* one of the built-in ones: 1 */
{
	static const int sum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
	const int y = e->year, mo = e->mon < 1 || e->mon > 12 ? 1 : e->mon, leap = (y % 4 == 0 && y % 100) || y % 400 == 0, yd = sum[mo - 1] + e->day - 1 + (leap && mo > 2);
	const int p = y - 1, wd = (int)(((unsigned)(p + p / 4 - p / 100 + p / 400) + 1u + (unsigned)yd) % 7);
	const char *yes = 0;
#define IS(s) (!strcmp(n, s))
#define F(...) do { snprintf(b, z, __VA_ARGS__); return 1; } while (0)
	if (IS("RIPVER")) F("RIPSCRIP015400");          /* 0: no terminal with a number of its own */
	if (IS("DATE")) F("%02d/%02d/%02d", mo, e->day, y % 100);
	if (IS("MONTH")) F("%s", MONTHS[mo - 1]);
	if (IS("MONTHNUM")) F("%02d", mo);
	if (IS("DAY")) F("%02d", e->day);
	if (IS("DOY")) F("%03d", yd + 1);
	if (IS("YEAR")) F("%02d", y % 100);
	if (IS("FYEAR")) F("%04d", y);
	if (IS("TIME")) F("%02d:%02d:%02d", e->h, e->m, e->s);
	if (IS("HOUR")) F("%02d", (e->h + 11) % 12 + 1);
	if (IS("MHOUR")) F("%02d", e->h);
	if (IS("MIN")) F("%02d", e->m);
	if (IS("SEC")) F("%02d", e->s);
	if (IS("AMPM")) F("%s", e->h < 12 ? "AM" : "PM");
	if (IS("DATETIME")) F("%.3s %.3s %2d %02d:%02d:%02d %04d", DAYS[wd], MONTHS[mo - 1], e->day, e->h, e->m, e->s, y);
	if (IS("TIMEZONE")) F("NONE");
	if (IS("DOW")) F("%s", DAYS[wd]);
	if (IS("ADOW")) F("%.3s", DAYS[wd]);
	if (IS("WDAY")) F("%d", wd);
	if (IS("WOY")) F("%02d", (yd + 7 - wd) / 7);
	if (IS("WOYM")) F("%02d", (yd + 7 - (wd + 6) % 7) / 7);
	const int m = e->cells ? 2 : 4;
	if (IS("X")) F("%0*d", m, e->mx);
	if (IS("Y")) F("%0*d", m, e->my);
	if (IS("XY")) F("%0*d:%0*d", m, e->mx, m, e->my);
	if (IS("M")) F("%d%d%d", e->mb & 1, e->mb >> 1 & 1, e->mb >> 2 & 1);
	if (IS("XYM")) F("%0*d:%0*d:%d%d%d", m, e->mx, m, e->my, e->mb & 1, e->mb >> 1 & 1, e->mb >> 2 & 1);
	if (IS("TWFONT")) F("%d", e->tw ? e->font : 0);
	if (IS("TWW")) F("%d", e->tw ? e->x1 - e->x0 + 1 : 0);
	if (IS("TWH")) F("%d", e->tw ? e->y1 - e->y0 + 1 : 0);
	if (IS("TWX0")) F("%d", e->tw ? e->x0 : 0);
	if (IS("TWY0")) F("%d", e->tw ? e->y0 : 0);
	if (IS("TWX1")) F("%d", e->tw ? e->x1 : 0);
	if (IS("TWY1")) F("%d", e->tw ? e->y1 : 0);
	if (IS("CURX")) F("%d", e->tw ? e->cx + 1 : 0);
	if (IS("CURY")) F("%d", e->tw ? e->cy + 1 : 0);
	if (IS("MSTAT")) yes = "YES";
	if (IS("TWIN")) yes = e->tw ? "YES" : "NO";
	if (IS("CURSOR")) yes = e->tw && e->cursor ? "YES" : "NO";
	if (IS("STATBAR")) yes = e->bar ? "YES" : "NO";
	if (yes) F("%s", yes);
	return 0;
#undef F
}
static int action(const char *n)        /* it does something, nothing is sent; what is not done here too (never asked of the user) */
{
	static const char all[] = " BEEP BLIP MUSIC ALARM PHASER REVPHASER REVPHASERS RESET SAVEALL RESTOREALL RESTALL EGW SMF RMF MKILL ETW DTW STW RTW CON COFF SCB RCB PCB SBARON SBAROFF "
		"VT102ON VT102OFF DWAYON DWAYOFF HKEYON HKEYOFF TABON TABOFF SAVE RESTORE OFF ";
	char k[RIPC_NAME + 3];
	size_t l = strlen(n);
	snprintf(k, sizeof k, " %s ", n);
	if (strstr(all, k)) return 1;
	if (!l || n[l - 1] < '0' || n[l - 1] > '9') return 0;
	return (l == 5 && !strncmp(n, "SAVE", 4)) || (l == 8 && !strncmp(n, "RESTORE", 7)) || (l == 4 && !strncmp(n, "APP", 3));
}

/* ---------------------------------------------------------------- a text with all that is in it */
static int list_end(const char *s, int n) { for (int i = 2; i + 1 < n; i++) if (s[i] == ')' && s[i + 1] == ')') return i; return 0; }
static void line_copy(char *d, const char *s, int n) { if (n > RIPC_LINE - 1) n = RIPC_LINE - 1; memcpy(d, s, (size_t)n); d[n] = 0; }
static void list(struct ripc_ask *q, const char *s, int n)      /* between (( and )) */
{
	int k = 0;
	memset(q, 0, sizeof *q);
	q->kind = RIPC_LIST;
	while (k + 1 < n && !(s[k] == ':' && s[k + 1] == ':')) k++;
	if (k + 1 < n) {
		int f = k && *s == '*';
		q->must = f;
		line_copy(q->q, s + f, k - f);
		s += k + 2;
		n -= k + 2;
	}
	while (n > 0 && q->n < RIPC_ITEMS) {
		int e = 0, at = -1, m = 0;
		while (e < n && s[e] != ',') { if (s[e] == '@' && at < 0) at = e; e++; }
		line_copy(q->val[q->n], s, at < 0 ? e : at);
		const char *t = at < 0 ? s : s + at + 1;
		int tn = at < 0 ? e : e - at - 1;
		for (int i = 0; i < tn && m < RIPC_LINE - 1; i++) {
			if (t[i] == '_' || t[i] == '~') { if (!q->key[q->n] && i + 1 < tn) q->key[q->n] = (uint8_t)up(t[i + 1]); if (at >= 0) continue; }
			q->text[q->n][m++] = t[i];
		}
		q->text[q->n++][m] = 0;
		s += e + 1;
		n -= e + 1;
	}
}
static int expand(struct ripc *c, struct sink *o, const char *s, int n, const char *in, int nin, int deep)     /* in: $?$'s text or 0; 1: the user is to be asked */
{
	while (n > 0 && o->n < RIPC_OUT - 1) {          /* full: no more, whatever refers to whatever */
		char k, name[RIPC_NAME + 1], v[RIPC_LINE];
		int e;
		if (ctrl(s, n, &k)) { put(o, &k, 1); s += 2; n -= 2; continue; }
		if (n > 4 && s[0] == '(' && s[1] == '(' && (e = list_end(s, n))) {
			list(&c->ask, s + 2, e - 2);
			s += e + 2;
			n -= e + 2;
			if (!c->ask.n) continue;
			if (c->at >= c->nans) { if (c->asks < RIPC_ASKS) return 1; continue; }
			plain(o, c->ans + c->at, (int)strlen(c->ans + c->at));
			c->at += (int)strlen(c->ans + c->at) + 1;
			continue;
		}
		if (*s == '$') {
			for (e = 1; e < n && s[e] != '$'; e++) ;
			if (e < n && !c->query && e == 2 && s[1] == '?' && in) { put(o, in, nin); s += 3; n -= 3; continue; }
			if (e < n && !c->query && e == 3 && s[1] == '?' && tid(s[2]) >= 0) {
				int t = tid(s[2]);
				if (deep >= 2) put(o, c->tpl + c->ta[t], c->tn[t]);     /* a template in a template in a template: as it is */
				else if (expand(c, o, c->tpl + c->ta[t], c->tn[t], 0, 0, deep + 1)) return 1;
				s += 4;
				n -= 4;
				continue;
			}
			if (e < n && e > 2 && e < 80 && s[1] == '>') {
				if (c->nacts + e < (int)sizeof c->acts) { memcpy(c->acts + c->nacts, s + 1, (size_t)(e - 1)); c->nacts += e; c->acts[c->nacts - 1] = 0; }
				s += e + 1;
				n -= e + 1;
				continue;
			}
			int good = e < n && e > 1 && e - 1 < RIPC_NAME && !(s[1] >= '0' && s[1] <= '9') && s[1] != '_';
			for (int i = 1; good && i < e; i++) { name[i - 1] = up(s[i]); good = tid(name[i - 1]) >= 0 || s[i] == '_'; }
			if (good) {
				name[e - 1] = 0;
				if (value(&c->e, name, v, sizeof v)) put(o, v, (int)strlen(v));
				else if (action(name)) { if (c->nacts + e < (int)sizeof c->acts) { memcpy(c->acts + c->nacts, name, (size_t)e); c->nacts += e; } }
				else {
					int l = c->get ? c->get(c->ctx, name, v, sizeof v) : 0;
					if (l < 0 && c->asks >= RIPC_ASKS) l = 0;
					if (l < 0) {
						memset(&c->ask, 0, sizeof c->ask);
						c->ask.kind = RIPC_VAR;
						c->ask.width = 60;
						strcpy(c->ask.name, name);
						return 1;
					}
					put(o, v, l);
				}
				s += e + 1;
				n -= e + 1;
				continue;
			}
		}
		put(o, s, 1);
		s++;
		n--;
	}
	return 0;
}

/* ---------------------------------------------------------------- the templates, the blocks of a command */
static void tpl_set(struct ripc *c, int t, const char *s, int n)
{
	int a = c->ta[t], old = c->tn[t];
	if (c->nt - old + n > RIPC_TPL) return;
	memmove(c->tpl + a, c->tpl + a + old, (size_t)(c->nt - a - old));
	c->nt -= old;
	for (int i = 0; i < 36; i++) if (c->has[i] && c->ta[i] > a) c->ta[i] = (uint16_t)(c->ta[i] - old);
	memcpy(c->tpl + c->nt, s, (size_t)n);
	c->ta[t] = (uint16_t)c->nt;
	c->tn[t] = (uint16_t)n;
	c->has[t] = 1;
	c->nt += n;
}
static int mark(const char *s, int n)           /* "[5:]" "[]" "[037]" at s: its length, else 0 */
{
	int k = 1;
	if (n < 2 || *s != '[') return 0;
	while (k < n && tid(s[k]) >= 0) k++;
	if (k == 2 && k < n && s[k] == ':') k++;
	return k < n && s[k] == ']' ? k + 1 : 0;
}
static int block(const char *s, int n)          /* up to the next one */
{
	int k = 0;
	while (k < n && !mark(s + k, n - k)) { int e = n - k > 4 && s[k] == '(' && s[k + 1] == '(' ? list_end(s + k, n - k) : 0; k += e ? e + 2 : 1; }
	return k;
}
static int run(struct ripc *c)                  /* from the start again, with the answers there are */
{
	struct sink o = { c->out, 0 };
	const char *s = c->cmd;
	int n = c->ncmd;
	c->at = c->nacts = 0;
	c->out[0] = 0;
	if (c->env) c->env(c->ctx, &c->e);
	if (c->query) { if (expand(c, &o, s, n, 0, 0, 0)) goto ask; }
	else while (n > 0) {
		int m = mark(s, n), l = block(s + m, n - m);
		const char *t = s + m;
		if (m == 4 && s[2] == ':') ;                    /* a template: set in define() */
		else if (m <= 2) { if (expand(c, &o, t, l, 0, 0, 0)) goto ask; }
		else {
			struct sink a = { c->a, 0 }, b = { c->b, 0 };
			c->a[0] = c->b[0] = 0;
			if (expand(c, &a, t, l, 0, 0, 0)) goto ask;
			for (int i = 1; s[i] != ']' && i <= 36; i++) {
				int k = tid(s[i]);
				if (!c->has[k]) continue;       /* no such template: the text goes on as it is */
				b.n = 0;
				if (expand(c, &b, c->tpl + c->ta[k], c->tn[k], a.b, a.n, 1)) goto ask;
				struct sink x = a;
				a = b;
				b = x;
			}
			put(&o, a.b, a.n);
		}
		s += m + l;
		n -= m + l;
	}
	c->n = o.n;
	if (c->clear && c->act) c->act(c->ctx, "RESET");
	for (int i = 0; i < c->nacts; i += (int)strlen(c->acts + i) + 1) if (c->act) c->act(c->ctx, c->acts + i);
	return RIPC_DONE;
ask:
	c->n = 0;
	c->wait = c->ask.kind;
	return RIPC_ASK;
}
static int begin(struct ripc *c, const char *s, int n, int query)
{
	if (n > RIP_CMD) n = RIP_CMD;
	memcpy(c->cmd, s, (size_t)n);
	c->cmd[n] = 0;
	c->ncmd = n;
	c->query = query;
	c->nans = c->def = c->clear = c->wait = c->asks = 0;
	return run(c);
}
static int last_def(const char *s, int n, int t, const char **d)        /* the last "[t:]" of a command: its text's length, else -1 */
{
	int r = -1;
	while (n > 0) {
		int m = mark(s, n), l = block(s + m, n - m);
		if (m == 4 && s[2] == ':' && tid(s[1]) == t) { *d = s + m; r = l; }
		s += m + l;
		n -= m + l;
	}
	return r;
}
static void define(struct ripc *c, struct rip *r, int i)        /* the templates of the field's command */
{
	const struct rip_field *f = &r->f[i];
	const char *d = 0;
	for (int t = 0; t < 36; t++) {
		int l = last_def(r->pool + f->at, f->n, t, &d);
		if (l < 0) continue;
		if (!(f->how & RIP_CHECK)) { tpl_set(c, t, d, l); continue; }
		int n = 0;                              /* boxes: the texts of all the chosen ones of the group */
		for (int k = 0; k < r->nf; k++) {
			const struct rip_field *g = &r->f[k];
			if (!(g->how & RIP_CHECK) || !(g->how & RIP_DOWN) || g->group != f->group) continue;
			if ((l = last_def(r->pool + g->at, g->n, t, &d)) < 0 || n + l > RIPC_OUT) continue;
			memcpy(c->a + n, d, (size_t)l);
			n += l;
		}
		tpl_set(c, t, c->a, n);
	}
}

/* ---------------------------------------------------------------- from outside */
void ripc_init(struct ripc *c) { memset(c, 0, sizeof *c); }
int ripc_query(struct ripc *c, const char *s, int n) { return begin(c, s, n, 1); }
void ripc_chosen(struct ripc *c, struct rip *r, int i)
{
	if (r->f[i].how & RIP_RADIO) for (int k = 0; k < r->nf; k++) if (k != i && r->f[k].how & RIP_RADIO && r->f[k].group == r->f[i].group) rip_press(r, k, 0);
	define(c, r, i);
}
int ripc_click(struct ripc *c, struct rip *r, int i)
{
	const struct rip_field *f = &r->f[i];
	if (f->how & RIP_RADIO) {
		rip_press(r, i, 1);
		ripc_chosen(c, r, i);
	} else {
		if (f->how & RIP_CHECK) rip_press(r, i, !(f->how & RIP_DOWN));
		define(c, r, i);
	}
	const int clear = f->how & RIP_CLEAR;
	int n = f->n;
	memcpy(c->cmd, r->pool + f->at, (size_t)n);
	c->ncmd = n;
	c->query = c->nans = c->def = c->wait = c->asks = 0;
	c->clear = clear != 0;
	return run(c);
}
int ripc_define(struct ripc *c, const char *s, int n)
{
	int flags = rip_num(s, n, 0, 3), k = 0, w = 0;
	char name[RIPC_NAME], old[RIPC_LINE], def[RIPC_LINE] = "";
	c->n = c->nacts = 0;
	c->wait = 0;
	s += 5;
	n -= 5;
	while (k < n && s[k] != ',' && s[k] != ':') k++;
	if (n < 2 || k < 1 || k >= RIPC_NAME || k >= n) return RIPC_DONE;
	for (int i = 0; i < k; i++) { name[i] = up(s[i]); if (tid(name[i]) < 0 && s[i] != '_') return RIPC_DONE; }
	name[k] = 0;
	if ((*name >= '0' && *name <= '9') || *name == '_' || action(name) || value(&c->e, name, old, sizeof old)) return RIPC_DONE;
	if (s[k] == ',') for (k++; k < n && s[k] >= '0' && s[k] <= '9' && w < 1000; k++) w = w * 10 + s[k] - '0';
	while (k < n && s[k] != ':') k++;
	k++;
	struct ripc_ask *q = &c->ask;
	memset(q, 0, sizeof *q);
	q->kind = RIPC_VAR;
	q->width = w < 1 || w > 60 ? 60 : w;
	q->save = flags & 1;
	q->must = flags >> 1 & 1;
	strcpy(q->name, name);
	if (k < n && s[k] == '?') {
		int e = k + 1;
		while (e < n && s[e] != '?') e++;
		line_copy(q->q, s + k + 1, e - k - 1);
		k = e + 1;
	}
	if (k < n) line_copy(def, s + k, n - k);
	int have = c->get ? c->get(c->ctx, name, old, sizeof old) : -1;
	if (flags & 4 && have >= 0) { if (*def && c->set) c->set(c->ctx, name, def); return RIPC_DONE; }
	strcpy(q->def, have > 0 ? old : def);
	q->def[q->width] = 0;
	c->def = 1;
	c->wait = RIPC_VAR;
	return RIPC_ASK;
}
int ripc_answer(struct ripc *c, const char *s)
{
	int kind = c->wait;
	c->wait = 0;
	c->n = 0;
	if (!kind) return RIPC_DONE;
	c->asks++;
	if (kind == RIPC_VAR) {
		if (c->set) c->set(c->ctx, c->ask.name, s ? s : "");
		if (c->def) { c->def = 0; return RIPC_DONE; }
		return run(c);
	}
	int l = s ? (int)strlen(s) : 0;
	if (c->nans + l + 1 > RIPC_OUT) l = 0;
	if (c->nans + 1 > RIPC_OUT) return RIPC_DONE;
	if (l) memcpy(c->ans + c->nans, s, (size_t)l);
	c->ans[c->nans + l] = 0;
	c->nans += l + 1;
	return run(c);
}
