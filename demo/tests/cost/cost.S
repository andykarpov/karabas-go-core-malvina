| Д0: the price of the writes the raster effects use, 25 MHz TG68K. Each function: d0.w turns of 16 longs.
	.text
	.macro	FN name
	.global	\name
\name:	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	movea.l	48(%sp),%a0		| source in SRAM
	movea.l	52(%sp),%a1		| destination
	move.l	56(%sp),%d0
	subq.w	#1,%d0
	.endm
	.macro	END
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
	.endm

	FN	c_empty
1:	dbra	%d0,1b
	END
	FN	c_movel			| move.l (a0)+,(a1)+
1:	movea.l	%a0,%a2
	movea.l	%a1,%a3
	.rept	16
	move.l	(%a2)+,(%a3)+
	.endr
	dbra	%d0,1b
	END
	FN	c_movem			| 2 x 8 registers
1:	movea.l	%a0,%a2
	movem.l	(%a2)+,%d1-%d7/%a3
	movem.l	%d1-%d7/%a3,(%a1)
	movem.l	(%a2)+,%d1-%d7/%a3
	movem.l	%d1-%d7/%a3,32(%a1)
	dbra	%d0,1b
	END
	FN	c_regs			| the colours already in registers
	movem.l	(%a0),%d1-%d7/%a3
1:	movem.l	%d1-%d7/%a3,(%a1)
	movem.l	%d1-%d7/%a3,32(%a1)
	dbra	%d0,1b
	END
	FN	c_word			| only G and B: 16 words
1:	movea.l	%a0,%a2
	lea	2(%a1),%a3
	.rept	16
	move.w	(%a2)+,(%a3)
	addq.l	#4,%a3
	.endr
	dbra	%d0,1b
	END
