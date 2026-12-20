/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* FatFs disk layer on libmv's disk blocks (Ф6.5): one drive, the image the MCU mounted. BLK needs an
 * even buffer address: an odd one (a user buffer FatFs reads into directly) goes through a bounce sector. */
#include "ff.h"
#include "diskio.h"
#include "mv.h"

static BYTE bounce[MV_SECTOR] __attribute__((aligned(4)));

DSTATUS disk_status(BYTE pdrv) { return pdrv || !mv_blk_present() ? STA_NOINIT | STA_NODISK : 0; }
DSTATUS disk_initialize(BYTE pdrv)
{
#if !FF_FS_READONLY
	/* the two-disk mode of the firmware (docs/HW.md): mv_blk_sectors() reads the service sector, which lifts
	 * the write latch an OS may have left armed (it outlives a machine reset); not in the ROM loader */
	if (!pdrv) (void)mv_blk_sectors();
#endif
	return disk_status(pdrv);
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
	if (pdrv) return RES_PARERR;
	if (!((uintptr_t)buff & 1)) return mv_blk_read(sector, buff, count) ? RES_ERROR : RES_OK;
	for (UINT i = 0; i < count; i++, buff += MV_SECTOR) {
		if (mv_blk_read(sector + i, bounce, 1)) return RES_ERROR;
		for (int k = 0; k < MV_SECTOR; k++) buff[k] = bounce[k];
	}
	return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
	if (pdrv) return RES_PARERR;
	if (!((uintptr_t)buff & 1)) return mv_blk_write(sector, buff, count) ? RES_ERROR : RES_OK;
	for (UINT i = 0; i < count; i++, buff += MV_SECTOR) {
		for (int k = 0; k < MV_SECTOR; k++) bounce[k] = buff[k];
		if (mv_blk_write(sector + i, bounce, 1)) return RES_ERROR;
	}
	return RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
	if (pdrv) return RES_PARERR;
	switch (cmd) {
	case CTRL_SYNC: return RES_OK;                      /* every write is done when mv_blk_write returns */
	case GET_SECTOR_COUNT: *(LBA_t *)buff = mv_blk_sectors(); return RES_OK;
	case GET_SECTOR_SIZE: *(WORD *)buff = MV_SECTOR; return RES_OK;
	case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
	}
	return RES_PARERR;
}
