/* О19 o19llm: the model file linked in (MODEL: its path, from the command line) */
	.section .rodata
	.globl	llm_blob
	.globl	llm_blob_end
	.balign	4
llm_blob:
	.incbin	MODEL
llm_blob_end:
	.byte	0
#ifdef __x86_64__
	.section .note.GNU-stack,"",@progbits
#endif
