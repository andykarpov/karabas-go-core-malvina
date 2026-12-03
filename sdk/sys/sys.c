/* picolibc's system hooks for Malvina (Ф6.3): stdin / stdout / stderr = SYS.DEBUG (USB serial through the
 * MCU on the board, the terminal in the emulator); the heap = __heap_start..__heap_end of ld/mvx.ld (sbrk of
 * picolibc); _exit is in crt0.S. Input: none yet (libmv gives the keyboard). */
#include <stdio.h>

#define SYS_DEBUG (*(volatile unsigned char *)0xE00019)

static int dbg_putc(char c, FILE *f)
{
	(void)f;
	SYS_DEBUG = (unsigned char)c;
	return (unsigned char)c;
}

static int dbg_getc(FILE *f)
{
	(void)f;
	return EOF;
}

static FILE __stdio = FDEV_SETUP_STREAM(dbg_putc, dbg_getc, NULL, _FDEV_SETUP_RW);
FILE *const stdin = &__stdio;
__strong_reference(stdin, stdout);
__strong_reference(stdin, stderr);
