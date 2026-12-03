/* the smallest Malvina program: text to SYS.DEBUG, then back */
#define DEBUG (*(volatile unsigned char *)0xE00019)
static void puts_dbg(const char *s) { while (*s) DEBUG = *s++; }
int counter = 3;                     /* .data */
static char buf[16];                 /* .bss */
int main(void)
{
	puts_dbg("hello from a .mvx program\n");
	for (int i = 0; i < counter; i++) { buf[0] = '0' + i; buf[1] = '\n'; buf[2] = 0; puts_dbg(buf); }
	return 0;
}
