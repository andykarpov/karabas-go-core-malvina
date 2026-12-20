/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О2: TLS of the libc module. picolibc (local-exec TLS) asks __m68k_read_tp for the thread pointer;
 * here it is the running task's (struct k_task .tls, os/include/os/kabi.h), so the kernel switches
 * nothing. 0 = the task has no block yet: __mv_tls_new makes one (first libc call of a task). Only a0
 * changes, like picolibc's own __m68k_read_tp. */
#include "os/kabi.h"
	.text
	.global	__m68k_read_tp
	.type	__m68k_read_tp, @function
__m68k_read_tp:
	move.l	MV_KPUB_CUR.w,%a0
	move.l	MV_KTASK_TLS(%a0),%a0
	cmpa.w	#0,%a0
	beq.s	1f
	rts
1:	movem.l	%d0-%d1/%a1,-(%sp)
	jsr	__mv_tls_new
	movem.l	(%sp)+,%d0-%d1/%a1
	rts
	.size	__m68k_read_tp, . - __m68k_read_tp
	.section .note.GNU-stack,"",@progbits
