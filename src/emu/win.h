/* Malvina emulator: the SDL window (win.c, build/malvina-emu-win only) */
#ifndef MALVINA_WIN_H
#define MALVINA_WIN_H
#include <stdint.h>
int win_open(int scale);
int win_frame(const uint8_t *rgb, int w, int h, double frame_us);   /* 0: closed */
void win_ended(void);           /* the program stopped: say so in the title */
void win_close(void);
#endif
