/* What is beside the program: lora.dat (tools/lzpack.c). */
#include "ff.h"
#include "lora.h"
#include "art/dat.h"
static FATFS vol[2]; static FIL dat; static int state;       /* 1 open, -1 there is none */
static struct { char name[16]; uint32_t at, len; } dir[80] __attribute__((aligned(4))); static uint32_t many;
uint8_t big[BIG] __attribute__((aligned(4))), raw[RAW] __attribute__((aligned(4)));
#define BL 32768
static uint8_t in[65536] __attribute__((aligned(4))), out[BL + 16] __attribute__((aligned(4))); static uint32_t at, have, left;

static int look(void)
{
	static const char *const path[] = { "1:/malvina/System/Games/lora.dat", "0:/System/Games/lora.dat", "1:/lora.dat", "0:/lora.dat" };   /* the first: the Catalogue puts it on the card */
	static uint32_t head[3]; UINT got; int other = 0;
	for (int i = 0; i < 2; i++) f_mount(&vol[i], i ? "1:" : "0:", 0);
	for (unsigned i = 0; i < sizeof path / sizeof path[0]; i++) {
		if (f_open(&dat, path[i], FA_READ) != FR_OK) continue;
		if (f_read(&dat, head, 12, &got) == FR_OK && got == 12 && head[0] == 0x4C524144 && head[1] == DAT_SUM && head[2] <= 80) {
			many = head[2]; if (f_read(&dat, dir, many * 24, &got) == FR_OK && got == many * 24) return 1;
		}
		other = 1; f_close(&dat);
	}
	printf(other ? "lora.dat is not of this build\n" : "no lora.dat\n");
	return -1;
}
static int more(void)                        /* the rest to the front, whole sectors after it */
{
	uint32_t r = have - at, n = (sizeof in - r) & ~511u; UINT got; if (n > left) n = left;
	memmove(in, in + at, r); at = 0; have = r; if (!n) return 1;
	if (f_read(&dat, in + r, n, &got) != FR_OK || got != n) return 0;
	have += n; left -= n; return 1;
}
static uint32_t begin(const char *name)
{
	if (!state) state = look();
	if (state < 0) return 0;
	for (uint32_t i = 0; i < many; i++) if (!strncmp(dir[i].name, name, 16)) {
		at = have = 0; left = (i + 1 < many ? dir[i + 1].at : f_size(&dat)) - dir[i].at;
		return f_lseek(&dat, dir[i].at) == FR_OK ? dir[i].len : 0;
	}
	printf("no %s in lora.dat\n", name); return 0;
}
static int block(uint8_t *d, uint32_t n)     /* the next n bytes (32 KB, or the rest) */
{
	if (have - at < BL + 2 && !more()) return 0;
	uint32_t c = (uint32_t)in[at] << 8 | in[at + 1]; const uint8_t *s = in + at + 2; at += 2 + (c ? c : n);
	if (at > have) return 0;
	if (!c) { memcpy(d, s, n); return 1; }
	unlz(s, c, d); return 1;
}
uint32_t res_ram(const char *name, void *to, uint32_t max)
{
	uint32_t l = begin(name); if (l > max) { printf("%s: too long\n", name); return 0; }
	uint8_t *d = to;
	for (uint32_t i = 0; i < l; i += BL) if (!block(d + i, l - i < BL ? l - i : BL)) return 0;
	return l;
}
int res_vram(const char *name, uint32_t to)
{
	uint32_t l = begin(name);
	for (uint32_t i = 0; i < l; i += BL) {
		uint32_t n = l - i < BL ? l - i : BL; if (!block(out, n)) return 0;
		vram_at(to + i); copy32((void *)VRAM(to + i), out, (n + 3) >> 2);
	}
	return l != 0;
}
