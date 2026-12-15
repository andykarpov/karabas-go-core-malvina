/* Malvina OS: mvscript's machine, the system for Lua's module (О11.3, msb.h; docs/LUA.md 6, 8, 9): sleep, the
 * terminal's keys and size, the clipboard, the system sounds, a fetch through the net library (built in: its task
 * may be absent, then an error). The state (the raw terminal) is the program's: msb (msb_mv.h). */
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "wm.h"
#include "snd.h"
#include "net.h"
#include "mvscript.h"
#include "msb.h"
#include "msb_mv.h"

int msb_sleep(msb *M, int32_t ms)
{
	(void)M;
	while (ms > 0) {                        /* a second at a time: us in 32 bits */
		int32_t k = ms < 1000 ? ms : 1000;
		if (mv_sleep_us((uint32_t)k * 1000u) == MV_EINTR) { mv_signal_check(MV_SIG_BREAK); return -1; }
		ms -= k;
	}
	return 0;
}
/* as BASIC's INKEY$ (apps/basic/sys_mv.c, О10.5): raw from the first call until a line is read */
int msb_inkey(msb *M, char *buf, int32_t size)
{
	if (!M->raw_on) {
		struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
		if (mv_tty_get(0, &t) < 0) return 0;
		struct mv_tty raw = t;
		raw.mode &= ~(uint32_t)(MV_TTY_ECHO | MV_TTY_CANON);
		if (mv_tty_set(0, &raw) < 0) return 0;
		M->cooked = t;
		M->raw_on = 1;
	}
	struct mv_pollfd p = { 0, MV_POLL_IN, 0 };
	if (mv_poll(&p, 1, 0) <= 0 || !(p.revents & MV_POLL_IN)) return 0;
	int32_t r = mv_read(0, buf, (uint32_t)size);
	return r > 0 ? r : 0;
}
void msb_cooked(msb *M)
{
	if (M->raw_on) { mv_tty_set(0, &M->cooked); M->raw_on = 0; }
}
void msb_termsize(int32_t *cols, int32_t *rows)
{
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	*cols = 80;
	*rows = 25;
	if (mv_tty_get(1, &t) == 0 && t.cols && t.rows) { *cols = t.cols; *rows = t.rows; }
}
#define CLIP_TYPE "text/plain;charset=utf-8"
int32_t msb_clip_get(char *buf, int32_t size) { return mv_clip_get(CLIP_TYPE, buf, (uint32_t)size); }
int msb_clip_put(const char *s, int32_t n) { return mv_clip_put(CLIP_TYPE, s, (uint32_t)n) < 0 ? MS_EARG : 0; }
void msb_sound(int kind) { mv_beep((uint32_t)kind); }

static const char *net_why(int32_t e)
{
	switch (e) {
	case MV_ENOSYS: return "no network in this system";
	case MV_ENODEV: return "no network module (https: the ZiFi32)";
	case MV_ENETDOWN: return "not joined to a network";
	case MV_EBUSY: return "another fetch is open";
	case MV_EHOSTUNREACH: return "no connection";
	case MV_ENOENT: return "the server answered: not found";
	case MV_EINVAL: return "a bad URL";
	case MV_ECONNRESET: return "the connection broke";
	case MV_ENOMEM: return "out of memory";
	}
	return "the fetch failed";
}
int msb_fetch(msb *M, const char *url, char **body, int32_t *len, const char **why)
{
	(void)M;
	*body = 0;
	*len = 0;
	struct mv_net_fetch f = { sizeof f, 0 };
	int32_t fd = mv_net_fetch(url, &f);
	if (fd == MV_EINTR) { mv_signal_check(MV_SIG_BREAK); return MS_EBREAK; }
	if (fd < 0) { *why = net_why(fd); return MS_EFILE; }
	int32_t n = 0, cap = f.length != MV_NET_FETCH_UNKNOWN && f.length < 0x7FFFFF00u ? (int32_t)f.length + 1 : 4096, r = 0;
	char *b = malloc((size_t)cap);
	while (b) {
		if (n + 1 >= cap) {
			char *g = realloc(b, (size_t)cap * 2);
			if (!g) { free(b); b = 0; break; }
			b = g;
			cap *= 2;
		}
		r = mv_read(fd, b + n, (uint32_t)(cap - 1 - n));
		if (r <= 0) break;
		n += r;
	}
	mv_close(fd);
	if (!b) { *why = net_why(MV_ENOMEM); return MS_ENOMEM; }
	if (r == MV_EINTR) { free(b); mv_signal_check(MV_SIG_BREAK); return MS_EBREAK; }
	if (r < 0) { free(b); *why = net_why(r); return MS_EFILE; }
	b[n] = 0;
	*body = b;
	*len = n;
	return 0;
}
