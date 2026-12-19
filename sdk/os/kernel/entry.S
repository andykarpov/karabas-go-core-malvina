| Malvina OS kernel (О1): start, vectors, the ways into the kernel and back (kernel.h).
| From user mode (S = 0 in the frame) every entry saves the registers into k_pub.cur (struct k_ctx)
| and drops the frame, so the kernel stack is empty again; the way back (k_resume) asks k_schedule
| which task runs and builds its frame. From supervisor mode (the kernel itself, the idle stop) an
| interrupt is handled on the kernel stack and returns where it came from; an exception is a panic.
	.equ	CTX_A0, 32
	.equ	CTX_A1, 36
	.equ	CTX_USP, 60
	.equ	CTX_PC, 64
	.equ	CTX_SR, 68
	.equ	CTX_BANK, 70		| the task's VIDEO.VRAM_BANK (О4): the CPU window into video memory is per task
	.equ	VRAM_BANK, 0xE10008
	.equ	K_CUR, 0x408		| k_pub.cur (kernel.h: struct k_pub at 0x400)
#include "kcalls.h"

	.section .text.start, "ax"
	.global	_start
_start:
	move.w	#0x2700,%sr
	lea	k_sstack_top,%sp
	clr.w	0xE00004		| SYS.CTRL: overlay off, the vectors at 0 are SRAM
	lea	k_vectors,%a0
	suba.l	%a1,%a1
	move.w	#255,%d0
1:	move.l	(%a0)+,(%a1)+
	dbra	%d0,1b
	lea	__bss_start,%a1
	lea	__bss_end,%a2
2:	cmpa.l	%a2,%a1
	bcc.s	3f
	clr.l	(%a1)+
	bra.s	2b
3:	move.l	#k_sstack_top,(0).w
	jsr	k_main			| sets up the kernel and the first task, returns with SR = 2700
	bra	k_resume

| save the interrupted user task: frame (SR.w, PC.l) on the kernel stack, removed here
	.macro	SAVE
	move.l	%a0,-(%sp)
	move.l	K_CUR,%a0
	movem.l	%d0-%d7,(%a0)
	movem.l	%a1-%a6,CTX_A1(%a0)
	move.l	(%sp)+,CTX_A0(%a0)
	move.l	%usp,%a1
	move.l	%a1,CTX_USP(%a0)
	move.w	(%sp)+,CTX_SR(%a0)
	move.l	(%sp)+,CTX_PC(%a0)
	move.w	VRAM_BANK,CTX_BANK(%a0)
	.endm

| back to user mode: k_schedule picks k_pub.cur, its registers and a frame for rte
	.global	k_resume
k_resume:
	move.w	#0x2700,%sr
	lea	k_sstack_top,%sp
	jsr	k_schedule
	move.l	K_CUR,%a0
	btst	#5,CTX_SR(%a0)		| О5.8: a user task never runs in supervisor mode (the board's panics)
	bne	k_bad_ctx
	move.w	CTX_BANK(%a0),VRAM_BANK
	move.l	CTX_PC(%a0),-(%sp)
	move.w	CTX_SR(%a0),-(%sp)
	move.l	CTX_USP(%a0),%a1
	move.l	%a1,%usp
	movem.l	(%a0),%d0-%d7
	movem.l	CTX_A1(%a0),%a1-%a6
	move.l	CTX_A0(%a0),%a0
	rte

| TRAP #0: a kernel call, with interrupts on while it runs (the kernel is still not preempted:
| an interrupt now comes from supervisor mode and never switches tasks)
k_trap0:
	btst	#5,(%sp)
	bne.s	k_super_trap
	SAVE
	move.w	#0x2000,%sr
	jsr	k_call
	bra	k_resume
| TRAP #0 in supervisor mode: a driver's interrupt handler (or the kernel) may only signal a task
| (mv_signal: it never waits); anything else is a panic. The arguments: above the frame (6 bytes) and
| the return address of the exec stub (4).
k_super_trap:
	cmp.l	#K_SIGNAL,%d0
	bne.s	1f
	movem.l	%d1/%a0-%a1,-(%sp)
	pea	22(%sp)
	jsr	k_super_signal
	addq.l	#4,%sp
	movem.l	(%sp)+,%d1/%a0-%a1
	rte
1:	move.w	#32,k_vec
	bra	k_exc_common

| autovector interrupts
	.macro	IRQ n
k_irq\n:
	btst	#5,(%sp)
	bne.s	1f
	SAVE
	pea	\n
	jsr	k_irq
	addq.l	#4,%sp
	bra	k_resume
1:	cmp.l	#__bss_end,2(%sp)	| О5.8: supervisor mode in a program's memory (the heap): never
	bcc	k_irq_bad
	movem.l	%d0-%d1/%a0-%a1,-(%sp)
	pea	\n
	jsr	k_irq
	addq.l	#4,%sp
	movem.l	(%sp)+,%d0-%d1/%a0-%a1
	rte
	.endm
	IRQ 1
	IRQ 2
	IRQ 3
	IRQ 4
	IRQ 5
	IRQ 6
	IRQ 7

k_spurious:
	rte

| exceptions: one entry per vector so the number is known
	.macro	EXC n
k_exc\n:	move.w	#\n,k_vec
	bra	k_exc_common
	.endm
	.irp	n, 2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23
	EXC	\n
	.endr
	.irp	n, 33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48
	EXC	\n
	.endr
k_exc_common:
	btst	#5,(%sp)
	bne.s	1f
	SAVE
	move.w	#0x2700,%sr
	moveq	#0,%d0
	move.w	k_vec,%d0
	move.l	%d0,-(%sp)
	jsr	k_exception
	addq.l	#4,%sp
	bra	k_resume
1:	move.w	#0x2700,%sr
	move.l	%sp,%a1			| the frame
	move.l	%d0,-(%sp)		| d0 as it came (a trap: the call number)
	move.l	%a1,-(%sp)
	moveq	#0,%d0
	move.w	(%a1),%d0		| SR
	move.l	%d0,-(%sp)
	move.l	2(%a1),-(%sp)		| PC
	move.w	k_vec,%d0
	move.l	%d0,-(%sp)
	jsr	k_panic
2:	bra.s	2b

| О5.8 diagnostics: a task's saved SR says supervisor mode (100); an interrupt came from supervisor mode
| with its PC in the heap (101)
k_bad_ctx:
	clr.l	-(%sp)
	move.l	%sp,-(%sp)
	moveq	#0,%d0
	move.w	CTX_SR(%a0),%d0
	move.l	%d0,-(%sp)
	move.l	CTX_PC(%a0),-(%sp)
	pea	100
	jsr	k_panic
	bra.s	2b
k_irq_bad:
	move.w	#101,k_vec
	bra	k_exc_common

| the idle: no task is ready. Sleep until an interrupt (handled on the kernel stack), then masked
| again; k_schedule looks at the ready list once more.
	.global	k_idle
k_idle:
	stop	#0x2000
	move.w	#0x2700,%sr
	rts

| k_fill(p, value, words): fast fill (the stacks of new tasks)
	.global	k_fill
k_fill:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a0		| p
	move.l	52(%sp),%d0		| value
	move.l	56(%sp),%d1		| words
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
	lea	(%a0,%d1.l),%a6		| the end: movem fills downwards from it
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

	.section .rodata.vectors, "a"
	.align	2
k_vectors:
	.long	0, 0
	.long	k_exc2, k_exc3, k_exc4, k_exc5, k_exc6, k_exc7, k_exc8, k_exc9, k_exc10, k_exc11, k_exc12
	.long	k_exc13, k_exc14, k_exc15, k_exc16, k_exc17, k_exc18, k_exc19, k_exc20, k_exc21, k_exc22, k_exc23
	.long	k_spurious
	.long	k_irq1, k_irq2, k_irq3, k_irq4, k_irq5, k_irq6, k_irq7
	.long	k_trap0
	.long	k_exc33, k_exc34, k_exc35, k_exc36, k_exc37, k_exc38, k_exc39, k_exc40, k_exc41, k_exc42
	.long	k_exc43, k_exc44, k_exc45, k_exc46, k_exc47
	.rept	208
	.long	k_exc48			| 48..255: not used by the OS
	.endr

	.bss
	.align	2
	.global	k_vec
k_vec:	.space	2
	.align	4
k_sstack:	.space	4096
k_sstack_top:
	.section .note.GNU-stack,"",@progbits

| k_boot_go(from, to, size, entry, stack) (boot.c, interrupts masked): the copy goes over the kernel itself, its stack
| and this code, so it runs from 00F000 (free: nothing of the system there, below the boot mailbox) and has all in
| registers. By longs, up or down as the two overlap.
	.equ	BOOT_AT, 0xF000
	.section .text
	.global	k_boot_go
k_boot_go:
	addq.l	#4,%sp
	movem.l	(%sp)+,%d2-%d6		| from, to, size, entry, stack
	lea	k_boot_code(%pc),%a0
	lea	BOOT_AT,%a1
	moveq	#(k_boot_end - k_boot_code + 3) / 4 - 1,%d0
1:	move.l	(%a0)+,(%a1)+
	dbra	%d0,1b
	move.l	%d2,%a0
	move.l	%d3,%a1
	move.l	%d5,%a2
	addq.l	#3,%d4
	lsr.l	#2,%d4			| longs
	jmp	BOOT_AT
	.balign	4
k_boot_code:
	move.l	%d6,%sp
	cmp.l	%a0,%a1
	bcc.s	2f
1:	move.l	(%a0)+,(%a1)+
	subq.l	#1,%d4
	bne.s	1b
	jmp	(%a2)
2:	move.l	%d4,%d0
	lsl.l	#2,%d0
	add.l	%d0,%a0
	add.l	%d0,%a1
3:	move.l	-(%a0),-(%a1)
	subq.l	#1,%d4
	bne.s	3b
	jmp	(%a2)
k_boot_end:
