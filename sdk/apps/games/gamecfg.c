/* Б1.8: games.cfg shared by the games (gamecfg.h). */
#include <stdio.h>
#include <string.h>
#include "gamecfg.h"

int gc_merge(char *out, int size, const char *old, const char *prefix, const char *own)
{
	static const char head[] = "# the games' settings and records (Mines, Solitaire, Fifteen write their lines)\n";
	int n = 0, pl = (int)strlen(prefix);
	if (size <= 0) return 0;
	if (!old[0] && (int)sizeof head < size) { memcpy(out, head, sizeof head - 1); n = (int)sizeof head - 1; }
	for (const char *ln = old, *nl; *ln; ln = nl + 1) {
		if (!(nl = strchr(ln, '\n'))) nl = ln + strlen(ln);
		int len = (int)(nl - ln);
		if (len && strncmp(ln, prefix, (size_t)pl) && n + len + 1 < size) { memcpy(out + n, ln, (size_t)len); n += len; out[n++] = '\n'; }
		if (!*nl) break;
	}
	for (const char *ln = own, *nl; *ln; ln = nl + 1) {
		if (!(nl = strchr(ln, '\n'))) nl = ln + strlen(ln);
		int len = (int)(nl - ln);
		if (len && n + len + 1 < size) { memcpy(out + n, ln, (size_t)len); n += len; out[n++] = '\n'; }
		if (!*nl) break;
	}
	out[n] = 0;
	return n;
}

char *gc_line(char **p)
{
	char *s = *p, *e;
	if (!s || !*s) return 0;
	if ((e = strchr(s, '\n'))) { *e = 0; *p = e + 1; }
	else *p = s + strlen(s);
	return s;
}

int gc_time(char *out, int size, int32_t secs)
{
	if (secs < 0) secs = 0;
	if (secs > 5999) secs = 5999;
	return snprintf(out, (size_t)size, "%d:%02d", (int)(secs / 60), (int)(secs % 60));
}

int32_t gc_day(int64_t s)
{
	int64_t d = s / 86400;
	if (s % 86400 < 0) d--;
	d += 719468;                            /* days from 0000-03-01 (H. Hinnant's civil_from_days) */
	int64_t era = (d >= 0 ? d : d - 146096) / 146097;
	int64_t doe = d - era * 146097;
	int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	int64_t mp = (5 * doy + 2) / 153;
	int64_t day = doy - (153 * mp + 2) / 5 + 1, mon = mp < 10 ? mp + 3 : mp - 9;
	return (int32_t)((yoe + era * 400 + (mon <= 2)) * 10000 + mon * 100 + day);
}

#ifndef GC_HOST
#include "dos.h"
int gc_load(char *buf, int size)
{
	int32_t fd = mv_open(GC_FILE, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, buf, (uint32_t)size - 1);
	if (fd >= 0) mv_close(fd);
	if (n < 0) n = 0;
	buf[n] = 0;
	return n;
}
void gc_save(const char *prefix, const char *own)
{
	static char old[GC_SIZE], out[GC_SIZE];
	gc_load(old, sizeof old);
	int n = gc_merge(out, sizeof out, old, prefix, own);
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(GC_FILE, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, out, (uint32_t)n); mv_close(fd); }
}
#endif
