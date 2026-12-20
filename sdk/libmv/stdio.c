/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* libmv: picolibc's stdin / stdout / stderr (Ф6.4): output to the debug console (SYS.DEBUG: USB serial
 * through the MCU on the board, the terminal in the emulator), input from the keyboard (mv_getchar). */
#include <stdio.h>
#include "mv.h"

static int put(char c, FILE *f) { (void)f; mv_debug_putc((unsigned char)c); return (unsigned char)c; }
static int get(FILE *f) { (void)f; int c = mv_getchar(); return c == '\r' ? '\n' : c; }

static FILE __stdio = FDEV_SETUP_STREAM(put, get, NULL, _FDEV_SETUP_RW);
FILE *const stdin = &__stdio;
__strong_reference(stdin, stdout);
__strong_reference(stdin, stderr);
