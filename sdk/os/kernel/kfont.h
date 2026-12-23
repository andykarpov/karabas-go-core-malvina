/* О47: the letters of diag.c: kfont.c, made by
 *   src/tools/mkfont.py LiberationMono-Regular.ttf 13 k_font out.c --chars "<ASCII 32 .. 126 and the Russian words of diag.c>" */
#ifndef KFONT_H
#define KFONT_H
#include <stdint.h>
struct kglyph { uint16_t code; int8_t adv, xoff, yoff; uint8_t w, h; uint16_t off; };
struct kfont { int line, ascent, count; const struct kglyph *g; const unsigned char *data; };
extern const struct kfont k_font;
#endif
