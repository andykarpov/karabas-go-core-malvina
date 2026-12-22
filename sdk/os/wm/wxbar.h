/* Malvina OS (О41, sketch docs/sketches/o41-weather.png A, B2): the weather on the top bar - included by wm.c after the
 * clock's popover. A mark left of the updates' arrow (its picture, the temperature) while the forecast of
 * /disk/System/Settings/weather.txt is fresh (6 h) and weather.cfg shows it; a press: the popover (mopen 6) of now and 5
 * days. The forecast: /disk/System/Bin/weather.mvx -check started (no window) 20 s after the start, then when 30 min
 * passed since the last one fetched (a failed try: again in 5 min), and soon after weather.cfg changes the place or
 * the language does. The folder watched: the settings' (weather.cfg, weather.txt): a change only reads them again. */
#include "../../apps/weather/wxcore.h"
#include "net.h"

extern volatile uint32_t __mv_locale_gen;
#define WX_APP "/disk/System/Bin/weather.mvx"
#define WX_PICS "/disk/System/Weather/icons.wxi"   /* os/wm/wxicons.png as tools/mkicons.py --raw writes it */
#define WX_W 330                        /* the popover (B2) */
#define WX_H 246
static struct wx wxd;                   /* the forecast read */
static struct wx_cfg wxc;
static int wx_ok;                       /* the mark shown */
static int wx_bw;                       /* its width */
static char wx_temp[16];
static mv_surface_t *wx_pics;           /* the pictures (ARGB4444), loaded once shown */
static mv_port_t *wx_port;
uint32_t __mv_wm_wx_first_us = 20000000, __mv_wm_wx_retry_us = 300000000;    /* the first try after the start, a failed one again (the tests: less) */
int32_t __mv_wm_wx_again_s = 1800, __mv_wm_wx_fresh_s = 21600;               /* fetched again after, shown while */
uint32_t __mv_wm_wx_asked;              /* tries made (the tests) */
uint32_t __mv_wm_wx_load_us;            /* the pictures' longest load step took (the tests) */

static const struct mv_tstr wx_texts[WXT_N] = {
	TS(126, "Clear"), TS(127, "Mainly clear"), TS(128, "Partly cloudy"), TS(129, "Overcast"), TS(130, "Fog"), TS(131, "Drizzle"),
	TS(132, "Freezing drizzle"), TS(133, "Light rain"), TS(134, "Rain"), TS(135, "Heavy rain"), TS(136, "Freezing rain"),
	TS(137, "Light snow"), TS(138, "Snow"), TS(139, "Heavy snow"), TS(140, "Snow grains"), TS(141, "Showers"),
	TS(142, "Snow showers"), TS(143, "Thunderstorm"), TS(144, "Thunderstorm, hail") };
static const struct mv_tstr wx_dirs[8] = { TS(145, "N"), TS(146, "NE"), TS(147, "E"), TS(148, "SE"), TS(149, "S"), TS(150, "SW"), TS(151, "W"), TS(152, "NW") };

/* %s, %d and %% of f into b */
static void wx_fmt(char *b, uint32_t size, const char *f, const char *s1, int32_t d1, const char *s2)
{
	char *o = b, *e = b + size - 1;
	int ns = 0;
	for (; *f && o < e; f++) {
		if (*f != '%') { *o++ = *f; continue; }
		f++;
		if (*f == '%') *o++ = '%';
		else if (*f == 's') put_s(&o, e, ns++ ? (s2 ? s2 : "") : (s1 ? s1 : ""));
		else if (*f == 'd') { if (d1 < 0) { *o++ = '-'; d1 = -d1; } put_n(&o, e, d1, 1); }
		else if (!*f) break;
	}
	*o = 0;
}
static int32_t wx_x(void) { return (upd_n ? upd_x() - 6 : vol_on ? VOL_X0 : SW - 96) - wx_bw; }
static int32_t marks_left(void) { return wx_ok ? wx_x() : upd_n ? upd_x() - 6 : vol_on ? VOL_X0 : SW - 96; }
static int32_t titles_end(void) { return wx_ok ? wx_x() - 2 : upd_n ? upd_x() - 8 : SW - 96; }
static int wx_hit(int32_t x, int32_t y) { int z; return desk_on && wx_ok && y >= 0 && y < TOPH && x >= wx_x() && x < wx_x() + wx_bw && hit(x, y, &z) < 0; }
/* the pictures: "WXI1", w, h, ARGB4444 rows, put as read, 24 rows (4 KB) a pass of wm's loop: no stop seen (a PNG took
 * 0.75 s here, the whole file at once 0.17 s); shown once all came */
static int wx_pics_st;                  /* 0 not asked, 1 loading, 2 there, 3 none */
static int32_t wx_pics_fd = -1, wx_pics_y;
static void wx_paint(void);
static void wx_pics_step(void)
{
	if (wx_pics_st == 2 || wx_pics_st == 3) return;
	uint64_t t0 = mv_time_us();
	static uint16_t rows[88 * 24];
	if (!wx_pics_st) {
		uint8_t h[8];
		wx_pics_st = 3;
		if ((wx_pics_fd = mv_open(WX_PICS, MV_O_RDONLY, 0)) < 0) return;
		if (mv_read(wx_pics_fd, h, 8) == 8 && !memcmp(h, "WXI1", 4) && (h[4] << 8 | h[5]) == 88 && (h[6] << 8 | h[7]) == 480
		    && (wx_pics = mv_surface_new(88, 480, MV_FMT_ARGB4444, 0))) { wx_pics_st = 1; wx_pics_y = 0; }
		else { mv_close(wx_pics_fd); wx_pics_fd = -1; }
	} else if (mv_read(wx_pics_fd, rows, sizeof rows) != (int32_t)sizeof rows) {
		mv_close(wx_pics_fd); wx_pics_fd = -1;
		mv_surface_free(wx_pics); wx_pics = 0;
		wx_pics_st = 3;
	} else {
		mv_put(wx_pics, 0, wx_pics_y, rows, 88, 24, 176, MV_FMT_ARGB4444);
		if ((wx_pics_y += 24) >= 480) {
			mv_close(wx_pics_fd); wx_pics_fd = -1;
			wx_pics_st = 2;
			bar_dirty = 1;
			if (mopen == 6) wx_paint();
		}
	}
	uint32_t d = (uint32_t)(mv_time_us() - t0);
	if (d > __mv_wm_wx_load_us) __mv_wm_wx_load_us = d;
}
static void wx_layout(void)             /* the mark from the forecast, the settings and the time: drawn again when it changed */
{
	int was = wx_ok, was_code = wxd.code * 2 + wxd.day;
	static int shown_code = -1;
	char t[16];
	strcpy(t, wx_temp);
	int64_t age = mv_clock() - wxd.fetched;
	wx_ok = wxc.show && wxd.ok && age > -3600 && age < __mv_wm_wx_fresh_s;
	if (wx_ok) {
		wx_deg_str(wx_temp, wxd.t10, wxc.units_f, 0);
		fonts_desk();
		wx_bw = 6 + 16 + 4 + (f_r13 ? mv_text_width(f_r13, wx_temp, -1) : 24) + 8;
	}
	if (wx_ok != was || (wx_ok && (strcmp(t, wx_temp) || was_code != shown_code))) bar_dirty = 1;
	shown_code = was_code;
	if (!wx_ok && mopen == 6) menu_close();
}
static void wx_pic(mv_surface_t *s, int32_t x, int32_t y, int k, int size)   /* WX_* k at size 48, 24 or 16 */
{
	if (wx_pics_st != 2 || k < 0 || k >= 10) return;
	int32_t px = size == 48 ? 0 : size == 24 ? 48 : 72;
	mv_blend(s, x, y, wx_pics, &(mv_rect_t){ (int16_t)px, (int16_t)(k * size), (int16_t)size, (int16_t)size });
}
static void wx_bar(void)                /* bar_draw: the mark */
{
	if (!wx_ok) return;
	int32_t x = wx_x();
	int lit = mopen == 6;
	if (lit) mv_fill(base, &(mv_rect_t){ (int16_t)x, 0, (int16_t)wx_bw, TOPH - 1 }, C(MENU_ACC));
	wx_pic(base, x + 6, (TOPH - 1 - 16) / 2, wx_icon(wxd.code, wxd.day), 16);
	text_at(f_r13, x + 26, BAR_TY, wx_temp, lit ? 0xFFFFFFFFu : C(DESK_BAR_TEXT));
}
static int wx_read_file(const char *p, char *b, int32_t max)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n = 0;
	if (fd >= 0) { n = mv_read(fd, b, (uint32_t)max); mv_close(fd); }
	return n > 0 ? n : 0;
}
static uint32_t wx_sig;                 /* the place and language asked for: a new one - asked again soon */
static uint32_t wx_sig_now(void)
{
	uint32_t h = 2166136261u;
	const char *parts[4] = { wxc.set ? wxc.lat : "ip", wxc.set ? wxc.lon : "", wxc.server, mv_lang() };
	for (int k = 0; k < 4; k++) for (const char *s = parts[k]; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
	return h;
}
static void wx_paint(void);
static void wx_read(void)
{
	static char b[4096];
	int n = wx_read_file(WX_CFG, b, sizeof b);
	wx_cfg_parse(b, (size_t)n, &wxc);
	n = wx_read_file(WX_TXT, b, sizeof b);
	struct wx w;
	if (n && wx_parse(b, (size_t)n, &w)) wxd = w;         /* a broken one, none (weather -check renaming it): the one before kept */
	wx_layout();
	if (mopen == 6) wx_paint();
}
static void wx_check(void)              /* from input(): the files changed, time to fetch */
{
	static int watched;
	static uint64_t look, since, next;
	static int force;                   /* the place or the language changed: asked until a new forecast comes */
	if (!desk_on || !wx_port) return;
	uint64_t now = mv_time_us();
	if (!since) { since = now; next = now + __mv_wm_wx_first_us; wx_read(); wx_sig = wx_sig_now(); }
	int again = 0;
	for (struct mv_msg *q; (q = mv_msg_get(wx_port)); mv_free(q)) again = 1;
	if (!watched && now >= look) {
		look = now + 10000000;
		if (mv_dir_watch(wx_port, 1, "/disk/System/Settings") == 0) watched = again = 1;
	}
	static uint32_t lgen;
	if (lgen != __mv_locale_gen) { lgen = __mv_locale_gen; again = 1; }
	if (again) {
		int64_t was = wxd.fetched;
		wx_read();
		uint32_t s = wx_sig_now();
		if (s != wx_sig) { wx_sig = s; force = 1; if (next > now + 2000000 && now > since + 2000000) next = now + 2000000; }
		else if (wxd.fetched && wxd.fetched != was) force = 0;   /* a new one came */
	}
	static uint64_t tick;
	if (now - tick >= 1000000) { tick = now; wx_layout(); }   /* a forecast getting old: the mark goes */
	if (wx_ok) wx_pics_step();
	if (!wxc.show || now < next) return;
	int64_t age = mv_clock() - wxd.fetched;
	if (!force && wxd.fetched > 0 && age >= 0 && age < __mv_wm_wx_again_s) { next = now + 1000000; return; }
	next = now + __mv_wm_wx_retry_us;
	struct mv_net_status ns = { .size = sizeof ns };
	if (mv_net_status(&ns) || !ns.joined || !sys_have(WX_APP)) return;   /* no network: no process started for nothing */
	__mv_wm_wx_asked++;
	run_path(WX_APP, "-check");
}
static mv_font_t *wx_bigf;
static void wx_paint(void)
{
	mv_surface_t *s = cal_bk ? cal_bk : msurf;
	if (!s) return;
	mv_color_t tx = C(MENU_TEXT), dim = C(MENU_OFF), blue = look.dark ? 0xFF6EA8F0u : 0xFF2F6FC0u;
	mv_fill(s, 0, C(MENU_BG));
	mv_frame(s, &(mv_rect_t){ 0, 0, WX_W, WX_H }, C(MENU_LINE));
	char b[96], t1[16], t2[16];
	const char *place = wxc.set && wxc.name[0] ? wxc.name : wxd.place[0] ? wxd.place : T(153, "Weather");
	mv_text(s, f_b12, 14, 22, place, -1, tx);
	wx_fmt(b, sizeof b, wxc.set ? "%s" : T(154, "by IP · %s"), wxd.at[0] ? wxd.at + 11 : "", 0, 0);
	mv_text(s, f_r12, WX_W - 14 - mv_text_width(f_r12, b, -1), 22, b, -1, dim);
	wx_pic(s, 12, 32, wx_icon(wxd.code, wxd.day), 48);
	wx_deg_str(t1, wxd.t10, wxc.units_f, 0);
	mv_font_t *bf = wx_bigf ? wx_bigf : tfont;
	mv_text(s, bf, 70, 66, t1, -1, tx);
	int32_t dx = 70 + mv_text_width(bf, t1, -1) + 14;
	mv_text(s, f_r13, dx, 50, TT(wx_texts[wx_text(wxd.code)]), -1, tx);
	wx_deg_str(t2, wxd.feel10, wxc.units_f, 0);
	wx_fmt(b, sizeof b, T(155, "feels like %s"), t2, 0, 0);
	mv_text(s, f_r12, dx, 67, b, -1, dim);
	char l1[128], l2[128], *o;
	l1[0] = l2[0] = 0;
	o = l1;
	if (wxd.wind10 >= 0) { wx_fmt(b, sizeof b, T(156, "wind %d m/s, %s"), wxd.dir >= 0 ? TT(wx_dirs[wx_dir8(wxd.dir)]) : "", (wxd.wind10 + 5) / 10, 0); put_s(&o, l1 + 127, b); }
	if (wxd.hum >= 0) { if (o != l1) put_s(&o, l1 + 127, " · "); wx_fmt(b, sizeof b, T(157, "humidity %d %%"), 0, wxd.hum, 0); put_s(&o, l1 + 127, b); }
	*o = 0;
	o = l2;
	int en = !strcmp(mv_lang(), "en");
	if (wxd.hpa > 0) { wx_fmt(b, sizeof b, en ? T(158, "pressure %d hPa") : T(159, "pressure %d mm"), 0, en ? wxd.hpa : wx_mmhg(wxd.hpa), 0); put_s(&o, l2 + 127, b); }
	int today = 0;
	for (int k = 0; k < wxd.nd; k++) {
		const struct wx_day *d = &wxd.days[k];
		if (wxd.at[0] && d->y == (wxd.at[0] - '0') * 1000 + (wxd.at[1] - '0') * 100 + (wxd.at[2] - '0') * 10 + (wxd.at[3] - '0')
		    && d->m == (wxd.at[5] - '0') * 10 + (wxd.at[6] - '0') && d->d == (wxd.at[8] - '0') * 10 + (wxd.at[9] - '0')) { today = k; break; }
	}
	if (wxd.nd && wxd.days[today].rise[0]) {
		const struct wx_day *d = &wxd.days[today];
		const char *r = d->rise[0] == '0' ? d->rise + 1 : d->rise;
		if (o != l2) put_s(&o, l2 + 127, " · ");
		wx_fmt(b, sizeof b, T(160, "sunrise %s, sunset %s"), r, 0, d->set);
		put_s(&o, l2 + 127, b);
	}
	*o = 0;
	mv_text(s, f_r12, 14, 100, l1, -1, dim);
	mv_text(s, f_r12, 14, 117, l2, -1, dim);
	mv_fill(s, &(mv_rect_t){ 10, 128, WX_W - 20, 1 }, C(MENU_LINE));
	int cw = (WX_W - 16) / 5;
	for (int k = 0; k < 5 && today + k < wxd.nd; k++) {
		const struct wx_day *d = &wxd.days[today + k];
		int32_t cxk = 8 + k * cw + cw / 2;
		o = b;
		if (!k) { put_s(&o, b + 95, T(120, "Today")); *o = 0; }
		else {
			int64_t dn = days_of(d->y, d->m, d->d);
			put_s(&o, b + 95, TT(cal_wd2[(dn % 7 + 7 + 3) % 7])); *o++ = ' '; put_n(&o, b + 95, d->d, 1); *o = 0;
		}
		cal_text(s, k ? f_r12 : f_b12, cxk, 147, b, k ? dim : tx);
		wx_pic(s, cxk - 12, 154, wx_icon(d->code, 1), 24);
		wx_deg_str(t1, d->max10, wxc.units_f, 1);
		cal_text(s, f_b12, cxk, 202, t1, tx);
		wx_deg_str(t2, d->min10, wxc.units_f, 0);
		cal_text(s, f_r12, cxk, 219, t2, dim);
		if (d->rain10 >= 5) { wx_fmt(b, sizeof b, T(161, "%d mm"), 0, (d->rain10 + 5) / 10, 0); cal_text(s, f_r12, cxk, 236, b, blue); }
	}
	if (s != msurf && msurf) mv_copy(msurf, 0, 0, s, 0);
}
static void wx_open(void)
{
	if (mopen || sw_on || !wx_ok) return;
	mv_surface_t *n = mv_surface_new(WX_W, WX_H, MV_FMT_RGB565, 0);
	if (!n) return;
	fonts_desk();
	if (!wx_bigf) wx_bigf = mv_font_open(0, look.small ? 24 : 30, 0);
	mopen = 6; mm = 0; mwin = -1; msub = -1; mhot = -1; mfresh = 1;
	menu_opened();
	layer0_off();
	msurf = n; mshadow = 1;
	cal_bk = mv_surface_new(WX_W, WX_H, MV_FMT_RGB565, 0);   /* the back one: a forecast come while open drawn whole */
	int32_t x = wx_x() + wx_bw / 2 - WX_W / 2;
	if (x > SW - WX_W - 4) x = SW - WX_W - 4;
	mx = x; my = TOPH; mw = WX_W; mh = WX_H;
	wx_paint();
	bar_dirty = 1;
}
static void wx_mouse(const struct k_input_ev *m, int moved)
{
	(void)moved;
	int32_t x = cx - mx, y = cy - my;
	int in = x >= 0 && x < mw && y >= 0 && y < mh;
	uint32_t nb = m->buttons, ch = nb ^ cbuttons;
	for (uint32_t b = 0; b < 3 && mopen == 6; b++) {
		if (!(ch & 1u << b)) continue;
		if ((nb >> b) & 1) {
			cbuttons |= 1u << b;
			if (!in && (!wx_hit(cx, cy) || !mfresh)) menu_close();   /* outside, the mark again: closed */
		} else {
			cbuttons &= ~(1u << b);
			if (b == 0) mfresh = 0;
		}
	}
	if (!mopen) cbuttons = nb;
}
const char *__mv_wm_wx_text(void) { return wx_ok ? wx_temp : ""; }   /* the mark's temperature, "" none (the tests) */
int32_t __mv_wm_wx_mid(void) { return wx_ok ? wx_x() + wx_bw / 2 : -1; }   /* its middle's x, -1 none */
static void wx_key(uint32_t k) { if (k == 0x29 || k == 0x28 || k == 0x58) menu_close(); }   /* Esc, Enter */
