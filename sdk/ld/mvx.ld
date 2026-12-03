/* Malvina program (.mvx): one image in SRAM from 010000 (text, rodata, data), then bss, the heap up to
 * the stack (__stack_top = the top of SRAM, 4 MB). 000000-0003FF: the vectors (crt0 copies them),
 * 000400-00FFFF: the loader (its data and the boot mailbox at 00FFE0). */
MEMORY {
	sram (rwx) : ORIGIN = 0x010000, LENGTH = 4M - 0x10000
}
ENTRY(_start)
SECTIONS {
	.text : {
		KEEP(*(.text.start))
		*(.text .text.*)
		*(.rodata .rodata.*)
		. = ALIGN(4);
	} > sram
	.data : { *(.data .data.*) . = ALIGN(4); } > sram
	.bss (NOLOAD) : { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(4); __bss_end = .; } > sram
	__heap_start = .;
	__stack_top = 0x400000;
	__heap_end = __stack_top - 0x10000;      /* 64 KB of stack */
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
