/* О25: FEATURES, BOARD, BUILD, the pads, the buttons, LINK (docs/HW.md), in the emulator and on the RTL (run_soc.sh link).
 * The bytes are asked for by "EMU ..." lines; on the RTL they come 0..40 clocks apart: DATA polled, COUNT first, by the
 * interrupt. Ends with the reload of the core. */
#include "../hw.h"
#include "../lib.h"

static volatile uint32_t links, inputs, got, sum;
static int fails;
void irq_dispatch(int level)
{
	uint16_t st = SYS_IRQ_STAT & SYS_IRQ_MASK;
	if (level == 2 && (st & IRQ_INPUT)) { SYS_IRQ_STAT = IRQ_INPUT; inputs++; }
	if (level == 3 && (st & IRQ_LINK)) {
		links++;
		for (uint16_t n = LINK_MIDI_COUNT; n; n--) { uint16_t v = LINK_MIDI_DATA; sum = sum * 31 + v; got++; }
		SYS_IRQ_STAT = IRQ_LINK;        /* stands again if more came */
	}
}
void exc_handler(uint32_t pc) { dbg_puts("exception "); dbg_hex(pc); SYS_DEBUG = 4; for (;;) ; }
static void check(const char *what, uint32_t v, uint32_t want)
{
	if (v == want) return;
	fails++;
	dbg_puts("FAIL "); dbg_puts(what); dbg_puts(": got "); dbg_hex(v); dbg_puts(" want "); dbg_hex(want); dbg_puts("\n");
}
static void us(uint32_t n) { uint32_t t = SYS_US; while (SYS_US - t < n) ; }
static void send(const char *what, uint32_t from, uint32_t n)      /* n bytes: from, from + 7, ... */
{
	static const char hex[] = "0123456789ABCDEF";
	dbg_puts(what);
	for (; n; n--, from += 7) { SYS_DEBUG = ' '; SYS_DEBUG = hex[from >> 4 & 15]; SYS_DEBUG = hex[from & 15]; }
	dbg_puts("\n");
}
int main(void)
{
	check("features", SYS_FEATURES, 0x7F);
	check("FEAT", FEAT(FEAT_MATRIX) != 0, 1);
	check("board", SYS_BOARD, 3);
	check("build", (uint32_t)SYS_BUILD(0) << 16 | SYS_BUILD(3), 0x454D4F52);
	check("joy, none", JOY_REG(0) | JOY_REG(1) | BTN_REG, 0);
	SYS_IRQ_MASK = IRQ_INPUT | IRQ_LINK;
	__asm__ volatile("move.w #0x2000,%%sr" ::: "cc");
	dbg_puts("EMU JOY 43 1001\n"); us(100);
	check("joy", (uint32_t)JOY_REG(0) << 16 | JOY_REG(1), 0x00431001);
	check("  its interrupt", inputs, 1);
	dbg_puts("EMU BTN 24\n"); us(100);
	check("buttons", BTN_REG, 0x24); check("  the interrupt", inputs, 2);
	dbg_puts("EMU BTN 0\n"); us(100); check("  let go", BTN_REG + 16 * inputs, 48);

	check("an empty one", LINK_MIDI_DATA | LINK_SER_DATA | LINK_MIDI_COUNT | LINK_SER_COUNT, 0);
	uint32_t from = 0;
	for (int round = 0; round < 8; round++) {       /* DATA polled while the bytes come */
		send("EMU SER", from, 80);
		uint32_t t = SYS_US;
		for (uint32_t k = 0; k < 80 && SYS_US - t < 2000;) {
			uint16_t v = LINK_SER_DATA;
			if (!v) continue;
			check("polled", v, 0x100 | (from & 255)); from += 7; k++;
		}
	}
	check("all of them", from, 8 * 80 * 7); check("  none left", LINK_SER_COUNT, 0); check("no interrupt without CTRL", links, 0);
	send("EMU MIDI", 3, 5); us(200);
	check("count", LINK_MIDI_COUNT, 5);
	LINK_CTRL = 0x100; check("emptied", LINK_MIDI_COUNT, 0);
	LINK_CTRL = 1; check("ctrl", LINK_CTRL, 1);
	uint32_t want = 0; for (uint32_t k = 0; k < 80; k++) want = want * 31 + (0x100 | (k * 7 & 255));
	send("EMU MIDI", 0, 80); us(1000);
	check("by the interrupt", got, 80); check("  the bytes", sum, want); check("  it came", links != 0, 1);
	LINK_CTRL = 0;
	LINK_PC = 0x90; LINK_PC = 0x3C; LINK_PC = 0x64;
	check("status", LINK_STATUS, 0);
	LINK_MTX_CTL = 1; LINK_MTX_PIXEL = 0x7F03; LINK_MTX_ROW = 0x1981; LINK_MTX_CTL = 0x56;
	LINK_RELOAD = 0x1234;                   /* not the word: nothing */
	us(50);
	dbg_puts(fails ? "LINKTEST FAILED\n" : "LINKTEST OK\n");
	LINK_RELOAD = 0x4B47;
	us(100);
	dbg_puts("not reloaded\n");
	SYS_DEBUG = 4;
	for (;;) ;
}
