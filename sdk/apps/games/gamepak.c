/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О51: gamepak.h. Built on the PC too (tests/o51pak, GP_HOST: the calls of the OS there). */
#include <string.h>
#include "gamepak.h"
#include "../../os/gfx/mvp.h"
#ifdef GP_HOST
#include "gphost.h"
#else
#include "dos.h"
#include "exec.h"
#endif

#define HEAD 24u
#define MAXN 512u                       /* 16 MB */

static uint32_t be32(const uint8_t *b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }
static int32_t whole(int32_t fd, void *b, uint32_t n)   /* all of n, or an error */
{
	int32_t r = mv_read(fd, b, n);
	return r < 0 ? r : (uint32_t)r == n ? 0 : MV_EIO;
}

static int32_t head(struct gpak *p)     /* of a packed file: its table read and looked through */
{
	uint8_t h[HEAD];
	int32_t r = whole(p->fd, h, HEAD);
	if (r < 0) return r;
	p->size = be32(h + 8);
	p->longest = be32(h + 16);
	p->n = be32(h + 20);
	if (memcmp(h, "MVPACK1", 8) || be32(h + 12) != GP_BLOCK || !p->n || p->n > MAXN || p->longest > 2 * GP_BLOCK
		|| p->size > p->n * GP_BLOCK || p->size <= (p->n - 1) * GP_BLOCK) return MV_EINVAL;
	uint32_t table = 4 * (p->n + 1), in = (p->longest + 3) & ~3u;
	if (!(p->off = mv_alloc(table + in + GP_BLOCK, 0))) return MV_ENOMEM;
	p->in = (uint8_t *)p->off + table;
	p->out = (uint16_t *)(void *)(p->in + in);
	if ((r = whole(p->fd, p->off, table)) < 0) return r;
	for (uint32_t k = 0; k <= p->n; k++) {
		p->off[k] = be32((const uint8_t *)&p->off[k]);
		if (k ? p->off[k] <= p->off[k - 1] || p->off[k] - p->off[k - 1] > p->longest : p->off[0] != HEAD + table) return MV_EINVAL;
	}
	return 0;
}

int32_t gp_open(struct gpak *p, const char *packed, const char *plain)
{
	memset(p, 0, sizeof *p);
	p->have = -1;
	if ((p->fd = mv_open(packed, MV_O_RDONLY, 0)) >= 0) {
		if (head(p) >= 0) return 0;
		gp_close(p);
	}
	memset(p, 0, sizeof *p);
	p->size = ~0u;                  /* read as it is */
	p->fd = mv_open(plain, MV_O_RDONLY, 0);
	return p->fd < 0 ? p->fd : 0;
}

static int32_t block(struct gpak *p, uint32_t k)
{
	uint32_t len = p->off[k + 1] - p->off[k], want = k + 1 < p->n ? GP_BLOCK : p->size - k * GP_BLOCK;
	uint16_t w, h;
	if (p->have == (int32_t)k) return 0;
	p->have = -1;
	if (mv_seek(p->fd, p->off[k], MV_SEEK_SET, 0) < 0) return MV_EIO;
	int32_t r = whole(p->fd, p->in, len);
	if (r < 0) return r;
	if (mvp_info(p->in, len, &w, &h) || h != 1 || w != (want + 1) / 2 || mvp_unpack(p->in, len, p->out)) return MV_EINVAL;
#ifdef GP_HOST                                  /* mvp.c gives words, the file has them big-endian */
	for (uint32_t i = 0; i < w; i++) p->out[i] = (uint16_t)(p->out[i] << 8 | p->out[i] >> 8);
#endif
	p->have = (int32_t)k;
	return 0;
}

int32_t gp_read(struct gpak *p, void *b, uint32_t n)
{
	if (p->fd < 0) return p->fd;
	if (!p->n) return mv_read(p->fd, b, n);
	uint32_t done = 0;
	while (done < n && p->at < p->size) {
		uint32_t in = p->at % GP_BLOCK, k = GP_BLOCK - in;
		int32_t r = block(p, p->at / GP_BLOCK);
		if (r < 0) return r;
		if (k > n - done) k = n - done;
		if (k > p->size - p->at) k = p->size - p->at;
		memcpy((uint8_t *)b + done, (const uint8_t *)p->out + in, k);
		p->at += k;
		done += k;
	}
	return (int32_t)done;
}

void gp_seek(struct gpak *p, uint32_t at)
{
	p->at = at;
	if (p->fd >= 0 && !p->n) mv_seek(p->fd, at, MV_SEEK_SET, 0);
}

void gp_close(struct gpak *p)
{
	if (p->off) mv_free(p->off);
	if (p->fd >= 0) mv_close(p->fd);
	p->off = 0;
	p->fd = -1;
}
