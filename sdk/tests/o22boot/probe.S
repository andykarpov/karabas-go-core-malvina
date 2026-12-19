| О22 o22boot: a bare program (MVX1) that says what machine it got, without changing it first. PATTERN bytes of a
| known pattern after it (over the kernel and its heap), summed up by probe.c.
	.section .text.start, "ax"
	.global	_start
_start:
	move.l	%sp,%d0
	move.l	%d0,-(%sp)
	clr.l	-(%sp)
	move.w	%sr,2(%sp)
	bsr	probe_main		| (sr, sp)
1:	stop	#0x2700
	bra.s	1b
	.data
	.global	pattern, pattern_end
	.balign	4
pattern:
	.set	k, 12345
	.rept	PATTERN / 4
	.long	k
	.set	k, (k * 1103515 + 12345) & 0x7FFFFFFF
	.endr
pattern_end:
