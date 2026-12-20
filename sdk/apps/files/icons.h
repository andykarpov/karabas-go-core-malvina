/* Files: the programs' own icons, 16 x 16 and 32 x 32. A shown program has a place (0 .. ICS - 1) in the icons' surfaces;
 * the places live while the window does, the longest unseen one goes first. On SD2 the read icons are kept in one file
 * (IC_FILE): the next start takes them from there instead of opening every program. */
#ifndef FILES_ICONS_H
#define FILES_ICONS_H
#include <stdint.h>

#define ICS 256
#define IC_DIR "/sd2/malvina/Cache"
#define IC_FILE IC_DIR "/icons.bin"

/* the rows are being made again, of the folder dir: what was not read yet is forgotten */
void ic_begin(const char *dir);
/* the place of the program dir/name (its size, time as listed; ent: for ic_path), -1: all are taken by this folder */
int ic_place(int32_t ent, const char *dir, const char *name, uint32_t bytes, uint32_t mtime);
int ic_left(void);                      /* places not read yet */
int ic_work(void);                      /* the same + icons to be kept on SD2: ic_step has work */
int ic_step(void);                      /* one of them done; 1: a place has got its icon */
void ic_forget(void);                   /* a medium changed: everything asked for again */
void ic_end(void);                      /* the file closed */

/* files.c's: the program's path (0: it does not fit); the place's pixels put (NULL: the common icon) and taken back */
int ic_path(int32_t ent, char *p, uint32_t size);
void ic_show(int place, const uint16_t *i16, const uint16_t *i32);
void ic_pixels(int place, uint16_t *i16, uint16_t *i32);
#endif
