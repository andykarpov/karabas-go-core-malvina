| О0 swtest: the core of the kernel - two user-mode tasks switched by the TIMER interrupt (level 6).
| Each task keeps a pattern in d0-d6 / a0-a5 and checks it in a loop; a6 points to its record
| (counter, errors). sw_run(switches) runs them, then comes back to the caller (supervisor).
	.text
	.global	sw_run, task_rec, sw_count, sw_user_sr_bad

	.equ	REC_CNT, 0
	.equ	REC_ERR, 4
	.equ	CTX_REGS, 0		| d0-d7 / a0-a6: 60 bytes
	.equ	CTX_USP, 60
	.equ	CTX_PC, 64
	.equ	CTX_SR, 68		| word
	.equ	CTX_SIZE, 72

| a task: its pattern, then the loop
	.macro	TASK n, base
task\n:	move.l	#\base+0,%d0
	move.l	#\base+1,%d1
	move.l	#\base+2,%d2
	move.l	#\base+3,%d3
	move.l	#\base+4,%d4
	move.l	#\base+5,%d5
	move.l	#\base+6,%d6
	move.l	#\base+8,%a0
	move.l	#\base+9,%a1
	move.l	#\base+10,%a2
	move.l	#\base+11,%a3
	move.l	#\base+12,%a4
	move.l	#\base+13,%a5
	lea	task_rec+8*\n,%a6
1:	addq.l	#1,REC_CNT(%a6)
	move.w	%sr,%d7			| user mode: S must be 0 (68000 lets user read SR)
	btst	#13,%d7
	beq.s	2f
	addq.l	#1,sw_user_sr_bad
2:	cmp.l	#\base+0,%d0
	bne.s	9f
	cmp.l	#\base+1,%d1
	bne.s	9f
	cmp.l	#\base+2,%d2
	bne.s	9f
	cmp.l	#\base+3,%d3
	bne.s	9f
	cmp.l	#\base+4,%d4
	bne.s	9f
	cmp.l	#\base+5,%d5
	bne.s	9f
	cmp.l	#\base+6,%d6
	bne.s	9f
	cmp.l	#\base+8,%a0
	bne.s	9f
	cmp.l	#\base+9,%a1
	bne.s	9f
	cmp.l	#\base+10,%a2
	bne.s	9f
	cmp.l	#\base+11,%a3
	bne.s	9f
	cmp.l	#\base+12,%a4
	bne.s	9f
	cmp.l	#\base+13,%a5
	bne.s	9f
	move.l	%sp,%d7			| the user stack is the task's own
	cmp.l	#ustack\n+1024,%d7
	beq.w	1b
9:	addq.l	#1,REC_ERR(%a6)
	bra.w	1b
	.endm

	TASK	0, 0x10000000
	TASK	1, 0x20000000

| sw_run(switches): returns the number of switches done
sw_run:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),sw_limit
	move.l	%sp,main_sp
	clr.l	sw_count
	move.w	#0x2700,%sr
	move.l	(30*4).w,old_vec
	move.l	#irq6,(30*4).w
	| the two contexts: PC = the task, SR = user with interrupts on, USP = its stack
	lea	ctx0,%a0
	move.l	#task0,CTX_PC(%a0)
	move.w	#0x0000,CTX_SR(%a0)
	move.l	#ustack0+1024,CTX_USP(%a0)
	lea	ctx1,%a0
	move.l	#task1,CTX_PC(%a0)
	move.w	#0x0000,CTX_SR(%a0)
	move.l	#ustack1+1024,CTX_USP(%a0)
	move.l	#ctx0,cur
	| the timer: period 100 us, only TIMER allowed
	move.w	#0x3F,0xE00008
	move.w	#0x10,0xE0000A
	move.l	#100,0xE0000C
	| into task 0: a frame as if it had been interrupted at its start
	move.l	#ustack0+1024,%a0
	move.l	%a0,%usp
	move.l	#task0,-(%sp)
	move.w	#0x0000,-(%sp)
	rte

| level 6: save the interrupted task, take the other one
irq6:	movem.l	%d0-%d7/%a0-%a6,-(%sp)	| 60 bytes, then SR (2) and PC (4) of the frame
	move.w	#0x10,0xE00008		| TIMER acknowledged
	move.l	cur,%a0
	lea	(%sp),%a1
	moveq	#14,%d0
1:	move.l	(%a1)+,(%a0)+		| d0-d7 / a0-a6
	dbra	%d0,1b
	move.l	%usp,%a1
	move.l	%a1,(%a0)+		| USP
	move.l	62(%sp),(%a0)+		| PC
	move.w	60(%sp),(%a0)		| SR
	btst	#5,60(%sp)		| interrupted in supervisor mode: the S bit of the frame
	beq.s	2f
	addq.l	#1,sw_frame_s
2:	addq.l	#1,sw_count
	move.l	sw_count,%d0
	cmp.l	sw_limit,%d0
	bcc.s	done
	move.l	cur,%a0
	cmp.l	#ctx0,%a0
	bne.s	3f
	lea	ctx1,%a0
	bra.s	4f
3:	lea	ctx0,%a0
4:	move.l	%a0,cur
	lea	(%sp),%a1
	moveq	#14,%d0
5:	move.l	(%a0)+,(%a1)+
	dbra	%d0,5b
	move.l	(%a0)+,%a1
	move.l	%a1,%usp
	move.l	(%a0)+,62(%sp)
	move.w	(%a0),60(%sp)
	movem.l	(%sp)+,%d0-%d7/%a0-%a6
	rte
done:	move.l	#0,0xE0000C		| timer off
	move.w	#0,0xE0000A
	move.l	old_vec,(30*4).w
	move.l	main_sp,%sp
	move.w	#0x2700,%sr
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	move.l	sw_count,%d0
	rts

| stop_run(n): supervisor idle as the kernel will do it - stop #$2000 until the TIMER interrupt,
| n times; returns the number of wake-ups (each wake-up must come from the interrupt: the handler
| counts, the loop checks the count moved)
	.global	stop_run, stop_irqs, stop_bad
stop_run:
	move.l	4(%sp),%d1
	move.w	#0x2700,%sr
	move.l	(30*4).w,old_vec
	move.l	#irq6s,(30*4).w
	clr.l	stop_irqs
	clr.l	stop_bad
	move.w	#0x3F,0xE00008
	move.w	#0x10,0xE0000A
	move.l	#200,0xE0000C
	moveq	#0,%d0
1:	move.l	stop_irqs,%d2
	stop	#0x2000			| supervisor, all levels on: sleeps until an interrupt
	cmp.l	stop_irqs,%d2
	bne.s	2f
	addq.l	#1,stop_bad		| woke up without the handler running
2:	addq.l	#1,%d0
	cmp.l	%d1,%d0
	bne.s	1b
	move.w	#0x2700,%sr
	move.l	#0,0xE0000C
	move.w	#0,0xE0000A
	move.l	old_vec,(30*4).w
	rts
irq6s:	move.w	#0x10,0xE00008
	addq.l	#1,stop_irqs
	rte

	.bss
	.align	2
stop_irqs:	.space	4
stop_bad:	.space	4
task_rec:	.space	16		| per task: counter, errors
sw_count:	.space	4
sw_limit:	.space	4
sw_user_sr_bad:	.space	4
	.global	sw_frame_s
sw_frame_s:	.space	4
main_sp:	.space	4
old_vec:	.space	4
cur:		.space	4
ctx0:		.space	CTX_SIZE
ctx1:		.space	CTX_SIZE
ustack0:	.space	1024
ustack1:	.space	1024
	.section .note.GNU-stack,"",@progbits
