/* made by tools/mksong.py: do not edit. The parts last as long as their music: frames */
#ifndef SONG_H
#define SONG_H
#include <stdint.h>
#define SONG_BARS 0
#define BARS_FRAMES 3136
#define SONG_PLASMA 1
#define PLASMA_FRAMES 1344
#define SONG_TUNNEL 2
#define TUNNEL_FRAMES 896
#define SONG_BOBS 3
#define BOBS_FRAMES 1344
#define SONG_TORUS 4
#define TORUS_FRAMES 896
#define SONG_LOGO 5
#define LOGO_FRAMES 896
#define SONG_FINALE 6
#define FINALE_FRAMES 3472
#define song_setup_n 202
extern const uint8_t song[], song_setup[], song_turn[];
extern const uint16_t song_at[];
#endif
