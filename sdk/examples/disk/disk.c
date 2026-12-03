/* Disk blocks: the image mounted in the OSD ("Disk"), 512-byte sectors. Reads sector 0, writes the
 * last sector and reads it back. (Files come with the file system library, not with libmv.) */
#include <stdio.h>
#include <string.h>
#include "mv.h"

static uint8_t buf[2 * MV_SECTOR];

int main(void)
{
	if (!mv_blk_present()) { printf("no disk\n"); return 1; }
	uint32_t n = mv_blk_sectors();
	printf("disk: %lu sectors (%lu KB)\n", (unsigned long)n, (unsigned long)(n / 2));
	if (mv_blk_read(0, buf, 1)) { printf("read error\n"); return 1; }
	printf("sector 0: %02x %02x %02x %02x ...\n", buf[0], buf[1], buf[2], buf[3]);
	for (int i = 0; i < MV_SECTOR; i++) buf[i] = (uint8_t)(i ^ 0x5A);
	int r = mv_blk_write(n - 1, buf, 1);
	memset(buf, 0, MV_SECTOR);
	r |= mv_blk_read(n - 1, buf + MV_SECTOR, 1);
	int same = 1;
	for (int i = 0; i < MV_SECTOR; i++) if (buf[MV_SECTOR + i] != (uint8_t)(i ^ 0x5A)) same = 0;
	printf("write + read back: %s\n", r == 0 && same ? "ok" : "FAILED");
	printf("past the end: %d\n", mv_blk_read(n, buf, 1));
	return 0;
}
