#ifndef FONT_H
#define FONT_H
#include <stdint.h>
typedef struct { uint16_t code; int8_t adv, xoff, yoff; uint8_t w, h; uint16_t off; } glyph_t;
typedef struct { int line, ascent, count; const glyph_t *g; const unsigned char *data; } font_t;
extern const font_t font_ui, font_bold;
#endif
