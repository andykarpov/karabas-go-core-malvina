/* The music: MIDI to the SAM2695 (tools/mksong.py), by the timer: the step of the original is 0.16 s, not whole frames.
 * A song: {wait in ticks of 10 ms, how many bytes, bytes}; 255: from the beginning. A call never waits for the port. */
#include "mega.h"

static const uint8_t *song, *at;
static int left;
static uint32_t now, due;                   /* ticks: what did not fit goes later, the rest keeps its time */

static void tick(void)
{
	int room = 16 - (MIDI_STATUS & 31);
	now++;
	while (room > 0) {
		if (!left) {
			if ((int32_t)(now - due) < 0) return;
			left = *at++;
			if (!left) { due += *at++; continue; }
			if (left == 255) { at = song; left = 0; due += *at++; continue; }
		}
		MIDI_DATA = *at++; room--;
		if (!--left) due += *at++;
	}
}
void song_start(const uint8_t *s)
{
	song = s; at = s; left = 0; now = 0; due = *at++;
	mv_timer(10000, tick);
}
void song_stop(void)
{
	mv_timer(0, 0);
	while (left && !(*at & 0x80)) { mv_midi_send(at++, 1); left--; }    /* the message begun ends */
	left = 0;
	for (int c = 0; c < 16; c++) {
		uint8_t b = (uint8_t)(0xB0 | c), m[24] = { b, 120, 0, b, 123, 0, b, 121, 0, b, 7, 100, b, 10, 64, b, 91, 40, b, 93, 0, (uint8_t)(0xC0 | c), 0 };
		mv_midi_send(m, 23);
	}
	while (MIDI_STATUS & 31) ;
}
