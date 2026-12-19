/* О22 o22boot: the state of the machine a bare program starts on, a line "probe <what> <hex>" each: the same from the
 * boot ROM and from mv_boot (run.sh compares them). NAME 'A' is the AUTORUN.MVX of the image: it ends the run. */
#include "mv/hw.h"

extern const uint32_t pattern[], pattern_end[];
static void putc_(int c) { uint32_t t = SYS_US; while (SYS_US - t < 100) ; SYS_DEBUG = (uint8_t)c; }    /* the console's FIFO is 8 deep */
static void puts_(const char *s) { while (*s) putc_(*s++); }
static void hex(const char *what, uint32_t v)
{
	puts_("probe "); puts_(what); puts_(" ");
	for (int i = 28; i >= 0; i -= 4) putc_("0123456789ABCDEF"[v >> i & 15]);
	puts_("\n");
}
void probe_main(uint32_t sr, uint32_t sp)
{
	uint32_t s = 0;
	const volatile uint32_t *v = (const volatile uint32_t *)0;
	for (int i = 0; i < 256; i++) s = (s << 1 | s >> 31) ^ v[i];
	hex("vectors", s);
	s = 0;
	for (const uint32_t *p = pattern; p < pattern_end; p++) s = (s << 1 | s >> 31) ^ *p;
	puts_("probe start " NAME "\n");
	hex("sr", sr); hex("sp", sp); hex("pattern", s);
	hex("ctrl", SYS_CTRL); hex("irq_mask", SYS_IRQ_MASK); hex("timer", SYS_TIMER);
	hex("voice0", SNDV_CTRL(0)); hex("voice1", SNDV_CTRL(1)); hex("esp_sound", SND_ESP & 1);
	hex("snd_fifo", SND_LEVEL); hex("thresh", SND_THRESH);
	hex("mode", VID_MODE); hex("bank", VID_VRAM_BANK); hex("backcol", VID_BACKCOL);
	hex("blit", BLT_STATUS & 1); hex("blk", BLK_STATUS & 1);
	hex("net_thresh", NET_RX_THRESH); hex("net_spi", NET_SPI_CTRL);
	hex("boot_magic", MV_BOOT_MAGIC); hex("boot_pic", MV_BOOT_PICM);
	uint32_t f = SYS_FRAME;
	while (SYS_FRAME - f < 3) ;             /* the windows, the sprites: what is seen of them */
	puts_("EMU SHOTS 1 " NAME "\n");
	f = SYS_FRAME;
	while (SYS_FRAME - f < 3) ;
	puts_("probe end " NAME "\n");
	if (NAME[0] == 'A') { SYS_DEBUG = 4; for (;;) ; }
	MV_BOOT_MAGIC = 0;                      /* as the demo: the ROM does what it does after a reset */
	(*(void (**)(void))0xF00004)();
}
