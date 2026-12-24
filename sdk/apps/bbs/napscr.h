/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О54: NAPLPS in the window, a part of bbs.c (the approved sketch docs/sketches/o54-naplps.png): ESC % A of a service makes the
 * picture of nap.c the screen, 640 x 480 dots; ESC % @ brings the text back. What comes waits in n_q while a pause lasts or the
 * picture is drawn: the window and the keys do not wait. A .nap file from the card, no BBS: the same. */
#include "nap.h"

static struct nap *N;                   /* with non only */
static uint8_t n_q[6144];
static uint32_t n_nq;
static int n_plain, n_held;             /* the setting: no NAPLPS; of ESC % A so many bytes wait for the rest */
static int n_new, n_cur, n_cx, n_cy, n_cw, n_ch;        /* it has just become the screen; the cursor as it is drawn */
static int n_end;                       /* a file: 1 read, 2 drawn */
static uint32_t n_lut[256];             /* two dots -> two of RGB565 */
static char n_path[300];                /* the file, for F5 */
static int n_said;                      /* the seconds in the line under the screen */

static uint32_t n_ms(void) { return (uint32_t)(mv_time_us() / 1000); }
static int n_room(void) { return n_nq + 1100 <= sizeof n_q; }
static int n_more(void) { return n_nq || nap_busy(N) || (*v_nm && n_end < 2); }

/* ---------------------------------------------------------------- the picture into the window */
static void n_put(mv_surface_t *s, int x0, int y0, int x1, int y1)      /* x0 even, x1 odd */
{
	const uint32_t w2 = (uint32_t)(x1 - x0 + 1) / 2;
	for (int y = y0; y <= y1; y += 16) {
		const int h = y1 - y + 1 < 16 ? y1 - y + 1 : 16;
		uint32_t *d = dots;
		for (int k = 0; k < h; k++) {
			const uint16_t *p = (const uint16_t *)(const void *)(N->pic + (y + k) * NAP_W + x0);
			for (uint32_t i = 0; i < w2; i++) { uint32_t v = *p++; *d++ = n_lut[(v >> 4 | v) & 255]; }
		}
		mv_put(s, px0 + x0, py0 + y, dots, w2 * 2, (uint32_t)h, w2 * 4, MV_FMT_RGB565);
	}
}
static void n_show(void)
{
	mv_surface_t *s = term ? mv_win_surface(w) : 0;
	int x, y, cw, ch;
	if (!s || n_new) return;
	if (N->newpal) {
		uint32_t c[16];
		for (int i = 0; i < 16; i++) {
			uint32_t v = nap_rgb(N, i);
			c[i] = RGB565(v >> 16, v >> 8 & 255, v & 255);
			if ((N->newpal >> i & 1) && N->cx1[i] >= N->cx0[i]) nap_touch(N, N->cx0[i], N->cy0[i], N->cx1[i], N->cy1[i]);
		}
		for (int i = 0; i < 256; i++) n_lut[i] = c[i >> 4] << 16 | c[i & 15];
		N->newpal = 0;
	}
	const int on = nap_cursor(N, &x, &y, &cw, &ch) && up_at && cw > 0 && ch > 2 && (phase || N->cursor == 1);
	if (n_cur && (!on || x != n_cx || y != n_cy || cw != n_cw || ch != n_ch)) { nap_touch(N, n_cx, n_cy + n_ch - 2, n_cx + n_cw - 1, n_cy + n_ch - 1); n_cur = 0; }
	if (N->dx0 <= N->dx1 && N->dy0 <= N->dy1) {
		const int x0 = N->dx0 & ~1, x1 = N->dx1 | 1, y0 = N->dy0, y1 = N->dy1;
		n_put(s, x0, y0, x1, y1);
		mv_rect_t r = { px0 + x0, py0 + y0, x1 - x0 + 1, y1 - y0 + 1 };
		mv_win_update(w, &r);
		nap_seen(N);
		n_cur = 0;
	}
	if (on && !n_cur) {
		mv_rect_t r = { px0 + x, py0 + y + ch - 2, cw, 2 };
		mv_fill(s, &r, 0xFF000000u | nap_rgb(N, N->fg));
		mv_win_update(w, &r);
		n_cur = 1; n_cx = x; n_cy = y; n_cw = cw; n_ch = ch;
	}
}

/* ---------------------------------------------------------------- begun, ended */
static void n_drop(void)
{
	if (N) free(N->pic);
	free(N);
	N = 0;
	non = n_new = n_cur = n_held = n_end = n_said = 0;
	n_nq = 0;
}
static int n_on(void)                   /* 0: no memory for it: the terminal of text stays */
{
	uint8_t *p = 0;
	n_drop();
	if (!(N = malloc(sizeof *N)) || !(p = malloc(NAP_W * NAP_H_))) { free(N); N = 0; return 0; }
	N->now = n_ms();
	nap_init(N, p);
	N->newpal = 0xFFFF;
	non = n_new = 1;
	return 1;
}

/* ---------------------------------------------------------------- what comes from the BBS: all that is for the screen */
static void n_text(const uint8_t *b, uint32_t n) { if (G) r_feed(0, b, n); else bb_put(&B, b, n); }
static void n_feed(void *ctx, const uint8_t *b, uint32_t n)
{
	(void)ctx;
	while (n) {
		if (non) {
			if (n > sizeof n_q - n_nq) n = sizeof n_q - n_nq;       /* never: net() asks n_room() */
			memcpy(n_q + n_nq, b, n);
			n_nq += n;
			return;
		}
		if (!n_held) {
			uint32_t k = 0;
			while (k < n && (b[k] != 27 || n_plain)) k++;
			if (k) n_text(b, k);
			b += k;
			n -= k;
			if (n) { n_held = 1; b++; n--; }
		} else if (n_held == 1 && *b == '%') { n_held = 2; b++; n--; }
		else if (n_held == 2) {         /* another one, such as G, UTF-8: nothing, it is not for the screen */
			n_held = 0;
			if (*b == 'A') { if (ron) r_start(); n_on(); }  /* a picture of RIPscrip ends: there is no room for both */
			b++;
			n--;
		} else { n_held = 0; n_text((const uint8_t *)"\033", 1); }
	}
}
static void n_off(void)                 /* the text again: what waits is for it */
{
	static uint8_t b[sizeof n_q];
	const uint32_t n = n_nq;
	memcpy(b, n_q, n);
	n_drop();
	n_new = 1;
	if (n) n_feed(0, b, n);
}
static int n_go(void)                   /* the program's loop: some of what waits */
{
	static uint64_t shown;
	if (!non) return 0;
	nap_tick(N, n_ms());
	if (v_fd >= 0 && n_room()) {
		int32_t k = mv_read(v_fd, n_q + n_nq, 1024);
		if (k > 0) n_nq += (uint32_t)k;
		else { mv_close(v_fd); v_fd = -1; n_end = 1; }
	}
	if ((n_nq || nap_busy(N)) && !N->waiting) {
		uint32_t k = nap_feed(N, n_q, n_nq);
		n_nq -= k;
		memmove(n_q, n_q + k, n_nq);
		if (N->bell) { N->bell = 0; mv_beep(MV_BEEP_INFO); }
		if (N->leave) {
			N->leave = 0;
			if (!*v_nm) { n_off(); return 1; }
		}
	}
	if (n_end == 1 && !n_nq && !nap_busy(N)) { nap_end(N); n_end = 2; }
	if (!n_more() || N->waiting || mv_time_us() - shown > 250000) { n_show(); shown = mv_time_us(); }
	return 0;
}
static uint32_t n_due(void)             /* us until it must be called again */
{
	if (n_more() && !N->waiting) return 0;
	return N->waiting || N->nbl ? 50000 : MV_FOREVER;
}

static void n_skip(void) { if (non) nap_skip(N); }

/* ---------------------------------------------------------------- a file from the card */
static int n_left(void) { return !N->waiting ? 0 : fixed_time ? 2 : (int)((N->until - N->now + 999) / 1000); }
static const char *n_foot(char *b, size_t n)
{
	if (!non || !*v_nm) return 0;
	n_said = n_left();
	if (n_said) snprintf(b, n, T(125, "a pause: %d s    Space — go on    F5 — from the start"), n_said);
	else snprintf(b, n, "NAPLPS    %s", T(126, "F5 — from the start"));
	return b;
}
static void n_again(void)
{
	int32_t fd = mv_open(n_path, MV_O_RDONLY, 0);
	if (fd < 0) return;
	if (v_fd >= 0) mv_close(v_fd);
	v_fd = fd;
	n_nq = 0;
	n_end = n_cur = 0;
	nap_init(N, N->pic);
	N->newpal = 0xFFFF;
	nap_touch(N, 0, 0, NAP_W - 1, NAP_H_ - 1);
}

/* ---------------------------------------------------------------- a picture from the card, no BBS: .rip, its icons beside it, nothing is written; .nap */
static void v_ask(void)
{
	struct mv_ui_file f = { sizeof f, 0, T(121, "A picture"), 0, "RIP, NAPLPS\trip nap" };
	if (v_file || onl_busy()) return;
	v_file = mv_ui_file(u, &f);
	if (v_file < 0) v_file = 0;
}
static void v_answer(int32_t v)
{
	static const char *const ok[] = { "OK" };
	char p[300];
	v_file = 0;
	if (v != 0 || mv_ui_file_path(u, p, sizeof p) <= 0 || onl_busy()) return;
	char *s = strrchr(p, '/');
	int32_t fd = mv_open(p, MV_O_RDONLY, 0);
	if (!s || fd < 0) { if (fd >= 0) mv_close(fd); mv_ui_alert(u, T(121, "A picture"), T(95, "The file cannot be read"), ok, 1); return; }
	const char *e = strrchr(s, '.');
	const int nap = e && (e[1] | 32) == 'n' && (e[2] | 32) == 'a' && (e[3] | 32) == 'p' && !e[4];
	n_drop();
	if (nap) { r_drop(); n_on(); snprintf(n_path, sizeof n_path, "%s", p); }
	else if (r_new_all()) r_before(0);
	if (!ron && !non) { mv_close(fd); to_list(); mv_ui_alert(u, T(121, "A picture"), T(211, "Not enough memory"), ok, 1); return; }
	*s = 0;
	if (strlen(p) < sizeof r_dir) strcpy(r_dir, p);
	snprintf(v_nm, sizeof v_nm, "%s", s + 1);
	snprintf(service, sizeof service, "%s", s + 1);
	v_fd = fd;
	if (G) G->local = 1;
	r_new = n_new = back = 0;
	term = 1;
	window();
}
static void v_go(void)                  /* some more of it: the window stays alive */
{
	static uint8_t b[1024];
	if (non) {
		n_go();
		if (*v_nm && n_left() != n_said) foot();
		return;
	}
	if (v_fd < 0) return;
	int32_t k = mv_read(v_fd, b, sizeof b);
	ripf_tick(F);
	if (k > 0) rip_feed(G, b, (uint32_t)k);
	else { mv_close(v_fd); v_fd = -1; rip_feed(G, (const uint8_t *)"\r\n", 2); }
	r_show();
}
