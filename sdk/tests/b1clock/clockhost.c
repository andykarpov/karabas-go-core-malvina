/* Б1.3 b1clock: clockcore.c on the PC: the stopwatch (laps, the best / worst), the timer (pause, the end, one more
 * minute), the texts, the calendar, the sine table, the hands' pixels. */
#include <stdio.h>
#include <string.h>
#include "clockcore.h"

static int n, bad;
static void check(const char *what, long long got, long long want)
{
	n++;
	printf("%-64s %14lld %14lld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void check_s(const char *what, const char *got, const char *want)
{
	n++;
	int ok = !strcmp(got, want);
	printf("%-64s %14s %14s  %s\n", what, got, want, ok ? "ok" : "WRONG");
	if (!ok) bad++;
}
#define S1 1000000LL

int main(void)
{
	char b[32];
	/* the stopwatch */
	struct sw s;
	sw_reset(&s);
	check("sw: 0 at the start", sw_time(&s, 5 * S1), 0);
	check("sw: a lap not running refused", sw_lap(&s, 5 * S1), -1);
	sw_toggle(&s, 10 * S1);
	check("sw: running", s.running, 1);
	check("sw: 2.5 s later", sw_time(&s, 12 * S1 + S1 / 2), 2 * S1 + S1 / 2);
	check("sw: lap 1 at 3 s", sw_lap(&s, 13 * S1), 0);
	check("  its length 3 s", s.lap[0], 3 * S1);
	check("  the lap under way 1 s later", sw_lap_now(&s, 14 * S1), S1);
	sw_lap(&s, 14 * S1 + S1 / 2);           /* lap 2: 1.5 s */
	sw_lap(&s, 18 * S1);                    /* lap 3: 3.5 s */
	check("  3 laps", s.n, 3);
	check("  the best: lap 2", sw_best(&s), 1);
	check("  the worst: lap 3", sw_worst(&s), 2);
	check("  their sum 8 s", s.laps_sum, 8 * S1);
	sw_toggle(&s, 20 * S1);
	check("sw: stopped at 10 s", sw_time(&s, 30 * S1), 10 * S1);
	check("  stopped: no lap", sw_lap(&s, 30 * S1), -1);
	sw_toggle(&s, 40 * S1);
	check("sw: on again from 10 s", sw_time(&s, 41 * S1), 11 * S1);
	sw_reset(&s);
	sw_toggle(&s, 0);
	sw_lap(&s, S1);
	check("sw: one lap: no best", sw_best(&s), -1);
	check("  no worst", sw_worst(&s), -1);
	sw_lap(&s, 3 * S1);
	sw_lap(&s, 4 * S1);
	check("sw: equal laps 1, 2, 1 s: the best the first", sw_best(&s), 0);
	check("  the worst the second", sw_worst(&s), 1);
	sw_reset(&s);
	sw_toggle(&s, 0);
	for (int k = 0; k < SW_LAPS; k++) sw_lap(&s, (k + 1) * S1);
	check("sw: 99 laps taken", s.n, SW_LAPS);
	check("  the 100th refused", sw_lap(&s, 200 * S1), -1);

	/* the timer */
	struct tmr t;
	tm_reset(&t);
	check("tm: idle", t.state, TM_IDLE);
	check("tm: 0 refused", tm_start(&t, 0, 0), -1);
	check("tm: over 23:59:59 refused", tm_start(&t, TM_MAX + S1, 0), -1);
	check("tm: 23:59:59 taken", tm_start(&t, TM_MAX, 0), 0);
	check("tm: 5 min", tm_start(&t, 300 * S1, 100 * S1), 0);
	check("  running", t.state, TM_RUN);
	check("  48 s later: 252 s left", tm_left(&t, 148 * S1), 252 * S1);
	check("  not ended", tm_tick(&t, 148 * S1), 0);
	tm_pause(&t, 150 * S1);
	check("  paused", t.state, TM_PAUSE);
	check("  250 s left, kept", tm_left(&t, 999 * S1), 250 * S1);
	check("  paused: no end", tm_tick(&t, 9999 * S1), 0);
	tm_pause(&t, 1000 * S1);
	check("  on again", t.state, TM_RUN);
	check("  its end now 1250 s", t.end, 1250 * S1);
	check("  1249.9 s: not yet", tm_tick(&t, 1250 * S1 - 1), 0);
	check("  1250 s: ended", tm_tick(&t, 1250 * S1), 1);
	check("  done", t.state, TM_DONE);
	check("  once", tm_tick(&t, 1251 * S1), 0);
	check("  left 0", tm_left(&t, 1300 * S1), 0);
	tm_more(&t, 60 * S1, 1300 * S1);
	check("tm: one more minute: running", t.state, TM_RUN);
	check("  60 s left", tm_left(&t, 1300 * S1), 60 * S1);
	check("  its total now 60 s", t.total, 60 * S1);
	check("  ends at 1360 s", tm_tick(&t, 1360 * S1), 1);
	tm_reset(&t);
	t.total = 90 * S1;
	check("tm: idle: the set time shown", tm_left(&t, 0), 90 * S1);
	tm_start(&t, 10 * S1, 0);
	check("tm: left never below 0", tm_left(&t, 20 * S1), 0);

	/* texts */
	clk_fmt_sw(b, 0, ','); check_s("fmt_sw 0", b, "00:00,0");
	clk_fmt_sw(b, 83 * S1 + 450000, ','); check_s("fmt_sw 83.45 s: tenths cut", b, "01:23,4");
	clk_fmt_sw(b, 3723 * S1 + 900000, '.'); check_s("fmt_sw 1:02:03.9", b, "1:02:03.9");
	clk_fmt_sw(b, 36000 * S1, ','); check_s("fmt_sw 10 h", b, "10:00:00,0");
	clk_fmt_sw(b, -5, ','); check_s("fmt_sw below 0: 0", b, "00:00,0");
	clk_fmt_left(b, 252 * S1); check_s("fmt_left 252 s", b, "04:12");
	clk_fmt_left(b, 251 * S1 + 1); check_s("fmt_left 251.000001 s: up", b, "04:12");
	clk_fmt_left(b, 0); check_s("fmt_left 0", b, "00:00");
	clk_fmt_left(b, 3600 * S1); check_s("fmt_left 1 h", b, "1:00:00");
	clk_fmt_left(b, TM_MAX); check_s("fmt_left 23:59:59", b, "23:59:59");
	int pm = -1;
	clk_fmt_hm(b, 10, 9, 42, 0, 1, &pm); check_s("fmt_hm 10:09", b, "10:09");
	check("  am", pm, 0);
	clk_fmt_hm(b, 7, 5, 3, 1, 1, &pm); check_s("fmt_hm 07:05:03", b, "07:05:03");
	clk_fmt_hm(b, 0, 30, 0, 0, 0, &pm); check_s("fmt_hm 12 h: 0:30 is 12:30", b, "12:30");
	check("  am", pm, 0);
	clk_fmt_hm(b, 13, 5, 0, 0, 0, &pm); check_s("fmt_hm 12 h: 13:05 is 1:05", b, "1:05");
	check("  pm", pm, 1);
	clk_fmt_hm(b, 12, 0, 0, 0, 0, &pm); check_s("fmt_hm 12 h: noon 12:00", b, "12:00");
	check("  pm", pm, 1);

	/* the calendar (local seconds since 1970) */
	int32_t y, mo, d, wd, h, mi, sc;
	clk_civil(0, &y, &mo, &d, &wd, &h, &mi, &sc);
	check("civil 0: 1970", y, 1970); check("  01", mo, 1); check("  01", d, 1); check("  Thursday (3)", wd, 3);
	clk_civil(1796897370LL, &y, &mo, &d, &wd, &h, &mi, &sc);   /* 2026-12-10 10:09:30 */
	check("civil: 2026", y, 2026); check("  12", mo, 12); check("  10", d, 10); check("  Thursday", wd, 3);
	check("  10 h", h, 10); check("  09 min", mi, 9); check("  30 s", sc, 30);
	clk_civil(951782400LL, &y, &mo, &d, &wd, &h, &mi, &sc);    /* 2000-02-29 */
	check("civil: 2000-02-29", y * 10000 + mo * 100 + d, 20000229); check("  Tuesday (1)", wd, 1);
	clk_civil(4102444799LL, &y, &mo, &d, &wd, &h, &mi, &sc);   /* 2099-12-31 23:59:59 */
	check("civil: 2099-12-31", y * 10000 + mo * 100 + d, 20991231); check("  23:59:59", h * 10000 + mi * 100 + sc, 235959);
	check("  Thursday", wd, 3);
	clk_civil(1709251199LL, &y, &mo, &d, &wd, &h, &mi, &sc);   /* 2024-02-29 23:59:59 */
	check("civil: 2024-02-29", y * 10000 + mo * 100 + d, 20240229);

	/* angles, sine */
	check("ang: 42 s", ang_sec(42), 2520);
	check("ang: 9 min 42 s", ang_min(9, 42), 582);
	check("ang: 10:09", ang_hour(10, 9), 3045);
	check("ang: 22:09 as 10:09", ang_hour(22, 9), 3045);
	int32_t sn, cs;
	clk_sincos(0, &sn, &cs); check("sin 0", sn, 0); check("cos 0", cs, 16384);
	clk_sincos(900, &sn, &cs); check("sin 90", sn, 16384); check("cos 90", cs, 0);
	clk_sincos(1800, &sn, &cs); check("sin 180", sn, 0); check("cos 180", cs, -16384);
	clk_sincos(2700, &sn, &cs); check("sin 270", sn, -16384); check("cos 270", cs, 0);
	clk_sincos(300, &sn, &cs); check("sin 30", sn, 8192); check("cos 30", cs, 14189);
	clk_sincos(1500, &sn, &cs); check("sin 150", sn, 8192); check("cos 150", cs, -14189);
	clk_sincos(2100, &sn, &cs); check("sin 210", sn, -8192); check("cos 210", cs, -14189);
	clk_sincos(3300, &sn, &cs); check("sin 330", sn, -8192); check("cos 330", cs, 14189);
	clk_sincos(3600 + 300, &sn, &cs); check("sin 390 = sin 30", sn, 8192);
	clk_sincos(-300, &sn, &cs); check("sin -30", sn, -8192);

	/* the mix */
	check("mix 0: the ground", clk_mix(0x1234, 0xFFFF, 0), 0x1234);
	check("mix 256: the colour", clk_mix(0x1234, 0xF800, 256), 0xF800);
	check("mix 128 black/white: grey", clk_mix(0x0000, 0xFFFF, 128), 0x7BEF);

	/* the hands: a 64 x 64 picture, the centre (32, 32) */
	static uint16_t p[64 * 64];
	memset(p, 0, sizeof p);
	clk_hand(p, 64, 64, 64, 32 << 8, 32 << 8, 0, 20 << 8, 4 << 8, 4 << 8, 4 << 8, 0xFFFF);   /* to 12, 4 wide */
	check("hand up: the axis lit", p[31 * 64 + 31], 0xFFFF);
	check("  10 px above lit", p[21 * 64 + 31], 0xFFFF);
	check("  its tip end 19 px up lit", p[13 * 64 + 31], 0xFFFF);
	check("  25 px up dark", p[7 * 64 + 31], 0);
	check("  20.5 px up (past the tip at 20) dark", p[11 * 64 + 31], 0);
	check("  19.5 px up lit", p[12 * 64 + 31], 0xFFFF);
	check("  the tail 3 px below lit", p[34 * 64 + 31], 0xFFFF);
	check("  6 px below dark", p[38 * 64 + 31], 0);
	check("  4 px beside dark", p[21 * 64 + 36], 0);
	check("  its edge (x 33..34) partly", p[21 * 64 + 33] != 0 && p[21 * 64 + 33] != 0xFFFF ? 1 : p[21 * 64 + 33] == 0xFFFF ? 2 : 0, 2);
	int lit = 0;
	for (int k = 0; k < 64 * 64; k++) lit += p[k] != 0;
	check("  about 4 x 24 pixels touched", lit >= 90 && lit <= 150, 1);
	memset(p, 0, sizeof p);
	clk_hand(p, 64, 64, 64, (32 << 8) + 64, 32 << 8, 0, 20 << 8, 0, 4 << 8, 4 << 8, 0xFFFF);   /* the axis at x 32.25 */
	check("hand at x 32.25: x 34 (2.25 off) smoothed: 1/4", p[21 * 64 + 34], clk_mix(0, 0xFFFF, 64));
	check("  x 30 (1.75 off): 3/4", p[21 * 64 + 30], clk_mix(0, 0xFFFF, 192));
	check("  x 31 (1.25 off) lit", p[21 * 64 + 31], 0xFFFF);
	check("  x 29 (2.75 off) dark", p[21 * 64 + 29], 0);
	memset(p, 0, sizeof p);
	clk_hand(p, 64, 64, 64, 32 << 8, 32 << 8, 900, 20 << 8, 0, 2 << 8, 2 << 8, 0xFFFF);   /* to 3 */
	check("hand to 3: 15 px right lit", p[31 * 64 + 47], 0xFFFF);
	check("  left of the axis dark", p[31 * 64 + 24], 0);
	check("  above dark", p[24 * 64 + 40], 0);
	memset(p, 0, sizeof p);
	clk_hand(p, 64, 64, 64, 32 << 8, 32 << 8, 1800, 20 << 8, 0, 2 << 8, 2 << 8, 0xFFFF);  /* to 6 */
	check("hand to 6: 15 px down lit", p[47 * 64 + 31], 0xFFFF);
	check("  above dark", p[20 * 64 + 31], 0);
	memset(p, 0, sizeof p);
	clk_hand(p, 64, 64, 64, 32 << 8, 32 << 8, 2700, 20 << 8, 0, 2 << 8, 2 << 8, 0xFFFF);  /* to 9 */
	check("hand to 9: 15 px left lit", p[31 * 64 + 16], 0xFFFF);
	check("  right dark", p[31 * 64 + 45], 0);
	memset(p, 0, sizeof p);
	clk_hand(p, 64, 64, 64, 32 << 8, 32 << 8, 450, 20 << 8, 0, 2 << 8, 2 << 8, 0xFFFF);   /* to 1:30, 45 degrees */
	check("hand 45 degrees: (42, 21) lit", p[21 * 64 + 42], 0xFFFF);
	check("  (21, 42) dark", p[42 * 64 + 21], 0);
	check("  (42, 42) dark", p[42 * 64 + 42], 0);
	memset(p, 0, sizeof p);
	clk_hand(p, 64, 64, 64, 32 << 8, 32 << 8, 0, 20 << 8, 0, 2 << 8, 8 << 8, 0xFFFF);     /* tapered: 2 wide at the axis, 8 at the tip */
	check("tapered: near the axis 3 px beside dark", p[29 * 64 + 34], 0);
	check("  near the tip 3 px beside lit", p[14 * 64 + 34], 0xFFFF);
	memset(p, 0, sizeof p);
	clk_hand(p, 64, 64, 64, 60 << 8, 32 << 8, 900, 30 << 8, 0, 2 << 8, 2 << 8, 0xFFFF);   /* runs off the right edge */
	check("hand off the picture: cut, the edge pixel lit", p[31 * 64 + 63], 0xFFFF);
	check("  not into the next row's start", p[32 * 64 + 5] | p[33 * 64 + 5], 0);

	printf("clockhost: %d checks, %d WRONG\n", n, bad);
	return bad != 0;
}
