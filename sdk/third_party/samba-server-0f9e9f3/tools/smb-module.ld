/* Custom loader uses file offsets for relocations: VMA must equal offset.
 * One section per allocation class, including ESP external-BSS attributes. */
OUTPUT_ARCH(xtensa)
ENTRY(smb_module_entry)
PHDRS { image PT_LOAD FILEHDR PHDRS FLAGS(7); }
SECTIONS
{
  . = SIZEOF_HEADERS;
  .hash : { *(.hash) } :image
  .dynsym : { *(.dynsym) } :image
  .dynstr : { *(.dynstr) } :image
  .rela.dyn : { *(.rela*) } :image
  .dynamic : { *(.dynamic) } :image
  .got : { *(.got) *(.got.plt) } :image
  .got.loc : { *(.got.loc) } :image
  .text ALIGN(16) : { *(.literal .literal.*) *(.text .text.*) } :image
  .rodata ALIGN(16) : { *(.rodata .rodata.*) } :image
  .data ALIGN(16) : { *(.data.rel.ro .data.rel.ro.*) *(.data .data.*) *(.sdata .sdata.*) . = ALIGN(16); } :image
  /* GCC emits relocated one-past-end sentinels for array iteration. Keep
   * them inside the allocation so the strict legacy loader can relocate. */
  .bss ALIGN(16) (NOLOAD) : { *(.bss .bss.*) *(.sbss .sbss.*) *(.ext_ram.bss .ext_ram.bss.*) *(COMMON) . += 4; } :image
  /DISCARD/ : { *(.interp) *(.comment) *(.xtensa.info) *(.xt.lit) *(.xt.prop) *(.eh_frame*) *(.debug*) }
}
