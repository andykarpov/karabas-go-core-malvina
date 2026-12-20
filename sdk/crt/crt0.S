/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
| Malvina program start (.mvx, linked by ld/mvx.ld at 010000 in SRAM). The loader jumps to _start
| with the interrupts masked; the program takes over the machine:
|  - stack at __stack_top (the top of SRAM);
|  - its own vector table copied to 000000 (the ROM overlay is switched off);
|  - .bss cleared, constructors (__libc_init_array), then main(); its return value goes to exit()
|    (atexit, destructors, open FILEs flushed; then libmv's _exit closes the files, back to the ROM).
| Autovector IRQs 1..7 call mv_irq_dispatch(level), the other exceptions mv_exception(vector, pc)
| (both weak: libmv or the program gives the real ones).
	.section .text.start, "ax"
	.global	_start
_start:
	move.w	#0x2700,%sr
	lea	__stack_top,%sp
	clr.w	0xE00004		| SYS.CTRL: overlay off (the vectors at 0 are SRAM)
	lea	_vectors,%a0
	suba.l	%a1,%a1
	move.w	#255,%d0
1:	move.l	(%a0)+,(%a1)+
	dbra	%d0,1b
	lea	__bss_start,%a1
	lea	__bss_end,%a2
2:	cmpa.l	%a2,%a1
	bcc.s	3f
	clr.l	(%a1)+
	bra.s	2b
3:	move.l	#__stack_top,(0).w	| vector 0 (SSP after a reset) is not used, keep it sane
	move.w	#0x2000,%sr		| supervisor, interrupts on (masked by SYS.IRQ_MASK)
	jsr	__libc_init_array
	clr.l	-(%sp)			| argv
	clr.l	-(%sp)			| argc
	jsr	main
	addq.l	#8,%sp
	move.l	%d0,-(%sp)
	jsr	exit
4:	bra.s	4b

| the table copied to 000000
	.section .rodata.vectors, "a"
	.align	2
_vectors:
	.long	0, 0			| 0 SSP, 1 PC (a reset runs the ROM: the overlay comes back)
	.long	_exc_2, _exc_3, _exc_4, _exc_5, _exc_6, _exc_7, _exc_8, _exc_9, _exc_10, _exc_11, _exc_12
	.long	_exc_13, _exc_14, _exc_15, _exc_16, _exc_17, _exc_18, _exc_19, _exc_20, _exc_21, _exc_22, _exc_23
	.long	_exc_spur		| 24 spurious
	.long	_irq1, _irq2, _irq3, _irq4, _irq5, _irq6, _irq7	| 25..31 autovectors
	.rept	224
	.long	_exc_trap
	.endr

	.text
	.macro	IRQ n
_irq\n:	movem.l	%d0-%d1/%a0-%a1,-(%sp)
	pea	\n
	jsr	mv_irq_dispatch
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

| exceptions 2..23 one entry each, so the handler knows the vector number
	.macro	EXC n
_exc_\n:	move.l	#\n,-(%sp)
	bra	_exc_common
	.endm
	.irp	n, 2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23
	EXC	\n
	.endr
_exc_spur:	move.l	#24,-(%sp)
	bra	_exc_common
_exc_trap:	move.l	#32,-(%sp)		| traps / user vectors 32..255 (number not kept)
_exc_common:
	movem.l	%d0-%d1/%a0-%a1,-(%sp)
	move.l	22(%sp),-(%sp)		| PC of the frame (short frame; bus / address errors: approximate)
	move.l	20(%sp),-(%sp)		| vector number
	jsr	mv_exception
	addq.l	#8,%sp
	movem.l	(%sp)+,%d0-%d1/%a0-%a1
	addq.l	#4,%sp
	rte

| weak defaults
	.weak	mv_irq_dispatch, mv_exception, _exit
mv_irq_dispatch:
	rts
mv_exception:			| print "EXC vv pc" to SYS.DEBUG and stop
	move.l	4(%sp),%d0
	lea	exc_msg,%a0
5:	move.b	(%a0)+,%d1
	beq.s	6f
	move.b	%d1,0xE00019
	bra.s	5b
6:	stop	#0x2700
	bra.s	6b
_exit:				| EOT to SYS.DEBUG (the emulator stops), then back to the ROM
	move.b	#4,0xE00019
	move.w	#0x2700,%sr
	movea.l	0xF00004,%a0
	jmp	(%a0)

	.section .rodata
exc_msg:	.asciz	"\nmalvina: unhandled exception\n"

	.section .note.GNU-stack,"",@progbits
