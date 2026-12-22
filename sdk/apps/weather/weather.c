/* Malvina OS (О41): the command weather - the forecast of karabas.uk (karabas-go-api /api/malvina/weather, MW1).
 *   weather            the weather now and the days, of the place of /disk/System/Settings/weather.cfg (by IP: none set)
 *   weather -check     no output: the answer to /disk/System/Settings/weather.txt for the top bar (wm starts it)
 *   weather -find NAME the places of that name: "lat<TAB>lon<TAB>tz<TAB>name<TAB>region, country" a line
 * Over the ESP8266 (a socket, HTTP/1.0) or the ZiFi32 alone (mv_net_fetch): apps/games/mghttp.c. Its texts: the catalog
 * "weather". Exit 0: done, 1: no answer (the file kept as it was), 2: bad usage. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "cmd.h"
#include "dos.h"
#include "exec.h"
#include "locale.h"
#include "l10n.h"
#include "mghttp.h"
#include "wxcore.h"

#define USAGE "weather [-check | -find NAME]"
#define WX_NEW "/disk/System/Settings/weather.new"
mv_catalog_t *l10n_cat;
static char body[8192];
static struct wx_cfg cfg;

static const struct mv_tstr texts[WXT_N] = {
	TS(10, "clear"), TS(11, "mainly clear"), TS(12, "partly cloudy"), TS(13, "overcast"), TS(14, "fog"), TS(15, "drizzle"),
	TS(16, "freezing drizzle"), TS(17, "light rain"), TS(18, "rain"), TS(19, "heavy rain"), TS(20, "freezing rain"),
	TS(21, "light snow"), TS(22, "snow"), TS(23, "heavy snow"), TS(24, "snow grains"), TS(25, "showers"),
	TS(26, "snow showers"), TS(27, "thunderstorm"), TS(28, "thunderstorm, hail") };
static const struct mv_tstr wd[7] = { TS(30, "Mo"), TS(31, "Tu"), TS(32, "We"), TS(33, "Th"), TS(34, "Fr"), TS(35, "Sa"), TS(36, "Su") };
static const struct mv_tstr dirs[8] = { TS(40, "N"), TS(41, "NE"), TS(42, "E"), TS(43, "SE"), TS(44, "S"), TS(45, "SW"), TS(46, "W"), TS(47, "NW") };

static void cfg_read(void)
{
	static char b[1024];
	int fd = open(WX_CFG, O_RDONLY), n = 0;
	if (fd >= 0) { n = (int)read(fd, b, sizeof b); close(fd); }
	wx_cfg_parse(b, n > 0 ? (size_t)n : 0, &cfg);
}

static void url_esc(char *o, size_t n, const char *s)   /* %XX all but the unreserved */
{
	static const char hx[] = "0123456789ABCDEF";
	size_t k = 0;
	for (; *s && k + 4 < n; s++) {
		unsigned char c = (unsigned char)*s;
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_') o[k++] = (char)c;
		else { o[k++] = '%'; o[k++] = hx[c >> 4]; o[k++] = hx[c & 15]; }
	}
	o[k] = 0;
}

static int get(const char *url)          /* the body's length (a whole one: ends with a line's end), -1 */
{
	struct mg_http_ctx c = { 20000, 0 };
	int n = mg_http(&c, url, body, (int)sizeof body - 1);
	if (n <= 0 || body[n - 1] != '\n') return -1;
	body[n] = 0;
	return n;
}

static int find(const char *q)
{
	static char url[512], e[256];
	url_esc(e, sizeof e, q);
	snprintf(url, sizeof url, "%s/api/malvina/place?l=%s&q=%s", cfg.server, mv_lang(), e);
	static struct wx_place pl[WX_PLACES];
	int n = get(url);
	int k = n > 0 ? wx_places(body, (size_t)n, pl, WX_PLACES) : -1;
	if (k < 0) return errs(q, T(2, "no answer from the server"));
	for (int i = 0; i < k; i++) outf("%s\t%s\t%s\t%s\t%s\n", pl[i].lat, pl[i].lon, pl[i].tz, pl[i].name, pl[i].detail);
	return 0;
}

static int fetch(void)                   /* the forecast into body; its length, -1 */
{
	static char url[256];
	int n = snprintf(url, sizeof url, "%s/api/malvina/weather?l=%s", cfg.server, mv_lang());
	if (cfg.set) snprintf(url + n, sizeof url - (size_t)n, "&lat=%s&lon=%s", cfg.lat, cfg.lon);
	return get(url);
}

static int check(void)                   /* -check: weather.txt, written whole (a .new renamed over it) */
{
	int n = fetch();
	struct wx w;
	if (n < 0 || !wx_parse(body, (size_t)n, &w)) return 1;
	static char head[32];
	int h = snprintf(head, sizeof head, "fetched %lld\n", (long long)mv_clock());
	int fd = open(WX_NEW, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (fd < 0) return 1;
	int ok = write(fd, head, (size_t)h) == h && write(fd, body, (size_t)n) == n;
	if (close(fd) || !ok) { unlink(WX_NEW); return 1; }
	return mv_rename(WX_NEW, WX_TXT) ? 1 : 0;
}

static int wday(int y, int m, int d)     /* 0 Monday */
{
	y -= m <= 2;
	int era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	long days = (long)era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
	return (int)((days % 7 + 7 + 3) % 7);
}

static int show(void)
{
	int n = fetch();
	struct wx w;
	if (n < 0 || !wx_parse(body, (size_t)n, &w)) return errs(cfg.server, T(2, "no answer from the server"));
	const char *l = mv_lang();
	int mm = strcmp(l, "en") != 0;           /* mm Hg but in English */
	char a[16], b[16];
	const char *place = cfg.set && cfg.name[0] ? cfg.name : w.place[0] ? w.place : T(3, "here");
	outf("%s (%s) %s\n", place, cfg.set ? T(4, "chosen") : T(5, "by IP"), w.at[0] ? w.at + 11 : "");
	wx_deg_str(a, w.t10, cfg.units_f, 0);
	wx_deg_str(b, w.feel10, cfg.units_f, 0);
	outf(T(6, "Now %s, %s; feels like %s\n"), a, TT(texts[wx_text(w.code)]), b);
	if (w.wind10 >= 0) outf(T(7, "wind %d m/s %s"), (w.wind10 + 5) / 10, w.dir >= 0 ? TT(dirs[wx_dir8(w.dir)]) : "");
	if (w.hum >= 0) outf(T(8, ", humidity %d %%"), w.hum);
	if (w.hpa > 0) outf(mm ? T(9, ", pressure %d mm\n") : ", pressure %d hPa\n", mm ? wx_mmhg(w.hpa) : w.hpa);
	else outc('\n');
	if (w.nd && w.days[0].rise[0]) outf(T(37, "sunrise %s, sunset %s\n"), w.days[0].rise, w.days[0].set);
	for (int k = 0; k < w.nd; k++) {
		const struct wx_day *d = &w.days[k];
		wx_deg_str(a, d->min10, cfg.units_f, 0);
		wx_deg_str(b, d->max10, cfg.units_f, 0);
		outf("%s %02d.%02d  %s .. %s  %s", TT(wd[wday(d->y, d->m, d->d)]), d->d, d->m, a, b, TT(texts[wx_text(d->code)]));
		if (d->rain10 >= 5) outf(T(38, ", %d mm"), (d->rain10 + 5) / 10);
		outc('\n');
	}
	return 0;
}

int main(int argc, char **argv)
{
	cmd_name = "weather";
	l10n_cat = mv_cat_open("weather");
	cfg_read();
	int r = 2;
	if (argc == 2 && !strcmp(argv[1], "-check")) return check();
	if (argc == 3 && !strcmp(argv[1], "-find")) r = find(argv[2]);
	else if (argc == 1) r = show();
	else cmd_usage(USAGE);
	out_flush();
	return r;
}
