| Malvina boot ROM start: vectors (read at 0 through the ROM overlay), copy them to SRAM,
| .data / .bss, overlay off, C main. Autovector IRQs 1..7 call irq_dispatch(level).
	.section .vectors, "ax"
	.long	__stack_top		| 0 SSP
	.long	_start			| 1 PC
	.rept	22
	.long	_exc			| 2..23 errors / traps
	.endr
	.long	_exc			| 24 spurious
	.long	_irq1, _irq2, _irq3, _irq4, _irq5, _irq6, _irq7	| 25..31 autovectors
	.rept	224
	.long	_exc			| 32..255
	.endr

	.text
	.global	_start
_start:
	move.w	#0x2700,%sr
	lea	__stack_top,%sp		| also when a program jumps back here (its _exit)
	lea	0xF00000,%a0		| vector table -> SRAM 0 (seen there once OVL is off)
	suba.l	%a1,%a1
	move.w	#255,%d0
1:	move.l	(%a0)+,(%a1)+
	dbra	%d0,1b
	lea	__data_load,%a0
	lea	__data_start,%a1
	lea	__data_end,%a2
2:	cmpa.l	%a2,%a1
	bcc.s	3f
	move.l	(%a0)+,(%a1)+
	bra.s	2b
3:	lea	__bss_start,%a1
	lea	__bss_end,%a2
4:	cmpa.l	%a2,%a1
	bcc.s	5f
	clr.l	(%a1)+
	bra.s	4b
5:	clr.w	0xE00004		| SYS.CTRL: overlay off
	jsr	main
6:	stop	#0x2700
	bra.s	6b

	.macro	IRQ n
_irq\n:	movem.l	%d0-%d1/%a0-%a1,-(%sp)
	pea	\n
	jsr	irq_dispatch
	addq.l	#4,%sp
	movem.l	(%sp)+,%d0-%d1/%a0-%a1
	rte
	.endm
	IRQ 1
	IRQ 2
	IRQ 3
	IRQ 4
	IRQ 5
	IRQ 6
	IRQ 7

_exc:	movem.l	%d0-%d1/%a0-%a1,-(%sp)
	move.l	18(%sp),-(%sp)		| PC of the frame (short frame for most traps)
	jsr	exc_handler
	addq.l	#4,%sp
	movem.l	(%sp)+,%d0-%d1/%a0-%a1
	rte

	.section .note.GNU-stack,"",@progbits
