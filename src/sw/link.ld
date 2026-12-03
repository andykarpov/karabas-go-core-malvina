/* Malvina boot ROM: code + rodata at F00000 (32 KB), data / bss in SRAM after the vector table. */
MEMORY {
	rom  (rx)  : ORIGIN = 0xF00000, LENGTH = 32K
	sram (rwx) : ORIGIN = 0x000400, LENGTH = 4M - 0x400
}
ENTRY(_start)
SECTIONS {
	.text : { KEEP(*(.vectors)) *(.text .text.*) *(.rodata .rodata.*) . = ALIGN(4); } > rom
	.data : { __data_start = .; *(.data .data.*) . = ALIGN(4); __data_end = .; } > sram AT > rom
	__data_load = LOADADDR(.data);
	.bss (NOLOAD) : { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(4); __bss_end = .; } > sram
	__heap_start = .;
	__stack_top = 0x400000;
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
