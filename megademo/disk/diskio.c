/* FatFs's disks for res.c (docs/HW.md, the two-disk mode of BLK): 0 the image, 1 the SD2 card. Nothing is written. */
#include "ff.h"
#include "diskio.h"
#include "mv.h"

DSTATUS disk_status(BYTE d) { return d > 1 || !mv_blk_present() ? STA_NOINIT | STA_NODISK : 0; }
DSTATUS disk_initialize(BYTE d) { return disk_status(d); }
DRESULT disk_read(BYTE d, BYTE *to, LBA_t sector, UINT n)
{
	static BYTE one[MV_SECTOR] __attribute__((aligned(4)));
	if (d > 1) return RES_PARERR;
	if (d) sector += 0x80000000u;
	if (!((uintptr_t)to & 1)) return mv_blk_read(sector, to, n) ? RES_ERROR : RES_OK;
	for (; n--; sector++) {
		if (mv_blk_read(sector, one, 1)) return RES_ERROR;
		for (int k = 0; k < MV_SECTOR; k++) *to++ = one[k];
	}
	return RES_OK;
}
DRESULT disk_write(BYTE d, const BYTE *from, LBA_t sector, UINT n) { (void)d; (void)from; (void)sector; (void)n; return RES_WRPRT; }
DRESULT disk_ioctl(BYTE d, BYTE cmd, void *p) { (void)d; (void)p; return cmd == CTRL_SYNC ? RES_OK : RES_PARERR; }
