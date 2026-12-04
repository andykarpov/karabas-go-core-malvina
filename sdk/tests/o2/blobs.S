/* О2.1: the MVX2 files the test loads (until О3 there are no files: the OS image carries them) */
	.section .rodata
	.balign 4
	.global	o2_libc, o2_libc_end, o2_pg, o2_pg_end, o2_pv, o2_pv_end
o2_libc:	.incbin	O2_LIBC
o2_libc_end:	.balign 4
o2_pg:	.incbin	O2_PG
o2_pg_end:	.balign 4
o2_pv:	.incbin	O2_PV
o2_pv_end:
	.section .note.GNU-stack,"",@progbits
