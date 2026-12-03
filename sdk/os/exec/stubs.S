| Malvina OS exec (О1): the slots that are kernel calls. The arguments stay on the user stack where
| the C caller put them; the kernel reads them above the return address (kernel/kernel.h).
#include "../kernel/kcalls.h"
	.text
	.macro	KC name, num
	.global	\name
\name:	moveq	#\num,%d0
	trap	#0
	rts
	.endm
	KC	mv_yield, K_YIELD
	KC	mv_task_spawn, K_SPAWN
	KC	mv_task_exit, K_EXIT
	KC	__mv_reap, K_REAP
	KC	mv_task_kill, K_KILL
	KC	mv_task_info, K_INFO
	KC	mv_task_list, K_LIST
	KC	mv_task_priority, K_PRIORITY
	KC	mv_signal_alloc, K_SIGALLOC
	KC	mv_signal_free, K_SIGFREE
	KC	mv_signal, K_SIGNAL
	KC	mv_wait, K_WAIT
	KC	mv_signal_check, K_SIGCHECK
	KC	mv_alloc, K_ALLOC
	KC	mv_free, K_FREE
	KC	mv_realloc, K_REALLOC
	KC	mv_mem_give, K_MEMGIVE
	KC	mv_mem_info, K_MEMINFO
	KC	mv_os_info, K_OSINFO
	KC	__mv_kdebug, K_DEBUG

| every task starts here in user mode: a0 = entry, d1 = its argument
	.global	__mv_task_start
__mv_task_start:
	move.l	%d1,-(%sp)
	jsr	(%a0)
	move.l	%d0,(%sp)
	jsr	mv_task_exit
1:	bra.s	1b
	.section .note.GNU-stack,"",@progbits
