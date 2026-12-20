/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: types of the snd library (sound streams through the mixer, MIDI out). О0 specification.
 * The mixer task (priority MV_PRI_AUDIO) mixes all open streams into SND: 48 kHz stereo 16 bit. */
#ifndef OS_SND_TYPES_H
#define OS_SND_TYPES_H
#include "os/types.h"

#define MV_SND_S16  0                   /* signed 16 bit, big-endian (the CPU's order) */
#define MV_SND_U8   1                   /* unsigned 8 bit */

struct mv_stream_new {
	uint32_t size;
	uint32_t rate;                  /* 8000..48000; other than 48000: resampled by the mixer (linear) */
	uint32_t channels;              /* 1, 2 */
	uint32_t format;                /* MV_SND_* */
	uint32_t buffer_frames;         /* 0 = 100 ms */
	uint32_t low_mask;              /* signal bits sent when the buffer drops below a quarter (0: none) */
};

struct mv_snd_info {
	uint32_t size;
	uint32_t rate;                  /* 48000 */
	uint32_t latency_frames;        /* from a write to the output, about */
	uint32_t streams, streams_max;
	uint32_t master;                /* 0..256 */
};

struct mv_snd_cfg {                     /* OS-API 67: the sound settings (mv_snd_get / mv_snd_set; sound.cfg) */
	uint32_t size;
	uint32_t master;                /* 0..256 */
	uint32_t mute;                  /* 1: silent (VOL 0, the synth's Master Volume 0); master kept */
	uint32_t midi;                  /* the synth's volume 0..100 (Universal SysEx Master Volume) */
	uint32_t beep;                  /* 1: mv_beep sounds */
	uint32_t icon;                  /* 1: the volume icon in the top bar */
	uint32_t thru;                  /* О25 (OS-API 93): 1: a MIDI keyboard plays the synth while no program reads it; a size without this field is taken too */
};

#define MV_MIDI_SYNTH 1                 /* mv_midi_send: the board's synthesizer */
#define MV_MIDI_PC    2                 /* the computer on the USB port (its MIDI input "Karabas MIDI") */

#define MV_BEEP_INFO    0
#define MV_BEEP_WARNING 1
#define MV_BEEP_ERROR   2

#endif
