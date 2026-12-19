/* Б1.8: /disk/System/Settings/games.cfg, shared by the games (Mines, Solitaire, Fifteen): each writes its own
 * "<prefix>." lines ("mines.", "cards.", "fifteen."), the other games' lines kept. gc_merge is plain C (the host
 * tests); gc_load / gc_save the file (not built with GC_HOST). */
#ifndef GAMECFG_H
#define GAMECFG_H
#define GC_FILE "/disk/System/Settings/games.cfg"
#define GC_SIZE 8192                    /* the net games keep a dozen opponents each */
/* old's lines without the prefix, then own (lines ending in '\n'), into out (size): its length; a new file (old empty)
 * starts with a remark; what does not fit is left out, whole lines */
int gc_merge(char *out, int size, const char *old, const char *prefix, const char *own);
/* the next line of a text (cut in place): its start, *p moved past it; NULL at the end */
char *gc_line(char **p);
#include <stdint.h>
int gc_time(char *out, int size, int32_t secs);         /* "m:ss", 99:59 at most */
int32_t gc_day(int64_t secs);                           /* seconds from 1970 (local) -> YYYYMMDD */
#ifndef GC_HOST
int gc_load(char *buf, int size);       /* the file into buf (0-ended): its length, 0 none */
void gc_save(const char *prefix, const char *own);   /* own lines in place of the prefix's */
#endif
#endif
