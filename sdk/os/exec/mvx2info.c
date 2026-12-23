/* Malvina OS (OS-API 61): mvx2_info - a program's name and icon from its MVX2 file (os/include/os/mvx2info.h). */
#include <string.h>
#include "os/types.h"
#include "os/mvx2.h"
#include "os/mvx2info.h"
#include "dos.h"
#include "locale.h"

static int32_t at(int32_t fd, uint32_t off, void *p, uint32_t n)
{
	mv_err_t e = mv_seek(fd, off, 0, 0);
	if (e) return e;
	int32_t r = mv_read(fd, p, n);
	return r < 0 ? r : (uint32_t)r == n ? 0 : MV_ENOEXEC;
}

/* the program's name in the language (О6.3): text 0 of its catalog, named as its file in lowercase without .mvx
 * ("/disk/Programs/Files.mvx": "files"); none: as it is */
int32_t mvx2_local_name(const char *path, char *name, uint32_t size)
{
	if (!path || !name || !size) return 0;
	const char *b = path;
	for (const char *p = path; *p; p++) if (*p == '/') b = p + 1;
	char cn[32];
	uint32_t n = 0;
	for (; b[n] && n < sizeof cn - 1; n++) cn[n] = b[n] >= 'A' && b[n] <= 'Z' ? (char)(b[n] + 32) : b[n];
	cn[n] = 0;
	if (n < 5 || b[n] || strcmp(cn + n - 4, ".mvx")) return 0;
	cn[n - 4] = 0;
	mv_catalog_t *c = mv_cat_open(cn);
	const char *t = mv_str(c, 0, 0);
	int32_t got = t && t[0];
	if (got) {
		size_t l = strlen(t);
		if (l > size - 1) { l = size - 1; while (l && ((uint8_t)t[l] & 0xC0) == 0x80) l--; }
		memcpy(name, t, l);
		name[l] = 0;
	}
	mv_cat_close(c);
	return got;
}

int32_t mvx2_info(const char *path, char *name, uint32_t size, uint16_t *icon16, uint16_t *icon48)
{
	if (name && size) name[0] = 0;
	if (icon16) memset(icon16, 0, 256 * 2);
	if (icon48) memset(icon48, 0, 2304 * 2);
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) return fd;
	struct mvx2_header h;
	int32_t e = at(fd, 0, &h, sizeof h);
	if (!e && (h.magic != MVX2_MAGIC || h.header_size < sizeof h || (h.flags & MVX2_F_LIBRARY))) e = MV_ENOEXEC;
	if (!e && name && size) {               /* the strings: the name first */
		uint32_t off = h.header_size + h.image_size + 4 * h.reloc_count + 8 * h.import_count + 4 * h.require_count;
		char s[64];
		uint32_t n = h.strings_size < sizeof s - 1 ? h.strings_size : sizeof s - 1;
		if (n && at(fd, off, s, n) == 0) {
			s[n] = 0;
			size_t l = strlen(s);
			if (l > size - 1) { l = size - 1; while (l && ((uint8_t)s[l] & 0xC0) == 0x80) l--; }
			memcpy(name, s, l);
			name[l] = 0;
		}
	}
	if (!e && h.icon && (icon16 || icon48)) {
		static uint16_t big[48 * 48];       /* static: the callers' stacks are small (wm's, a program's) */
		uint16_t *b = icon48 ? icon48 : big;
		if (at(fd, h.icon, b, 48 * 48 * 2) != 0) memset(b, 0, 48 * 48 * 2);
		else if (icon16)
			for (int y = 0; y < 16; y++)
				for (int x = 0; x < 16; x++) {
					uint32_t sa = 0, sr = 0, sg = 0, sb = 0;
					for (int j = 0; j < 3; j++)
						for (int i = 0; i < 3; i++) {
							uint16_t p = b[(3 * y + j) * 48 + 3 * x + i];
							uint32_t a = p >> 12;
							sa += a; sr += a * (p >> 8 & 15); sg += a * (p >> 4 & 15); sb += a * (p & 15);
						}
					icon16[y * 16 + x] = !sa ? 0 : (uint16_t)((sa + 4) / 9 << 12 | (sr + sa / 2) / sa << 8 | (sg + sa / 2) / sa << 4 | (sb + sa / 2) / sa);
				}
	}
	mv_close(fd);
	if (e) return e;
	if (name && size && !name[0]) {         /* no name in the header: the file's */
		const char *b = path;
		for (const char *p = path; *p; p++) if (*p == '/') b = p + 1;
		size_t l = strlen(b);
		if (l > 4 && !strcmp(b + l - 4, ".mvx")) l -= 4;
		else if (l > 4 && !strcmp(b + l - 4, ".MVX")) l -= 4;
		if (l > size - 1) { l = size - 1; while (l && ((uint8_t)b[l] & 0xC0) == 0x80) l--; }
		memcpy(name, b, l);
		name[l] = 0;
	}
	if (name && size) mvx2_local_name(path, name, size);
	return (int32_t)((uint32_t)h.group << 16 | h.flags);
}

int32_t mvx2_opens(const char *path, char *buf, uint32_t size)
{
	if (!buf || !size) return MV_EINVAL;
	buf[0] = 0;
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) return fd;
	struct mvx2_header h;
	static char s[320];                     /* name + version + opens (each up to 255): their first 320 bytes */
	int32_t e = at(fd, 0, &h, sizeof h), r = 0;
	if (!e && (h.magic != MVX2_MAGIC || h.header_size < sizeof h || (h.flags & MVX2_F_LIBRARY))) e = MV_ENOEXEC;
	if (!e) {
		uint32_t off = h.header_size + h.image_size + 4 * h.reloc_count + 8 * h.import_count + 4 * h.require_count;
		uint32_t n = h.strings_size < sizeof s - 1 ? h.strings_size : sizeof s - 1;
		if (n && at(fd, off, s, n) == 0) {
			s[n] = 0;
			uint32_t k = 0;
			for (int z = 0; z < 2 && k < n; z++) k += (uint32_t)strlen(s + k) + 1;   /* past the name, the version */
			if (k < n) {
				size_t l = strlen(s + k);
				if (l > size - 1) l = size - 1;
				memcpy(buf, s + k, l);
				buf[l] = 0;
				r = (int32_t)l;
			}
		}
	}
	mv_close(fd);
	return e ? e : r;
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
const char *mvx2_verb(const char *opens, const char *ext)
{
	if (!opens || !ext || !*ext) return 0;
	size_t el = strlen(ext);
	const char *p = opens;
	while (*p) {
		const char *c = strchr(p, ':');
		if (!c) return 0;
		const char *v = c + 1, *ve = v;
		while (*ve && *ve != ' ') ve++;
		int hit = 0;
		for (const char *q = p; q < c && !hit;) {    /* the extensions of this group */
			while (q < c && *q == ' ') q++;
			const char *qe = q;
			while (qe < c && *qe != ' ') qe++;
			if ((size_t)(qe - q) == el) {
				size_t i = 0;
				while (i < el && lower((uint8_t)q[i]) == lower((uint8_t)ext[i])) i++;
				hit = i == el;
			}
			q = qe;
		}
		if (hit) return ve - v == 4 && !strncmp(v, "open", 4) ? "open" : ve - v == 4 && !strncmp(v, "show", 4) ? "show" : ve - v == 3 && !strncmp(v, "run", 3) ? "run" : 0;
		p = ve;
		while (*p == ' ') p++;
	}
	return 0;
}
