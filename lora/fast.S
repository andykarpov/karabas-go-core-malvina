| void unlz(const uint8_t *s, uint32_t n, uint8_t *d): a block of LZ4
	.text
	.globl	unlz, copy32, pal256
unlz:	movem.l	%d2-%d4/%a2-%a3,-(%sp)
	movea.l	24(%sp),%a0
	move.l	28(%sp),%d4
	movea.l	32(%sp),%a1
	add.l	%a0,%d4			| the end
	movea.l	%d4,%a3
1:	moveq	#0,%d0
	move.b	(%a0)+,%d0
	move.w	%d0,%d1
	lsr.w	#4,%d0			| literals
	beq.s	4f
	cmp.w	#15,%d0
	bne.s	3f
2:	moveq	#0,%d2
	move.b	(%a0)+,%d2
	add.w	%d2,%d0
	cmp.b	#255,%d2
	beq.s	2b
3:	subq.w	#1,%d0
31:	move.b	(%a0)+,(%a1)+
	dbra	%d0,31b
4:	cmpa.l	%a3,%a0
	bcc.s	9f
	moveq	#0,%d3
	move.b	(%a0)+,%d2		| the offset, low byte first
	move.b	(%a0)+,%d3
	lsl.w	#8,%d3
	move.b	%d2,%d3
	movea.l	%a1,%a2
	suba.l	%d3,%a2
	and.w	#15,%d1
	cmp.w	#15,%d1
	bne.s	6f
5:	moveq	#0,%d2
	move.b	(%a0)+,%d2
	add.w	%d2,%d1
	cmp.b	#255,%d2
	beq.s	5b
6:	addq.w	#3,%d1
61:	move.b	(%a2)+,(%a1)+
	dbra	%d1,61b
	bra.s	1b
9:	movem.l	(%sp)+,%d2-%d4/%a2-%a3
	rts

| void copy32(void *d, const void *s, uint32_t longs)
copy32:	movea.l	4(%sp),%a1
	movea.l	8(%sp),%a0
	move.l	12(%sp),%d0
	move.l	%d0,%d1
	lsr.l	#3,%d0
	and.w	#7,%d1
	bra.s	2f
1:	move.l	(%a0)+,(%a1)+
	move.l	(%a0)+,(%a1)+
	move.l	(%a0)+,(%a1)+
	move.l	(%a0)+,(%a1)+
	move.l	(%a0)+,(%a1)+
	move.l	(%a0)+,(%a1)+
	move.l	(%a0)+,(%a1)+
	move.l	(%a0)+,(%a1)+
2:	dbra	%d0,1b
	bra.s	4f
3:	move.l	(%a0)+,(%a1)+
4:	dbra	%d1,3b
	rts

| void pal256(const uint32_t *p)
pal256:	movem.l	%d2-%d7/%a2-%a4,-(%sp)
	movea.l	40(%sp),%a0
	lea	0xE10400,%a1
	moveq	#31,%d0
1:	movem.l	(%a0)+,%d1-%d7/%a2
	movem.l	%d1-%d7/%a2,(%a1)
	lea	32(%a1),%a1
	dbra	%d0,1b
	movem.l	(%sp)+,%d2-%d7/%a2-%a4
	rts

| void earth1(const uint32_t *where, const uint16_t *light, const uint8_t *globe, const uint16_t *lut, volatile uint16_t *to, int pairs)
	.globl	earth1
earth1:	movem.l	%d2-%d3/%a2-%a4,-(%sp)
	movem.l	24(%sp),%a0-%a4
	move.l	44(%sp),%d3
	subq.w	#1,%d3
1:	move.l	(%a0)+,%d0
	move.w	(%a1)+,%d2
	move.b	(%a2,%d0.l),%d2
	add.w	%d2,%d2
	move.w	(%a3,%d2.w),%d1
	swap	%d1
	move.l	(%a0)+,%d0
	move.w	(%a1)+,%d2
	move.b	(%a2,%d0.l),%d2
	add.w	%d2,%d2
	move.w	(%a3,%d2.w),%d1
	move.l	%d1,(%a4)+
	dbra	%d3,1b
	movem.l	(%sp)+,%d2-%d3/%a2-%a4
	rts

| void turn3(const uint16_t *master, int32_t ac, int32_t al, int32_t dac, int32_t dal, volatile uint16_t *a, volatile uint16_t *b, int n)
|   ac: 16.16, a column of 256; al: a line in bits 9.. ; what is above or under the master is clear
	.globl	turn3
turn3:	movem.l	%d2-%d7/%a2,-(%sp)
	movea.l	32(%sp),%a0
	movem.l	36(%sp),%d0-%d1/%d3-%d4
	movea.l	52(%sp),%a1
	movea.l	56(%sp),%a2
	move.l	60(%sp),%d7
	move.l	#0xFFFFFE00,%d5
	subq.w	#1,%d7
	bmi.s	9f
1:	cmp.l	#480*512,%d1
	bcc.s	3f
	move.l	%d1,%d2
	and.l	%d5,%d2
	move.l	%d0,%d6
	swap	%d6
	cmp.w	#255,%d6
	bhi.s	3f
	add.w	%d6,%d6
	add.w	%d6,%d2
	move.w	(%a0,%d2.l),%d6
	move.w	%d6,(%a1)+
	move.w	%d6,(%a2)+
2:	add.l	%d3,%d0
	add.l	%d4,%d1
	dbra	%d7,1b
9:	movem.l	(%sp)+,%d2-%d7/%a2
	rts
3:	addq.l	#2,%a1
	addq.l	#2,%a2
	bra.s	2b

| void two3(const uint8_t *p, const uint32_t *t, volatile uint32_t *a, volatile uint32_t *b, int n): a line of a letter, for the air and for the water (64 KB further)
	.globl	two3
two3:	movem.l	%d2/%a2-%a4,-(%sp)
	movem.l	20(%sp),%a0-%a3
	move.l	36(%sp),%d2
	lea	32766(%a1),%a4
	lea	32766(%a4),%a4
	addq.l	#4,%a4
	subq.w	#1,%d2
1:	moveq	#0,%d0
	move.b	(%a0)+,%d0
	add.w	%d0,%d0
	add.w	%d0,%d0
	move.l	(%a1,%d0.w),(%a2)+
	move.l	(%a4,%d0.w),(%a3)+
	dbra	%d2,1b
	movem.l	(%sp)+,%d2/%a2-%a4
	rts

| void one3(const uint8_t *p, const uint32_t *t, volatile uint32_t *a, int n): the same, for the air alone
	.globl	one3
one3:	movea.l	4(%sp),%a0
	move.l	8(%sp),%d1
	movea.l	12(%sp),%a1
	move.l	%a2,-(%sp)
	movea.l	%d1,%a2
	move.l	20(%sp),%d1
	subq.w	#1,%d1
1:	moveq	#0,%d0
	move.b	(%a0)+,%d0
	add.w	%d0,%d0
	add.w	%d0,%d0
	move.l	(%a2,%d0.w),(%a1)+
	dbra	%d1,1b
	movea.l	(%sp)+,%a2
	rts

| void one4(const uint8_t *p, const uint32_t *t, volatile uint32_t *a, int rows): 32 pixels of 4 bits a row through tables of pairs, one for each half
	.globl	one4
one4:	movem.l	%d2/%a2-%a3,-(%sp)
	movea.l	16(%sp),%a0
	movea.l	20(%sp),%a1
	movea.l	24(%sp),%a2
	move.l	28(%sp),%d2
	lea	1024(%a1),%a3
	subq.w	#1,%d2
1:	.rept	8
	moveq	#0,%d0
	move.b	(%a0)+,%d0
	add.w	%d0,%d0
	add.w	%d0,%d0
	move.l	(%a1,%d0.w),(%a2)+
	.endr
	.rept	8
	moveq	#0,%d0
	move.b	(%a0)+,%d0
	add.w	%d0,%d0
	add.w	%d0,%d0
	move.l	(%a3,%d0.w),(%a2)+
	.endr
	dbra	%d2,1b
	movem.l	(%sp)+,%d2/%a2-%a3
	rts
