| The line engine: for each of the 600 lines of the picture 8 new colours (palette 1..8), then one step of the
| program. 25 MHz TG68K: a line = 660 clocks. The colours are loaded before the line begins and stored at once
| after it: ~110 clocks, inside the clean part (docs/HW.md, the palette in the middle of a frame). The step has
| ~400 clocks; a longer one loses the line, and that is counted.
| uint32_t beam(const uint32_t *ground, const uint32_t *ink, void (*step)(void))   in the blanking, IRQs off;
|   ground: 600 longs (colour 1); ink: 600 x 7 longs (colours 2..8); returns the lines lost
	.text
	.global	beam
beam:	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	movea.l	48(%sp),%a2
	movea.l	52(%sp),%a3
	movea.l	56(%sp),%a4
	lea	0xE10002,%a5		| LINE
	lea	0xE10404,%a6		| palette[1]
	clr.l	-(%sp)			| lost
	move.w	#599,-(%sp)
	move.w	#0x8272,%d7		| the line before: 626
0:	cmp.w	(%a5),%d7		| wait for it
	bne.s	0b
1:	move.l	(%a2)+,%d0
	movem.l	(%a3)+,%d1-%d6/%a0
2:	cmp.w	(%a5),%d7		| the line ends
	beq.s	2b
	movem.l	%d0-%d6/%a0,(%a6)
	move.w	(%a5),%d0		| which one is it?
	addq.w	#1,%d7
	cmpi.w	#0x8274,%d7		| 628 = 0 of the next frame
	bne.s	3f
	moveq	#0,%d7
3:	cmp.w	%d0,%d7
	beq.s	4f
	addq.l	#1,2(%sp)
	move.w	%d0,%d7
4:	jsr	(%a4)
	subq.w	#1,(%sp)
	bpl.s	1b
	addq.l	#2,%sp
	move.l	(%sp)+,%d0
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts

| The same with 16 colours a line, from anywhere: lines points at 600 pointers. Two halves of 8, ~270 clocks from the
| line's edge, inside the clean 460 (one window on the screen). The step has ~250 clocks.
| uint32_t beam16(const uint32_t *const *lines, void (*step)(void))
	.global	beam16
beam16:	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	movea.l	48(%sp),%a2
	movea.l	52(%sp),%a4
	lea	0xE10002,%a5
	lea	0xE10404,%a6
	clr.l	-(%sp)
	move.w	#599,-(%sp)
	move.w	#0x8272,%d7
0:	cmp.w	(%a5),%d7
	bne.s	0b
1:	movea.l	(%a2)+,%a3
	movem.l	(%a3)+,%d0-%d6/%a0
2:	cmp.w	(%a5),%d7
	beq.s	2b
	movem.l	%d0-%d6/%a0,(%a6)
	movem.l	(%a3),%d0-%d6/%a0
	movem.l	%d0-%d6/%a0,32(%a6)
	move.w	(%a5),%d0
	addq.w	#1,%d7
	cmpi.w	#0x8274,%d7
	bne.s	3f
	moveq	#0,%d7
3:	cmp.w	%d0,%d7
	beq.s	4f
	addq.l	#1,2(%sp)
	move.w	%d0,%d7
4:	jsr	(%a4)
	subq.w	#1,(%sp)
	bpl.s	1b
	addq.l	#2,%sp
	move.l	(%sp)+,%d0
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts

| void pal256(const uint32_t *p)
	.global	pal256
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
