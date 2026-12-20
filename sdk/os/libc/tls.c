/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О2: the TLS block of a task, made at its first libc call (tp.S): mv_alloc (owned by the task,
 * so it goes when the task ends), filled from the module's template by picolibc's _init_tls. */
#include <stdint.h>
#include "os/kabi.h"

#include "exec.h"
void _init_tls(void *tls);
extern char __tls_size[];
#define TP_OFFSET 0x7000                           /* as picolibc's _set_tls (m68k) */

void *__mv_tls_new(void)
{
	uint8_t *b = mv_alloc((uint32_t)__tls_size ? (uint32_t)__tls_size : 4, 0);
	if (!b) mv_task_exit(-2);                  /* MV_ENOMEM: libc cannot run without its state */
	_init_tls(b);
	void *tp = b + TP_OFFSET;
	*(void **)(*(uint8_t **)MV_KPUB_CUR + MV_KTASK_TLS) = tp;
	return tp;
}
