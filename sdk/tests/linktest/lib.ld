/* О0 linktest: the library image; its address comes from the Makefile (after the program) */
SECTIONS {
	.text LIBBASE : { KEEP(*(.lib.table)) *(.text .text.*) *(.rodata .rodata.*) }
	.data : { *(.data .data.*) }
	.bss : { *(.bss .bss.* COMMON) }
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
