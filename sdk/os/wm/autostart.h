/* Malvina OS (О26, OS-API 94): the programs the system opens at its start. One code for the system (wm.c: the start, the
 * Dock's menu) and for «Настройки» (apps/settings): both change the file, so each change reads it again first.
 *
 * /disk/System/Settings/autostart.cfg (with SD2: on the card): lines "run = <path>", in the order they start; '#' a
 * remark. No file: nothing starts. A path as in the menus, /disk/Programs/...; a program whose file is gone stays listed. */
#ifndef OS_WM_AUTOSTART_H
#define OS_WM_AUTOSTART_H
#include <string.h>
#include <strings.h>
#include "dos.h"

#define AS_FILE "/disk/System/Settings/autostart.cfg"
#define AS_MAX 16
#define AS_PATH 48                      /* with its 0: as the Dock's pins and the menu's programs */
struct as_list { int32_t n; char path[AS_MAX][AS_PATH]; };

static int32_t as_find(const struct as_list *l, const char *path)   /* FAT: the letters' case does not matter */
{
	for (int32_t i = 0; i < l->n; i++) if (!strcasecmp(l->path[i], path)) return i;
	return -1;
}
static int32_t as_load(struct as_list *l)   /* 0 (no file: an empty list), MV_E*: the file is there but cannot be read */
{
	char t[AS_MAX * 64 + 256];
	l->n = 0;
	int32_t fd = mv_open(AS_FILE, MV_O_RDONLY, 0), n = 0, r = 0;
	if (fd == MV_ENOENT) return 0;
	if (fd < 0) return fd;
	while (n < (int32_t)sizeof t - 1 && (r = mv_read(fd, t + n, (uint32_t)((int32_t)sizeof t - 1 - n))) > 0) n += r;
	mv_close(fd);
	if (r < 0) return r;
	t[n] = 0;
	for (char *p = t, *nx; *p; p = nx) {
		char *e = p + strcspn(p, "\r\n");
		nx = *e ? e + 1 : e;
		*e = 0;
		p += strspn(p, " \t");
		if (strncmp(p, "run", 3)) continue;
		p += 3; p += strspn(p, " \t");
		if (*p++ != '=') continue;
		p += strspn(p, " \t");
		size_t k = strlen(p);
		while (k && (p[k - 1] == ' ' || p[k - 1] == '\t')) p[--k] = 0;
		if (p[0] == '/' && k < AS_PATH && l->n < AS_MAX && as_find(l, p) < 0) memcpy(l->path[l->n++], p, k + 1);
	}
	return 0;
}
static int32_t as_save(const struct as_list *l)
{
	static const char head[] = "# the programs opened at the start, in order (Settings, the Dock's menu)\n";
	mv_mkdir("/disk/System", 0755);
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(AS_FILE, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return fd;
	int32_t r = mv_write(fd, head, sizeof head - 1);
	for (int32_t i = 0; i < l->n && r >= 0; i++) {
		char b[AS_PATH + 8];
		uint32_t k = (uint32_t)strlen(l->path[i]);
		memcpy(b, "run = ", 6); memcpy(b + 6, l->path[i], k); b[6 + k] = '\n';
		r = mv_write(fd, b, k + 7);
	}
	int32_t c = mv_close(fd);
	return r < 0 ? r : c < 0 ? c : 0;
}
/* path in (at the end) or out of the list; MV_ENOSPC: the list is full */
static int32_t as_set(struct as_list *l, const char *path, int on)
{
	int32_t r = as_load(l);
	if (r) return r;
	int32_t i = as_find(l, path);
	if (on ? i >= 0 : i < 0) return 0;
	if (on) {
		if (l->n >= AS_MAX) return MV_ENOSPC;
		if (strlen(path) >= AS_PATH) return MV_EINVAL;
		strcpy(l->path[l->n++], path);
	} else {
		memmove(l->path[i], l->path[i + 1], (size_t)(l->n - i - 1) * AS_PATH);
		l->n--;
	}
	return as_save(l);
}
#endif
