/* О3 o3fs: the file pack of the OS image (c.lib: libraries come from the pack until О3.5) */
	.section .rodata
	.balign 4
	.global	__mv_pack
__mv_pack:	.incbin	O2_PACK
	.section .note.GNU-stack,"",@progbits
