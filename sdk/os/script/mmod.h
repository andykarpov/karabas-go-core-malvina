/* Malvina OS: micromod with its state in a structure (О11.2, made by tools/mkmmod.py from
 * third_party/micromod-20260303/micromod.c: karabas: the file's variables are struct mm's fields; every function takes
 * it first; micromod_* are mm_*). (C) Martin Cameron, BSD 3-clause (third_party/micromod-20260303/licence.txt). */
#ifndef OS_SCRIPT_MMOD_H
#define OS_SCRIPT_MMOD_H
#define MAX_CHANNELS 16

struct note {
	unsigned short key;
	unsigned char instrument, effect, param;
};

struct instrument {
	unsigned char volume, fine_tune;
	unsigned long loop_start, loop_length;
	signed char *sample_data;
};

struct channel {
	struct note note;
	unsigned short period, porta_period;
	unsigned long sample_offset, sample_idx, step;
	unsigned char volume, panning, fine_tune, ampl, mute;
	unsigned char id, instrument, assigned, porta_speed, pl_row, fx_count;
	unsigned char vibrato_type, vibrato_phase, vibrato_speed, vibrato_depth;
	unsigned char tremolo_type, tremolo_phase, tremolo_speed, tremolo_depth;
	signed char tremolo_add, vibrato_add, arpeggio_add;
};

struct mm {
	signed char *module_data;
	unsigned char *pattern_data, *sequence;
	long song_length, restart, num_patterns, num_channels;
	struct instrument instruments[ 32 ];
	long sample_rate, gain, c2_rate, tick_len, tick_offset;
	long pattern, break_pattern, row, next_row, tick;
	long speed, pl_count, pl_channel, random_seed;
	struct channel channels[ MAX_CHANNELS ];
	short vol_table[ MAX_CHANNELS ][ 256 ];
	short vol_ampl[ MAX_CHANNELS ];
};

const char* mm_get_version( struct mm *M );
long mm_calculate_mod_file_len( struct mm *M, signed char *module_header );
long mm_initialise( struct mm *M, signed char *data, long sampling_rate );
void mm_get_string( struct mm *M, long instrument, char *string );
long mm_calculate_song_duration( struct mm *M );
void mm_set_position( struct mm *M, long pos );
long mm_mute_channel( struct mm *M, long channel );
void mm_set_gain( struct mm *M, long value );
void mm_get_audio( struct mm *M, short *output_buffer, long count );
long mm_get_channel_level( struct mm *M, long chan_idx );
void mm_get_row( struct mm *M, long *pos, long *row_idx );
long mm_get_song_length( struct mm *M );
#endif
