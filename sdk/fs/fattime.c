/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* FatFs: the time stamp of written files, from the clock (Ф6.5). Apart from diskio.c so a read-only
 * FatFs (the boot ROM) does not pull the clock in. */
#include "ff.h"
#include "mv.h"

DWORD get_fattime(void)
{
	mv_time_t t;
	mv_rtc_get(&t);
	return (DWORD)(t.year - 1980) << 25 | (DWORD)t.month << 21 | (DWORD)t.day << 16 |
	       (DWORD)t.hour << 11 | (DWORD)t.min << 5 | (DWORD)(t.sec / 2);
}
