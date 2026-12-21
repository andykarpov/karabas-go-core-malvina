/* Malvina OS kernel: K_BOOT (correction 91), the system's end: an MVX1 program from memory started on the bare machine,
 * which is left as the boot ROM leaves it (src/sw/loader/loader.c run()): what programs may count on is one thing. */
#include "kernel.h"
#include "mv/hw.h"
#include "os/mvx2.h"
#include "os/dos_types.h"

void k_boot_go(const void *from, uint32_t to, uint32_t size, uint32_t entry, uint32_t stack) __attribute__((noreturn));   /* entry.S */

/* nothing of the system runs any more, the machine is as the boot ROM leaves it; keep: the windows stay on the screen */
static void quiesce(int keep)
{
	__asm__ volatile("move.w #0x2700,%%sr" : : : "cc", "memory");    /* from here nothing of the system runs */
	SYS_IRQ_MASK = 0; SYS_TIMER = 0;
	while (BLK_STATUS & 1) ;                /* nothing comes into memory any more */
	while (BLT_STATUS & 1) ;
	for (int v = 0; v < SND_VOICES; v++) SNDV_CTRL(v) = 0;
	SND_THRESH = 0; SND_CTRL = SND_FLUSH; SND_ESP = 0; SND_VOL = 255;
	SND_VSTAT = 0xFFFF;
	for (int ch = 0; ch < 16; ch++) {       /* the synthesizer: all sound off, its controllers as at the start */
		static const uint8_t m[6] = { 0xB0, 120, 0, 0xB0, 121, 0 };
		for (int i = 0; i < 6; i++) {
			while ((MIDI_STATUS & 31) >= 15) ;
			MIDI_DATA = (uint16_t)(m[i] == 0xB0 ? 0xB0 | ch : m[i]);
		}
	}
	if (FEAT(FEAT_MIDI | FEAT_SER)) LINK_CTRL = 0x300;
	if (FEAT(FEAT_MATRIX)) LINK_MTX_CTL = 9;        /* dark, the level meter */
	while (NET_SPI_CTRL & 0x8000) ;
	NET_SPI_CTRL = 0x0300; NET_RX_THRESH = 0;
	for (int i = 0; i < VID_NWIN && !keep; i++) VID_WIN[i].ctrl = 0;
	for (int i = 0; i < 4; i++) VID_SPR[i].ctrl = 0;
	if (!keep) VID_BACKCOL = 0;
	VID_MODE = 0; VID_VRAM_BANK = 7;    /* the bank: the ROM's menu leaves 7 */
	SYS_IRQ_STAT = 0xFFFF;
	volatile uint32_t *v = (volatile uint32_t *)0;  /* the vectors: the ROM's, not the kernel's, which is about to go */
	const uint32_t *rom = (const uint32_t *)0xF00000;
	for (int i = 0; i < 256; i++) v[i] = rom[i];
	MV_BOOT_MAGIC = 0; MV_BOOT_PROG = 0; MV_BOOT_PICM = 0; MV_BOOT_SAFEM = 0; MV_BOOT_SYS = 0;
}

/* (file, n, go): n bytes, the 32-byte header first; go 0: only the header is looked at and need be there */
int32_t c_boot(uint32_t *a, struct k_task *c)
{
	(void)c;
	const uint32_t *h = (const uint32_t *)a[0];
	uint32_t load = h[1], entry = h[2], size = h[3], bss = h[4], stack = h[5];
	if (h[0] != MVX1_MAGIC) return MV_ENOEXEC;
	if (load < 0x10000 || load >= 0x400000 || size > 0x400000 || bss > 0x400000 || stack > 0x400000 || load + size + bss > stack ||
	    entry < load || entry >= load + size || ((load | entry | stack) & 1) || a[1] < 32 + size) return MV_ENOEXEC;
	if (!a[2]) return 0;

	quiesce(0);
	k_boot_go(h + 8, load, size, entry, stack);
}

/* K_SHUTDOWN (how): MV_DOWN_OFF: the screen as it is (wm's last one, dos's mv_shutdown) until a key, then as a restart;
 * MV_DOWN_RESTART, MV_DOWN_SAFE: the boot ROM from its reset vector, as after a reset. Does not return */
int32_t c_down(uint32_t *a, struct k_task *c)
{
	(void)c;
	uint32_t how = a[0];
	if (how > MV_DOWN_SAFE) return MV_EINVAL;
	quiesce(how == MV_DOWN_OFF);
	if (how == MV_DOWN_OFF) {
		kprintf("the power can be switched off\n");
		while (KBD_DATA) ;              /* what was pressed before */
		for (uint16_t k = 0; !k || (k & 0x8000); ) k = KBD_DATA;
		for (int i = 0; i < VID_NWIN; i++) VID_WIN[i].ctrl = 0;
		VID_BACKCOL = 0;
	}
	if (how == MV_DOWN_SAFE) MV_BOOT_SAFEM = MV_BOOT_SAFEOK;
	__asm__ volatile("move.l 0xF00000,%sp\n\tmove.l 0xF00004,%a0\n\tjmp (%a0)");
	for (;;) ;
}
