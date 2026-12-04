| О0 draft of the vbcc runtime for Malvina: the helpers vbcc calls, mapped to libgcc (О9 completes it:
| vbcc declares 112 of them, machines/m68k/machine.c declare_builtin).
| Integer division: arguments in d0, d1, result in d0. Double: arguments on the stack, result in
| d0:d1 - the same as libgcc, so a jump is enough.
	.text
	.global	_divs, _divu, _mods, _modu, __divs, __divu, _lshint64, _rshsint64, _rshuint64, _ieeeaddd, _ieeesubd, _ieeemuld, _ieeedivd, _ieeefixdsl, _ieeefltsd
	.macro	DIV name, fn
\name:	movem.l	%a0-%a1,-(%sp)		| libgcc may change a0 / a1; kept, d1 too (only d0 is the result)
	move.l	%d1,-(%sp)
	move.l	%d0,-(%sp)
	jsr	\fn
	addq.l	#4,%sp
	move.l	(%sp)+,%d1		| d1 back too: only d0 is the result
	movem.l	(%sp)+,%a0-%a1
	rts
	.endm
	DIV	_divs, __divsi3
	DIV	_divu, __udivsi3
	DIV	_mods, __modsi3
	DIV	_modu, __umodsi3
| __divs / __divu (vbcc's inline % : jsr __divs, move.l d1,d0): quotient in d0, remainder in d1.
| The stack after the movem / pushes: a, b, then the saved a0 / a1; libgcc takes (a, b) above its return address.
	.macro	DIVMOD name, mod, div
\name:	movem.l	%a0-%a1,-(%sp)
	move.l	%d1,-(%sp)			| b
	move.l	%d0,-(%sp)			| a
	jsr	\mod				| d0 = a % b
	move.l	%d0,-(%sp)			| r; now r, a, b
	move.l	8(%sp),-(%sp)			| b; now b, r, a, b
	move.l	8(%sp),-(%sp)			| a; now a, b, r, a, b
	jsr	\div				| d0 = a / b
	addq.l	#8,%sp
	move.l	(%sp)+,%d1			| the remainder
	addq.l	#8,%sp
	movem.l	(%sp)+,%a0-%a1
	rts
	.endm
	DIVMOD	__divs, __modsi3, __divsi3
	DIVMOD	__divu, __umodsi3, __udivsi3
| 64-bit shifts: (long long, int) on the stack, result d0:d1 - as libgcc
_lshint64:	jmp	__ashldi3
_rshsint64:	jmp	__ashrdi3
_rshuint64:	jmp	__lshrdi3
_ieeeaddd:	jmp	__adddf3
_ieeesubd:	jmp	__subdf3
_ieeemuld:	jmp	__muldf3
_ieeedivd:	jmp	__divdf3
_ieeefixdsl:	jmp	__fixdfsi
_ieeefltsd:	jmp	__floatsidf
	.section .note.GNU-stack,"",@progbits
