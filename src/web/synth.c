/* Malvina in the browser (О73.4): the board's MIDI synth (SAM2695) for the page: General MIDI on TinySoundFont, an instrument a
 * file (mkgm.py), read when a note needs it. A program of its own (synth.js / .wasm, loaded at the first note). The page calls
 *   synth_frame(frames, events)   after a frame of the machine: synth_pcm() has its sound, the synth's is added; synth_events()
 *                                 has the MIDI bytes, each (frame << 8 | byte). -1: done; n: instrument n is needed first:
 *                                 synth_font (or 0 bytes: there is none, its notes are silent), then the same call again
 *   synth_wish()                  an instrument just chosen (-1: none): read it before its first note */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_HEADER_ONLY
#include "tsf/stb_vorbis.c"
#define TSF_NO_STDIO
#define TSF_STATIC
#define TSF_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "tsf/tsf.h"
#pragma GCC diagnostic pop
#undef STB_VORBIS_HEADER_ONLY
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define EX EMSCRIPTEN_KEEPALIVE
#else
#define EX
#endif

#define RATE 48000
#define MAXF 9600                       /* web.c: frames, */
#define MAXE 1024                       /*        events of a call */
#define FONTS 256                       /* 0..127 the programs, 128 + kit */
#define LIVE 64                         /* instruments sounding: a channel's present one and those still ringing */
#define VOICES 48                       /* of one of them */
#define POLY 64                         /* of all, as the SAM2695 */
#define GAIN 0.6f                       /* the demos' music as loud as the system's sounds */

static int16_t pcm[2 * MAXF];
static uint32_t evs[MAXE];
static tsf *font[FONTS];
static uint8_t have[FONTS];             /* 0 not asked, 1 there, 2 none */
static int at, ev_at;                   /* this call: the frame reached, the event reached */

static struct ch { uint8_t prog, vol, expr, pan, mod, sus, rev, cho, rpn[2], data[2]; int bend; float range, fine, coarse; } ch[16];
static struct live { int c, f; tsf *t; } live[LIVE];
static int wish[32], wishes;
static float master = 1;                /* the system's MIDI volume and its "mute": Universal SysEx Master Volume (sdk/os/snd/snd.c) */
static double vib;                      /* the mod wheel's vibrato: its phase */

/* ---------------------------------------------------------------- the room: Schroeder's (as Freeverb), and a chorus */
#define NC 8
static const int comb_n[NC] = { 1214, 1293, 1390, 1476, 1548, 1623, 1695, 1760 }, all_n[4] = { 605, 480, 371, 245 };
static float comb[2][NC][1800], combf[2][NC], allp[2][4][640], cbuf[2048];
static int combi[2][NC], alli[2][4], ci;
static double cph;

static void room(const float *in, const float *cin, float *out, int n)
{
	static const float FB = .83f, DAMP = .28f;
	for (int i = 0; i < n; i++) {
		float x = in[i] * .02f + 1e-18f;
		for (int s = 0; s < 2; s++) {
			float y = 0;
			for (int k = 0; k < NC; k++) {
				float *b = comb[s][k]; int p = combi[s][k];
				float v = b[p];
				y += v;
				combf[s][k] = v * (1 - DAMP) + combf[s][k] * DAMP;
				b[p] = x + combf[s][k] * FB;
				combi[s][k] = p + 1 >= comb_n[k] + 23 * s ? 0 : p + 1;
			}
			for (int k = 0; k < 4; k++) {
				float *b = allp[s][k]; int p = alli[s][k];
				float v = b[p];
				b[p] = y + v * .5f;
				y = v - y;
				alli[s][k] = p + 1 >= all_n[k] + 23 * s ? 0 : p + 1;
			}
			out[2 * i + s] += y;
		}
		cbuf[ci & 2047] = cin[i];
		for (int s = 0; s < 2; s++) {
			float d = 620 + 180 * sinf((float)(cph + s * 1.5707963)), p = (float)(ci & 2047) - d;
			if (p < 0) p += 2048;
			int a = (int)p;
			float f = p - (float)a, u = cbuf[a & 2047], w = cbuf[(a + 1) & 2047];
			out[2 * i + s] += (u + (w - u) * f) * .8f;
		}
		ci = (ci + 1) & 2047;
		cph += 2 * 3.14159265358979 * .5 / RATE;
	}
	if (cph > 6.283185307) cph -= 6.283185307;
}

/* ---------------------------------------------------------------- the channels */
static int font_of(int c) { return c == 9 ? 128 + ch[9].prog : ch[c].prog; }

static void ctl(tsf *t, const struct ch *h, float tune)
{
	float v = (float)h->vol * (float)h->expr / (127.f * 127.f);
	tsf_channel_set_volume(t, 0, v * v);
	tsf_channel_set_pan(t, 0, h->pan <= 1 ? 0 : (float)(h->pan - 1) / 126.f);
	tsf_channel_set_pitchrange(t, 0, h->range);
	tsf_channel_set_pitchwheel(t, 0, h->bend);
	tsf_channel_set_tuning(t, 0, h->fine + h->coarse + tune);
	tsf_channel_set_sustain(t, 0, h->sus);
}
static void ctls(int c) { for (int i = 0; i < LIVE; i++) if (live[i].t && live[i].c == c) ctl(live[i].t, &ch[c], 0); }

static void fresh(int c, int all)       /* all: a reset of the synth; else CC 121 (the volume, the pan, the program stay) */
{
	struct ch *h = &ch[c];
	if (all) { h->prog = 0; h->vol = 100; h->pan = 64; h->rev = 40; h->cho = 0; h->fine = h->coarse = 0; h->range = 2; }
	h->expr = 127; h->mod = h->sus = 0; h->bend = 8192; h->rpn[0] = h->rpn[1] = 127;
	ctls(c);
}
static void drop(struct live *l) { tsf_close(l->t); l->t = 0; }

static tsf *player(int c)               /* the channel's present instrument, 0: silent */
{
	int f = font_of(c), k = -1;
	if (!font[f]) return 0;
	for (int i = 0; i < LIVE; i++) if (live[i].t && live[i].c == c && live[i].f == f) return live[i].t;
	for (int i = 0; i < LIVE && k < 0; i++) if (!live[i].t) k = i;
	for (int i = 0; i < LIVE && k < 0; i++) if (!tsf_active_voice_count(live[i].t)) { drop(&live[i]); k = i; }
	if (k < 0) return 0;
	tsf *t = tsf_copy(font[f]);
	if (!t) return 0;
	tsf_set_output(t, TSF_STEREO_INTERLEAVED, RATE, 0);
	tsf_set_max_voices(t, VOICES);
	tsf_channel_set_presetindex(t, 0, 0);
	ctl(t, &ch[c], 0);
	live[k] = (struct live){ c, f, t };
	return t;
}

/* too many voices: the one longest in its release goes, if there is none the oldest */
static unsigned born[LIVE][VOICES], births;
static void thin(void)
{
	int n = 0;
	for (int i = 0; i < LIVE; i++) if (live[i].t) n += tsf_active_voice_count(live[i].t);
	for (; n > POLY; n--) {
		struct tsf_voice *w = 0; int rel = 0; unsigned old = 0;
		for (int i = 0; i < LIVE; i++) for (int k = 0; live[i].t && k < live[i].t->voiceNum; k++) {
			struct tsf_voice *v = &live[i].t->voices[k];
			if (v->playingPreset == -1) continue;
			int r = v->ampenv.segment >= TSF_SEGMENT_RELEASE; unsigned age = births - born[i][k];
			if (!w || r > rel || (r == rel && age > old)) { w = v; rel = r; old = age; }
		}
		if (!w) return;
		tsf_voice_kill(w);
	}
}
static void note_on(int c, int key, int vel)
{
	tsf *t = player(c);
	if (!t) return;
	unsigned id = t->voicePlayIndex;
	float v = (float)vel / 127.f;
	tsf_channel_note_on(t, 0, key, (vel + .01f) / 127.f);
	/* TinySoundFont takes the velocity as it is, General MIDI's synths its square */
	int l = 0;
	while (live[l].t != t) l++;
	births++;
	for (int i = 0; i < t->voiceNum; i++)
		if (t->voices[i].playingPreset != -1 && t->voices[i].playIndex == id) { t->voices[i].noteGainDB += tsf_gainToDecibels(v); born[l][i] = births; }
	thin();
}
static void each(int c, int what, int key)
{
	for (int i = 0; i < LIVE; i++) {
		tsf *t = live[i].t;
		if (!t || live[i].c != c) continue;
		if (what == 0) tsf_channel_note_off(t, 0, key);
		else if (what == 1) tsf_channel_note_off_all(t, 0);
		else tsf_channel_sounds_off_all(t, 0);
	}
}

static void control(int c, int k, int v)
{
	struct ch *h = &ch[c];
	switch (k) {
	case 1: h->mod = (uint8_t)v; if (!v) ctls(c); return;
	case 7: h->vol = (uint8_t)v; break;
	case 10: h->pan = (uint8_t)v; break;
	case 11: h->expr = (uint8_t)v; break;
	case 64: h->sus = v >= 64; break;
	case 91: h->rev = (uint8_t)v; return;
	case 93: h->cho = (uint8_t)v; return;
	case 98: case 99: h->rpn[0] = h->rpn[1] = 127; return;
	case 100: h->rpn[1] = (uint8_t)v; return;
	case 101: h->rpn[0] = (uint8_t)v; return;
	case 6: case 38:
		h->data[k == 38] = (uint8_t)v;
		if (h->rpn[0]) return;
		if (k == 6) h->data[1] = 0;
		if (h->rpn[1] == 0) h->range = (float)h->data[0] + .01f * (float)h->data[1];
		else if (h->rpn[1] == 1) h->fine = (float)((h->data[0] << 7 | h->data[1]) - 8192) / 8192.f;
		else if (h->rpn[1] == 2) h->coarse = (float)h->data[0] - 64;
		else return;
		break;
	case 120: each(c, 2, 0); return;
	case 121: fresh(c, 0); return;
	case 123: case 124: case 125: case 126: case 127: each(c, 1, 0); return;
	default: return;                    /* the banks too: the GM ones only */
	}
	ctls(c);
}

/* ---------------------------------------------------------------- the bytes */
static uint8_t st, d[2], sx[16];
static int nd, nsx;

EX void synth_reset(void)
{
	for (int i = 0; i < LIVE; i++) if (live[i].t) drop(&live[i]);
	for (int c = 0; c < 16; c++) fresh(c, 1);
	memset(comb, 0, sizeof comb); memset(combf, 0, sizeof combf); memset(allp, 0, sizeof allp); memset(cbuf, 0, sizeof cbuf);
	for (int f = 0; f < FONTS; f++) if (have[f] == 2) have[f] = 0;   /* asked for once more */
	master = 1;
	st = 0; nd = 0; wishes = 0; at = ev_at = 0;
}
static void quiet(void) { for (int c = 0; c < 16; c++) { each(c, 2, 0); fresh(c, 1); } }

/* a byte; the instrument it cannot do without (the byte is then not taken), or -1 */
static int byte(uint8_t b)
{
	if (b >= 0xF8) return -1;
	if (b & 0x80) {
		if (st == 0xF0 && b == 0xF7) {  /* GM on, GS reset */
			static const uint8_t gm[] = { 0x7E, 0x7F, 9, 1 }, gs[] = { 0x41, 0x10, 0x42, 0x12, 0x40, 0, 0x7F, 0, 0x41 };
			if (nsx == 6 && sx[0] == 0x7F && sx[2] == 4 && sx[3] == 1) { float v = (float)(sx[5] << 7 | sx[4]) / 16383.f; master = v * v; }
			if ((nsx == 4 && sx[0] == 0x7E && !memcmp(sx + 2, gm + 2, 2)) || (nsx == 9 && !memcmp(sx, gs, 9))) quiet();
		}
		st = b == 0xF0 || b < 0xF0 ? b : 0;
		nd = nsx = 0;
		return -1;
	}
	if (st == 0xF0) { if (nsx < 16) sx[nsx] = b; nsx++; return -1; }
	if (!st) return -1;
	int k = st & 0xF0, c = st & 15;
	if (k == 0xC0) {
		if (c == 9) {                   /* a kit there is not: the nearest of its kind */
			static const uint8_t kits[] = { 48, 40, 32, 25, 24, 16, 8, 0 };
			int i = 0;
			while (kits[i] > b) i++;
			b = b > 55 ? 0 : kits[i];
		}
		ch[c].prog = b;
		if (!have[font_of(c)] && wishes < 32) wish[wishes++] = font_of(c);
		return -1;
	}
	if (k == 0xD0) return -1;
	if (nd == 0) { d[0] = b; nd = 1; return -1; }
	if (k == 0x90 && b && !have[font_of(c)]) return font_of(c);
	nd = 0;
	if (k == 0x90 && b) note_on(c, d[0], b);
	else if (k == 0x90 || k == 0x80) each(c, 0, d[0]);
	else if (k == 0xB0) control(c, d[0], b);
	else if (k == 0xE0) { ch[c].bend = b << 7 | d[0]; ctls(c); }
	return -1;
}

/* ---------------------------------------------------------------- the sound */
static void render(int n)
{
	static float one[2 * 240], mix[2 * 240], rev[240], cho[240];
	while (n > 0) {
		int k = n < 240 ? n : 240;
		memset(mix, 0, sizeof mix); memset(rev, 0, sizeof rev); memset(cho, 0, sizeof cho);
		vib += 2 * 3.14159265358979 * 5.5 * k / RATE;
		if (vib > 6.283185307) vib -= 6.283185307;
		for (int i = 0; i < LIVE; i++) {
			struct live *l = &live[i];
			if (!l->t) continue;
			const struct ch *h = &ch[l->c];
			if (!tsf_active_voice_count(l->t)) { if (l->f != font_of(l->c)) drop(l); continue; }
			if (h->mod) ctl(l->t, h, (float)(sin(vib) * h->mod / 127. * .5));
			tsf_render_float(l->t, one, k, 0);
			float r = (float)h->rev / 127.f, c = (float)h->cho / 127.f;
			for (int j = 0; j < k; j++) {
				float m = (one[2 * j] + one[2 * j + 1]) * .5f;
				mix[2 * j] += one[2 * j]; mix[2 * j + 1] += one[2 * j + 1];
				rev[j] += m * r; cho[j] += m * c;
			}
		}
		room(rev, cho, mix, k);
		int16_t *o = pcm + 2 * at;
		for (int j = 0; j < 2 * k; j++) {
			float x = mix[j] * GAIN * master, a = fabsf(x);
			if (a > .7f) x = copysignf(.7f + .3f * tanhf((a - .7f) / .3f), x);   /* a loud place bends, it does not crack */
			x = x * 32767.f + (float)o[j];
			o[j] = (int16_t)(x > 32767.f ? 32767.f : x < -32768.f ? -32768.f : x);
		}
		at += k; n -= k;
	}
}

EX int16_t *synth_pcm(void) { return pcm; }
EX uint32_t *synth_events(void) { return evs; }
EX int synth_wish(void) { return wishes ? wish[--wishes] : -1; }
EX int synth_frame(int n, int ne)
{
	if (n > MAXF) n = MAXF;
	for (; ev_at < ne && ev_at < MAXE; ev_at++) {
		int f = (int)(evs[ev_at] >> 8);
		if (f > n) f = n;
		if (f > at) render(f - at);
		f = byte((uint8_t)evs[ev_at]);
		if (f >= 0) return f;
	}
	if (n > at) render(n - at);
	at = ev_at = 0;
	return -1;
}
EX uint8_t *synth_room(int n) { return malloc((size_t)n); }
EX void synth_font(int f, uint8_t *b, int n)    /* takes b (of synth_room) */
{
	if (f >= 0 && f < FONTS && have[f] != 1) {
		font[f] = n ? tsf_load_memory(b, n) : 0;
		/* TinySoundFont mixes a point with the next one, also at a sample's end: SF2 has zeros there, unpacked Vorbis nothing */
		for (int p = 0; font[f] && p < font[f]->presetNum; p++) for (int i = 0; i < font[f]->presets[p].regionNum; i++) {
			struct tsf_region *r = &font[f]->presets[p].regions[i];
			if (r->end) r->end--;
			if (r->loop_end >= r->end) r->loop_end = r->end ? r->end - 1 : 0;
			if (r->offset > r->end) r->offset = r->end;
		}
		if (font[f]) {                      /* one count is the font's own, for the copies */
			font[f]->refCount = malloc(sizeof(int));
			*font[f]->refCount = 1;
		}
		have[f] = font[f] ? 1 : 2;
	}
	free(b);
}
EX int synth_voices(void) { int v = 0; for (int i = 0; i < LIVE; i++) if (live[i].t) v += tsf_active_voice_count(live[i].t); return v; }

#include "tsf/stb_vorbis.c"
