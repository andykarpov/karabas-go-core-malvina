/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О65: fujinet-fuji.h. */
#include <stdio.h>
#include <sys/stat.h>
#include "fujinet-fuji.h"

uint16_t ak_creator_id;
uint8_t ak_app_id;
enum AppKeySize ak_appkey_size;

static uint16_t most(void) { return ak_appkey_size == SIZE_256 ? 256 : 64; }
static void name(char *b, size_t n, uint8_t key)
{
#ifdef FN_KEYS
	const char *dir = FN_KEYS;
#else
	struct stat st;                         /* where the programs keep their settings */
	const char *dir = stat("/sd2/malvina", &st) == 0 ? "/sd2/malvina/Settings" : "/disk/System/Settings";
	mkdir(dir, 0755);
#endif
	snprintf(b, n, "%s/fn%04x%02x%02x.key", dir, (unsigned)ak_creator_id, (unsigned)ak_app_id, (unsigned)key);
}
bool fuji_read_appkey(uint8_t key_id, uint16_t *count, uint8_t *data)
{
	char p[100];
	*count = 0;
	name(p, sizeof p, key_id);
	FILE *f = fopen(p, "rb");
	if (!f) return false;
	*count = (uint16_t)fread(data, 1, most(), f);
	bool ok = !ferror(f);
	fclose(f);
	return ok;
}
bool fuji_write_appkey(uint8_t key_id, uint16_t count, uint8_t *data)
{
	char p[100];
	if (count > most()) return false;
	name(p, sizeof p, key_id);
	FILE *f = fopen(p, "wb");
	if (!f) return false;
	bool ok = fwrite(data, 1, count, f) == count;
	return fclose(f) == 0 && ok;
}
