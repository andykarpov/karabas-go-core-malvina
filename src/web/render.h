/* render.c: video_render (src/emu/gpu.c) by rows and runs, for the browser */
#ifndef WEB_RENDER_H
#define WEB_RENDER_H
#include <stdint.h>
void fast_render(uint32_t *out, int *w, int *h);        /* bytes R G B FF, rows of *w pixels */
#endif
