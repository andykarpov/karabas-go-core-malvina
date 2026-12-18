| Д0: 20 new colours for every line of the picture, written in the clean part of the line (docs/HW.md: the
| compositor reads the palette while the beam is at 281..600 of the 1056 pixels of the line before).
| void raster(const uint32_t *colours, int delay)   600 x 20 longs, interrupts off, called in the blanking.
| 25 MHz TG68K: a line = 660 clocks; 10 colours loaded ahead, then store 10, load 10, store 10 = ~280 clocks.
	.text
	.global	raster
raster:	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	movea.l	48(%sp),%a0
	move.l	52(%sp),%d7		| delay
	lea	0xE10002,%a5		| LINE
	lea	0xE10404,%a1		| colours 1..20
	move.w	#599,%d6
0:	move.w	(%a5),%d0		| line 626: its writes show on line 0 of the picture
	cmpi.w	#0x8272,%d0
	bne.s	0b
	bra.s	3f
1:	move.w	%d0,%d1
2:	move.w	(%a5),%d0		| the next line begins
	cmp.w	%d1,%d0
	beq.s	2b
3:	movem.l	(%a0)+,%d1-%d5/%a2-%a4/%a6	| 9
	move.w	%d7,-(%sp)
4:	subq.w	#1,(%sp)
	bne.s	4b
	addq.l	#2,%sp
	movem.l	%d1-%d5/%a2-%a4/%a6,(%a1)
	movem.l	(%a0)+,%d1-%d5/%a2-%a4/%a6
	movem.l	%d1-%d5/%a2-%a4/%a6,36(%a1)
	move.l	(%a0)+,72(%a1)
	move.l	(%a0)+,76(%a1)
	dbra	%d6,1b
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
