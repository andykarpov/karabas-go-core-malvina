| Lines of a filled shape, a blitter FILL each (H = 1, the colour and the rest set before); the CPU makes the next
| line while the blitter fills this one.
| void spans(int32_t xl, int32_t dl, int32_t xr, int32_t dr, uint32_t row, int n)    x: 16.16; pixels xl..xr-1
	.text
	.global	spans
spans:	movem.l	%d2-%d7/%a2,-(%sp)
	movem.l	32(%sp),%d0-%d5		| xl dl xr dr row n
	lea	0xE20000,%a0
	lea	0xE20003,%a1		| STATUS, the low byte
	movea.w	#1600,%a2
	subq.w	#1,%d5
	bmi.s	9f
1:	move.l	%d0,%d6
	swap	%d6
	move.l	%d2,%d7
	swap	%d7
	sub.w	%d6,%d7			| the width
	ble.s	3f
	add.w	%d6,%d6
	ext.l	%d6
	add.l	%d4,%d6
2:	btst	#0,(%a1)
	bne.s	2b
	move.l	%d6,8(%a0)		| DST
	move.w	%d7,16(%a0)		| W
	move.w	#1,(%a0)		| FILL
3:	add.l	%d1,%d0
	add.l	%d3,%d2
	add.l	%a2,%d4
	dbra	%d5,1b
9:	movem.l	(%sp)+,%d2-%d7/%a2
	rts
