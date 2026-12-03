| 32-bit multiply / divide helpers for the plain 68000. The libgcc of Ubuntu's m68k-linux-gnu
| is built for 68020+ (bsr.l, divu.l): never link -lgcc. ABI: d0-d1 / a0-a1 scratch.
	.text
	.global	__mulsi3, __udivsi3, __umodsi3, __divsi3, __modsi3

__mulsi3:				| (a, b) -> a * b mod 2^32
	move.w	4(%sp),%d0		| ah
	mulu.w	10(%sp),%d0		| ah * bl
	move.w	6(%sp),%d1		| al
	mulu.w	8(%sp),%d1		| al * bh
	add.w	%d1,%d0
	swap	%d0
	clr.w	%d0
	move.w	6(%sp),%d1
	mulu.w	10(%sp),%d1		| al * bl
	add.l	%d1,%d0
	rts

| d0 = n, d1 = d (d != 0) -> d0 = n / d, d1 = n % d; uses d2 (saved by the callers), a0, a1
udivmod:
	cmp.l	#0xFFFF,%d1
	bhi.s	2f
	move.l	%d0,%d2			| 16-bit divisor: two divu
	clr.w	%d2
	swap	%d2			| 0 : n_hi
	divu.w	%d1,%d2			| r1 : q_hi
	move.l	%d2,%a0
	move.w	%d0,%d2			| r1 : n_lo
	divu.w	%d1,%d2			| r : q_lo
	move.l	%a0,%d0
	swap	%d0
	move.w	%d2,%d0			| q_hi : q_lo
	clr.w	%d2
	swap	%d2
	move.l	%d2,%d1
	rts
2:	move.l	%d1,%a1			| restoring division, one bit per step
	moveq	#0,%d2
	moveq	#31,%d1
3:	add.l	%d0,%d0
	addx.l	%d2,%d2
	cmp.l	%a1,%d2
	bcs.s	4f
	sub.l	%a1,%d2
	addq.l	#1,%d0
4:	dbra	%d1,3b
	move.l	%d2,%d1
	rts

__udivsi3:
	move.l	%d2,-(%sp)
	move.l	8(%sp),%d0
	move.l	12(%sp),%d1
	bsr.w	udivmod
	move.l	(%sp)+,%d2
	rts

__umodsi3:
	move.l	%d2,-(%sp)
	move.l	8(%sp),%d0
	move.l	12(%sp),%d1
	bsr.w	udivmod
	move.l	%d1,%d0
	move.l	(%sp)+,%d2
	rts

| signed: |n| / |d|; quotient negative when the signs differ, remainder takes the sign of n
__divsi3:
	movem.l	%d2-%d3,-(%sp)
	move.l	12(%sp),%d0
	move.l	16(%sp),%d1
	move.l	%d0,%d3
	eor.l	%d1,%d3			| bit 31 = sign of the quotient
	tst.l	%d0
	bpl.s	1f
	neg.l	%d0
1:	tst.l	%d1
	bpl.s	2f
	neg.l	%d1
2:	bsr.w	udivmod
	tst.l	%d3
	bpl.s	3f
	neg.l	%d0
3:	movem.l	(%sp)+,%d2-%d3
	rts

__modsi3:
	movem.l	%d2-%d3,-(%sp)
	move.l	12(%sp),%d0
	move.l	16(%sp),%d1
	move.l	%d0,%d3			| sign of the remainder = sign of n
	bpl.s	1f
	neg.l	%d0
1:	tst.l	%d1
	bpl.s	2f
	neg.l	%d1
2:	bsr.w	udivmod
	move.l	%d1,%d0
	tst.l	%d3
	bpl.s	3f
	neg.l	%d0
3:	movem.l	(%sp)+,%d2-%d3
	rts

	.section .note.GNU-stack,"",@progbits
