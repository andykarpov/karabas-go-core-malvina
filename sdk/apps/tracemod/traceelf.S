| О70.2: the module of traceroute for the ZiFi32 (trace.c, made by build.sh), in the command
	.section .rodata
	.balign 4
	.globl trace_elf, trace_elf_end
trace_elf:
	.incbin TRACE_ELF
trace_elf_end:
	.balign 4
