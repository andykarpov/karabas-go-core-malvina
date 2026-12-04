/* О2 o2proc: the file pack of the OS image (until О3 there are no files) */
	.section .rodata
	.balign 4
	.global	__mv_pack
__mv_pack:	.incbin	O2_PACK
	.section .note.GNU-stack,"",@progbits
