/* The language of the demo's texts, from the system's settings: locale.cfg of the SD2 card, else of the image (as os/start/start.c).
 * Russian for ru, uk, ol, zm; English for anything else, and without a file or a disk. */
#include <string.h>
#include "ff.h"
#include "demo.h"

int en = 1;

#ifndef LANG
static FATFS vol[2];
static int look(const char *path)        /* 1 English, 0 Russian, -1 no file */
{
	static FIL f;
	static char b[256];
	UINT got = 0;
	if (f_open(&f, path, FA_READ) != FR_OK) return -1;
	if (f_read(&f, b, sizeof b - 1, &got) != FR_OK) got = 0;
	f_close(&f);
	b[got] = 0;
	for (const char *p = b; p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : 0) {
		if (strncmp(p, "lang", 4)) continue;
		for (p += 4; *p == ' ' || *p == '\t' || *p == '='; ) p++;
		return !((!strncmp(p, "ru", 2) || !strncmp(p, "uk", 2) || !strncmp(p, "ol", 2) || !strncmp(p, "zm", 2)) && (p[2] < 'a' || p[2] > 'z'));
	}
	return 1;
}
#endif
void lang_read(void)                     /* before the interrupts go off and the beam is watched */
{
#ifdef LANG
	en = LANG;                               /* the tests: 0 Russian, 1 English */
#else
	f_mount(&vol[0], "0:", 0); f_mount(&vol[1], "1:", 0);
	int l = look("1:/malvina/Settings/locale.cfg");
	if (l < 0) l = look("0:/System/Settings/locale.cfg");
	en = l != 0;
#endif
}
