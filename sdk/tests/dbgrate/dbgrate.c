/* О2: the pace at which the MCU empties the board's console FIFO (kg_mcu2 port 0, 256 bytes, the CPU
 * cannot see it full). A loader program (.mvx, no OS): SYS.DEBUG is written directly.
 *   pace phases: 16 KB each as 32-byte lines at P bytes per ms (P = 16 ... 512, then unpaced);
 *   burst phases: 16 bursts of B bytes (256 = the FIFO, 512, 1024) with G ms between them.
 * Every line: "<phase> <n> <checksum>" padded to 32 bytes; analyze.py counts the lines that came whole. */
#include <stdint.h>
#include "mv/hw.h"

static void wait_us(uint32_t us) { uint32_t t = SYS_US; while (SYS_US - t < us) ; }

static void hex(char *p, uint32_t v, int n) { while (n--) { p[n] = "0123456789abcdef"[v & 15]; v >>= 4; } }

/* a 32-byte line: "Pxxxx Lnnnnn ccccc ..........\n" */
static void line(char *b, uint32_t phase, uint32_t n)
{
	for (int i = 0; i < 31; i++) b[i] = '.';
	b[0] = 'P'; hex(b + 1, phase, 4); b[5] = ' ';
	b[6] = 'L'; hex(b + 7, n, 5); b[12] = ' ';
	hex(b + 13, (phase * 2654435761u) ^ (n * 40503u), 8);
	b[31] = '\n';
}

/* P bytes per ms (0: as fast as the CPU writes) */
static void paced(uint32_t phase, uint32_t p, uint32_t bytes)
{
	char b[32];
	uint32_t t = SYS_US, sent = 0;
	for (uint32_t n = 0; n < bytes / 32; n++) {
		line(b, phase, n);
		for (int i = 0; i < 32; i++) {
			if (p) while (sent >= p * ((SYS_US - t) / 1000 + 1)) ;
			SYS_DEBUG = (uint8_t)b[i];
			sent++;
		}
	}
}

static void bursts(uint32_t phase, uint32_t burst, uint32_t gap_ms)
{
	char b[32];
	uint32_t n = 0;
	for (int k = 0; k < 16; k++) {
		for (uint32_t i = 0; i < burst / 32; i++) {
			line(b, phase, n++);
			for (int j = 0; j < 32; j++) SYS_DEBUG = (uint8_t)b[j];
		}
		wait_us(gap_ms * 1000);
	}
}

static void mark(const char *s) { while (*s) SYS_DEBUG = (uint8_t)*s++; wait_us(200000); }

int main(void)
{
	static const uint32_t pace[] = { 16, 32, 64, 128, 256, 512, 0 };
	static const uint32_t burst[] = { 256, 512, 1024 }, gap[] = { 1, 2, 5, 10, 20, 50 };
	mark("\nDBGRATE BEGIN\n");
	for (uint32_t i = 0; i < sizeof pace / sizeof pace[0]; i++) {
		paced(0x1000 | pace[i], pace[i], 16384);
		mark("\n");
	}
	for (uint32_t i = 0; i < 3; i++)
		for (uint32_t g = 0; g < 6; g++) {
			bursts(0x2000 | burst[i] >> 8 << 8 | gap[g], burst[i], gap[g]);
			mark("\n");
		}
	mark("DBGRATE END\n");
	return 0;
}
