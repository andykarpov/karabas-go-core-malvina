/* О73.4: the page's synth on the PC. synth <dir of the instruments> check            what must hold for the synth itself
 *   synth <dir> list <seconds per note> <out.s16>    every instrument: C4 (a kit: its drums one after another), 48 kHz stereo
 *   synth <dir> play <events> <out.s16>              events: lines "<frame at 48 kHz> <byte hex>" */
#include <stdio.h>
#include "../synth.c"

static const char *dir;
static int loads;
static void load(int f)
{
	char p[512];
	snprintf(p, sizeof p, "%s/%d.sf3", dir, f);
	FILE *h = fopen(p, "rb");
	long n = 0;
	if (h) { fseek(h, 0, SEEK_END); n = ftell(h); rewind(h); }
	uint8_t *b = synth_room((int)n + 1);
	if (h) { if (fread(b, 1, (size_t)n, h) != (size_t)n) n = 0; fclose(h); }
	loads++;
	synth_font(f, b, (int)n);
}
static FILE *out;
static double run(int frames, int ne)   /* RMS of what sounded, events already in evs */
{
	double e = 0; int all = frames;
	while (frames > 0) {
		int n = frames < 800 ? frames : 800, f, k = 0;
		static uint32_t rest[MAXE]; int r = 0;
		for (int i = 0; i < ne; i++) if ((int)(evs[i] >> 8) >= n && frames > n) rest[r++] = evs[i] - (uint32_t)(n << 8); else k++;
		memset(pcm, 0, sizeof pcm);
		while ((f = synth_frame(n, k)) >= 0) load(f);
		for (int i = 0; i < 2 * n; i++) e += (double)pcm[i] * pcm[i];
		if (out) fwrite(pcm, 4, (size_t)n, out);
		memcpy(evs, rest, sizeof *evs * (size_t)r);
		ne = r;
		frames -= n;
	}
	return sqrt(e / (2. * all));
}
static int put(int at, const char *hex)  /* bytes into evs, 15 frames apart as on the wire */
{
	int n = 0, k, v;
	while (sscanf(hex, "%x%n", (unsigned *)&v, &k) == 1) { evs[n] = (uint32_t)(at + 15 * n) << 8 | (uint32_t)v; n++; hex += k; }
	return n;
}
static double say(int frames, const char *hex) { return run(frames, put(0, hex)); }
static int bad;
static void ok(int c, const char *s) { printf("%s synth: %s\n", c ? "ok" : "WRONG", s); bad |= !c; }
/* the pitch by the zero crossings of a sine-like sound */
static double pitch(void) { int c = 0; run(9600, 0); static int16_t q[1600]; for (int i = 0; i < 800; i++) q[i] = pcm[2 * i]; for (int i = 1; i < 800; i++) c += q[i - 1] < 0 && q[i] >= 0; return c * 60.; }

int main(int argc, char **argv)
{
	dir = argv[1];
	synth_reset();
	if (argc > 3 && !strcmp(argv[2], "list")) {
		out = fopen(argv[4], "wb");
		int s = (int)(atof(argv[3]) * RATE);
		for (int f = 0; f < 128; f++) { char h[64]; snprintf(h, sizeof h, "B0 5B 0 C0 %x 90 3C 64", f); say(s * 3 / 4, h); say(s / 4, "80 3C 0 B0 78 0"); }
		say(1, "B9 5B 0");
		for (int k = 35; k < 82; k++) { char h[64]; snprintf(h, sizeof h, "99 %x 64", k); say(s * 3 / 4, h); say(s / 4, "B9 78 0"); }
		fclose(out);
		return 0;
	}
	if (argc > 3 && !strcmp(argv[2], "play")) {
		FILE *f = fopen(argv[3], "r"); out = fopen(argv[4], "wb");
		long t, end = 0; unsigned v; int n = 0, peak = 0, most = 0; long at = 0;
		static long et[1 << 20]; static uint8_t eb[1 << 20];
		int m = 0;
		while (m < 1 << 20 && fscanf(f, "%ld %x", &t, &v) == 2) { et[m] = t; eb[m++] = (uint8_t)v; end = t; }
		for (int i = 0; at < end + RATE; at += 800) {
			for (n = 0; i < m && et[i] < at + 800 && n < MAXE; i++) evs[n++] = (uint32_t)(et[i] - at) << 8 | eb[i];
			run(800, n);
			for (int j = 0; j < 1600; j++) if (abs(pcm[j]) > peak) peak = abs(pcm[j]);
			if (synth_voices() > most) most = synth_voices();
		}
		printf("%.1f s, peak %d, voices %d, instruments %d\n", (double)at / RATE, peak, most, loads);
		fclose(out);
		return 0;
	}
	ok(say(4800, "B0 7 64 C0 4F") < 1 && !loads && synth_wish() == 0x4F && synth_wish() == -1, "no note, no sound, nothing read; the chosen instrument is wished for");
	double a = say(24000, "90 45 64");
	ok(a > 50 && loads == 1, "the first note reads its instrument and sounds");
	double p = pitch();
	ok(p > 400 && p < 480, "A4 is 440 Hz");
	say(4800, "E0 7F 7F"); double p2 = pitch();
	ok(p2 > 455 && p2 < 535 && p2 > p, "the wheel up: two semitones");
	say(4800, "B0 65 0 64 0 6 C"); p2 = pitch();
	ok(p2 > 800 && p2 < 960, "the range by RPN 0, running status: an octave");
	say(4800, "E0 0 40 B0 7 20"); double b = say(9600, "");
	ok(b < a * .2, "the volume falls");
	say(4800, "B0 7 64 5B 0 45 0"); say(4800, "90 45 0"); run(48000, 0);
	ok(say(4800, "") < 1 && !synth_voices(), "a note of velocity 0 ends it");
	say(4800, "B0 40 7F 90 45 64 45 0"); ok(say(9600, "") > 50, "the pedal holds it"); say(4800, "B0 40 0"); run(48000, 0); ok(!synth_voices(), "the pedal lets it go");
	say(4800, "90 45 64"); say(2400, "B0 78 0"); say(4800, ""); ok(!synth_voices(), "CC 120 silences at once");
	say(4800, "90 45 64 F8 40 64"); ok(synth_voices() >= 2, "a clock byte inside a message");
	double c = say(4800, "C0 0 90 3C 64"); ok(c > 50 && loads == 2 && synth_voices() >= 3, "a new program, the old one's notes sound on");
	say(9600, "F0 7E 7F 9 1 F7"); ok(!synth_voices(), "GM reset");
	say(4800, "C0 4F 90 45 64"); double f0 = say(4800, "F0 7F 7F 4 1 7F 7F F7"), f1 = say(4800, "F0 7F 7F 4 1 0 40 F7"), f2 = (say(480, "F0 7F 7F 4 1 0 0 F7"), say(4800, ""));
	ok(f0 > 50 && f1 < f0 * .5 && f1 > 5 && f2 < 1, "Master Volume: the system's MIDI volume and mute");
	say(4800, "F0 7F 7F 4 1 7F 7F F7 80 45 0"); run(48000, 0);
	int l0 = loads; double e = say(9600, "C9 0 99 24 64"); ok(e > 50 && loads == l0 + 1 && have[128] == 1, "channel 10: the drums");
	say(100, "C9 1B"); ok(ch[9].prog == 25, "a kit there is not: the nearest");
	synth_reset(); ok(say(9600, "") < 1 && !synth_voices(), "the machine's reset");
	dir = "/none"; ok(say(9600, "C0 5 90 3C 64") < 1, "no file: silent, and the synth goes on"); dir = argv[1];
	synth_reset(); ok(say(9600, "C0 5 90 3C 64") > 50, "after a reset it is asked for once more");
	/* everything at once: no crash, no crack */
	synth_reset(); int top = 0;
	for (int i = 0; i < 300; i++) { char h[64]; int q = i * 7919; snprintf(h, sizeof h, "%x %x %x %x 7F %x 7F", 0xC0 | i % 9, q % 128, 0x90 | i % 9, 30 + q % 60, 31 + q % 50); say(480, h); if (synth_voices() > top) top = synth_voices(); }
	ok(top > 40 && top <= POLY, "300 loud notes over all instruments: 64 voices at most");
	say(4800, "B0 5B 7F"); for (int c = 0; c < 16; c++) { char h[32]; snprintf(h, sizeof h, "%x 7B 0", 0xB0 | c); say(480, h); }
	run(48000 * 12, 0); ok(say(4800, "") < 1, "the room dies away");
	/* every instrument and kit over all its keys (with -fsanitize=address: no read past a sample) */
	synth_reset(); double most = 0;
	for (int f = 0; f < 136; f++) {
		static const int kit[] = { 0, 8, 16, 24, 25, 32, 40, 48 };
		int c = f < 128 ? 0 : 9; char h[64];
		snprintf(h, sizeof h, "%x %x", 0xC0 | c, f < 128 ? f : kit[f - 128]); say(100, h);
		for (int k = 0; k < 128; k += 5) { snprintf(h, sizeof h, "%x %x 7F %x 7F", 0x90 | c, k, k + 2 & 127); double r = say(2400, h); if (r > most) most = r; }
		snprintf(h, sizeof h, "%x 7B 0", 0xB0 | c); say(9600, h); say(100, c ? "B9 78 0" : "B0 78 0");
	}
	run(48000 * 12, 0); ok(most > 100 && say(4800, "") < 1, "every instrument, every key: and silence after them");
	return bad;
}
