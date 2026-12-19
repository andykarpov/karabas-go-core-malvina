/* what gen.c takes of ../../demo.h, on the PC */
#include <stdint.h>
extern uint8_t *host_vram;
#define VRAM(a) (host_vram + (a))
uint32_t mv_vram_alloc(uint32_t bytes);
void vram_at(uint32_t a);
