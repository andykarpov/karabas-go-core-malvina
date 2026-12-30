/* Malvina emulator: SND (48 kHz PCM FIFO), MIDI out, RTC. See docs/HW.md (Ф5).
 * The frame logic (snd_push / snd_frame) is also the reference model of the RTL bench src/sim/snd. */
#include <string.h>
#include <time.h>
#include "malvina.h"

/* ---------------------------------------------------------------- SND model (no time, no IRQ) */

void snd_model_reset(snd_t *s)
{
	memset(s, 0, sizeof *s);
	s->vol = 255;
	s->esp_ph = 0xFFFF;
	s->esp_quiet = 63;
}

/* write of DATA's low word: the frame (high word latched before) goes to the FIFO */
void snd_push(snd_t *s, uint32_t frame)
{
	if (s->count >= SND_FIFO) return;
	s->fifo[(s->head + s->count) % SND_FIFO] = frame;
	s->count++;
}

void snd_ctrl(snd_t *s, uint16_t v)
{
	s->play = v & 1;
	if (v & 2) s->head = s->count = 0;
}

void snd_esp_write(snd_t *s, uint16_t v) { s->esp_on = v & 1; }
uint16_t snd_esp_read(const snd_t *s) { return (uint16_t)((s->esp_quiet != 63 ? 0x8000 : 0) | s->esp_on); }
void snd_esp_frame(snd_t *s, int16_t l, int16_t r)
{
	s->esp_pl = s->esp_cl; s->esp_pr = s->esp_cr;
	s->esp_cl = l; s->esp_cr = r;
	s->esp_ph = 0; s->esp_quiet = 0;
}
void snd_esp_clocks(snd_t *s, uint32_t n)
{
	uint32_t ph = s->esp_ph + 116u * (n > 1000 ? 1000 : n);
	s->esp_ph = (uint16_t)(ph > 0xFFFF ? 0xFFFF : ph);
}

static int16_t snd_scale(int16_t x, uint8_t vol) { return (int16_t)(((int32_t)x * (vol + 1)) >> 8); }

/* ---------------------------------------------------------------- voices */

uint16_t snd_voice_read(snd_t *s, int v, int off)
{
	snd_voice_t *x = &s->v[v];
	switch (off) {
	case 0x06: return x->pos;
	case 0x08: return x->avail;
	case 0x0C: return x->voll;
	case 0x0E: return x->volr;
	case 0x10: return x->ctrl;
	}
	return 0;                               /* ADDR, LEN, STEP, LOW: write-only */
}

/* CTRL.0 = 0: AVAIL = 0, the position's fraction = 0 (the voice empty). POS: written while off. */
void snd_voice_write(snd_t *s, int v, int off, uint16_t d)
{
	snd_voice_t *x = &s->v[v];
	switch (off) {
	case 0x00: x->addr = (x->addr & 0xFFFF) | (uint32_t)(d & 0x3F) << 16; break;   /* 22 bits, even */
	case 0x02: x->addr = (x->addr & 0x3F0000) | (d & 0xFFFE); break;
	case 0x04: x->len = d; break;
	case 0x06: if (!(x->ctrl & SV_ON)) x->pos = d; break;
	case 0x08: x->avail = (uint16_t)(x->avail + d); break;
	case 0x0A: x->step = d; break;
	case 0x0C: x->voll = d > 256 ? 256 : d; break;
	case 0x0E: x->volr = d > 256 ? 256 : d; break;
	case 0x10:
		if (!(d & SV_ON)) { x->avail = 0; x->frac = 0; }
		x->ctrl = d & 15;
		break;
	case 0x12: x->low = d; break;
	}
}

static uint8_t mem8(const snd_t *s, uint32_t a)   /* the SRAM's 4 MB: an address past them wraps (22 bits) */
{
	a &= 0x3FFFFF;
	return a < s->mem_size ? s->mem[a] : 0xFF;
}

/* VSTAT (W1C) and VGO (the pause off for the voices of the bits, in one frame) */
uint16_t snd_vstat(const snd_t *s) { return s->vstat; }
void snd_vstat_clear(snd_t *s, uint16_t bits) { s->vstat &= (uint8_t)~bits; }
void snd_vgo(snd_t *s, uint16_t bits)
{
	for (int i = 0; i < SND_VOICES; i++) if (bits >> i & 1) s->v[i].ctrl &= (uint16_t)~SV_PAUSE;
}

/* frame k of voice x's ring at its volume: *l, *r */
static void voice_load(const snd_t *s, const snd_voice_t *x, uint16_t k, int32_t *l, int32_t *r)
{
	int st = x->ctrl & SV_STEREO, bpf = (x->ctrl & SV_U8 ? 1 : 2) * (st ? 2 : 1);
	uint32_t a = x->addr + (uint32_t)k * bpf;
	int16_t L, R;
	if (x->ctrl & SV_U8) {
		L = (int16_t)((mem8(s, a) - 128) << 8);
		R = st ? (int16_t)((mem8(s, a + 1) - 128) << 8) : L;
	} else {
		L = (int16_t)(mem8(s, a) << 8 | mem8(s, a + 1));
		R = st ? (int16_t)(mem8(s, a + 2) << 8 | mem8(s, a + 3)) : L;
	}
	*l = x->voll == 256 ? L : (L * (int32_t)x->voll) >> 8;
	*r = x->volr == 256 ? R : (R * (int32_t)x->volr) >> 8;
}

/* voice x's frame now (added to *l, *r) and its step; 1: it crossed LOW */
static int voice_frame(snd_t *s, snd_voice_t *x, int32_t *l, int32_t *r)
{
	if (!(x->ctrl & SV_ON) || (s->psnap >> (x - s->v) & 1) || !x->avail || !x->len || !s->mem) return 0;
	int32_t l0, r0, l1, r1;
	voice_load(s, x, x->pos, &l0, &r0);
	if (x->avail > 1) voice_load(s, x, (uint16_t)(x->pos + 1 == x->len ? 0 : x->pos + 1), &l1, &r1);
	else { l1 = l0; r1 = r0; }
	int32_t f = x->frac >> 1;
	*l += l0 + ((int32_t)(int16_t)((l1 - l0) >> 1) * f >> 14);   /* 17 bits: the sum's saturation takes it */
	*r += r0 + ((int32_t)(int16_t)((r1 - r0) >> 1) * f >> 14);
	uint32_t fr = (uint32_t)x->frac + (x->step ? x->step : 0x10000);
	x->frac = (uint16_t)fr;
	if (!(fr >> 16)) return 0;
	x->pos = (uint16_t)(x->pos + 1 == x->len ? 0 : x->pos + 1);
	x->avail--;
	return x->low && x->avail + 1 >= x->low && x->avail < x->low;
}

static int16_t sat16(int32_t v) { return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

/* one 48 kHz frame out: returns the output (L << 16 | R) after the volume; *irq = FIFO threshold or a voice's LOW crossed */
/* a frame in three parts (the RTL: the FIFO and voice 0 in the tick's clock, voice v v clocks later, the output after):
 * the bench puts a register write between them where the RTL has it */
void snd_frame_begin(snd_t *s, int *irq)
{
	*irq = 0;
	int32_t l = 0, r = 0;
	s->vol_q = s->vol;
	s->psnap = 0;
	for (int v = 0; v < SND_VOICES; v++) if (s->v[v].ctrl & SV_PAUSE) s->psnap |= (uint8_t)(1 << v);
	if (s->play) {
		if (!s->count) s->underrun++;
		else {
			uint32_t f = s->fifo[s->head];
			s->head = (s->head + 1) % SND_FIFO;
			s->count--;
			if (s->thresh && s->count + 1 >= s->thresh && s->count < s->thresh) *irq = 1;
			l = (int16_t)(f >> 16); r = (int16_t)f;
		}
	}
	s->acc_l = l; s->acc_r = r;
	s->eq_on = s->esp_on; s->eq_pl = s->esp_pl; s->eq_pr = s->esp_pr; s->eq_ph = s->esp_ph;
	s->eq_dl = s->esp_cl - s->esp_pl; s->eq_dr = s->esp_cr - s->esp_pr;
	if (s->esp_quiet != 63) s->esp_quiet++;   /* a frame in the same clock resets it after */
}

void snd_frame_voice(snd_t *s, int v, int *irq)
{
	if (voice_frame(s, &s->v[v], &s->acc_l, &s->acc_r)) { s->vstat |= (uint8_t)(1 << v); *irq = 1; }
}

uint32_t snd_frame_end(snd_t *s)
{
	if (s->eq_on) {                     /* the ESP32: the voices' interpolation */
		int32_t f = s->eq_ph >> 1;
		s->acc_l += s->eq_pl + ((int32_t)(int16_t)(s->eq_dl >> 1) * f >> 14);
		s->acc_r += s->eq_pr + ((int32_t)(int16_t)(s->eq_dr >> 1) * f >> 14);
	}
	int16_t L = snd_scale(sat16(s->acc_l), s->vol_q), R = snd_scale(sat16(s->acc_r), s->vol_q);
	return (uint32_t)(uint16_t)L << 16 | (uint16_t)R;
}

uint32_t snd_frame(snd_t *s, int *irq)
{
	snd_frame_begin(s, irq);
	for (int v = 0; v < SND_VOICES; v++) snd_frame_voice(s, v, irq);
	return snd_frame_end(s);
}

/* ---------------------------------------------------------------- in the machine */

static void wav_header(FILE *f, uint32_t frames)
{
	uint32_t data = frames * 4;
	uint8_t h[44] = { 'R','I','F','F', 0,0,0,0, 'W','A','V','E', 'f','m','t',' ', 16,0,0,0, 1,0, 2,0,
		0x80,0xBB,0,0, 0x00,0xEE,0x02,0, 4,0, 16,0, 'd','a','t','a', 0,0,0,0 };
	uint32_t riff = 36 + data;
	for (int i = 0; i < 4; i++) { h[4 + i] = (uint8_t)(riff >> 8 * i); h[40 + i] = (uint8_t)(data >> 8 * i); }
	fseek(f, 0, SEEK_SET);
	fwrite(h, 1, 44, f);
	fseek(f, 0, SEEK_END);
}

void (*snd_sink)(uint32_t lr);
void (*midi_sink)(uint8_t b, double us);         /* О73.4: a byte left for the synth at this time */
int (*snd_esp_src)(int16_t *l, int16_t *r);

void snd_open_wav(const char *path)
{
	M->wav = fopen(path, "wb");
	if (M->wav) wav_header(M->wav, 0);
}

void snd_close(void)
{
	if (M->wav) { wav_header(M->wav, (uint32_t)M->wav_frames); fclose(M->wav); M->wav = NULL; }
	if (M->midi_out) { fclose(M->midi_out); M->midi_out = NULL; }
}

/* frames due by now (48 kHz from time 0), MIDI bytes sent (320 us each: 10 bits at 31250 baud) */
void snd_update(void)
{
	double now = machine_now_us();
	uint64_t due = (uint64_t)(now * 0.048);
	while (M->snd_pos < due) {
		int irq;
		/* the ESP's frames up to this one's time (the RTL: ph counts 25 MHz clocks since the last; 25e6 / 48000 =
		 * 520.83 clocks a frame, 25e6 / 44100 = 566.89 clocks an ESP frame) */
		uint64_t clk_now = M->snd_pos * 25000000ull / 48000ull, clk_last = 0;
		int got = 0;
		while (snd_esp_src && M->esp_pos * 25000000ull / 44100ull <= clk_now) {
			int16_t l, r;
			clk_last = M->esp_pos * 25000000ull / 44100ull;
			M->esp_pos++;
			if (snd_esp_src(&l, &r)) { snd_esp_frame(&M->snd, l, r); got = 1; }
		}
		if (got) snd_esp_clocks(&M->snd, (uint32_t)(clk_now - clk_last));
		else snd_esp_clocks(&M->snd, 521);
		uint32_t o = snd_frame(&M->snd, &irq);
		if (irq) { M->irq_stat |= IRQ_SND; machine_update_irq(); }
		if (snd_sink) snd_sink(o);
		if (M->wav) {
			uint8_t b[4] = { (uint8_t)(o >> 16), (uint8_t)(o >> 24), (uint8_t)o, (uint8_t)(o >> 8) };
			fwrite(b, 1, 4, M->wav);
			M->wav_frames++;
		}
		M->snd_pos++;
	}
	while (M->midi_count && now >= M->midi_done_us) {
		if (M->midi_out) { fprintf(M->midi_out, "%02X\n", M->midi_fifo[M->midi_head]); fflush(M->midi_out); }
		if (midi_sink) midi_sink(M->midi_fifo[M->midi_head], M->midi_done_us);
		M->midi_head = (M->midi_head + 1) % 16;
		M->midi_count--;
		M->midi_done_us += 320.0;
	}
}

void midi_write(uint8_t b)
{
	snd_update();
	if (M->midi_count >= 16) return;
	if (!M->midi_count) M->midi_done_us = machine_now_us() + 320.0;
	M->midi_fifo[(M->midi_head + M->midi_count) % 16] = b;
	M->midi_count++;
}

/* RTC: the host clock at the start, BCD, 24 hours (register B = 02), as the MCU gives it */
static uint8_t bcd(int v) { return (uint8_t)(v / 10 << 4 | v % 10); }

static time_t rtc_start;
static int rtc_fixed;                   /* --rtc: rtc_start is the registers' time read as UTC (no host zone) */

static double rtc_now_s(void)           /* О39: --rtc-stop: the MCU's time stands still from then on (its I2C hung) */
{
	double s = machine_now_us() / 1e6;
	return M->rtc_stop_s > 0 && s > M->rtc_stop_s ? M->rtc_stop_s : s;
}

static time_t rtc_t(void)               /* the clock's time now: --rtc-jump S@T moves it by S seconds at T */
{
	time_t t = rtc_start + (time_t)rtc_now_s();
	if (M->rtc_jump_at > 0 && machine_now_us() / 1e6 >= M->rtc_jump_at) t += M->rtc_jump_s;
	return t;
}

static void rtc_time(void)             /* registers 0-9 from the host clock at the start + machine time */
{
	time_t t = rtc_t();
	struct tm *tm = rtc_fixed ? gmtime(&t) : localtime(&t);
	M->rtc[0] = bcd(tm->tm_sec); M->rtc[2] = bcd(tm->tm_min); M->rtc[4] = bcd(tm->tm_hour);
	M->rtc[6] = (uint8_t)(tm->tm_wday + 1); M->rtc[7] = bcd(tm->tm_mday); M->rtc[8] = bcd(tm->tm_mon + 1);
	M->rtc[9] = bcd(tm->tm_year % 100);
}

void rtc_init(void)
{
	memset(M->rtc, 0, sizeof M->rtc);
	rtc_start = time(NULL);
	struct tm a = { 0 };
	if (M->rtc_at && sscanf(M->rtc_at, "%d-%d-%d %d:%d:%d", &a.tm_year, &a.tm_mon, &a.tm_mday, &a.tm_hour, &a.tm_min, &a.tm_sec) == 6) {
		a.tm_year -= 1900; a.tm_mon -= 1;
		rtc_start = timegm(&a);
		rtc_fixed = 1;
	}
	rtc_time();
	M->rtc[0x0A] = 0x20; M->rtc[0x0B] = 0x02; M->rtc[0x0D] = 0x80;
}

/* О39: register B written with SET off after SET on: the time registers written are the clock's time from now on
 * (as the MCU sets the DS3231) */
void rtc_commit(void)
{
	int bin = (M->rtc[0x0B] & 4) != 0;
#define R(n) (bin ? M->rtc[n] : (M->rtc[n] >> 4) * 10 + (M->rtc[n] & 15))
	struct tm a = { .tm_sec = R(0), .tm_min = R(2), .tm_hour = R(4), .tm_mday = R(7), .tm_mon = R(8) - 1, .tm_year = R(9) + 100, .tm_isdst = -1 };
#undef R
	time_t t = rtc_fixed ? timegm(&a) : mktime(&a);
	rtc_start += t - rtc_t();
}

/* the emulator's clock runs from the host clock (writes of the time registers are kept until the next read) */
uint8_t rtc_read(int n)
{
	if (n <= 9 && machine_now_us() < M->rtc_late_us) return 0;   /* --rtc-late: the MCU has not filled them yet (the board after load / reset) */
	if (n <= 9 && n != 1 && n != 3 && n != 5) rtc_time();
	return M->rtc[n];
}
