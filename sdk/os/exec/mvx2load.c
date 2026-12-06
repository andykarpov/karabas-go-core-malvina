/* Malvina OS (О2): the MVX2 loader, see mvx2load.h and os/include/os/mvx2.h. Everything in the file
 * is checked before a byte is written: TG68K raises no address error, so a bad offset would quietly
 * write anywhere. */
#include "mvx2load.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

/* the slot's address, or 0 (no such slot / an empty one) */
static uint32_t slot_of(const struct mvx2_lib *l, uint32_t slot)
{
	if (!l || slot < 1 || slot > l->nslots) return 0;
	return be32(l->table + 4 * slot);
}

/* the header's counts fit the file: the offset of the requires, or 0 */
static uint32_t req_offset(const uint8_t *f, uint32_t len)
{
	if (len < 64 || be32(f) != 0x4D565832u || be16(f + 4) != 1 || be32(f + 8) != 64) return 0;
	uint32_t isz = be32(f + 12), nrel = be32(f + 28), nimp = be32(f + 32), nreq = be32(f + 36), room = len - 64;
	if ((isz & 3) || isz > room) return 0;
	room -= isz;
	if (nrel > room / 4) return 0;
	room -= 4 * nrel;
	if (nimp > room / 8) return 0;
	room -= 8 * nimp;
	if (nreq > room / 4) return 0;
	return 64 + isz + 4 * nrel + 8 * nimp;
}

int32_t mvx2_peek(const uint8_t *f, uint32_t len, uint32_t *stack_size, uint16_t *flags, uint8_t *lib_id)
{
	if (!req_offset(f, len)) return MVX2_EFORMAT;
	*stack_size = be32(f + 20);
	*flags = be16(f + 6);
	*lib_id = (be16(f + 6) & 1) ? f[46] : 0;
	return 0;
}

uint32_t mvx2_name(const uint8_t *f, uint32_t len, char *out, uint32_t size)
{
	uint32_t q = req_offset(f, len), n = 0;
	if (size) out[0] = 0;
	if (!q || !size) return 0;
	q += 4 * be32(f + 36);
	uint32_t nstr = be32(f + 40);
	if (nstr > len - q) return 0;
	while (n < nstr && f[q + n]) n++;
	if (n == nstr) return 0;                /* not terminated */
	if (n > size - 1) {
		n = size - 1;
		while (n && (f[q + n] & 0xC0) == 0x80) n--;   /* not half a character */
	}
	for (uint32_t i = 0; i < n; i++) out[i] = (char)f[q + i];
	out[n] = 0;
	return n;
}

int32_t mvx2_requires(const uint8_t *f, uint32_t len, int32_t (*need)(uint8_t id, uint16_t slots, void *ctx), void *ctx)
{
	uint32_t q = req_offset(f, len);
	if (!q) return MVX2_EFORMAT;
	for (uint32_t i = 0, n = be32(f + 36); i < n; i++) {
		int32_t r = need(f[q + 4 * i], be16(f + q + 4 * i + 2), ctx);
		if (r) return r;
	}
	return 0;
}

int32_t mvx2_load(const uint8_t *f, uint32_t len, const struct mvx2_env *env, struct mvx2_loaded *out)
{
	if (len < 64 || be32(f) != 0x4D565832u || be16(f + 4) != 1 || be32(f + 8) != 64) return MVX2_EFORMAT;
	uint16_t flags = be16(f + 6);
	uint32_t isz = be32(f + 12), bss = be32(f + 16), stack = be32(f + 20), entry = be32(f + 24);
	uint32_t nrel = be32(f + 28), nimp = be32(f + 32), nreq = be32(f + 36), nstr = be32(f + 40);
	uint8_t lib_id = f[46];
	uint32_t table = be32(f + 48);
	/* the parts must fit the file; each count is bounded first, so no sum overflows */
	uint32_t room = len - 64;
	if ((isz & 3) || isz > room) return MVX2_EFORMAT;
	room -= isz;
	if (nrel > room / 4) return MVX2_EFORMAT;
	room -= 4 * nrel;
	if (nimp > room / 8) return MVX2_EFORMAT;
	room -= 8 * nimp;
	if (nreq > room / 4) return MVX2_EFORMAT;
	room -= 4 * nreq;
	if (nstr > room || bss > 0x400000 || isz > 0x400000) return MVX2_EFORMAT;
	const uint8_t *img = f + 64, *rel = img + isz, *imp = rel + 4 * nrel, *req = imp + 8 * nimp, *str = req + 4 * nreq;
	/* the icon: even, after the strings, whole in the file */
	uint32_t icon = be32(f + 56), end = (uint32_t)(str - f) + nstr;
	if (icon && ((icon & 1) || icon < end || len < MVX2_ICON_BYTES || icon > len - MVX2_ICON_BYTES)) return MVX2_EFORMAT;
	if (isz < 4) return MVX2_EFORMAT;
	int lib = (flags & 1) != 0;
	if (lib ? (!lib_id || (entry && (entry & 1 || entry > isz - 2))) : (entry & 1 || entry > isz - 2)) return MVX2_EFORMAT;
	uint32_t nslots = 0;
	if (lib) {
		if ((table & 3) || table > isz - 4) return MVX2_EFORMAT;
		nslots = be32(img + table);
		if (nslots > 65535 || nslots > (isz - table - 4) / 4) return MVX2_EFORMAT;
	}
	/* relocations: even, ascending, inside the image */
	for (uint32_t i = 0, prev = 0; i < nrel; i++) {
		uint32_t r = be32(rel + 4 * i);
		if ((r & 1) || r > isz - 4 || (i && r <= prev)) return MVX2_EFORMAT;
		prev = r;
	}
	/* requires: loaded, with enough slots */
	for (uint32_t i = 0; i < nreq; i++) {
		const struct mvx2_lib *l = env->find(req[4 * i], env->ctx);
		if (!l || l->nslots < be16(req + 4 * i + 2)) return MVX2_ENOLIB;
	}
	/* imports: even site inside the image, a slot that holds something, of a required library */
	for (uint32_t i = 0; i < nimp; i++) {
		const uint8_t *e = imp + 8 * i;
		uint32_t site = be32(e);
		if ((site & 1) || site > isz - 4) return MVX2_EFORMAT;
		uint8_t lid = e[4];
		int listed = 0;
		for (uint32_t k = 0; k < nreq; k++) if (req[4 * k] == lid) listed = 1;
		if (!listed) return MVX2_EFORMAT;
		if (!slot_of(env->find(lid, env->ctx), be16(e + 6))) return MVX2_ENOLIB;
	}
	/* all checked: load */
	uint8_t *m = env->alloc(isz + bss, env->ctx);
	if (!m) return MVX2_ENOMEM;
	uint32_t base = env->addr(m, env->ctx);
	if (base & 1) { env->free(m, env->ctx); return MVX2_ENOMEM; }
	for (uint32_t i = 0; i < isz; i++) m[i] = img[i];
	for (uint32_t i = 0; i < bss; i++) m[isz + i] = 0;
	for (uint32_t i = 0; i < nrel; i++) {
		uint8_t *w = m + be32(rel + 4 * i);
		put32(w, be32(w) + base);
	}
	for (uint32_t i = 0; i < nimp; i++) {
		const uint8_t *e = imp + 8 * i;
		uint8_t *w = m + be32(e);
		put32(w, slot_of(env->find(e[4], env->ctx), be16(e + 6)) + be32(w));
	}
	out->mem = m;
	out->size = isz + bss;
	out->image_size = isz;
	out->entry = lib && !entry ? 0 : base + entry;
	out->flags = flags;
	out->lib_id = lib ? lib_id : 0;
	out->stack_size = stack;
	out->table = lib ? base + table : 0;
	out->nslots = nslots;
	uint32_t n = 0;
	while (n < nstr && n < sizeof out->name - 1 && str[n]) { out->name[n] = (char)str[n]; n++; }
	out->name[n] = 0;
	out->icon = icon ? f + icon : 0;
	return 0;
}
