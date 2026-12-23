/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О53: RIPscrip in the window, a part of bbs.c (the approved sketch docs/sketches/o53-rip.png): all that is for the screen goes
 * through rip.c; its first command makes the picture the screen, 640 x 350 dots, or 640 x 480 in the proportions of a PC's
 * monitor. Buttons by the mouse and by their keys; a list, a question of the BBS (ripcmd.c): a window of ours. */
#include "rip.h"
#include "riptext.h"
#include "ripcmd.h"

static struct rip *G;                   /* 0: no RIPscrip */
static struct ript *X;
static struct ripc *C;
static int ron, r_new;                  /* the picture is the screen; it has just become it */
static int r43;                         /* the setting: 4:3 */
static uint32_t r_lut[256];             /* two dots -> two of RGB565 */
static int r_cur, r_cx, r_cy, r_cw, r_ch;       /* the text's cursor as it is drawn */
static int r_mx, r_my, r_mb;            /* the mouse, dots; the buttons as $M$ */
static int r_held = -1, r_hand;         /* the field under the button held down */
static struct rip_field r_was;
static char r_click1[2][RIP_CMD + 1];   /* what is sent for a click beside the fields: the picture, the text window */
static int r_nclick[2], r_cells;
static uint8_t r_q[4096];               /* commands that wait for the answer to a question: length, bytes */
static int r_nq;
static mv_win_t *r_dw;                  /* the question */
static mv_ui_t *r_du;
static int32_t r_d_ok, r_d_no, r_d_what, r_d_keep;

static int scr_h(void) { return !ron ? SCR_H : r43 ? 480 : RIP_H_; }
static int r_y(int y) { return r43 ? y * 48 / 35 : y; } /* a line of the picture -> of the window */
static int r_dot(const struct mv_event *e, int *x, int *y)      /* the pointer's dot; 0: beside the picture */
{
	int a = e->x - px0, b = e->y - py0;
	if (a < 0 || a >= RIP_W || b < 0 || b >= scr_h()) return 0;
	*x = a;
	*y = r43 ? (b * 35 + 34) / 48 : b;
	return 1;
}

/* ---------------------------------------------------------------- the picture into the window */
static void r_put(mv_surface_t *s, int x0, int y0, int x1, int y1)
{
	uint32_t *d = dots;
	int n = 0, at = r_y(y0);
	x0 &= ~1;
	x1 |= 1;
	const uint32_t w2 = (uint32_t)(x1 - x0 + 1) / 2;
	for (int y = y0; y <= y1; y++) {
		const uint32_t *from = d;
		const uint16_t *p = (const uint16_t *)(const void *)(G->pic + y * RIP_W + x0);
		for (uint32_t i = 0; i < w2; i++) { uint32_t v = *p++; *d++ = r_lut[(v >> 4 | v) & 255]; }
		n++;
		if (r_y(y + 1) - r_y(y) > 1) { memcpy(d, from, w2 * 4); d += w2; n++; }
		if (n < 15 && y < y1) continue;
		mv_put(s, px0 + x0, py0 + at, dots, w2 * 2, (uint32_t)n, w2 * 4, MV_FMT_RGB565);
		at += n;
		n = 0;
		d = dots;
	}
}
static void r_show(void)
{
	mv_surface_t *s = term ? mv_win_surface(w) : 0;
	int x, y, cw, ch, on;
	if (!s || r_new) return;
	ript_flush(X);
	if (G->newpal) {
		uint32_t c[16];
		G->newpal = 0;
		for (int i = 0; i < 16; i++) { uint32_t v = rip_rgb(G->pal[i]); c[i] = RGB565(v >> 16, v >> 8 & 255, v & 255); }
		for (int i = 0; i < 256; i++) r_lut[i] = c[i >> 4] << 16 | c[i & 15];
		rip_touch(G, 0, 0, RIP_W - 1, RIP_H_ - 1);
	}
	on = phase && up_at && !r_dw && ript_cursor(X, &x, &y, &cw, &ch);
	if (r_cur && (!on || x != r_cx || y != r_cy || cw != r_cw || ch != r_ch)) { rip_touch(G, r_cx, r_cy, r_cx + r_cw - 1, r_cy + r_ch - 1); r_cur = 0; }
	int any = G->dx0 <= G->dx1 && G->dy0 <= G->dy1;
	if (!any && (!on || r_cur)) return;
	mv_rect_t r = { 0, 0, 0, 0 };
	if (any) {
		int x0 = G->dx0 & ~1, x1 = G->dx1 | 1;
		r_put(s, x0, G->dy0, x1, G->dy1);
		r = (mv_rect_t){ px0 + x0, py0 + r_y(G->dy0), x1 - x0 + 1, r_y(G->dy1 + 1) - r_y(G->dy0) };
		mv_win_update(w, &r);
		rip_seen(G);
	}
	r_cur = 0;
	if (on) {
		r = (mv_rect_t){ px0 + x, py0 + r_y(y + ch) - 2, cw, 2 };
		mv_fill(s, &r, 0xFF000000u | rip_rgb(G->pal[15]));
		mv_win_update(w, &r);
		r_cur = 1; r_cx = x; r_cy = y; r_cw = cw; r_ch = ch;
	}
}

/* ---------------------------------------------------------------- the answers kept for a BBS: <Settings>/bbs.ans */
#define R_VARS 24
static struct { char name[RIPC_NAME], val[RIPC_LINE]; uint8_t keep; } r_v[R_VARS];
static int r_nv, r_keep;
static char r_who[80];                  /* host:port */
static char r_ans[8192];
static void r_path(char *b, size_t n) { snprintf(b, n, "%s", onl_cfg); char *e = strrchr(b, '.'); if (e) snprintf(e, 5, ".ans"); }
static int r_get(void *ctx, const char *name, char *b, int size)
{
	(void)ctx;
	for (int i = 0; i < r_nv; i++) if (!strcmp(r_v[i].name, name)) return snprintf(b, (size_t)size, "%s", r_v[i].val);
	return -1;
}
static void r_load(void)                /* lines "host:port<TAB>NAME<TAB>value", the value in the BBS's own characters */
{
	char p[100];
	r_nv = 0;
	r_path(p, sizeof p);
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, r_ans, sizeof r_ans - 1);
	if (fd >= 0) mv_close(fd);
	r_ans[n > 0 ? n : 0] = 0;
	for (char *l = r_ans, *e; *l && r_nv < R_VARS; l = e) {
		if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
		char *a = strchr(l, '\t'), *v = a ? strchr(a + 1, '\t') : 0;
		if (!v) continue;
		*a++ = *v++ = 0;
		if (strcmp(l, r_who)) continue;
		snprintf(r_v[r_nv].name, RIPC_NAME, "%s", a);
		snprintf(r_v[r_nv].val, RIPC_LINE, "%s", v);
		r_v[r_nv++].keep = 1;
	}
}
static void r_save(void)                /* the other BBSes' lines as they are */
{
	char p[100];
	uint32_t k = 0, me = (uint32_t)strlen(r_who);
	r_path(p, sizeof p);
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, r_ans, sizeof r_ans - 1);
	if (fd >= 0) mv_close(fd);
	r_ans[n > 0 ? n : 0] = 0;
	for (char *l = r_ans, *e; *l; l = e) {
		e = strchr(l, '\n');
		e = e ? e + 1 : l + strlen(l);
		if (!strncmp(l, r_who, me) && l[me] == '\t') continue;
		memmove(r_ans + k, l, (size_t)(e - l));
		k += (uint32_t)(e - l);
	}
	if ((fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) < 0) return;
	mv_write(fd, r_ans, k);
	for (int i = 0; i < r_nv; i++) if (r_v[i].keep) {
		char b[240];
		mv_write(fd, b, (uint32_t)snprintf(b, sizeof b, "%s\t%s\t%s\n", r_who, r_v[i].name, r_v[i].val));
	}
	mv_close(fd);
}
static void r_set(void *ctx, const char *name, const char *val)
{
	int i = 0;
	(void)ctx;
	while (i < r_nv && strcmp(r_v[i].name, name)) i++;
	if (i == R_VARS) return;
	if (i == r_nv) r_nv++;
	int was = r_v[i].keep;
	snprintf(r_v[i].name, RIPC_NAME, "%s", name);
	snprintf(r_v[i].val, RIPC_LINE, "%s", val);
	for (char *c = r_v[i].val; *c; c++) if (*c == '\t' || *c == '\n' || *c == '\r') *c = ' ';
	r_v[i].keep = (uint8_t)r_keep;
	if (was || r_keep) r_save();
	r_keep = 0;
}

/* ---------------------------------------------------------------- what the variables do, what they are */
static void r_env(void *ctx, struct ripc_env *e)
{
	time_t now = time(0);
	const struct tm *d = localtime(&now);
	(void)ctx;
	*e = (struct ripc_env){ .year = d->tm_year + 1900, .mon = d->tm_mon + 1, .day = d->tm_mday, .h = d->tm_hour, .m = d->tm_min, .s = d->tm_sec, .mx = r_mx, .my = r_my, .mb = r_mb, .cells = r_cells,
		.tw = X->on, .font = X->font + 1, .x0 = X->x0, .y0 = X->y0, .x1 = X->x1, .y1 = X->y1, .cx = X->x, .cy = X->y, .cursor = X->cursor, .bar = 1 };
	if (r_cells) { static const uint8_t cw[5] = { 8, 7, 8, 7, 16 }, ch[5] = { 8, 8, 14, 14, 14 }; e->mx = r_mx / cw[X->font] - X->x0; e->my = r_my / ch[X->font] - X->y0; }
}
#define R_SHOTS 4                       /* pictures kept at a time, 112 KB each */
static struct { uint8_t *b; uint8_t pal[16]; } r_shot[11];
static void r_keep_pic(int k)
{
	int n = 0;
	for (int i = 0; i < 11; i++) n += r_shot[i].b != 0;
	if (!r_shot[k].b && (n >= R_SHOTS || !(r_shot[k].b = malloc(RIP_W * RIP_H_ / 2)))) return;
	for (int i = 0; i < RIP_W * RIP_H_ / 2; i++) r_shot[k].b[i] = (uint8_t)(G->pic[2 * i] << 4 | G->pic[2 * i + 1]);
	memcpy(r_shot[k].pal, G->pal, 16);
}
static void r_back_pic(int k)
{
	if (!r_shot[k].b) return;
	for (int i = 0; i < RIP_W * RIP_H_ / 2; i++) { G->pic[2 * i] = r_shot[k].b[i] >> 4; G->pic[2 * i + 1] = r_shot[k].b[i] & 15; }
	memcpy(G->pal, r_shot[k].pal, 16);
	G->newpal = 1;
}
static struct { struct rip_field f[RIP_FIELDS]; char pool[RIP_POOL]; int nf, npool; } *r_fields;
static struct { int kept, on, font, wrap, x0, y0, x1, y1, x, y; } r_text;
static void r_act(void *ctx, const char *n)
{
	(void)ctx;
#define IS(s) (!strcmp(n, s))
	const int all = IS("SAVEALL"), back1 = IS("RESTOREALL") || IS("RESTALL");
	if (!ron) { if (IS("BEEP")) mv_beep(MV_BEEP_INFO); return; }
	ript_flush(X);
	if (IS("RESET")) { rip_do(G, "*", 1); return; }
	if (IS("MKILL")) { rip_do(G, "1K", 2); return; }
	if (IS("EGW")) { rip_do(G, "E", 1); return; }
	if (IS("ETW")) { ript_command(X, "e", 1); return; }
	if (IS("DTW")) { ript_off(X); return; }
	if (IS("CON") || IS("COFF")) { X->cursor = IS("CON"); return; }
	if (IS("PCB")) { rip_paste(G, G->cx, G->cy, 0); return; }
	if (IS("BEEP") || IS("BLIP") || IS("MUSIC") || IS("PHASER") || !strncmp(n, "REVPHASER", 9)) { mv_beep(MV_BEEP_INFO); return; }
	if (IS("ALARM")) { mv_beep(MV_BEEP_ERROR); return; }
	if ((all || IS("SMF")) && (r_fields || (r_fields = malloc(sizeof *r_fields)))) {
		memcpy(r_fields->f, G->f, sizeof G->f);
		memcpy(r_fields->pool, G->pool, sizeof G->pool);
		r_fields->nf = G->nf;
		r_fields->npool = G->npool;
	}
	if ((back1 || IS("RMF")) && r_fields) {
		memcpy(G->f, r_fields->f, sizeof G->f);
		memcpy(G->pool, r_fields->pool, sizeof G->pool);
		G->nf = r_fields->nf;
		G->npool = r_fields->npool;
	}
	if (all || IS("STW")) { r_text.kept = 1; r_text.on = X->on; r_text.font = X->font; r_text.wrap = X->wrap; r_text.x0 = X->x0; r_text.y0 = X->y0; r_text.x1 = X->x1; r_text.y1 = X->y1; r_text.x = X->x; r_text.y = X->y; }
	if ((back1 || IS("RTW")) && r_text.kept) { ript_window(X, r_text.on, r_text.font, r_text.wrap, r_text.x0, r_text.y0, r_text.x1, r_text.y1); if (r_text.on) { X->x = r_text.x; X->y = r_text.y; } }
	if (!strncmp(n, "SAVE", 4) && (!n[4] || (n[4] <= '9' && !n[5]))) r_keep_pic(n[4] ? n[4] - '0' + 1 : 0);
	else if (all) r_keep_pic(0);
	if (!strncmp(n, "RESTORE", 7) && (!n[7] || (n[7] <= '9' && !n[8]))) r_back_pic(n[7] ? n[7] - '0' + 1 : 0);
	else if (back1) r_back_pic(0);
#undef IS
}

/* ---------------------------------------------------------------- the questions */
static void r_done(int r);
static void r_d_close(void)
{
	if (r_du) mv_ui_free(r_du);
	if (r_dw) mv_win_close(r_dw);
	r_du = 0;
	r_dw = 0;
}
static void r_d_draw(void)              /* the head of a list; the line under a question */
{
	char b[RIPC_LINE * 3];
	mv_surface_t *s = r_dw ? mv_win_surface(r_dw) : 0;
	mv_rect_t r = { 16, 100, 400, 18 };
	if (!s) return;
	if (C->ask.kind == RIPC_LIST) {
		r = (mv_rect_t){ 16, 12, 300, 20 };
		mv_fill(s, &r, C_PAGE);
		if (*C->ask.q) bb_utf8(B.cp, C->ask.q, b, sizeof b); else snprintf(b, sizeof b, "%s", T(112, "Choose:"));
		mv_text(s, b13, 16, 27, b, mv_text_fit(b13, b, -1, 300), ONL_C_TXT);
		mv_win_update(r_dw, &r);
		return;
	}
	mv_fill(s, &r, C_PAGE);
	snprintf(b, sizeof b, T(114, "The variable %s. Without your answer the BBS gets an empty line."), C->ask.name);
	mv_text(s, r11, 16, 112, b, mv_text_fit(r11, b, -1, 398), C_DIM);
	mv_win_update(r_dw, &r);
}
static void r_d_open(void)              /* C->ask */
{
	const struct ripc_ask *q = &C->ask;
	const int list = q->kind == RIPC_LIST, rows = q->n < 4 ? 4 : q->n > 10 ? 10 : q->n;
	const int32_t aw = list ? 332 : 430, lh = rows * 20 + 6, ah = list ? 44 + lh + 56 : 188;
	static char t[RIPC_ITEMS][RIPC_LINE * 3];
	const char *p[RIPC_ITEMS];
	char b[RIPC_LINE * 3 + 8];
	struct mv_win_new n = { sizeof n, list ? T(110, "The BBS offers a choice") : T(111, "The BBS asks"), MV_WIN_CENTER, MV_WIN_CENTER, aw, ah, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	if (!(r_dw = mv_win_open(&n))) return;
	if (!(r_du = mv_ui_new(r_dw))) { r_d_close(); return; }
	struct mv_ui_item it = { .size = sizeof it };
	bb_utf8(B.cp, *q->q ? q->q : q->name, b, sizeof b);
	it.kind = list ? MV_UI_OWN : MV_UI_LABEL; it.x = 16; it.y = 14; it.w = (int16_t)(aw - 32); it.h = list ? 18 : 0; it.text = b;
	mv_ui_add(r_du, &it);
	if (list) {
		for (int i = 0; i < q->n; i++) { bb_utf8(B.cp, q->text[i], t[i], sizeof t[i]); p[i] = t[i]; }
		it.kind = MV_UI_LIST; it.y = 38; it.h = (int16_t)lh; it.text = 0;
		r_d_what = mv_ui_add(r_du, &it);
		mv_ui_items(r_du, r_d_what, p, (uint32_t)q->n);
		mv_ui_set(r_du, r_d_what, 0);
	} else {
		bb_utf8(B.cp, q->def, t[0], sizeof t[0]);
		it.kind = MV_UI_FIELD; it.y = 38; it.h = 0; it.text = t[0]; it.max = q->width * 2;
		r_d_what = mv_ui_add(r_du, &it);
		it.kind = MV_UI_CHECK; it.y = 74; it.h = 0; it.max = 0; it.text = T(113, "Remember the answer for this BBS");
		r_d_keep = mv_ui_add(r_du, &it);
		it.kind = MV_UI_OWN; it.y = 100; it.h = 18; it.text = 0;
		mv_ui_add(r_du, &it);
	}
	it.kind = MV_UI_BUTTON; it.h = 0; it.y = (int16_t)(ah - 40); it.w = list ? 100 : 110; it.x = (int16_t)(aw - 14 - it.w); it.flags = MV_UI_DEFAULT; it.text = list ? T(115, "Choose") : T(116, "Answer");
	r_d_ok = mv_ui_add(r_du, &it);
	it.w = list ? 100 : 120; it.x = (int16_t)(it.x - 10 - it.w); it.flags = (uint16_t)(MV_UI_CANCEL | (list && q->must ? MV_UI_OFF : 0)); it.text = list ? T(205, "Cancel") : T(117, "Do not answer");
	r_d_no = mv_ui_add(r_du, &it);
	mv_ui_focus(r_du, r_d_what);
	mv_ui_draw(r_du);
	r_d_draw();
}
static void r_d_end(int yes)
{
	char u8[RIPC_LINE * 3], a[RIPC_LINE + 8];
	const char *s = 0;
	if (yes && C->ask.kind == RIPC_LIST) {
		int32_t k = mv_ui_get(r_du, r_d_what);
		if (k < 0 || k >= C->ask.n) return;
		s = strcpy(a, C->ask.val[k]);
	} else if (yes) {
		int k = 0, n = 0;
		mv_ui_text_get(r_du, r_d_what, u8, sizeof u8);
		const char *q = u8, *e = u8 + strlen(u8);
		for (uint32_t c; n < C->ask.width && bb_utf(&q, e, &c); n++) { int m = bb_key(&B, c, (uint8_t *)a + k); if (k + m < RIPC_LINE) k += m; }
		a[k] = 0;
		s = a;
		r_keep = mv_ui_get(r_du, r_d_keep) != 0;
	} else if (C->ask.kind == RIPC_LIST && C->ask.must) return;
	r_d_close();
	r_done(ripc_answer(C, s));
}
static void r_d_event(const struct mv_event *ev)        /* its window's (0: a tick) */
{
	struct mv_ui_act a = { .size = sizeof a };
	if (ev && ev->type == MV_EV_CLOSE) { r_d_end(0); return; }
	if (ev && ev->type == MV_EV_CHAR && C->ask.kind == RIPC_LIST)
		for (int i = 0; i < C->ask.n; i++) if (C->ask.key[i] && (ev->ch | 32) == (C->ask.key[i] | 32u)) { mv_ui_set(r_du, r_d_what, i); r_d_end(1); return; }
	if (mv_ui_event(r_du, ev, &a) != 1) return;
	if ((a.what == MV_UI_PRESS && a.id == r_d_ok) || a.what == MV_UI_ENTER) r_d_end(1);
	else if (a.what == MV_UI_PRESS && a.id == r_d_no) r_d_end(0);
}

/* ---------------------------------------------------------------- the commands */
static void r_command(const char *s, int n)             /* of level 1: a query, a variable */
{
	if (s[1] == 'D') r_done(ripc_define(C, s + 2, n - 2));
	else if (n >= 6 && s[2] == '0') { r_cells = 0; r_done(ripc_query(C, s + 6, n - 6)); }
	else if (n >= 6 && (s[2] == '1' || s[2] == '2')) {
		int k = s[2] - '1';
		r_nclick[k] = n - 6;
		memcpy(r_click1[k], s + 6, (size_t)(n - 6));
		if (n == 11 && !memcmp(s + 6, "$OFF$", 5)) r_nclick[k] = 0;
	}
}
static void r_next(void)                /* what has waited */
{
	static char b[RIP_CMD + 1];
	while (r_nq && !r_dw) {
		int n = r_q[0] << 8 | r_q[1];
		memcpy(b, r_q + 2, (size_t)n);
		b[n] = 0;
		r_nq -= n + 2;
		memmove(r_q, r_q + n + 2, (size_t)r_nq);
		r_command(b, n);
	}
}
static void r_done(int r)               /* of ripcmd.c: an answer to send, or the user is asked */
{
	while (r == RIPC_ASK) {
		r_d_open();
		if (r_dw) { r_cur = 0; if (ron) rip_touch(G, r_cx, r_cy, r_cx + r_cw - 1, r_cy + r_ch - 1); return; }
		r = ripc_answer(C, 0);          /* no window: no answer */
	}
	if (C->n) say(C->out, (uint32_t)C->n);
	C->n = 0;
}
static void r_other(void *ctx, const char *s, int n)
{
	(void)ctx;
	if (ript_command(X, s, n) || n < 2 || s[0] != '1' || (s[1] != 27 && s[1] != 'D')) return;
	if (!r_dw) { r_command(s, n); return; }
	if (r_nq + n + 2 > (int)sizeof r_q) return;
	r_q[r_nq++] = (uint8_t)(n >> 8);
	r_q[r_nq++] = (uint8_t)n;
	memcpy(r_q + r_nq, s, (size_t)n);
	r_nq += n;
}
static void r_before(void *ctx)
{
	(void)ctx;
	if (!ron) {
		uint8_t *p = malloc(RIP_W * RIP_H_);
		if (!p) { G->off = G->over = 1; return; }       /* no memory for it: a terminal of text */
		memset(p, 0, RIP_W * RIP_H_);
		G->pic = p;
		G->clip = malloc(RIP_W * RIP_H_);
		G->newpal = 1;
		ron = r_new = 1;
	}
	ript_flush(X);
}
static void r_words(void *ctx, const uint8_t *b, uint32_t n) { (void)ctx; if (ron) ript_feed(X, b, n); else bb_put(&B, b, n); }
static void r_query(void *ctx) { (void)ctx; to_server(0, (const uint8_t *)"RIPSCRIP015400", 14); }
static void r_chosen(void *ctx, int i) { (void)ctx; ripc_chosen(C, G, i); }
static void r_feed(void *ctx, const uint8_t *b, uint32_t n) { (void)ctx; rip_feed(G, b, n); }

/* ---------------------------------------------------------------- the user */
static void r_press(int i)              /* the field i: its command */
{
	r_cells = 0;
	if (up_at && !r_dw && !z_busy()) r_done(ripc_click(C, G, i));
}
static int r_key(int c)                 /* a byte typed: a button's key */
{
	int i = ron && up_at && !r_dw && !z_busy() ? rip_key(G, c) : -1;
	if (i < 0) return 0;
	r_press(i);
	r_show();
	return 1;
}
static int r_same(void) { return r_held < G->nf && G->f[r_held].at == r_was.at && G->f[r_held].x0 == r_was.x0 && G->f[r_held].y0 == r_was.y0; }
static int r_mouse(const struct mv_event *e)    /* 1: taken */
{
	int x = 0, y = 0, in = r_dot(e, &x, &y), i = in ? rip_hit(G, x, y) : -1;
	if (e->type != MV_EV_MOUSE_MOVE && e->type != MV_EV_BUTTON_DOWN && e->type != MV_EV_BUTTON_UP) return 0;
	if (in) { r_mx = x; r_my = y; }
	r_mb = (e->buttons & 1) | (e->buttons & 4) >> 1 | (e->buttons & 2) << 1;
	int hand = i >= 0 && up_at;
	if (hand != r_hand) { r_hand = hand; mv_win_cursor(w, hand ? MV_CURSOR_HAND : MV_CURSOR_ARROW); }
	if (r_held >= 0 && !r_same()) r_held = -1;
	const int look1 = r_held >= 0 && !(r_was.how & (RIP_RADIO | RIP_CHECK));
	if (e->type == MV_EV_BUTTON_DOWN && e->button == 1 && in && up_at && !r_dw) {
		if (i >= 0) {
			r_held = i;
			r_was = G->f[i];
			if (!(r_was.how & (RIP_RADIO | RIP_CHECK))) rip_press(G, i, 1);
		} else {
			int cw, ch, cx, cy, t = ript_cursor(X, &cx, &cy, &cw, &ch) && x >= X->x0 * cw && x < (X->x1 + 1) * cw && y >= X->y0 * ch && y < (X->y1 + 1) * ch;
			t = t && r_nclick[1];
			if (r_nclick[t]) { r_cells = t; r_mb |= 1; r_done(ripc_query(C, r_click1[t], r_nclick[t])); }
		}
	} else if (e->type == MV_EV_MOUSE_MOVE && look1) rip_press(G, r_held, i == r_held);
	else if (e->type == MV_EV_BUTTON_UP && e->button == 1 && r_held >= 0) {
		int k = r_held;
		r_held = -1;
		if (look1) rip_press(G, k, 0);
		if (i == k) r_press(k);         /* let go beside it: nothing */
	}
	r_show();
	return 1;
}

/* ---------------------------------------------------------------- begun, ended */
static void r_drop(void)
{
	r_d_close();
	for (int i = 0; i < 11; i++) { free(r_shot[i].b); r_shot[i].b = 0; }
	free(r_fields);
	r_fields = 0;
	if (G) { free(G->pic); free(G->clip); }
	free(G);
	free(X);
	free(C);
	G = 0;
	X = 0;
	C = 0;
	B.pic = 0;
	ron = r_new = r_cur = r_nq = r_nclick[0] = r_nclick[1] = r_text.kept = 0;
	r_held = -1;
	if (r_hand) { r_hand = 0; mv_win_cursor(w, MV_CURSOR_ARROW); }
}
static void r_start(void)               /* a connection to a BBS with RIPscrip on */
{
	const struct onl_service *s = &onl_s[onl_sel];
	r_drop();
	if (s->plain) return;
	G = malloc(sizeof *G);
	X = malloc(sizeof *X);
	C = malloc(sizeof *C);
	if (!G || !X || !C) { r_drop(); return; }
	rip_init(G, 0);
	G->text = r_words;
	G->other = r_other;
	G->before = r_before;
	G->query = r_query;
	G->field = r_chosen;
	ript_init(X, G, B.cp);
	X->send = to_server;
	ripc_init(C);
	C->env = r_env;
	C->act = r_act;
	C->get = r_get;
	C->set = r_set;
	snprintf(r_who, sizeof r_who, "%s:%d", s->host, s->port);
	r_load();
	B.pic = r_feed;
}
