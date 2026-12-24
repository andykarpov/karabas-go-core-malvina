/* Part 3: a column of dots (struct work, struct size: part3.c). Every dot becomes two entries of the lists: the ball and its
 * reflection; while it counts, the blitter gets the next thing of the queue whenever it is free.
 * d2 x, d3 y, d5 size, d7 the dots left; a1 / a2 the ends of the lists, a3 tint, a4 rows, a5 the shifts, a6 work */
#define BLT 0xE20000
/* If the blitter is free, the next of the queue (as pump() in part3.c); d0 d1 d4 d6 a0 are spoilt */
	.macro	FEED
	move.w	BLT+2,%d0
	lsr.w	#1,%d0
	bcs.s	93f
	move.l	32(%a6),%a0
	tst.w	44(%a6)
	bne.s	92f
	cmp.l	36(%a6),%a0			/* wipe the next */
	beq.s	91f
	movem.l	(%a0)+,%d0/%d1/%d4/%d6
	move.l	%a0,32(%a6)
	move.l	%d1,%d0
	add.l	40(%a6),%d0
	move.l	#0x06400640,%d4
	movem.l	%d0/%d1/%d4/%d6,BLT+4
	move.w	#2,BLT
	bra.s	93f
91:	bsr	more
	bra.s	93f
92:	move.l	%a0,%d0				/* draw the next */
	beq.s	91b
	movem.l	(%a0),%d0/%d1/%d4/%d6
	move.l	%d4,32(%a6)
	move.l	#0x00380640,%d4
	movem.l	%d0/%d1/%d4/%d6,BLT+4
	move.w	#4,BLT
93:
	.endm
	.text
more:	move.l	%a1,-(%sp)			/* the next list */
	jsr	pump_more
	move.l	(%sp)+,%a1
	rts
	.globl dots
dots:	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	lea	work,%a6
	movem.w	(%a6),%d2-%d3
	move.w	6(%a6),%d5
	move.w	10(%a6),%d7
	move.l	12(%a6),%a5
	movem.l	20(%a6),%a1-%a3
	lea	row_at,%a4
1:	lsr.w	#1,%d7
	bcc	8f
	FEED
	move.w	%d5,%d0				/* the size */
	asr.w	#8,%d0
	sub.w	#9,%d0
	bcc.s	4f
	moveq	#0,%d0
4:	cmp.w	#17,%d0
	bls.s	5f
	moveq	#17,%d0
5:	lsl.w	#5,%d0
	lea	sizes,%a0
	add.w	%d0,%a0
	move.w	%d2,%d0
	add.w	(%a5),%d0
	move.w	%d3,%d1
	add.w	2(%a5),%d1
	move.w	%d1,%d4
	sub.w	(%a0),%d0
	asr.w	#5,%d0				/* the left edge */
	sub.w	(%a0),%d1
	asr.w	#5,%d1				/* the upper one */
	cmp.w	2(%a0),%d0
	bhi	20f
	cmp.w	4(%a0),%d1
	bhi	20f
	asr.w	#5,%d4
	lsl.w	#3,%d4				/* the colour by the height */
	move.l	(%a3,%d4.w),%d6
	add.l	8(%a0),%d6
	move.l	%d6,(%a1)+
	add.w	%d0,%d0
	ext.l	%d0
	add.l	16(%a6),%d0
	move.w	%d1,%d6
	add.w	%d6,%d6
	add.w	%d6,%d6
	move.l	(%a4,%d6.w),%d6
	add.l	%d0,%d6
	move.l	%d6,(%a1)+
	move.l	16(%a0),(%a1)+			/* the ball before it of this size */
	moveq	#-12,%d6
	add.l	%a1,%d6
	move.l	%d6,16(%a0)
	move.l	20(%a0),(%a1)+
	move.w	6(%a0),%d6			/* the reflection */
	sub.w	%d1,%d6
	asr.w	#1,%d6
	cmp.w	#600,%d6
	bge	7f
	cmp.w	#468,%d6
	ble	30f
	cmp.w	28(%a0),%d6
	bgt	30f
	move.l	4(%a3,%d4.w),%d1
	add.l	12(%a0),%d1
	move.l	%d1,(%a2)+
	add.w	%d6,%d6
	add.w	%d6,%d6
	move.l	(%a4,%d6.w),%d1
	add.l	%d0,%d1
	move.l	%d1,(%a2)+
	moveq	#8,%d1				/* the next one is behind it */
	add.l	%a2,%d1
	move.l	%d1,(%a2)+
	move.l	24(%a0),(%a2)+
7:	FEED
8:	addq.l	#4,%a5
	add.w	4(%a6),%d3
	add.w	8(%a6),%d5
	tst.w	%d7
	bne	1b
	movem.l	%a1-%a2,20(%a6)
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
20:	movem.l	%a1-%a2,20(%a6)			/* at the edge of the screen */
	move.w	%d5,%d0
	ext.l	%d0
	move.l	%d0,-(%sp)
	ext.l	%d4
	move.l	%d4,-(%sp)
	move.w	%d2,%d0
	add.w	(%a5),%d0
	ext.l	%d0
	move.l	%d0,-(%sp)
	jsr	put_slow
	lea	12(%sp),%sp
	movem.l	20(%a6),%a1-%a2
	bra	8b
30:	movem.l	%a1-%a2,20(%a6)			/* a reflection that is cut */
	move.l	%a0,-(%sp)
	asr.w	#3,%d4
	ext.l	%d4
	move.l	%d4,-(%sp)
	ext.l	%d6
	move.l	%d6,-(%sp)
	sub.l	16(%a6),%d0
	asr.l	#1,%d0
	move.l	%d0,-(%sp)
	jsr	pale_slow
	lea	16(%sp),%sp
	movem.l	20(%a6),%a1-%a2
	bra	8b

/* int stars_fly(seen, star, base, n): every star nearer by a step; those on the screen into seen (at, 4 words, ink, big) */
	.globl stars_fly
stars_fly:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	movem.l	48(%sp),%a1-%a3			/* seen, star, base */
	exg	%a1,%a2				/* a1 star, a2 seen */
	move.l	%a3,%d7
	move.l	60(%sp),%d5
	subq.w	#1,%d5
	lea	by_z,%a3
	lea	row_at,%a4
	lea	work,%a6
	move.l	%a2,%a5
1:	FEED
	move.w	4(%a1),%d2
	sub.w	#44,%d2
	bcs.s	5f
2:	move.w	%d2,4(%a1)
	lsr.w	#2,%d2
	and.w	#0xFFFC,%d2
	move.w	(%a3,%d2.w),%d3
	move.w	(%a1),%d0
	muls.w	%d3,%d0
	asr.l	#8,%d0
	add.w	#400,%d0
	cmp.w	#798,%d0
	bhi.s	6f
	muls.w	2(%a1),%d3
	asr.l	#8,%d3
	add.w	#190,%d3
	cmp.w	#465,%d3
	bhi.s	6f
	add.w	%d3,%d3
	add.w	%d3,%d3
	move.l	(%a4,%d3.w),%d1
	add.w	%d0,%d0
	ext.l	%d0
	add.l	%d0,%d1
	add.l	%d7,%d1
	move.l	%d1,(%a2)+
	addq.l	#8,%a2
	move.w	2(%a3,%d2.w),(%a2)+
	cmp.w	#1440,%d2
	scs	%d0				/* near: 2 x 2 pixels */
	ext.w	%d0
	move.w	%d0,(%a2)+
4:	addq.l	#6,%a1
	dbra	%d5,1b
	move.l	%a2,%d0
	sub.l	%a5,%d0
	lsr.l	#4,%d0
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
5:	move.w	%d2,4(%a1)			/* behind us: a new one far away */
	move.l	%a1,-(%sp)
	move.l	%a1,-(%sp)
	jsr	star_new
	addq.l	#4,%sp
	move.l	(%sp)+,%a1
	move.w	4(%a1),%d2
	bra.s	2b
6:	cmp.w	#2800,%d2			/* near and off the screen: gone */
	bcc.s	4b
	clr.w	4(%a1)
	bra.s	4b
