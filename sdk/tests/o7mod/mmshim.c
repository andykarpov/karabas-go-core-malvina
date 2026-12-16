/* О11.2 o7mod: micromod's calls of modmain.c over os/script/mmod.c (micromod with its state in struct mm, made by
 * tools/mkmmod.py): the same cases must give upstream's samples (the library script plays MOD by it) */
#include "../../os/script/mmod.h"

static struct mm S;
long micromod_initialise(signed char *data, long rate) { return mm_initialise(&S, data, rate); }
long micromod_mute_channel(long channel) { return mm_mute_channel(&S, channel); }
void micromod_get_audio(short *out, long count) { mm_get_audio(&S, out, count); }
