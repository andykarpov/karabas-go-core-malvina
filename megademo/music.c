/* The music: MIDI to the SAM2695 (tools/mksong.py). The step of the originals is 0.16 or 0.1 s, not whole frames, so the
 * clock is SYS_US. A song: {wait in ticks of 10 ms, how many bytes, bytes}; 255: from the beginning. song_poll() sends
 * at most one byte and never waits: ~200 clocks, so it fits in a line of the beam (part 2); else the timer calls it. */
#include "mega.h"

static const uint8_t *song, *at;
static int left;
#ifdef LEADS
static uint8_t say[24]; static int says, said, again;     /* a message between those of the song */
void song_lead(int k)
{
	static const uint8_t v[7][2] = { { 81, 78 }, { 81, 62 }, { 90, 84 }, { 80, 78 }, { 82, 90 }, { 73, 96 }, { 63, 78 } };
	says = 0;
	for (int c = 3; c < 6; c += 2) { say[says++] = (uint8_t)(0xC0 | c); say[says++] = v[k][0]; say[says++] = (uint8_t)(0xB0 | c); say[says++] = 7; say[says++] = v[k][1]; }
	said = 0;
}
#endif
static uint32_t due;

int song_poll(void)                          /* 0: nothing to do now */
{
	if (!at) return 0;
#ifdef LEADS
	if (!left && said < says) {
		if ((MIDI_STATUS & 31) > 15) return 0;
		MIDI_DATA = say[said++];
		return 1;
	}
#endif
	if (!left) {
		if ((int32_t)(SYS_US - due) < 0) return 0;
		left = *at++;
		if (left == 255) {
			at = song; left = 0;
#ifdef LEADS
			again = 1;                       /* the song sets its own sounds first, then ours come back */
#endif
		}
		if (!left) { due += (uint32_t)*at++ * 10000u; return 1; }
	}
	if ((MIDI_STATUS & 31) > 15) return 0;
	MIDI_DATA = *at++;
	if (!--left) {
		due += (uint32_t)*at++ * 10000u;
#ifdef LEADS
		if (again) { again = 0; said = 0; }
#endif
	}
	return 1;
}
static void tick(void) { while (song_poll()) ; }
void song_start(const uint8_t *s, int timer)
{
#ifdef LEADS
	says = said = 0;
#endif
	song = s; at = s; left = 0; due = SYS_US + (uint32_t)*at++ * 10000u;
	if (timer) mv_timer(10000, tick);
}
void song_stop(void)
{
	mv_timer(0, 0);
	while (left && !(*at & 0x80)) { mv_midi_send(at++, 1); left--; }    /* the message begun ends */
	left = 0; at = 0;
	for (int c = 0; c < 16; c++) {
		uint8_t b = (uint8_t)(0xB0 | c), m[24] = { b, 120, 0, b, 123, 0, b, 121, 0, b, 7, 100, b, 10, 64, b, 91, 40, b, 93, 0, (uint8_t)(0xC0 | c), 0 };
		mv_midi_send(m, 23);
	}
	while (MIDI_STATUS & 31) ;
}
