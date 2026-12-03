/* libmv: disk blocks (BLK, 512-byte sectors, the image the MCU mounted) (Ф6.4). */
#include "mv.h"
#include "mv/hw.h"

int mv_blk_present(void) { return (BLK_STATUS & 4) != 0; }
uint32_t mv_blk_sectors(void) { return mv_blk_present() ? BLK_SECTORS : 0; }

static int xfer(uint16_t cmd, uint32_t lba, uint32_t addr, uint32_t count)
{
	if (!mv_blk_present()) return MV_ENODEV;
	if ((addr & 1) || addr + count * MV_SECTOR > 0x400000u || lba + count > BLK_SECTORS || lba + count < lba) return MV_EINVAL;
	while (count) {
		uint16_t n = count > 0x8000u ? 0x8000u : (uint16_t)count;
		while (BLK_STATUS & 1) ;
		BLK_LBA = lba; BLK_ADDR = addr; BLK_COUNT = n; BLK_CMD = cmd;
		while (BLK_STATUS & 1) ;
		if (BLK_STATUS & 2) return MV_EIO;
		lba += n; addr += (uint32_t)n * MV_SECTOR; count -= n;
	}
	return 0;
}

int mv_blk_read(uint32_t lba, void *buf, uint32_t count) { return xfer(1, lba, (uint32_t)buf, count); }
int mv_blk_write(uint32_t lba, const void *buf, uint32_t count) { return xfer(2, lba, (uint32_t)buf, count); }
