/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О51: a game's file of pictures, packed (tools/gamepak.py: blocks of 32 KB, os/gfx/mvp.c) or plain, read alike, from any place.
 * The plain one (chess.set ...) is what the images before Malvina 0.22 have: a game newer than its image may find only that. */
#ifndef GAMEPAK_H
#define GAMEPAK_H
#include <stdint.h>

#define GP_BLOCK 32768u
struct gpak {
	int32_t fd;                     /* < 0: not open */
	uint32_t size, at;              /* the file as unpacked; the place read next */
	uint32_t n, longest;            /* packed: its blocks, the longest one packed; plain: n = 0 */
	int32_t have;                   /* the block in out; -1: none */
	uint32_t *off;                  /* n + 1 places; one piece of memory with in, out */
	uint8_t *in;
	uint16_t *out;
};
/* the packed file, else (none, no memory, damaged at its head) the plain one: 0, or a negative error; the memory (GP_BLOCK and
 * the longest packed block) is held until gp_close */
int32_t gp_open(struct gpak *p, const char *packed, const char *plain);
int32_t gp_read(struct gpak *p, void *b, uint32_t n);   /* the bytes read, fewer at the end; < 0: an error, a damaged block */
void gp_seek(struct gpak *p, uint32_t at);
void gp_close(struct gpak *p);                          /* also after a failed gp_open */
#endif
