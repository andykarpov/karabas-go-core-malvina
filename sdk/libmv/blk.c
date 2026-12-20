/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* libmv: disk blocks (BLK, 512-byte sectors, the image the MCU mounted) (Ф6.4). */
#include "mv.h"
#include "mv/hw.h"

int mv_blk_present(void) { return (BLK_STATUS & 4) != 0; }
static int xfer(uint16_t cmd, uint32_t lba, uint32_t addr, uint32_t count);

/* the two-disk mode (docs/HW.md, О3.6): SECTORS reads FFFFFFFF, the image's own size is in the service
 * sector (a FatFs f_mkfs must not see 2 TB) */
uint32_t mv_blk_sectors(void)
{
	static uint32_t svc[128];
	if (!mv_blk_present()) return 0;
	uint32_t n = BLK_SECTORS;
	if (n != 0xFFFFFFFFu || xfer(1, 0xFFFFFFFEu, (uint32_t)svc, 1) || svc[0] != 0x4D564432u) return n;
	return svc[2];
}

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
