| Malvina OS program start (MVX2, ld/os_mvx2.ld), for gcc and vbcc programs alike. The process start
| in exec (os/exec/proc.c) has loaded the program and its libraries and calls _start in the first task
| of the process (user mode); the value _start returns is the exit code of the process.
| argc / argv from mv_proc_args (dos), the program's constructors, then main(argc, argv).
| Not yet (О2): exit() / atexit / destructors, the per-process stdio of libc.
	.section .text.start, "ax"
	.global	_start
_start:
	move.l	%a2,-(%sp)
	subq.l	#4,%sp			| argv
	pea	(%sp)
	jsr	mv_proc_args
	addq.l	#4,%sp
	move.l	%d0,-(%sp)		| argc; the stack is now argc, argv: main's arguments
	lea	__init_array_start,%a2
1:	cmpa.l	#__init_array_end,%a2
	bcc.s	2f
	move.l	(%a2)+,%a0
	jsr	(%a0)
	bra.s	1b
2:	jsr	main
	addq.l	#8,%sp
	move.l	(%sp)+,%a2
	rts
	.section .note.GNU-stack,"",@progbits
