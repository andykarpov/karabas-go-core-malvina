| О70: the SMB server's module for the ZiFi32 (third_party/samba-server-0f9e9f3/SMB.ELF, as its author published it), in the program
	.section .rodata
	.balign 4
	.globl smb_elf, smb_elf_end
smb_elf:
	.incbin SMB_ELF
smb_elf_end:
	.balign 4
