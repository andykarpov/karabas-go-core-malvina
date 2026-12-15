/* Malvina OS: mvscript's machine on Malvina, inside (О11.2): a program's state, msb_mv.c's and msb_snd.c's */
#ifndef OS_SCRIPT_MSB_MV_H
#define OS_SCRIPT_MSB_MV_H
#include "gfx.h"
#include "msb.h"
#include "mvscript.h"

struct msnd;                            /* msb_snd.c's: made at the first BEEP / PLAY */
struct msb {
	msb_win *wins;                  /* MS_WINDOWS */
	mv_font_t *fonts[25];           /* by size, opened once */
	struct msnd *snd;
};
void msb_snd_free(msb *M);              /* msb_snd.c: stopped, freed */
#endif
