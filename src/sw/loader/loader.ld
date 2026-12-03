/* Malvina boot ROM loader (Ф6.6): code + rodata at F00000 (32 KB); data, bss and the stack in SRAM
 * 000400-00FFDF, below the programs (010000 and up, sdk/ld/mvx.ld) and the boot mailbox (00FFE0). */
MEMORY {
	rom  (rx)  : ORIGIN = 0xF00000, LENGTH = 32K
	sram (rwx) : ORIGIN = 0x000400, LENGTH = 0xFFE0 - 0x400
}
ENTRY(_start)
SECTIONS {
	.text : { KEEP(*(.vectors)) *(.text .text.*) *(.rodata .rodata.*) . = ALIGN(4); } > rom
	.data : { __data_start = .; *(.data .data.*) . = ALIGN(4); __data_end = .; } > sram AT > rom
	__data_load = LOADADDR(.data);
	.bss (NOLOAD) : { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(4); __bss_end = .; } > sram
	__stack_top = 0xFFE0;
	ASSERT(__bss_end <= __stack_top - 0x2000, "loader: less than 8 KB of stack")
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
