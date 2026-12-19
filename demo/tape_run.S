| The tape's line: void tape_run(tape_t *t, int lines), lines >= 1. For each line: wait for it, the border's colour,
| one or two samples (792 / 625 a line = 48 kHz), the keys on line 600, then a step of the picture: 4 of its
| pixels (doubled: 8) on one row of the screen. All of it in registers: ~300 of the line's 660 clocks.
	.text
	.global	tape_run
tape_run:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	movea.l	48(%sp),%a4
	movem.l	(%a4),%d4-%d7/%a2-%a3	| paper, paper ^ ink, border, sample, where, the bits
	move.w	24(%a4),%d3		| steps left
	move.w	26(%a4),%d2		| the samples' remainder
	move.w	28(%a4),%d1		| LINE as last seen
	lea	0xE10002,%a5
	lea	0xE03000,%a6
1:	cmp.w	(%a5),%d1		| still that line: the step before was in time
	beq.s	2f
	addq.l	#1,30(%a4)
2:	move.w	(%a5),%d0
	cmp.w	%d1,%d0
	beq.s	2b
	move.l	%d6,0xE10404		| palette[1]
	move.w	%d0,%d1
	move.l	%d7,(%a6)
	addi.w	#792-625,%d2
	cmpi.w	#625,%d2
	blt.s	3f
	subi.w	#625,%d2
	move.l	%d7,(%a6)
3:	cmpi.w	#0x8258,%d0		| line 600
	bne.s	4f
	move.w	%d1,-(%sp)
	jsr	keys
	move.w	(%sp)+,%d1
4:	tst.w	%d3
	beq.s	7f
	moveq	#0,%d0
	move.b	(%a3),%d0
	lea	tape_mask,%a0
	btst	#0,%d3
	bne.s	5f
	andi.w	#0xF0,%d0		| the left 4
	lsr.w	#1,%d0
	adda.w	%d0,%a0
	move.l	(%a0)+,%d0
	and.l	%d5,%d0
	eor.l	%d4,%d0
	move.l	%d0,(%a2)+
	move.l	(%a0),%d0
	and.l	%d5,%d0
	eor.l	%d4,%d0
	move.l	%d0,(%a2)+
	bra.s	6f
5:	andi.w	#15,%d0			| the right 4, then the next row
	lsl.w	#3,%d0
	adda.w	%d0,%a0
	move.l	(%a0)+,%d0
	and.l	%d5,%d0
	eor.l	%d4,%d0
	move.l	%d0,(%a2)+
	move.l	(%a0),%d0
	and.l	%d5,%d0
	eor.l	%d4,%d0
	move.l	%d0,(%a2)
	lea	500(%a2),%a2
	btst	#1,%d3			| every row of the picture twice
	bne.s	6f
	lea	256(%a3),%a3
6:	subq.w	#1,%d3
7:	subq.w	#1,54(%sp)
	bne.w	1b
	movem.l	%a2-%a3,16(%a4)
	move.w	%d3,24(%a4)
	move.w	%d2,26(%a4)
	move.w	%d1,28(%a4)
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
