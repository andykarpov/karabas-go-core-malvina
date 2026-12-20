/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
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
		/* constructors / destructors and atexit (picolibc's __libc_init_array, exit) */
		PROVIDE_HIDDEN(__preinit_array_start = .);
		PROVIDE_HIDDEN(__bothinit_array_start = .);
		KEEP(*(.preinit_array))
		PROVIDE_HIDDEN(__preinit_array_end = .);
		PROVIDE_HIDDEN(__init_array_start = .);
		KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
		KEEP(*(.init_array .ctors))
		PROVIDE_HIDDEN(__init_array_end = .);
		PROVIDE_HIDDEN(__bothinit_array_end = .);
		PROVIDE_HIDDEN(__fini_array_start = .);
		KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*) SORT_BY_INIT_PRIORITY(.dtors.*)))
		KEEP(*(.fini_array .dtors))
		KEEP(*(.fini_array*))
		PROVIDE_HIDDEN(__fini_array_end = .);
	} > sram
	.data : { *(.data .data.*) . = ALIGN(4); } > sram
	.bss (NOLOAD) : { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(4); __bss_end = .; } > sram
	__heap_start = .;
	__stack_top = 0x400000;
	__heap_end = __stack_top - 0x10000;      /* 64 KB of stack */
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
