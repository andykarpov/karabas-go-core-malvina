/* tlstest: an exception prints its vector and PC (the default of crt0 prints only a line) */
#include "mv/hw.h"
static void hx(unsigned long v) { for (int i = 28; i >= 0; i -= 4) SYS_DEBUG = "0123456789abcdef"[(v >> i) & 15]; }
void mv_exception(unsigned long vec, unsigned long pc)
{
	SYS_DEBUG = '\n'; hx(vec); SYS_DEBUG = ' '; hx(pc); SYS_DEBUG = '\n';
	for (;;) SYS_DEBUG = 4;
}
