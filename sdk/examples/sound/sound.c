/* Sound by callback: the SND interrupt asks for more frames when the FIFO runs low; here a 440 Hz
 * sine (from a table) for half a second, then a 660 Hz one. The program meanwhile is free. */
#include <stdio.h>
#include <math.h>
#include "mv.h"

static int16_t sine[256];
static uint32_t phase, step;                    /* 8.24 fixed point position in the table */

static void fill(int16_t *lr, int frames, void *user)
{
	(void)user;
	for (int i = 0; i < frames; i++) {
		int16_t v = sine[phase >> 24];
		phase += step;
		lr[2 * i] = v; lr[2 * i + 1] = v;
	}
}

static uint32_t step_for(int hz) { return (uint32_t)((double)hz * 256.0 * 16777216.0 / MV_SND_RATE); }

int main(void)
{
	for (int i = 0; i < 256; i++) sine[i] = (int16_t)(8000.0 * sin(i * 2 * M_PI / 256));
	step = step_for(440);
	uint16_t u0 = mv_snd_underruns();
	mv_snd_start(fill, 0);
	for (int i = 0; i < 30; i++) mv_wait_frame();
	step = step_for(660);
	for (int i = 0; i < 30; i++) mv_wait_frame();
	mv_snd_stop();
	printf("played 1 s, underruns %d\n", (uint16_t)(mv_snd_underruns() - u0));
	return 0;
}
