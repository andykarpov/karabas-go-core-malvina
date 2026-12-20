/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS (О2): a program or a library as an MVX2 file (os/include/os/mvx2.h, tools/mkmvx2.py).
 * Linked at 0 with --emit-relocs; the loader puts it anywhere and relocates. One image (text, rodata,
 * the init / fini arrays, data, the TLS template of a library), then the bss. No absolute addresses:
 * the stack comes from the loader (the first task's), the heap from the OS. */
ENTRY(_start)
SECTIONS {
	. = 0;
	.text : {
		KEEP(*(.text.start))
		*(.text .text.*)
		*(.rodata .rodata.*)
		. = ALIGN(4);
		KEEP(*(.lib.table))                      /* a library: its slot table (__lib_table) */
		. = ALIGN(4);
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
	}
	.data : { *(.data .data.*) . = ALIGN(4); }
	/* the TLS template (libc): .tdata copied, .tbss cleared into the block of each task (_init_tls) */
	.tdata : { __tdata_start = .; *(.tdata .tdata.*) . = ALIGN(4); __tdata_end = .; }
	.tbss : { __tbss_start = .; *(.tbss .tbss.*) . = ALIGN(4); __tbss_end = .; }
	__tdata_source = LOADADDR(.tdata);
	__tdata_size = __tdata_end - __tdata_start;
	__tbss_size = __tbss_end - __tbss_start;
	__tbss_offset = __tbss_start - __tdata_start;
	__tls_size = __tbss_end - __tdata_start;
	__tls_align = MAX(ALIGNOF(.tdata), ALIGNOF(.tbss));
	. = __tdata_end;                                 /* .tbss takes no room in the image */
	.bss (NOLOAD) : { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(4); __bss_end = .; }
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
