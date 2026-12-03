/* MIDI out to the on-board synthesizer (SAM2695, General MIDI): a C major arpeggio on a piano. */
#include <stdio.h>
#include "mv.h"

int main(void)
{
	static const int notes[] = { 60, 64, 67, 72 };
	mv_midi_program(0, 0);                          /* acoustic grand piano */
	for (int i = 0; i < 4; i++) {
		mv_midi_note_on(0, notes[i], 100);
		mv_delay_us(250000);
		mv_midi_note_off(0, notes[i]);
	}
	printf("4 notes sent\n");
	return 0;
}
