/* Malvina OS: the part of lua.mvx beside Lua's lua.c (unchanged). lua.c sets a handler of SIGINT around a chunk;
 * libc has no signals (correction 29), so this keeps it and never calls it: Ctrl+C at the prompt gives a new
 * line (__mv_lua_readline), a running chunk is not stopped: under the shell (О5.5) a second Ctrl+C kills lua. */
#include <signal.h>
#include <stdio.h>
#include "exec.h"

_sig_func_ptr signal(int sig, _sig_func_ptr h)
{
	(void)sig;
	(void)h;
	return SIG_DFL;
}

int __mv_lua_readline(char *b, int n, const char *prompt)
{
	for (;;) {
		fputs(prompt, stdout);
		fflush(stdout);
		if (fgets(b, n, stdin)) return 1;
		if (feof(stdin)) return 0;
		clearerr(stdin);                /* Ctrl+C: the read ended with EINTR */
		mv_wait(MV_SIG_BREAK, 0);       /* the terminal has echoed ^C and a new line */
	}
}
