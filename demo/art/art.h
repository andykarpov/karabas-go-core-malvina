/* made by tools/mkart.py: do not edit */
#include <stdint.h>
#define LOGO_W 612
#define LOGO_H 112
#define GLYPH_H 64          /* 4 bits a pixel, art_gw wide; a glyph's box overlaps the next by GLYPH_PAD * 2 - 2 */
#define GLYPH_PAD 4
extern const uint8_t art_zx[6912], art_font8[1024], art_logo[], art_glyph[], art_gw[], art_text[];
extern const uint32_t art_gofs[];
extern const uint16_t art_text_n[2];     /* letters: Russian, then English */
