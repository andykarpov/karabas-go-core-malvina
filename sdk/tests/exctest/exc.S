| О0 exctest: run one test function in user or supervisor mode and catch the exception it makes.
| trial(fn, user): user 0 = supervisor, 1 = user mode (interrupts masked), 2 = user with interrupts; returns the vector number (47 = trap #15 = the function returned normally);
| the first 16 bytes of the exception frame go to exc_frame, the USP at the exception to exc_usp.
	.text
	.global	trial, exc_install, exc_frame, exc_usp, exc_vec, irq_count, irq_sr
trial:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a0		| fn
	move.l	52(%sp),%d0		| user
	move.l	%sp,resume_sp
	clr.w	exc_vec
	move.w	#0x2700,%sr
	tst.l	%d0
	beq.s	1f
	lea	ustack_top,%a1
	move.l	%a1,%usp
	cmp.l	#2,%d0
	beq.s	2f
	andi.w	#0xDFFF,%sr		| S off: on the user stack from here (interrupts still masked)
	bra.s	1f
2:	andi.w	#0xD8FF,%sr		| S off and interrupts on
1:	jsr	(%a0)
	trap	#15			| the function returned
resume:
	move.w	#0x2700,%sr
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	moveq	#0,%d0
	move.w	exc_vec,%d0
	rts

| one entry per vector: the number, then the common part
	.macro	H n
h_\n:	move.w	#\n,exc_vec
	bra	common
	.endm
	.irp	n, 2,3,4,5,6,7,8,9,10,11,32,33,47
	H	\n
	.endr
common:
	movem.l	%a0-%a1,-(%sp)
	lea	8(%sp),%a0		| the frame
	lea	exc_frame,%a1
	move.l	(%a0)+,(%a1)+
	move.l	(%a0)+,(%a1)+
	move.l	(%a0)+,(%a1)+
	move.l	(%a0)+,(%a1)+
	move.l	%usp,%a0
	move.l	%a0,exc_usp
	movem.l	(%sp)+,%a0-%a1
	move.l	resume_sp,%sp		| drop the frame: back into trial()
	bra	resume

| level 6 autovector (TIMER): count, keep the SR of the frame (was the CPU in user mode?), acknowledge
h_irq6:	addq.l	#1,irq_count
	move.w	(%sp),irq_sr
	move.w	#0x10,0xE00008		| SYS.IRQ_STAT: TIMER acknowledged
	rte

exc_install:
	.irp	n, 2,3,4,5,6,7,8,9,10,11,32,33,47
	move.l	#h_\n,(\n*4).w
	.endr
	move.l	#h_irq6,(30*4).w
	rts

	.bss
	.align	2
resume_sp:	.space	4
exc_frame:	.space	16
exc_usp:	.space	4
exc_vec:	.space	2
irq_sr:		.space	2
irq_count:	.space	4
	.space	4096
ustack_top:
	.section .note.GNU-stack,"",@progbits
