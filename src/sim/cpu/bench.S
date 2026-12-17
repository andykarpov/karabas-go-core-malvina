| Ф0: TG68K micro-benchmarks. 68000 cycles per iteration (MC68000 UM tables) in the comments.
| Each test writes its number to RESULT (testbench prints the clock count since the last mark).
	.equ	MARK, 0xFFFF0000
	.equ	DONE, 0xFFFF0004
	.equ	N, 200

	.text
	.long	0x00010000		| initial SSP
	.long	start			| initial PC

start:
	lea	0x4000,%a0
	lea	0x8000,%a1
	move.l	#1,MARK			| t1: copy long, 68000: 20 + 10 = 30
	move.w	#N-1,%d0
1:	move.l	(%a0)+,(%a1)+
	dbra	%d0,1b
	move.l	#2,MARK			| t2: fill long, 68000: 12 + 10 = 22
	lea	0x8000,%a1
	move.w	#N-1,%d0
2:	move.l	%d1,(%a1)+
	dbra	%d0,2b
	move.l	#3,MARK			| t3: register ALU, 68000: 8+8+10+8+10 = 44
	move.w	#N-1,%d0
3:	add.l	%d1,%d2
	eor.l	%d2,%d3
	lsl.l	#1,%d3
	addq.l	#1,%d4
	dbra	%d0,3b
	move.l	#4,MARK			| t4: byte scan with compare + branch, 68000: 8+4+8(bne not taken)+4.. see PLAN: 8+4+8+10 = 30
	lea	0x4000,%a0
	move.w	#N-1,%d0
	moveq	#-1,%d2
4:	move.b	(%a0)+,%d1
	cmp.b	%d2,%d1
	beq.s	5f
	dbra	%d0,4b
5:	move.l	#5,MARK			| t5: 16x16 multiply, 68000 mulu ~38+2n (n=ones) ~ 70 + dbra 10
	move.w	#N-1,%d0
	move.w	#0x5555,%d1
6:	move.w	%d1,%d2
	mulu.w	%d1,%d2
	dbra	%d0,6b
	move.l	#6,MARK			| t6: subroutine call, 68000: bsr 18 + rts 16 + dbra 10 = 44
	move.w	#N-1,%d0
7:	bsr.w	8f
	dbra	%d0,7b
	move.l	#7,MARK			| t7 (О19): 4 x MAC int8 weight * int16 activation, 68000 ~4 x (8+4+~54+8) + 10
	lea	0x4000,%a0
	lea	0x8000,%a1
	move.w	#N-1,%d0
	moveq	#0,%d2
10:	.rept	4
	move.b	(%a0)+,%d1
	ext.w	%d1
	muls.w	(%a1)+,%d1
	add.l	%d1,%d2
	.endr
	dbra	%d0,10b
	move.l	#8,MARK			| t8 (О19): 4 x ternary weight as an index list: add activation[idx], 68000 ~4 x (8+14) + 10
	lea	0x4000,%a0
	lea	0x8000,%a1
	move.w	#N-1,%d0
11:	.rept	4
	move.w	(%a0)+,%d3
	add.w	0(%a1,%d3.w),%d2
	.endr
	dbra	%d0,11b
	move.l	#9,MARK			| t9 (О19): 4 x MAC from registers only (muls.w d,d + add.l)
	move.w	#N-1,%d0
12:	.rept	4
	move.w	%d4,%d1
	muls.w	%d5,%d1
	add.l	%d1,%d2
	.endr
	dbra	%d0,12b
	move.l	#0,DONE
9:	bra.s	9b
8:	rts
