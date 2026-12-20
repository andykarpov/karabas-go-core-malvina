/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
| Malvina OS program start (MVX2, ld/os_mvx2.ld), for gcc and vbcc programs alike. The process start
| in exec (os/exec/proc.c) has loaded the program and its libraries and calls _start in the first task
| of the process (user mode). argc / argv from mv_proc_args (dos); the program's destructors are an
| atexit function (the first one: they run last), its constructors run, then exit(main(argc, argv)):
| libc's exit (os/libc/proc.c) runs the atexit functions, flushes the process's FILEs, ends the process.
	.section .text.start, "ax"
	.global	_start
_start:
	pea	fini
	jsr	atexit
	addq.l	#4,%sp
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
	move.l	%d0,-(%sp)
	jsr	exit			| does not return
fini:	move.l	%a2,-(%sp)		| the destructors, the last one first
	lea	__fini_array_end,%a2
1:	cmpa.l	#__fini_array_start,%a2
	bls.s	2f
	move.l	-(%a2),%a0
	jsr	(%a0)
	bra.s	1b
2:	move.l	(%sp)+,%a2
	rts
	.section .note.GNU-stack,"",@progbits
