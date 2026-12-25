#include <stdio.h>
#include <string.h>
#include "ff.h"
#include "res.h"
#include "art/dat.h"
static FATFS vol[2]; static FIL dat; static int state;       /* 1 open, -1 there is none */
static struct { char name[16]; uint32_t at, len; } dir[16]; static uint32_t many;

static int look(void)
{
	static const char *const path[] = { "1:/malvina/System/Games/shick.dat", "0:/System/Games/shick.dat", "1:/shick.dat", "0:/shick.dat" };   /* the first: the Catalogue puts it on the card */
	static uint32_t head[3] __attribute__((aligned(4)));
	UINT got; int other = 0;
	for (int i = 0; i < 2; i++) f_mount(&vol[i], i ? "1:" : "0:", 0);
	for (unsigned i = 0; i < sizeof path / sizeof path[0]; i++) {
		if (f_open(&dat, path[i], FA_READ) != FR_OK) continue;
		if (f_read(&dat, head, 12, &got) == FR_OK && got == 12 && head[0] == 0x53484B44 && head[1] == DAT_SUM && head[2] <= 16) {
			many = head[2];
			if (f_read(&dat, dir, many * 24, &got) == FR_OK && got == many * 24) return 1;
		}
		other = 1; f_close(&dat);
	}
	printf(other ? "shick.dat is not of this build\n" : "no shick.dat\n");
	return -1;
}
int32_t res_open(const char *name)
{
	if (!state) state = look();
	if (state < 0) return -1;
	for (uint32_t i = 0; i < many; i++) if (!strncmp(dir[i].name, name, 16)) return f_lseek(&dat, dir[i].at) == FR_OK ? (int32_t)dir[i].len : -1;
	return -1;
}
int res_read(void *p, uint32_t n) { UINT got; return f_read(&dat, p, n, &got) == FR_OK && got == n; }
