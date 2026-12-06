/* Malvina OS, the library lua (spec correction 56): what Lua's files want of the OS beyond our libc
 * (os/lua/mvlua.h maps them here). No writable data: the library is shared, its state is the process's. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "exec.h"
#include "dos.h"

/* os.tmpname: /ram/lua_<process>_<time>, a name nobody has yet */
int __mv_lua_tmpnam(char *b)
{
	static const char hex[] = "0123456789abcdef";
	for (int k = 0; k < 16; k++) {
		uint32_t t = (uint32_t)mv_time_us() + (uint32_t)k * 7919u, p = (uint32_t)getpid();
		char *s = b;
		memcpy(s, "/ram/lua_", 9);
		s += 9;
		for (int i = 12; i >= 0; i -= 4) *s++ = hex[p >> i & 15];
		*s++ = '_';
		for (int i = 28; i >= 0; i -= 4) *s++ = hex[t >> i & 15];
		*s = 0;
		struct mv_stat st;
		memset(&st, 0, sizeof st);
		st.size = sizeof st;
		if (mv_stat(b, &st) < 0) return 0;
	}
	return 1;
}

char *__mv_lua_setlocale(int cat, const char *l)
{
	(void)cat;
	if (!l || !*l || !strcmp(l, "C") || !strcmp(l, "POSIX")) return (char *)"C";
	return NULL;
}
