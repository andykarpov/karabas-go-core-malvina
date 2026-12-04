/* Malvina OS exec (О2): the file pack in the OS image (tools/mkpack.py), the only files until О3.
 * The image that has one defines __mv_pack (a .incbin); without it nothing is found. */
#include <stdint.h>
#include "pack.h"

extern const uint8_t __mv_pack[] __attribute__((weak));

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static int count(void)
{
	const uint8_t *p = __mv_pack;
	if (!p || p[0] != 'M' || p[1] != 'V' || p[2] != 'P' || p[3] != 'K') return 0;
	return (int)be32(p + 4);
}

int __mv_pack_entry(int i, const char **name, const uint8_t **data, uint32_t *size)
{
	if (i < 0 || i >= count()) return 0;
	const uint8_t *e = __mv_pack + 8 + 32 * i;
	*name = (const char *)e;
	*data = __mv_pack + be32(e + 24);
	*size = be32(e + 28);
	return 1;
}

/* a path: "/name", "name" (no directories yet) */
const uint8_t *__mv_pack_find(const char *path, uint32_t *size)
{
	if (!path) return 0;
	while (*path == '/') path++;
	const char *name;
	const uint8_t *data;
	for (int i = 0; __mv_pack_entry(i, &name, &data, size); i++) {
		int k = 0;
		while (k < 24 && name[k] && name[k] == path[k]) k++;
		if ((k == 24 || !name[k]) && !path[k]) return data;
	}
	return 0;
}
