/* The music: MIDI to the SAM2695 (tools/mksong.py): {wait in ticks of 10 ms, how many bytes, bytes}; 255: from the beginning. By the timer. */
#include "lora.h"
static uint8_t tune[112 * 1024]; static const uint8_t *at; static int left, need; static uint8_t st, note; static uint32_t due;
volatile uint8_t song_level[16]; volatile uint16_t song_mask = 0xFFFF; static uint8_t hush, was[3]; static int nwas;
static void out(uint8_t b) { MIDI_DATA = b; }
static int poll(void)                        /* 0: nothing to do now */
{
	if (!at) return 0;
	if ((MIDI_STATUS & 31) > 12) return 0;
	if (nwas) { for (int i = 0; i < nwas; i++) out(was[i]); nwas = 0; return 1; }
	if (!left) {
		if ((int32_t)(SYS_US - due) < 0) return 0;
		left = *at++; if (left == 255) { at = tune; left = 0; }
		if (!left) { due += (uint32_t)*at++ * 10000u; return 1; }
	}
	uint8_t b = *at++;
	if (b & 0x80) { st = b; need = 0; hush = (b & 0xF0) == 0x90 && !(song_mask >> (b & 15) & 1); }
	else if ((st & 0xF0) == 0x90) { if (!need) { note = b; need = 1; } else { need = 0; if (b && !hush && b > song_level[st & 15]) song_level[st & 15] = b; } }
	if (!hush) out(b);
	if (!--left) due += (uint32_t)*at++ * 10000u;
	return 1;
}
static void tick(void)
{
	static uint8_t n;
	while (poll()) ;
	if (++n & 1) for (int i = 0; i < 16; i++) { uint8_t v = song_level[i]; song_level[i] = (uint8_t)(v - ((v + 7) >> 3)); }
}
static void silence(void)
{
	while (left && !(*at & 0x80)) { mv_midi_send(at++, 1); left--; }    /* the message begun ends */
	left = 0; at = 0; nwas = 0;
	for (int c = 0; c < 16; c++) {
		uint8_t b = (uint8_t)(0xB0 | c), m[24] = { b, 120, 0, b, 123, 0, b, 121, 0, b, 7, 100, b, 10, 64, b, 91, 40, b, 93, 0, (uint8_t)(0xC0 | c), 0 };
		mv_midi_send(m, 23); song_level[c] = 0;
	}
}
static void go(void) { left = 0; hush = 0; need = 0; due = SYS_US + (uint32_t)tune[0] * 10000u; at = tune + 1; mv_timer(10000, tick); }
int song(int n)
{
	char s[8] = "song0"; s[4] = (char)('0' + n); mv_timer(0, 0); song_mask = 0xFFFF;
	if (!res_ram(s, tune, sizeof tune)) return 0;
	go(); return 1;
}
void song_again(void)                       /* in the middle of a picture: only the notes of the channels that were heard end (silence() takes 120 ms); the tune begins with its own setup */
{
	mv_timer(0, 0);
	for (; left && !(*at & 0x80); at++, left--) if (!hush) mv_midi_send(at, 1);
	for (int c = 0; c < 16; c++) if (song_mask >> c & 1) { uint8_t m[3] = { (uint8_t)(0xB0 | c), 123, 0 }; mv_midi_send(m, 3); }
	go();
}
void song_stop(void) { mv_timer(0, 0); silence(); while (MIDI_STATUS & 31) ; }
