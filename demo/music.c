/* The music: MIDI to the SAM2695 (tools/mksong.py -> art/song.c). A section for each part; the clock is SYS_FRAME, so a
 * call that comes late catches up. It never waits: what does not fit the port's 16 bytes goes with the next call. */
#ifdef SONG_LOG                          /* tests/song.sh: the frames where the sections begin and end */
#include <stdio.h>
#define LOG(w) printf("song: %s at frame %lu\n", w, (unsigned long)SYS_FRAME)
#else
#define LOG(w)
#endif
#include "demo.h"
#include "art/song.h"

static const uint8_t *at;                /* the next message(s): a wait in frames, how many bytes (255: the end), bytes */
static uint8_t cut[64]; static int cuts, cut_i;  /* goes first: the silence after a part that was skipped */
static int left;                         /* bytes still to send of those that are due */
static uint32_t due;                     /* the frame of the next ones */

void music(void)
{
	int room = 16 - (MIDI_STATUS & 31);
	while (cut_i < cuts) {
		if (room <= 0) return;
		MIDI_DATA = cut[cut_i++]; room--;
	}
	while (at) {
		if (!left) {
#ifndef TEST                             /* (the tests: no waits, so every call sends all it can) */
			if ((int32_t)(SYS_FRAME - due) < 0) return;
#endif
			left = *at++;
			if (left == 255) { at = 0; left = 0; LOG("end"); return; }
		}
		while (left) {
			if (room <= 0) return;
			MIDI_DATA = *at++; left--; room--;
		}
		due += *at++;
	}
}
void music_part(int n)                   /* at the part's first frame */
{
	uint16_t sr = mv_irq_disable();
	if (at && cut_i == cuts) {               /* the one before was skipped: the message begun ends, all is silent */
		cuts = cut_i = 0;
		while (left && !(*at & 0x80)) { cut[cuts++] = *at++; left--; }
		for (int c = 0; c < 16; c++) {           /* all sound off; the two pads' expression */
			if (c != 15 && c != 9) { cut[cuts++] = (uint8_t)(0xB0 | c); cut[cuts++] = 120; cut[cuts++] = 0; }
			if (c == 3 || c == 14) { cut[cuts++] = (uint8_t)(0xB0 | c); cut[cuts++] = 11; cut[cuts++] = 127; }
		}
	}
	LOG("begin");
	at = song + song_at[n]; left = 0; due = SYS_FRAME + *at++;
	music();
	mv_irq_restore(sr);
}
void music_turn(int i)                   /* the bobs' secret: a note a turn, the one before ends */
{
	static int was;
	if (at || (MIDI_STATUS & 31) > 4) return;
	if (was) { uint8_t m[6] = { 0x98, (uint8_t)was, 0, 0x96, (uint8_t)was, 0 }; mv_midi_send(m, 6); }
	was = i >= 0 ? song_turn[i] : 0;
	if (was) { uint8_t m[6] = { 0x98, (uint8_t)was, 104, 0x96, (uint8_t)was, 64 }; mv_midi_send(m, 6); }
}
void music_setup(void) { mv_midi_send(song_setup, song_setup_n); }
void music_reset(void)                   /* waits ~60 ms: the synthesizer as the system expects it */
{
	while (cut_i < cuts) mv_midi_send(&cut[cut_i++], 1);
	while (left && !(*at & 0x80)) { mv_midi_send(at++, 1); left--; }
	at = 0; left = 0;
	for (int c = 0; c < 16; c++) {           /* silent, the controllers and the instrument as after power on */
		uint8_t m[20] = { (uint8_t)(0xB0 | c), 120, 0, (uint8_t)(0xB0 | c), 123, 0, (uint8_t)(0xB0 | c), 121, 0,
			(uint8_t)(0xB0 | c), 7, 100, (uint8_t)(0xB0 | c), 10, 64, (uint8_t)(0xB0 | c), 91, 40, (uint8_t)(0xC0 | c), 0 };
		mv_midi_send(m, 20);
		uint8_t k[3] = { (uint8_t)(0xB0 | c), 93, 0 }; mv_midi_send(k, 3);
	}
	while (MIDI_STATUS & 31) ;
}
