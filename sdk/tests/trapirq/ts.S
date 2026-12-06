| trapirq: TRAP #0 from user mode in a tight loop while TIMER (level 6) hits every phase of it
| (the period walks 5..36 us). Each frame is checked: a trap's frame must say user mode (S = 0) with
| its PC in the loop; an interrupt's frame from user mode: PC in the loop; from supervisor mode: PC in
| the trap handler (the only supervisor code that runs below level 6). The first bad frame is kept.
	.text
	.global	ts_run, ts_traps, ts_irqs, ts_bad, ts_bad_sr, ts_bad_pc, ts_bad_kind, ts_loops, ts_regbad, ts_super_irqs
	.equ	TIMER_STAT, 0xE00008
| ts_run(irqs): returns when that many interrupts came
ts_run:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),ts_limit
	move.l	%sp,main_sp
	move.w	#0x2700,%sr
	move.l	(30*4).w,old6
	move.l	(32*4).w,old32
	move.l	#irq6,(30*4).w
	move.l	#trap0,(32*4).w
	move.l	#5,period
	move.w	#0x3F,0xE00008
	move.w	#0x10,0xE0000A
	move.l	#5,0xE0000C
	move.l	#ustack+1024,%a0
	move.l	%a0,%usp
	move.l	#uloop,-(%sp)
	move.w	#0x0000,-(%sp)
	rte

| user mode: registers keep a pattern across the traps and the interrupts
uloop:	move.l	#0x11111111,%d2
	move.l	#0x22222222,%d3
	move.l	#0x33333333,%a2
	move.l	#0x44444444,%a3
1:	addq.l	#1,ts_loops
	moveq	#12,%d0
	trap	#0
	nop
	moveq	#12,%d0
	trap	#0
	cmp.l	#0x11111111,%d2
	bne.s	8f
	cmp.l	#0x22222222,%d3
	bne.s	8f
	cmp.l	#0x33333333,%a2
	bne.s	8f
	cmp.l	#0x44444444,%a3
	beq.s	1b
8:	addq.l	#1,ts_regbad
	bra.s	uloop
uend:

| TRAP #0 as the kernel's k_trap0 starts: look at the frame, then back
trap0:	btst	#5,(%sp)
	bne.s	1f
	cmp.l	#uloop,2(%sp)
	bcs.s	1f
	cmp.l	#uend,2(%sp)
	bcc.s	1f
	addq.l	#1,ts_traps
	move.w	#0x2000,%sr
	nop
	nop
	rte
1:	tst.l	ts_bad
	bne.s	2f
	move.w	(%sp),ts_bad_sr
	move.l	2(%sp),ts_bad_pc
	move.w	#1,ts_bad_kind
2:	addq.l	#1,ts_bad
	addq.l	#1,ts_traps
	rte
tend:

irq6:	move.w	#0x10,TIMER_STAT
	movem.l	%d0/%a0,-(%sp)
	move.l	10(%sp),%a0		| the frame's PC (above d0 / a0: 8 bytes, SR 2)
	btst	#5,8(%sp)
	bne.s	1f
	cmp.l	#uloop,%a0		| from user mode: in the loop
	bcs.s	bad
	cmp.l	#uend,%a0
	bcc.s	bad
	bra.s	ok
1:	addq.l	#1,ts_super_irqs
	cmp.l	#trap0,%a0		| from supervisor mode: in the trap handler
	bcs.s	bad
	cmp.l	#tend,%a0
	bcc.s	bad
ok:	addq.l	#1,ts_irqs
	move.l	period,%d0		| the next period: 5..36 us
	addq.l	#1,%d0
	cmp.l	#37,%d0
	bcs.s	2f
	moveq	#5,%d0
2:	move.l	%d0,period
	move.l	%d0,0xE0000C
	move.l	ts_irqs,%d0
	cmp.l	ts_limit,%d0
	bcc.s	done
	movem.l	(%sp)+,%d0/%a0
	rte
bad:	tst.l	ts_bad
	bne.s	3f
	move.w	8(%sp),ts_bad_sr
	move.l	%a0,ts_bad_pc
	move.w	#2,ts_bad_kind
3:	addq.l	#1,ts_bad
	bra.s	ok
done:	move.l	#0,0xE0000C
	move.w	#0,0xE0000A
	move.l	old6,(30*4).w
	move.l	old32,(32*4).w
	move.l	main_sp,%sp
	move.w	#0x2700,%sr
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	move.l	ts_irqs,%d0
	rts

	.bss
	.align	2
ts_traps:	.space	4
ts_irqs:	.space	4
ts_super_irqs:	.space	4
ts_bad:		.space	4
ts_bad_pc:	.space	4
ts_bad_sr:	.space	2
ts_bad_kind:	.space	2
ts_loops:	.space	4
ts_regbad:	.space	4
ts_limit:	.space	4
period:		.space	4
main_sp:	.space	4
old6:		.space	4
old32:		.space	4
ustack:		.space	1024
	.section .note.GNU-stack,"",@progbits
