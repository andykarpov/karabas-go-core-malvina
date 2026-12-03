/* Ф5.0 board test ROM (Mini G): everything goes to SYS.DEBUG (USB serial through the MCU).
 * 1. banner: ID, version, frame rate (frames per 1 s of SYS_US);
 * 2. disk (BLK, image on SD through the MCU): sectors, read speed of 1 MB in 64 KB requests, the
 *    pattern of tools/mkdiskimg.py (sector n: long n, then bytes (n + i) & 255), a write + read back of
 *    the last sector;
 * 3. keyboard / mouse echo forever: "key 04 down", "mouse x y btn".
 * The screen: no windows, BACKCOL green = all checks passed, red = a failure; a key press changes it. */
#include "../hw.h"
#include "../lib.h"

#define CHUNK 128                        /* sectors per request (64 KB) */
static uint8_t buf[CHUNK * 512];
static int fails;

static void sdec(int v) { if (v < 0) { dbg_puts("-"); v = -v; } dbg_dec((uint32_t)v); }

void irq_dispatch(int level) { (void)level; }
void exc_handler(uint32_t pc) { dbg_puts("exception "); dbg_hex(pc); dbg_puts("\n"); for (;;) ; }

static void fail(const char *what, uint32_t got, uint32_t want)
{
	fails++;
	dbg_puts("FAIL "); dbg_puts(what); dbg_puts(": "); dbg_hex(got); dbg_puts(" want "); dbg_hex(want); dbg_puts("\n");
}

static int blk(uint16_t cmd, uint32_t lba, void *p, uint16_t n)
{
	BLK_LBA = lba; BLK_ADDR = (uint32_t)p; BLK_COUNT = n; BLK_CMD = cmd;
	while (BLK_STATUS & 1) ;
	return BLK_STATUS & 2 ? -1 : 0;
}

static int check_sector(const uint8_t *s, uint32_t lba)
{
	uint32_t head = (uint32_t)s[0] << 24 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 8 | s[3];
	if (head != lba) { fail("sector head", head, lba); return -1; }
	for (int i = 4; i < 512; i++)
		if (s[i] != (uint8_t)(lba + i)) { fail("sector byte", (uint32_t)i << 16 | s[i], (uint8_t)(lba + i)); return -1; }
	return 0;
}

static void test_disk(void)
{
	if (!(BLK_STATUS & 4)) {             /* a mount comes as a pulse: wait up to 60 s for one */
		dbg_puts("disk: waiting for a mount (60 s)\n");
		uint32_t t = SYS_US;
		while (!(BLK_STATUS & 4) && SYS_US - t < 60000000u) ;
	}
	uint16_t st = BLK_STATUS;
	uint32_t n = BLK_SECTORS;
	dbg_puts("disk: status "); dbg_hex(st); dbg_puts(", sectors "); dbg_dec(n); dbg_puts("\n");
	if (!(st & 4)) { fail("disk present", st, 4); return; }
	uint32_t total = n < 2048 ? n & ~(uint32_t)(CHUNK - 1) : 2048;
	uint32_t t0 = SYS_US;
	for (uint32_t lba = 0; lba < total; lba += CHUNK)
		if (blk(1, lba, buf, CHUNK)) { fail("read", lba, 0); return; }
	uint32_t us = SYS_US - t0;
	dbg_puts("disk: read "); dbg_dec(total / 2); dbg_puts(" KB in "); dbg_dec(us / 1000); dbg_puts(" ms = ");
	dbg_dec(us >= 1000 ? total / 2 * 1000u / (us / 1000) : 0); dbg_puts(" KB/s\n");
	/* the last chunk read is in buf: check its pattern, and one more single sector */
	uint32_t first = total - CHUNK, bad = 0;
	for (uint32_t k = 0; k < CHUNK && !bad; k++) bad = check_sector(buf + 512 * k, first + k) != 0;
	if (blk(1, 5, buf, 1) == 0) check_sector(buf, 5);
	/* write + read back of the last sector (its pattern is restored) */
	uint32_t last = n - 1;
	for (int i = 0; i < 512; i++) buf[i] = (uint8_t)(0xA5 ^ i);
	t0 = SYS_US;
	if (blk(2, last, buf, 1)) fail("write", last, 0);
	us = SYS_US - t0;
	memset(buf, 0, 512);
	if (blk(1, last, buf, 1)) fail("read back", last, 0);
	for (int i = 0; i < 512; i++) if (buf[i] != (uint8_t)(0xA5 ^ i)) { fail("read back byte", i, 0); break; }
	dbg_puts("disk: write of 1 sector "); dbg_dec(us / 1000); dbg_puts(" ms\n");
	buf[0] = last >> 24; buf[1] = last >> 16; buf[2] = last >> 8; buf[3] = last;
	for (int i = 4; i < 512; i++) buf[i] = (uint8_t)(last + i);
	blk(2, last, buf, 1);
	if (blk(2, n, buf, 1) == 0) fail("write past the end", 0, 1);
}

int main(void)
{
	VID_BACKCOL = 0x404040;
	dbg_puts("\nMalvina board test: ID "); dbg_hex(SYS_ID); dbg_puts(" version "); dbg_hex(REG16(0xE00002)); dbg_puts("\n");
	uint32_t f0 = SYS_FRAME, t0 = SYS_US;
	while (SYS_US - t0 < 1000000u) ;
	dbg_puts("frames in 1 s: "); dbg_dec(SYS_FRAME - f0); dbg_puts("\n");
	test_disk();
	dbg_puts(fails ? "BOARDTEST FAIL\n" : "BOARDTEST OK\n");
	uint32_t col = fails ? 0xC02020 : 0x20A040;
	VID_BACKCOL = col;
	dbg_puts("keys / mouse:\n");
	uint16_t mx = MOUSE_X, my = MOUSE_Y, mb = MOUSE_BTN;
	for (;;) {
		while (KBD_COUNT) {
			uint16_t e = KBD_DATA;
			dbg_puts("key "); dbg_hex(e & 0xFF); dbg_puts(e & 0x8000 ? " up\n" : " down\n");
			if (!(e & 0x8000)) { col = (col << 8 | col >> 16) & 0xFFFFFF; VID_BACKCOL = col; }
		}
		uint16_t x = MOUSE_X, y = MOUSE_Y, b = MOUSE_BTN;
		if (x != mx || y != my || b != mb) {
			dbg_puts("mouse "); sdec((int16_t)(x - mx)); dbg_puts(" "); sdec((int16_t)(y - my));
			dbg_puts(" btn "); dbg_dec(b); dbg_puts("\n");
			mx = x; my = y; mb = b;
		}
	}
}
