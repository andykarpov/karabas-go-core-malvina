| heavy_regs_ok(p): fill d2-d7 / a2-a6 with patterns, call v_heavy(p), 1 if all came back the same
	.text
	.global	heavy_regs_ok
heavy_regs_ok:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a0
	move.l	#0x22222222,%d2
	move.l	#0x33333333,%d3
	move.l	#0x44444444,%d4
	move.l	#0x55555555,%d5
	move.l	#0x66666666,%d6
	move.l	#0x77777777,%d7
	move.l	#0x2A2A2A2A,%a2
	move.l	#0x3A3A3A3A,%a3
	move.l	#0x4A4A4A4A,%a4
	move.l	#0x5A5A5A5A,%a5
	move.l	#0x6A6A6A6A,%a6
	move.l	%a0,-(%sp)
	jsr	v_heavy
	addq.l	#4,%sp
	moveq	#0,%d0
	cmp.l	#0x22222222,%d2
	bne.s	1f
	cmp.l	#0x33333333,%d3
	bne.s	1f
	cmp.l	#0x44444444,%d4
	bne.s	1f
	cmp.l	#0x55555555,%d5
	bne.s	1f
	cmp.l	#0x66666666,%d6
	bne.s	1f
	cmp.l	#0x77777777,%d7
	bne.s	1f
	cmp.l	#0x2A2A2A2A,%a2
	bne.s	1f
	cmp.l	#0x3A3A3A3A,%a3
	bne.s	1f
	cmp.l	#0x4A4A4A4A,%a4
	bne.s	1f
	cmp.l	#0x5A5A5A5A,%a5
	bne.s	1f
	cmp.l	#0x6A6A6A6A,%a6
	bne.s	1f
	moveq	#1,%d0
1:	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
	.section .note.GNU-stack,"",@progbits
