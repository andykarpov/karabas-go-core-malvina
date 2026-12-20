/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* libmv: time, interrupts, the debug console (Ф6.4). */
#include "mv.h"
#include "mv/hw.h"

uint32_t mv_us(void) { return SYS_US; }          /* move.l: the high word first, the low word latched */
uint32_t mv_frame(void) { return SYS_FRAME; }

void mv_delay_us(uint32_t us)
{
	uint32_t t0 = SYS_US;
	while (SYS_US - t0 < us) ;
}

void mv_wait_frame(void)
{
	uint32_t f = SYS_FRAME;
	while (SYS_FRAME == f) ;
}

static mv_irq_fn handlers[MV_IRQ_COUNT];
static uint16_t mask;

uint16_t mv_irq_disable(void)
{
	uint16_t sr;
	__asm__ volatile("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d"(sr) : : "memory", "cc");
	return sr;
}

void mv_irq_restore(uint16_t sr)
{
	__asm__ volatile("move.w %0,%%sr" : : "d"(sr) : "memory", "cc");
}

void mv_irq_set(int source, mv_irq_fn fn)
{
	if (source < 0 || source >= MV_IRQ_COUNT) return;
	uint16_t s = mv_irq_disable();
	handlers[source] = fn;
	if (fn) mask |= (uint16_t)(1u << source); else mask &= (uint16_t)~(1u << source);
	SYS_IRQ_STAT = (uint16_t)(1u << source);     /* an old event must not call the new handler */
	SYS_IRQ_MASK = mask;
	mv_irq_restore(s);
}

void mv_timer(uint32_t period_us, mv_irq_fn fn)
{
	if (!period_us || !fn) { SYS_TIMER = 0; mv_irq_set(MV_IRQ_TIMER, 0); return; }
	mv_irq_set(MV_IRQ_TIMER, fn);
	SYS_TIMER = period_us;                       /* move.l: takes effect with the low word */
}

/* crt0: every autovector comes here; one level may have several sources (TIMER and SND are both 6) */
void mv_irq_dispatch(int level)
{
	(void)level;
	uint16_t st = SYS_IRQ_STAT & mask;
	SYS_IRQ_STAT = st;                           /* acknowledge first: an event during the handler stays */
	for (int i = 0; st; i++, st >>= 1)
		if ((st & 1) && handlers[i]) handlers[i]();
}

void mv_debug_putc(int c) { SYS_DEBUG = (uint8_t)c; }

/* the end of a program (return from main, exit, abort): files libmvfs still has open are closed (their
 * size and time written to the directory; stdio buffers were flushed by exit()), what it started is stopped, the MIDI bytes
 * still queued go out (a note-off must not be lost; up to 20 ms), then EOT to the debug console (the
 * emulator stops) and back to the boot ROM. Replaces the weak _exit of crt0. */
void mvfs_close_all(void) __attribute__((weak));   /* libmvfs, when linked: the files still open */

void _exit(int status)
{
	if (mvfs_close_all) mvfs_close_all();       /* before the interrupts go: the disk works by polling, still */
	mv_irq_disable();
	SYS_TIMER = 0;
	SYS_IRQ_MASK = 0;
	SND_THRESH = 0;
	SND_CTRL = SND_FLUSH;
	uint32_t t0 = SYS_US;
	while ((MIDI_STATUS & 31) && SYS_US - t0 < 20000) ;
	MV_BOOT_STATUS = (uint32_t)status;
	MV_BOOT_MAGIC = MV_BOOT_EXIT;
	SYS_DEBUG = 4;
	void (*rom)(void) = *(void (**)(void))0xF00004;
	rom();
	for (;;) ;
}
