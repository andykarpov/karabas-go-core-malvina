/* Malvina OS (О41): the weather of the top bar, the part shared by wm (os/wm/wm.c), the command weather (weather.c) and
 * Settings: the answer of karabas.uk (karabas-go-api /api/malvina/weather "MW1", /api/malvina/place "MP1", docs/API.md
 * there) parsed, the settings file, the units. Header only, no allocation, no libc beyond string.h: wm is in the kernel.
 * The text from the server is untrusted: lines cut, values range-checked, names cleaned of control bytes.
 *   /disk/System/Settings/weather.cfg   show = 0|1, place = ip|set, lat = , lon = , name = , units = c|f, server =
 *   /disk/System/Settings/weather.txt   "fetched <UTC seconds>", then the MW1 answer as it came (weather -check writes it)
 *   /disk/System/Weather/icons.wxi      the pictures (os/wm/wxicons.png: 48, 24, 16 px of each WX_* in a row; mkicons.py --raw) */
#ifndef WXCORE_H
#define WXCORE_H
#include <stdint.h>
#include <string.h>

#define WX_CFG "/disk/System/Settings/weather.cfg"
#define WX_TXT "/disk/System/Settings/weather.txt"
#define WX_SERVER "http://karabas.uk"
#define WX_DAYS 7
#define WX_PLACES 10

struct wx_day {
	int16_t y, m, d;
	int16_t code;
	int16_t max10, min10;           /* tenths of °C */
	int16_t rain10, wind10;         /* tenths of mm, of m/s */
	char rise[6], set[6];           /* "HH:MM", "" none */
};
struct wx {
	int ok;                         /* an answer with "now" */
	int64_t fetched;                /* UTC seconds */
	char place[96];                 /* "" when the place was chosen (the name is in weather.cfg) */
	int src_ip;
	char at[17];                    /* "2026-12-22 21:00", local */
	int16_t t10, feel10, code, day, hum, wind10, dir, hpa;
	int nd;
	struct wx_day days[WX_DAYS];
};
struct wx_cfg {
	int show, set, units_f;
	char lat[16], lon[16], name[96], server[96];
};
struct wx_place { char lat[16], lon[16], tz[40], name[96], detail[128]; };

static inline void wx_copy(char *d, size_t n, const char *s, size_t len)  /* a value: control bytes to spaces, cut whole */
{
	if (len >= n) { len = n - 1; while (len && ((uint8_t)s[len] & 0xC0) == 0x80) len--; }
	for (size_t k = 0; k < len; k++) d[k] = (uint8_t)s[k] < 32 || s[k] == 127 ? ' ' : s[k];
	d[len] = 0;
}
static inline int wx_num10(const char *s, const char *e, int32_t *v)    /* "-3.4" -> -34; 1 parsed */
{
	int neg = 0, any = 0;
	int32_t x = 0, f = 0;
	if (s < e && *s == '-') { neg = 1; s++; }
	while (s < e && *s >= '0' && *s <= '9') { if (x < 100000) x = x * 10 + (*s - '0'); s++; any = 1; }
	if (s < e && *s == '.') { s++; if (s < e && *s >= '0' && *s <= '9') { f = *s - '0'; s++; } while (s < e && *s >= '0' && *s <= '9') s++; }
	if (!any || s != e) return 0;
	*v = neg ? -(x * 10 + f) : x * 10 + f;
	return 1;
}
/* the value of "key=" in a line l..e of "k=v k=v": 1 found */
static inline int wx_kv(const char *l, const char *e, const char *key, int32_t *v)
{
	size_t kn = strlen(key);
	for (const char *p = l; p + kn < e; p++) {
		if ((p == l || p[-1] == ' ') && !memcmp(p, key, kn) && p[kn] == '=') {
			const char *s = p + kn + 1, *t = s;
			while (t < e && *t != ' ') t++;
			return wx_num10(s, t, v);
		}
	}
	return 0;
}
static inline int wx_kvs(const char *l, const char *e, const char *key, char *out, size_t n)
{
	size_t kn = strlen(key);
	for (const char *p = l; p + kn < e; p++)
		if ((p == l || p[-1] == ' ') && !memcmp(p, key, kn) && p[kn] == '=') {
			const char *s = p + kn + 1, *t = s;
			while (t < e && *t != ' ') t++;
			wx_copy(out, n, s, (size_t)(t - s));
			return 1;
		}
	return 0;
}
static inline int16_t wx_clamp(int32_t v, int32_t lo, int32_t hi) { return (int16_t)(v < lo ? lo : v > hi ? hi : v); }

/* weather.txt or a bare MW1 answer -> w; 1: a forecast (w->ok), 0: none (an error, a limit, garbage) */
static inline int wx_parse(const char *t, size_t n, struct wx *w)
{
	memset(w, 0, sizeof *w);
	const char *p = t, *end = t + n;
	int mw = 0;
	while (p < end) {
		const char *e = memchr(p, '\n', (size_t)(end - p));
		if (!e) e = end;
		const char *le = e > p && e[-1] == '\r' ? e - 1 : e;
		size_t l = (size_t)(le - p);
		int32_t v;
		if (l > 8 && !memcmp(p, "fetched ", 8)) {
			int64_t x = 0;
			for (const char *q = p + 8; q < le && *q >= '0' && *q <= '9'; q++) x = x * 10 + (*q - '0');
			w->fetched = x;
		} else if (l == 6 && !memcmp(p, "MW1 ok", 6)) mw = 1;
		else if (!mw) ;
		else if (l > 6 && !memcmp(p, "place ", 6)) wx_copy(w->place, sizeof w->place, p + 6, l - 6);
		else if (l == 6 && !memcmp(p, "src ip", 6)) w->src_ip = 1;
		else if (l == 19 && !memcmp(p, "at ", 3)) wx_copy(w->at, sizeof w->at, p + 3, 16);
		else if (l > 4 && !memcmp(p, "now ", 4)) {
			if (!wx_kv(p, le, "t", &v)) { p = e + 1; continue; }
			w->t10 = wx_clamp(v, -999, 999);
			w->feel10 = wx_kv(p, le, "feel", &v) ? wx_clamp(v, -999, 999) : w->t10;
			w->code = wx_kv(p, le, "code", &v) ? wx_clamp(v / 10, 0, 99) : 0;
			w->day = wx_kv(p, le, "day", &v) ? v != 0 : 1;
			w->hum = wx_kv(p, le, "hum", &v) ? wx_clamp(v / 10, 0, 100) : -1;
			w->wind10 = wx_kv(p, le, "wind", &v) ? wx_clamp(v, 0, 9999) : -1;
			w->dir = wx_kv(p, le, "dir", &v) ? wx_clamp(v / 10, 0, 360) : -1;
			w->hpa = wx_kv(p, le, "hpa", &v) ? wx_clamp(v / 10, 0, 2000) : -1;
			w->ok = 1;
		} else if (l > 15 && !memcmp(p, "day ", 4) && w->nd < WX_DAYS) {
			struct wx_day *d = &w->days[w->nd];
			const char *s = p + 4;
			if (!(s[4] == '-' && s[7] == '-' && s[10] == ' ')) { p = e + 1; continue; }
			d->y = (int16_t)((s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0'));
			d->m = (int16_t)((s[5] - '0') * 10 + (s[6] - '0'));
			d->d = (int16_t)((s[8] - '0') * 10 + (s[9] - '0'));
			if (d->m < 1 || d->m > 12 || d->d < 1 || d->d > 31) { p = e + 1; continue; }
			d->code = wx_kv(p, le, "code", &v) ? wx_clamp(v / 10, 0, 99) : 0;
			if (!wx_kv(p, le, "max", &v)) { p = e + 1; continue; }
			d->max10 = wx_clamp(v, -999, 999);
			d->min10 = wx_kv(p, le, "min", &v) ? wx_clamp(v, -999, 999) : d->max10;
			d->rain10 = wx_kv(p, le, "rain", &v) ? wx_clamp(v, 0, 9999) : 0;
			d->wind10 = wx_kv(p, le, "wind", &v) ? wx_clamp(v, 0, 9999) : 0;
			wx_kvs(p, le, "rise", d->rise, sizeof d->rise);
			wx_kvs(p, le, "set", d->set, sizeof d->set);
			w->nd++;
		}
		p = e + 1;
	}
	return w->ok;
}

/* an MP1 answer -> up to max places; -1: not one (an error, a limit) */
static inline int wx_places(const char *t, size_t n, struct wx_place *pl, int max)
{
	const char *p = t, *end = t + n;
	int k = 0, ok = 0;
	while (p < end) {
		const char *e = memchr(p, '\n', (size_t)(end - p));
		if (!e) e = end;
		const char *le = e > p && e[-1] == '\r' ? e - 1 : e;
		if (le - p == 6 && !memcmp(p, "MP1 ok", 6)) ok = 1;
		else if (ok && le - p > 2 && p[0] == 'p' && p[1] == '\t' && k < max) {
			const char *f[5];                   /* lat lon tz name [detail] */
			int nf = 0;
			f[nf++] = p + 2;
			for (const char *q = p + 2; q < le && nf < 5; q++) if (*q == '\t') f[nf++] = q + 1;
			if (nf == 4 || nf == 5) {
				struct wx_place *x = &pl[k];
				memset(x, 0, sizeof *x);
				const char *fe[5];
				for (int i = 0; i < nf; i++) fe[i] = i + 1 < nf ? f[i + 1] - 1 : le;
				int32_t v;
				if (wx_num10(f[0], fe[0], &v) && wx_num10(f[1], fe[1], &v)) {
					wx_copy(x->lat, sizeof x->lat, f[0], (size_t)(fe[0] - f[0]));
					wx_copy(x->lon, sizeof x->lon, f[1], (size_t)(fe[1] - f[1]));
					wx_copy(x->tz, sizeof x->tz, f[2], (size_t)(fe[2] - f[2]));
					wx_copy(x->name, sizeof x->name, f[3], (size_t)(fe[3] - f[3]));
					if (nf == 5) wx_copy(x->detail, sizeof x->detail, f[4], (size_t)(fe[4] - f[4]));
					if (x->name[0]) k++;
				}
			}
		}
		p = e + 1;
	}
	return ok ? k : -1;
}

/* weather.cfg -> c (defaults: shown, by IP, °C, karabas.uk) */
static inline void wx_cfg_parse(const char *t, size_t n, struct wx_cfg *c)
{
	memset(c, 0, sizeof *c);
	c->show = 1;
	strcpy(c->server, WX_SERVER);
	const char *p = t, *end = t + n;
	while (p < end) {
		const char *e = memchr(p, '\n', (size_t)(end - p));
		if (!e) e = end;
		const char *le = e > p && e[-1] == '\r' ? e - 1 : e;
		const char *eq = memchr(p, '=', (size_t)(le - p));
		if (eq) {
			const char *k = p, *ke = eq, *v = eq + 1;
			while (k < ke && *k == ' ') k++;
			while (ke > k && ke[-1] == ' ') ke--;
			while (v < le && *v == ' ') v++;
			size_t kl = (size_t)(ke - k), vl = (size_t)(le - v);
			if (kl == 4 && !memcmp(k, "show", 4)) c->show = vl && *v != '0';
			else if (kl == 5 && !memcmp(k, "place", 5)) c->set = vl == 3 && !memcmp(v, "set", 3);
			else if (kl == 5 && !memcmp(k, "units", 5)) c->units_f = vl && (*v == 'f' || *v == 'F');
			else if (kl == 3 && !memcmp(k, "lat", 3)) wx_copy(c->lat, sizeof c->lat, v, vl);
			else if (kl == 3 && !memcmp(k, "lon", 3)) wx_copy(c->lon, sizeof c->lon, v, vl);
			else if (kl == 4 && !memcmp(k, "name", 4)) wx_copy(c->name, sizeof c->name, v, vl);
			else if (kl == 6 && !memcmp(k, "server", 6) && vl > 7 && !memcmp(v, "http://", 7)) wx_copy(c->server, sizeof c->server, v, vl);
		}
		p = e + 1;
	}
	int32_t x;
	if (c->set && !(c->lat[0] && c->lon[0] && wx_num10(c->lat, c->lat + strlen(c->lat), &x) && wx_num10(c->lon, c->lon + strlen(c->lon), &x)))
		c->set = 0;             /* a chosen place without its point: by IP */
}

/* tenths of °C -> whole degrees in the units, rounded half away from 0 */
static inline int wx_deg(int32_t t10, int f)
{
	if (f) t10 = t10 * 9 / 5 + 320;
	return t10 >= 0 ? (t10 + 5) / 10 : -((-t10 + 5) / 10);
}
/* "−3°" ("+3°" with plus, "0°"): the minus is U+2212 */
static inline void wx_deg_str(char *b, int32_t t10, int f, int plus)
{
	int d = wx_deg(t10, f);
	char *o = b;
	if (d < 0) { *o++ = (char)0xE2; *o++ = (char)0x88; *o++ = (char)0x92; d = -d; }
	else if (d > 0 && plus) *o++ = '+';
	if (d >= 100) *o++ = (char)('0' + d / 100);
	if (d >= 10) *o++ = (char)('0' + d / 10 % 10);
	*o++ = (char)('0' + d % 10);
	*o++ = (char)0xC2; *o++ = (char)0xB0;
	*o = 0;
}
static inline int wx_mmhg(int hpa) { return (hpa * 750 + 500) / 1000; }   /* 1 hPa = 0.750 mm Hg */
static inline int wx_dir8(int deg) { return ((deg % 360) * 8 + 180) / 360 % 8; }   /* 0 N, 1 NE, ... 7 NW (from where) */

/* the picture of a WMO code (os/wm/wxicons: WXI_*) */
enum { WX_CLEAR, WX_CLEAR_N, WX_PARTLY, WX_PARTLY_N, WX_CLOUDY, WX_FOG, WX_DRIZZLE, WX_RAIN, WX_SNOW, WX_THUNDER };
static inline int wx_icon(int code, int day)
{
	if (code <= 1) return day ? WX_CLEAR : WX_CLEAR_N;
	if (code == 2) return day ? WX_PARTLY : WX_PARTLY_N;
	if (code == 3) return WX_CLOUDY;
	if (code == 45 || code == 48) return WX_FOG;
	if (code >= 51 && code <= 57) return WX_DRIZZLE;
	if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return WX_RAIN;
	if ((code >= 71 && code <= 77) || code == 85 || code == 86) return WX_SNOW;
	if (code >= 95) return WX_THUNDER;
	return WX_CLOUDY;
}
/* the text of a code: an index of wx_texts (each program's catalog has them at its own numbers) */
enum { WXT_CLEAR, WXT_MAINLY, WXT_PARTLY, WXT_OVERCAST, WXT_FOG, WXT_DRIZZLE, WXT_FDRIZZLE, WXT_RAIN_L, WXT_RAIN, WXT_RAIN_H,
       WXT_FRAIN, WXT_SNOW_L, WXT_SNOW, WXT_SNOW_H, WXT_GRAINS, WXT_SHOWERS, WXT_SSHOWERS, WXT_THUNDER, WXT_HAIL, WXT_N };
static inline int wx_text(int code)
{
	switch (code) {
	case 0: return WXT_CLEAR;
	case 1: return WXT_MAINLY;
	case 2: return WXT_PARTLY;
	case 3: return WXT_OVERCAST;
	case 45: case 48: return WXT_FOG;
	case 51: case 53: case 55: return WXT_DRIZZLE;
	case 56: case 57: return WXT_FDRIZZLE;
	case 61: return WXT_RAIN_L;
	case 63: return WXT_RAIN;
	case 65: return WXT_RAIN_H;
	case 66: case 67: return WXT_FRAIN;
	case 71: return WXT_SNOW_L;
	case 73: return WXT_SNOW;
	case 75: return WXT_SNOW_H;
	case 77: return WXT_GRAINS;
	case 80: case 81: case 82: return WXT_SHOWERS;
	case 85: case 86: return WXT_SSHOWERS;
	case 95: return WXT_THUNDER;
	case 96: case 99: return WXT_HAIL;
	}
	return WXT_OVERCAST;
}
#endif
