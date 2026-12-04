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
| __divs / __divu (vbcc's inline % : jsr __divs, move.l d1,d0): quotient in d0, remainder in d1
__divs:	movem.l	%d0-%d1/%a0-%a1,-(%sp)
	jsr	__modsi3			| (a, b) on the stack: a = 0(sp), b = 4(sp) after the return address
	move.l	%d0,4(%sp)			| the remainder in place of d1
	jsr	__divsi3
	addq.l	#4,%sp				| the saved d0 (a)
	move.l	(%sp)+,%d1			| the remainder
	movem.l	(%sp)+,%a0-%a1
	rts
__divu:	movem.l	%d0-%d1/%a0-%a1,-(%sp)
	jsr	__umodsi3
	move.l	%d0,4(%sp)
	jsr	__udivsi3
	addq.l	#4,%sp
	move.l	(%sp)+,%d1
	movem.l	(%sp)+,%a0-%a1
	rts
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
