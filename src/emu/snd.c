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

static int16_t snd_scale(int16_t x, uint8_t vol) { return (int16_t)(((int32_t)x * (vol + 1)) >> 8); }

/* one 48 kHz frame out: returns the output (L << 16 | R) after the volume; *irq = threshold crossed */
uint32_t snd_frame(snd_t *s, int *irq)
{
	*irq = 0;
	if (!s->play) return 0;
	if (!s->count) { s->underrun++; return 0; }
	uint32_t f = s->fifo[s->head];
	s->head = (s->head + 1) % SND_FIFO;
	s->count--;
	if (s->thresh && s->count + 1 >= s->thresh && s->count < s->thresh) *irq = 1;
	int16_t l = snd_scale((int16_t)(f >> 16), s->vol), r = snd_scale((int16_t)f, s->vol);
	return (uint32_t)(uint16_t)l << 16 | (uint16_t)r;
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

static void rtc_time(void)             /* registers 0-9 from the host clock at the start + machine time */
{
	time_t t = rtc_start + (time_t)(machine_now_us() / 1e6);
	struct tm *tm = localtime(&t);
	M->rtc[0] = bcd(tm->tm_sec); M->rtc[2] = bcd(tm->tm_min); M->rtc[4] = bcd(tm->tm_hour);
	M->rtc[6] = (uint8_t)(tm->tm_wday + 1); M->rtc[7] = bcd(tm->tm_mday); M->rtc[8] = bcd(tm->tm_mon + 1);
	M->rtc[9] = bcd(tm->tm_year % 100);
}

void rtc_init(void)
{
	memset(M->rtc, 0, sizeof M->rtc);
	rtc_start = time(NULL);
	rtc_time();
	M->rtc[0x0A] = 0x20; M->rtc[0x0B] = 0x02; M->rtc[0x0D] = 0x80;
}

/* the emulator's clock runs from the host clock (writes of the time registers are kept until the next read) */
uint8_t rtc_read(int n)
{
	if (n <= 9 && machine_now_us() < M->rtc_late_us) return 0;   /* --rtc-late: the MCU has not filled them yet (the board after load / reset) */
	if (n <= 9 && n != 1 && n != 3 && n != 5) rtc_time();
	return M->rtc[n];
}
