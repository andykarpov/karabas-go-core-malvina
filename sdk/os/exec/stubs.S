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
	KC	mv_proc_exit, K_PEXIT
	KC	__mv_reap, K_REAP
	KC	__mv_detach, K_DETACH
	KC	mv_task_kill, K_KILL
	KC	mv_task_info, K_INFO
	KC	mv_task_list, K_LIST
	KC	mv_proc_cpu, K_PROCCPU
	KC	mv_task_priority, K_PRIORITY
	KC	mv_signal_alloc, K_SIGALLOC
	KC	mv_signal_free, K_SIGFREE
	KC	mv_signal, K_SIGNAL
	KC	mv_wait, K_WAIT
	KC	mv_signal_check, K_SIGCHECK
	KC	__mv_k_alloc, K_ALLOC
	KC	mv_free, K_FREE
	KC	mv_realloc, K_REALLOC
	KC	mv_mem_give, K_MEMGIVE
	KC	mv_mem_info, K_MEMINFO
	KC	mv_os_info, K_OSINFO
	KC	__mv_kdebug_try, K_DEBUG
	KC	mv_port_create, K_PORT_CREATE
	KC	mv_port_delete, K_PORT_DELETE
	KC	mv_port_find, K_PORT_FIND
	KC	mv_port_signal, K_PORT_SIGNAL
	KC	mv_msg_put, K_MSG_PUT
	KC	mv_msg_get, K_MSG_GET
	KC	mv_msg_reply, K_MSG_REPLY
	KC	mv_sem_create, K_SEM_CREATE
	KC	mv_sem_delete, K_SEM_DELETE
	KC	mv_sem_obtain, K_SEM_OBTAIN
	KC	mv_sem_try, K_SEM_TRY
	KC	mv_sem_release, K_SEM_RELEASE
	KC	mv_vram_alloc, K_VALLOC
	KC	mv_vram_free, K_VFREE
	KC	mv_timer_start, K_TIMER_START
	KC	mv_timer_stop, K_TIMER_STOP
	KC	mv_clock, K_CLOCK
	KC	mv_clock_set, K_CLOCKSET
	KC	__mv_bootpic_take, K_BOOTPIC   | О8, wm only: not a slot
	KC	__mv_k_boot, K_BOOT     | correction 91, dos's mv_boot only: not a slot
	KC	__mv_k_down, K_SHUTDOWN     | correction 96, dos's mv_shutdown only: not a slot

| __mv_fill(p, value, words): fast fill in user mode (MV_MEM_CLEAR: not inside the kernel, which is
| not preempted - clearing a megabyte there would hold every task for tens of milliseconds)
	.global	__mv_fill
__mv_fill:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a0
	move.l	52(%sp),%d0
	move.l	56(%sp),%d1
	move.l	%d0,%d2
	move.l	%d0,%d3
	move.l	%d0,%d4
	move.l	%d0,%d5
	move.l	%d0,%d6
	move.l	%d0,%d7
	move.l	%d0,%a1
	move.l	%d0,%a2
	move.l	%d0,%a3
	move.l	%d0,%a4
	move.l	%d0,%a5
	lsl.l	#2,%d1
	lea	(%a0,%d1.l),%a6
1:	cmp.l	#48,%d1
	bcs.s	2f
	movem.l	%d0/%d2-%d7/%a1-%a5,-(%a6)
	sub.l	#48,%d1
	bra.s	1b
2:	tst.l	%d1
	beq.s	3f
	move.l	%d0,-(%a6)
	subq.l	#4,%d1
	bra.s	2b
3:	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts

| every task starts here in user mode: a0 = entry, d1 = its argument
	.global	__mv_task_start
__mv_task_start:
	move.l	%d1,-(%sp)
	jsr	(%a0)
	move.l	%d0,(%sp)
	jsr	mv_task_exit
1:	bra.s	1b
	.section .note.GNU-stack,"",@progbits
