/* Malvina OS (О31): the starter's disks (docs/HW.md, the two-disk mode of BLK): 0 the image, 1 the SD2 card. Read only:
 * the one sector the starter writes goes past FatFs (start.c). */
#include "ff.h"
#include "diskio.h"
#include "mv.h"
#include "os/sd2svc.h"

static BYTE bounce[MV_SECTOR] __attribute__((aligned(4)));

DSTATUS disk_status(BYTE pdrv) { return pdrv > 1 || !mv_blk_present() ? STA_NOINIT | STA_NODISK : 0; }
DSTATUS disk_initialize(BYTE pdrv) { return disk_status(pdrv); }
DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
	if (pdrv > 1) return RES_PARERR;
	if (pdrv) sector += SD2SVC_SD2_BASE;
	if (!((uintptr_t)buff & 1)) return mv_blk_read(sector, buff, count) ? RES_ERROR : RES_OK;
	for (UINT i = 0; i < count; i++, buff += MV_SECTOR) {
		if (mv_blk_read(sector + i, bounce, 1)) return RES_ERROR;
		for (int k = 0; k < MV_SECTOR; k++) buff[k] = bounce[k];
	}
	return RES_OK;
}
