| О72.3: the pictures of the emoji (emoji.bin: mkemoji.py), in the program
	.section .rodata
	.balign 4
	.globl emoji_bin
emoji_bin:
	.incbin EMOJI_BIN
	.balign 4
