| Malvina OS image: memcpy, memmove, memset for the 68000 (О3.7). The kernel links no libc; its own
| were byte loops in kdebug.c (17 % + 6.5 % of o3fs's instructions), and fs copies every byte of a
| file at least twice (BLK / the video window -> xfer -> the caller). These move longs, 32 bytes a loop,
| when both ends have the same parity (one byte first if odd); otherwise bytes. Plain 68000: no unaligned
| word or long (TG68K would take them, the 68000 traps). They take precedence over libc.a in the OS image;
| programs get theirs from the c module. cdecl: d0, d1, a0, a1 may change; the result in d0 and a0.

	.text

| a0 dst, a1 src, d0 n: forward
fwd:
	moveq	#16,%d1
	cmp.l	%d1,%d0
	bcs.s	fbytes			| short: bytes
	move.l	%a0,%d1
	sub.l	%a1,%d1
	btst	#0,%d1
	bne.s	fbytes			| another parity: bytes
	move.l	%a0,%d1
	btst	#0,%d1
	beq.s	1f
	move.b	(%a1)+,(%a0)+		| both odd: one byte, then both even
	subq.l	#1,%d0
1:	move.l	%d0,%d1
	lsr.l	#5,%d1			| 32-byte blocks
	beq.s	3f
2:	move.l	(%a1)+,(%a0)+
	move.l	(%a1)+,(%a0)+
	move.l	(%a1)+,(%a0)+
	move.l	(%a1)+,(%a0)+
	move.l	(%a1)+,(%a0)+
	move.l	(%a1)+,(%a0)+
	move.l	(%a1)+,(%a0)+
	move.l	(%a1)+,(%a0)+
	subq.l	#1,%d1
	bne.s	2b
3:	moveq	#28,%d1			| longs left (0-7)
	and.l	%d0,%d1
	lsr.w	#2,%d1
	bra.s	5f
4:	move.l	(%a1)+,(%a0)+
5:	dbra	%d1,4b
	and.l	#3,%d0			| bytes left (0-3)
fbytes:
	tst.l	%d0
	beq.s	7f
	cmp.l	#8,%d0			| О7.3: 8 bytes a loop (another parity: PNG rows from the inflate window)
	bcs.s	6f
	move.l	%d0,%d1
	lsr.l	#3,%d1
8:	move.b	(%a1)+,(%a0)+
	move.b	(%a1)+,(%a0)+
	move.b	(%a1)+,(%a0)+
	move.b	(%a1)+,(%a0)+
	move.b	(%a1)+,(%a0)+
	move.b	(%a1)+,(%a0)+
	move.b	(%a1)+,(%a0)+
	move.b	(%a1)+,(%a0)+
	subq.l	#1,%d1
	bne.s	8b
	and.l	#7,%d0
	beq.s	7f
6:	move.b	(%a1)+,(%a0)+
	subq.l	#1,%d0
	bne.s	6b
7:	rts

| a0 dst end, a1 src end, d0 n: backward (memmove onto a later place)
bwd:
	moveq	#16,%d1
	cmp.l	%d1,%d0
	bcs.s	bbytes
	move.l	%a0,%d1
	sub.l	%a1,%d1
	btst	#0,%d1
	bne.s	bbytes
	move.l	%a0,%d1
	btst	#0,%d1
	beq.s	1f
	move.b	-(%a1),-(%a0)
	subq.l	#1,%d0
1:	move.l	%d0,%d1
	lsr.l	#5,%d1
	beq.s	3f
2:	move.l	-(%a1),-(%a0)
	move.l	-(%a1),-(%a0)
	move.l	-(%a1),-(%a0)
	move.l	-(%a1),-(%a0)
	move.l	-(%a1),-(%a0)
	move.l	-(%a1),-(%a0)
	move.l	-(%a1),-(%a0)
	move.l	-(%a1),-(%a0)
	subq.l	#1,%d1
	bne.s	2b
3:	moveq	#28,%d1
	and.l	%d0,%d1
	lsr.w	#2,%d1
	bra.s	5f
4:	move.l	-(%a1),-(%a0)
5:	dbra	%d1,4b
	and.l	#3,%d0
bbytes:
	tst.l	%d0
	beq.s	7f
6:	move.b	-(%a1),-(%a0)
	subq.l	#1,%d0
	bne.s	6b
7:	rts

	.global	memcpy
memcpy:					| void *memcpy(void *dst, const void *src, size_t n)
	movea.l	4(%sp),%a0
	movea.l	8(%sp),%a1
	move.l	12(%sp),%d0
	bsr	fwd
	move.l	4(%sp),%d0
	movea.l	%d0,%a0			| gcc (m68k SVR4) takes a pointer result from a0, vbcc from d0
	rts

	.global	memmove
memmove:				| void *memmove(void *dst, const void *src, size_t n)
	movea.l	4(%sp),%a0
	movea.l	8(%sp),%a1
	move.l	12(%sp),%d0
	cmpa.l	%a1,%a0
	bls.s	1f			| dst <= src: forward is safe
	move.l	%a1,%d1
	add.l	%d0,%d1
	cmp.l	%a0,%d1
	bls.s	1f			| src + n <= dst: no overlap
	adda.l	%d0,%a0
	adda.l	%d0,%a1
	bsr	bwd
	bra.s	2f
1:	bsr	fwd
2:	move.l	4(%sp),%d0
	movea.l	%d0,%a0			| gcc (m68k SVR4) takes a pointer result from a0, vbcc from d0
	rts

	.global	memset
memset:					| void *memset(void *s, int c, size_t n)
	movea.l	4(%sp),%a0
	move.l	12(%sp),%d0
	moveq	#16,%d1
	cmp.l	%d1,%d0
	bcs.s	sbytes0
	move.l	%a0,%d1
	btst	#0,%d1
	beq.s	1f
	move.b	11(%sp),(%a0)+
	subq.l	#1,%d0
1:	move.l	%d0,-(%sp)		| n, while d0 holds the pattern
	moveq	#0,%d0
	move.b	15(%sp),%d0
	move.w	%d0,%d1
	lsl.w	#8,%d1
	or.w	%d1,%d0
	move.w	%d0,%d1
	swap	%d0
	move.w	%d1,%d0			| d0 = cccc cccc
	move.l	(%sp),%d1
	lsr.l	#5,%d1
	beq.s	3f
2:	move.l	%d0,(%a0)+
	move.l	%d0,(%a0)+
	move.l	%d0,(%a0)+
	move.l	%d0,(%a0)+
	move.l	%d0,(%a0)+
	move.l	%d0,(%a0)+
	move.l	%d0,(%a0)+
	move.l	%d0,(%a0)+
	subq.l	#1,%d1
	bne.s	2b
3:	moveq	#28,%d1
	and.l	(%sp),%d1
	lsr.w	#2,%d1
	bra.s	5f
4:	move.l	%d0,(%a0)+
5:	dbra	%d1,4b
	move.l	(%sp)+,%d1
	and.l	#3,%d1
	bra.s	sbytes
sbytes0:
	move.l	%d0,%d1
	move.b	11(%sp),%d0
sbytes:					| d1 bytes of d0's low byte
	tst.l	%d1
	beq.s	7f
6:	move.b	%d0,(%a0)+
	subq.l	#1,%d1
	bne.s	6b
7:	move.l	4(%sp),%d0
	movea.l	%d0,%a0			| gcc (m68k SVR4) takes a pointer result from a0, vbcc from d0
	rts
