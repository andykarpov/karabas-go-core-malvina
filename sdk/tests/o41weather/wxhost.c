/* О41 o41weather: apps/weather/wxcore.h on the PC: the answers of karabas.uk parsed, the settings, the units. */
#include <stdio.h>
#include <string.h>
#include "wxcore.h"

static int bad;
static void check(const char *what, long got, long want)
{
	printf("  %-60s %8ld %8ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void checks(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	printf("  %-60s %s / %s  %s\n", what, got, want, ok ? "ok" : "WRONG");
	if (!ok) bad++;
}

int main(void)
{
	struct wx w;
	const char *a = "fetched 1798059600\nMW1 ok\nplace \x01Лукоморье\nsrc ip\ntz Etc/GMT-2\nat 2026-12-22 21:00\n"
		"now t=-3.4 feel=-8.1 code=3 day=0 hum=86 wind=4.2 dir=315 hpa=1003\n"
		"day 2026-12-22 code=73 max=-1.2 min=-6.0 rain=2.1 wind=6.0 rise=07:55 set=15:57\r\n"
		"day 2026-12-23 code=3 max=0.3 min=-4.0 rain=0.0 wind=0.0\n"
		"day 2026-13-23 code=3 max=0.3 min=-4.0\n"
		"day 2026-12-25 code=3 min=-4.0\n"
		"day 2026-12-26 code=95 max=12345.6 min=-4.0\n";
	check("a forecast", wx_parse(a, strlen(a), &w), 1);
	check("  fetched", (long)w.fetched, 1798059600L);
	checks("  the place, a control byte to a space", w.place, " Лукоморье");
	check("  by IP", w.src_ip, 1);
	checks("  at", w.at, "2026-12-22 21:00");
	check("  t", w.t10, -34); check("  feel", w.feel10, -81); check("  code", w.code, 3); check("  night", w.day, 0);
	check("  hum", w.hum, 86); check("  wind", w.wind10, 42); check("  dir", w.dir, 315); check("  hPa", w.hpa, 1003);
	check("  days: a bad month and one without max skipped", w.nd, 3);
	check("  day 1", w.days[0].y * 10000 + w.days[0].m * 100 + w.days[0].d, 20261222);
	check("  day 1 code / max / min / rain", w.days[0].code * 1000000 + (w.days[0].max10 + 500) * 1000 + w.days[0].min10 + 500, 73488440);
	check("  day 1 rain", w.days[0].rain10, 21);
	checks("  day 1 rise", w.days[0].rise, "07:55"); checks("  day 1 set (CR cut)", w.days[0].set, "15:57");
	checks("  day 2 no rise", w.days[1].rise, "");
	check("  a huge value held", w.days[2].max10, 999);
	const char *b = "MW1 limit\n";
	check("a limit: none", wx_parse(b, strlen(b), &w), 0);
	const char *c = "now t=5\n";
	check("no MW1 ok: none", wx_parse(c, strlen(c), &w), 0);
	const char *d = "MW1 ok\nsrc set\nnow t=x\n";
	check("a bad t: none", wx_parse(d, strlen(d), &w), 0);
	const char *e = "MW1 ok\nnow t=21.6\n";
	check("only t", wx_parse(e, strlen(e), &w), 1);
	check("  feel = t", w.feel10, 216); check("  day by default", w.day, 1); check("  hum unknown", w.hum, -1);

	struct wx_place pl[WX_PLACES];
	const char *p = "MP1 ok\np\t12.3456\t65.4321\tEtc/GMT-2\tТридевятое\tСказочная обл., Страна\np\tx\t1\tUTC\tBad\t\np\t1.5\t-2\tUTC\tBare\n";
	check("places", wx_places(p, strlen(p), pl, WX_PLACES), 2);
	checks("  name", pl[0].name, "Тридевятое"); checks("  detail", pl[0].detail, "Сказочная обл., Страна");
	checks("  lat", pl[0].lat, "12.3456"); checks("  tz", pl[0].tz, "Etc/GMT-2");
	checks("  without a detail", pl[1].name, "Bare"); checks("  its lon", pl[1].lon, "-2");
	const char *q = "MP1 limit\n";
	check("places: a limit", wx_places(q, strlen(q), pl, WX_PLACES), -1);
	const char *q2 = "MP1 ok\n";
	check("places: none", wx_places(q2, strlen(q2), pl, WX_PLACES), 0);
	check("places: at most max", wx_places(p, strlen(p), pl, 1), 1);

	struct wx_cfg cf;
	wx_cfg_parse("", 0, &cf);
	check("cfg: shown by default", cf.show, 1); check("  by IP", cf.set, 0); check("  °C", cf.units_f, 0);
	checks("  the server", cf.server, "http://karabas.uk");
	const char *s = "show = 0\nplace = set\nlat = 12.3456\nlon = 65.4321\nname = Тридевятое\nunits = f\nserver = http://127.0.0.1:8041\n";
	wx_cfg_parse(s, strlen(s), &cf);
	check("cfg: off", cf.show, 0); check("  set", cf.set, 1); check("  °F", cf.units_f, 1);
	checks("  name", cf.name, "Тридевятое"); checks("  server", cf.server, "http://127.0.0.1:8041");
	const char *s2 = "place = set\nlat = 12.3\nserver = ftp://x\n";
	wx_cfg_parse(s2, strlen(s2), &cf);
	check("cfg: a set place without lon: by IP", cf.set, 0); checks("  not an http server: the default", cf.server, "http://karabas.uk");

	char t[16];
	wx_deg_str(t, -34, 0, 0); checks("−3°", t, "\xE2\x88\x92" "3\xC2\xB0");
	wx_deg_str(t, -35, 0, 0); checks("−3.5 -> −4°", t, "\xE2\x88\x92" "4\xC2\xB0");
	wx_deg_str(t, 4, 0, 1); checks("0.4 -> 0° (no plus)", t, "0\xC2\xB0");
	wx_deg_str(t, 25, 0, 1); checks("+3° with plus", t, "+3\xC2\xB0");
	wx_deg_str(t, -34, 1, 0); checks("−3.4 °C = 26 °F", t, "26\xC2\xB0");
	wx_deg_str(t, -300, 1, 0); checks("−30 °C = −22 °F", t, "\xE2\x88\x92" "22\xC2\xB0");
	wx_deg_str(t, 400, 1, 1); checks("40 °C = +104 °F", t, "+104\xC2\xB0");
	check("1003 hPa = 752 mm", wx_mmhg(1003), 752);
	check("315° = NW", wx_dir8(315), 7); check("10° = N", wx_dir8(10), 0); check("350° = N", wx_dir8(350), 0); check("100° = E", wx_dir8(100), 2);
	check("icon: 0 night", wx_icon(0, 0), WX_CLEAR_N); check("icon: 1 day", wx_icon(1, 1), WX_CLEAR); check("icon: 2 day", wx_icon(2, 1), WX_PARTLY); check("icon: 48", wx_icon(48, 1), WX_FOG);
	check("icon: 57", wx_icon(57, 1), WX_DRIZZLE); check("icon: 81", wx_icon(81, 1), WX_RAIN); check("icon: 86", wx_icon(86, 1), WX_SNOW);
	check("icon: 99", wx_icon(99, 1), WX_THUNDER); check("icon: unknown", wx_icon(42, 1), WX_CLOUDY);
	check("text: 75", wx_text(75), WXT_SNOW_H); check("text: 96", wx_text(96), WXT_HAIL);
	printf("WXHOST END %d WRONG\n", bad);
	return bad != 0;
}
