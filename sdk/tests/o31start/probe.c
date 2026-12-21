/* О31 o31start: a "kernel" the starter starts: says which it is and what it was told, then ends the run. Its name: NAME___,
 * put in by startcheck.py; 1 MB of a pattern after it, as big as the kernel, is summed: the whole of it was read. */
#include <stdio.h>
#include "mv.h"
#include "mv/hw.h"

const char __mvx_bootpic = 1;
const volatile char name[] = "NAME____";
const volatile uint32_t pattern[262144] = { 0x50415454u, 1 };   /* filled by startcheck.py; the last one: the sum */

int main(void)
{
	uint32_t s = 0;
	for (int i = 0; i < 262143; i++) s = (s << 1 | s >> 31) + pattern[i];
	char n[9];
	for (int i = 0; i < 9; i++) n[i] = name[i];
	printf("PROBE %s sys %08lX safe %d pic %d %s\n", n, (unsigned long)MV_BOOT_SYS, MV_BOOT_SAFEM == MV_BOOT_SAFEOK, MV_BOOT_PICM == MV_BOOT_PICOK && MV_BOOT_PIC, s == pattern[262143] ? "whole" : "BROKEN");
	mv_debug_putc(4);
	for (;;) ;
}
