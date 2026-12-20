/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* libmv: sound FIFO (push or interrupt-driven refill) and MIDI out (Ф6.4). */
#include "mv.h"
#include "mv/hw.h"

#define FIFO 1024
#define THRESH 512                              /* refill when below half: 10 ms of sound left */
#define CHUNK 128

static mv_snd_fill fill_fn;
static void *fill_user;
static int16_t chunk[2 * CHUNK];

static void push(const int16_t *lr, int n)
{
	for (int i = 0; i < n; i++, lr += 2)
		SND_DATA = (uint32_t)(uint16_t)lr[0] << 16 | (uint16_t)lr[1];    /* move.l: the low word pushes */
}

static void refill(void)
{
	int free_ = FIFO - SND_LEVEL;
	while (free_ > 0) {
		int n = free_ < CHUNK ? free_ : CHUNK;
		fill_fn(chunk, n, fill_user);
		push(chunk, n);
		free_ -= n;
	}
}

void mv_snd_start(mv_snd_fill fn, void *user)
{
	mv_snd_stop();
	fill_fn = fn; fill_user = user;
	refill();                                   /* full FIFO before playing: no underrun at the start */
	SND_THRESH = THRESH;
	mv_irq_set(MV_IRQ_SND, refill);
	SND_CTRL = SND_PLAY;
}

void mv_snd_stop(void)
{
	mv_irq_set(MV_IRQ_SND, 0);
	SND_THRESH = 0;
	SND_CTRL = SND_FLUSH;                       /* stop and empty */
	fill_fn = 0;
}

int mv_snd_write(const int16_t *lr, int frames)
{
	int done = 0;
	while (done < frames) {
		int free_ = FIFO - SND_LEVEL;
		if (free_ <= 0) { SND_CTRL = SND_PLAY; continue; }    /* full: let it play, wait */
		int n = frames - done < free_ ? frames - done : free_;
		push(lr + 2 * done, n);
		done += n;
	}
	SND_CTRL = SND_PLAY;
	return done;
}

void mv_snd_volume(int v) { SND_VOL = (uint16_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
uint16_t mv_snd_underruns(void) { return SND_UNDERRUN; }

void mv_midi_send(const uint8_t *b, int n)
{
	for (int i = 0; i < n; i++) {
		while ((MIDI_STATUS & 31) >= 16) ;      /* FIFO full */
		MIDI_DATA = b[i];
	}
}

void mv_midi_note_on(int ch, int note, int vel) { uint8_t m[3] = { (uint8_t)(0x90 | (ch & 15)), (uint8_t)(note & 127), (uint8_t)(vel & 127) }; mv_midi_send(m, 3); }
void mv_midi_note_off(int ch, int note) { uint8_t m[3] = { (uint8_t)(0x80 | (ch & 15)), (uint8_t)(note & 127), 0 }; mv_midi_send(m, 3); }
void mv_midi_program(int ch, int prog) { uint8_t m[2] = { (uint8_t)(0xC0 | (ch & 15)), (uint8_t)(prog & 127) }; mv_midi_send(m, 2); }
