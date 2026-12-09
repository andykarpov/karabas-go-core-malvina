/* loadertest О8: a program that takes the boot screen over (it defines __mvx_bootpic: mkmvx.py sets MVX_F_BOOTPIC);
 * prints the boot mailbox and its picture's first pixels, waits 2 s (the screen still the loader's), ends with 0 */
#include <stdio.h>
#include "mv.h"
#include "mv/hw.h"

__attribute__((used)) const int __mvx_bootpic = 1;

int main(void)
{
	if (MV_BOOT_PICM == MV_BOOT_PICOK) {
		uint16_t px[4];
		mv_vram_read(px, MV_BOOT_PIC, sizeof px);
		printf("bootpic: handed over at %06lX, %lu bytes, pixels %04X %04X %04X %04X\n", (unsigned long)MV_BOOT_PIC,
		       (unsigned long)MV_BOOT_PICN, px[0], px[1], px[2], px[3]);
	} else
		printf("bootpic: no boot screen\n");
	for (uint32_t t = mv_us(); mv_us() - t < 2000000;) ;
	return 0;
}
