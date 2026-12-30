/* Malvina emulator: memory map, SYS / INPUT / BLK / VIDEO registers, interrupts. See docs/HW.md. */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "malvina.h"
#include "net.h"
#include "../../sdk/os/include/os/kabi.h"
#include "musashi/m68k.h"

extern int m68ki_remaining_cycles;   /* musashi/m68kcpu.c: VRAM wait cycles are taken from the slice */

double machine_now_us(void)
{
	return (double)(M->cycle_base + (uint64_t)m68k_cycles_run()) / M->mhz;
}

void machine_reset(void)
{
	M->ctrl = 1;                 /* OVL */
	M->irq_stat = M->irq_mask = 0;
	M->timer_us = 0;
	snd_model_reset(&M->snd);
	net_reset();
	M->snd.mem = M->sram; M->snd.mem_size = SRAM_SIZE;
	M->midi_head = M->midi_count = 0;
	M->kbd_head = M->kbd_count = 0;
	M->link_en = 0;
	for (int k = 0; k < 2; k++) M->lq[k].head = M->lq[k].tail;
	if (M->matrix_log) fprintf(M->matrix_log, "60 0009\n");
	M->blk_status = 0;
	M->blit_busy = 0;
	M->vram_bank = 0;
	M->mode = M->mode_live = 0;
	memset(M->win, 0, sizeof M->win);
	memset(M->spr, 0, sizeof M->spr);
	m68k_pulse_reset();
}

/* ---------------------------------------------------------------- interrupts */

static const int irq_level[8] = { 2, 3, 4, 5, 6, 6, 3, 3 };

void machine_update_irq(void)
{
	uint16_t p = M->irq_stat & M->irq_mask;
	int lvl = 0;
	for (int i = 0; i < 8; i++)
		if ((p >> i) & 1 && irq_level[i] > lvl)
			lvl = irq_level[i];
	m68k_set_irq(lvl);
}

int malvina_int_ack(int level)
{
	(void)level;
	return M68K_INT_ACK_AUTOVECTOR;     /* level stays until the handler clears IRQ_STAT */
}

static void raise(uint16_t bits)
{
	M->irq_stat |= bits;
	machine_update_irq();
}

/* ---------------------------------------------------------------- LINK E06000 */
static uint32_t lq_count(int k) { uint32_t n = M->lq[k].tail - M->lq[k].head; return n > 1024 ? 1024 : n; }
static void link_irq(void)              /* a level: the bit stands again while an enabled FIFO has bytes */
{
	if (((M->link_en & 1) && lq_count(0)) || ((M->link_en & 2) && lq_count(1))) raise(IRQ_LINK);
}
static void link_put(int k, uint8_t b)
{
	struct linkq *q = &M->lq[k];
	if (q->tail - q->head < sizeof q->b) q->b[q->tail++ % sizeof q->b] = b;
}
static uint16_t link_get(int k)
{
	struct linkq *q = &M->lq[k];
	return q->tail == q->head ? 0 : (uint16_t)(0x100 | q->b[q->head++ % sizeof q->b]);
}
static void matrix_cmd(uint8_t c, uint16_t v)   /* --matrix: the frames to the MCU, as mv_io sends them */
{
	if (M->matrix_log) { fprintf(M->matrix_log, "%02X %04X\n", c, v); fflush(M->matrix_log); }
}
static uint16_t link_read(uint32_t off)
{
	switch (off) {
	case 0x00: return (uint16_t)lq_count(0);
	case 0x02: return link_get(0);
	case 0x06: {                            /* DEBUG full, with --debug-fifo */
		if (M->dbg_period_us <= 0) return 0;
		return machine_now_us() < M->dbg_next_us && M->dbg_level >= 256 ? 2 : 0;
	}
	case 0x08: return (uint16_t)lq_count(1);
	case 0x0A: return link_get(1);
	case 0x0E: return M->link_en;
	}
	return 0;
}
static void link_write(uint32_t off, uint16_t v)
{
	switch (off) {
	case 0x04: if (M->midi_pc) { fprintf(M->midi_pc, "%02X\n", v & 0xFF); fflush(M->midi_pc); } break;
	case 0x0E:
		M->link_en = v & 3;
		for (int k = 0; k < 2; k++) if (v & (0x100 << k)) M->lq[k].head = M->lq[k].tail;
		link_irq();
		break;
	case 0x10: matrix_cmd(0x60, v & 0xFF); break;
	case 0x12: matrix_cmd(0x61, v); break;
	case 0x14: matrix_cmd(0x62, v); break;
	case 0x16: if (v == 0x4B47) { printf("EMU RELOAD\n"); fflush(stdout); malvina_stop(); } break;
	}
}

static int blk_wait;                    /* blk_ext said "later" */
/* timers / DMA ends; called between slices and after register writes */
void machine_poll_events(void)
{
	snd_update();
	double now = machine_now_us();
	if (M->timer_us && now >= (double)M->timer_next) {
		raise(IRQ_TIMER);
		while ((double)M->timer_next <= now)
			M->timer_next += M->timer_us;
	}
	if ((M->blk_status & 1) && !blk_wait && now >= (double)M->blk_done_us) {
		M->blk_status &= ~1;
		raise(IRQ_BLK);
	}
	if (net_update(now)) raise(IRQ_NET);
	if (usbnet_on()) {
		uint8_t b[64];
		int room = 1024 - (int)lq_count(1), n = usbnet_read(now, b, room < (int)sizeof b ? room : (int)sizeof b);
		for (int i = 0; i < n; i++) link_put(1, b[i]);
	}
	link_irq();
	if (M->blit_busy && now >= (double)M->blit_done_us) {
		M->blit_busy = 0;
		raise(IRQ_BLIT);
	}
}

/* ---------------------------------------------------------------- input */

void input_joy(unsigned l, unsigned r) { M->joy[0] = (uint16_t)l; M->joy[1] = (uint16_t)r; raise(IRQ_INPUT); }
void input_key(int hid, int up)
{
	if (M->kbd_count < 16) {
		M->kbd_fifo[(M->kbd_head + M->kbd_count) % 16] = (uint16_t)((hid & 0xFF) | (up ? 0x8000 : 0));
		M->kbd_count++;
	}
	raise(IRQ_INPUT);
}

void input_mouse(int dx, int dy, int buttons, int wheel)
{
	M->mouse_x += (uint16_t)dx;
	M->mouse_y += (uint16_t)dy;
	M->mouse_btn = (uint16_t)buttons;
	M->mouse_wheel += (uint16_t)wheel;
	raise(IRQ_INPUT);
}

/* ---------------------------------------------------------------- BLK */

static int disk_there(void) { return M->two_disks || M->med[0].present; }   /* STATUS bit 2 */

/* the service sector of the two-disk mode (sdk/os/include/os/sd2svc.h): big-endian */
static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void svc_sector(uint8_t *p)
{
	memset(p, 0, 512);
	put32(p, 0x4D564432);                   /* 'MVD2' */
	p[4] = 0; p[5] = 1;                     /* version */
	p[6] = 0; p[7] = 26;                    /* bytes valid */
	put32(p + 8, M->med[0].present ? M->med[0].sectors : 0);
	put32(p + 12, M->med[0].changes);
	put32(p + 16, M->med[1].present ? M->med[1].sectors : 0);
	put32(p + 20, M->med[1].changes);
}

static uint32_t file_sectors(FILE *f) { fseeko(f, 0, SEEK_END); return (uint32_t)(ftello(f) / 512); }

/* "swap" (the other file), "eject", "insert": what the OSD / a card slot does on the board */
static void blk_media(int d, const char *what)
{
	struct medium *m = &M->med[d];
	int k = m->cur;
	if (!strcmp(what, "swap")) do k = (k + 1) % 4; while (!m->f[k] && k != m->cur);
	if (!strcmp(what, "swap") && k != m->cur) { m->cur = k; m->present = 1; }
	else if (!strcmp(what, "eject")) m->present = 0;
	else if (!strcmp(what, "insert") && m->f[m->cur]) m->present = 1;
	else { fprintf(stderr, "EMU MEDIA: cannot %s %s\n", what, d ? "sd2" : "disk"); return; }
	if (m->present) m->sectors = file_sectors(m->f[m->cur]);
	m->changes++;
	m->latch = 1;           /* every change after the load (the firmware: all but a medium's first mount) */
}

int (*blk_ext)(int d, int cmd, uint32_t lba, uint32_t n, uint8_t *mem);
double blk_ext_speed = 1;
void blk_ext_done(int bad)
{
	if (!blk_wait) return;
	blk_wait = 0;
	if (bad) M->blk_status |= 2;
	if (M->blk_done_us < (uint64_t)machine_now_us()) M->blk_done_us = (uint64_t)machine_now_us();
}

static void blk_cmd(int cmd)
{
	uint32_t n = M->blk_count, lba = M->blk_lba;
	M->blk_status &= ~2;
	struct medium *m = &M->med[0];
	int bad = !disk_there() || (cmd != 1 && cmd != 2) || M->blk_addr + n * 512u > SRAM_SIZE || (M->blk_addr & 1);
	if (!bad && M->two_disks && lba == 0xFFFFFFFEu && n == 1) {     /* the service sector */
		if (cmd != 1) bad = 1;
		else {
			svc_sector(M->sram + M->blk_addr);
			M->med[0].latch = M->med[1].latch = 0;
			M->blk_status |= 1;
			M->blk_done_us = (uint64_t)(machine_now_us() + 300.0);
			return;
		}
	}
	if (!bad && M->two_disks && lba >= 0x80000000u) { m = &M->med[1]; lba -= 0x80000000u; }
	if (!bad && ((uint64_t)lba + n > (m->present ? m->sectors : 0) || (M->two_disks && lba + (uint64_t)n > 0x80000000u)))
		bad = 1;
	if (!bad && cmd == 2 && m->latch) bad = 1;      /* the medium changed: no write until the service sector is read */
	if (bad) {
		M->blk_status |= 2;
		raise(IRQ_BLK);
		return;
	}
	FILE *f = m->f[m->cur];
	size_t r;
	if (blk_ext) {
		int e = blk_ext(m == &M->med[1], cmd, lba, n, M->sram + M->blk_addr);
		blk_wait = e > 0;
		r = e < 0 ? n + 1 : n;
	} else if (fseeko(f, (off_t)lba * 512, SEEK_SET), cmd == 1)
		r = fread(M->sram + M->blk_addr, 512, n, f);
	else if (M->blk_cut > 0 && M->blk_written + (long)n >= M->blk_cut) {
		/* a power cut: the sectors up to the N-th reach the disk, then the machine is gone */
		size_t k = (size_t)(M->blk_cut - M->blk_written);
		r = fwrite(M->sram + M->blk_addr, 512, k, f);
		fflush(f);
		fflush(stdout);
		fprintf(stderr, "BLK CUT after %ld sector writes\n", M->blk_cut);
		exit(3);
	} else {
		r = fwrite(M->sram + M->blk_addr, 512, n, f);
		fflush(f);
		M->blk_written += n;
	}
	if (r != n)
		M->blk_status |= 2;
	/* board: SD1 image through the MCU, ~1 MB/s read (core-ft2 measured), 0.5 MB/s write */
	double us = 200.0 + n * 512.0 / (cmd == 1 ? 1.0 : 0.5);
	if (blk_ext) us /= blk_ext_speed;
	M->blk_status |= 1;
	M->blk_done_us = (uint64_t)(machine_now_us() + us);
}

/* ---------------------------------------------------------------- registers */

static uint16_t io_read(uint32_t a)
{
	uint32_t blk = a & 0xFFF000, off = a & 0xFFF;
	switch (blk) {
	case 0xE00000:
		switch (off) {
		case 0x00: return 0x4D56;
		case 0x02: return 0x0001;
		case 0x04: return M->ctrl;
		case 0x08: return M->irq_stat;
		case 0x0A: return M->irq_mask;
		case 0x0C: return (uint16_t)(M->timer_us >> 16);
		case 0x0E: return (uint16_t)M->timer_us;
		/* a read of the high word latches the low word (docs/HW.md: long counters) */
		case 0x10: {                        /* --us-tear: the board's RTL gives the high word one clock older than the low
		                                     * one it latches: a read at the carry gets the old high word; widened to W us */
			uint32_t u = (uint32_t)machine_now_us();
			M->us_lo = (uint16_t)u;
			if (M->us_tear_us && (u & 0xFFFF) < M->us_tear_us) u -= 0x10000;
			return (uint16_t)(u >> 16);
		}
		case 0x12: return M->us_lo;
		case 0x14: M->frame_lo = (uint16_t)M->frame; return (uint16_t)(M->frame >> 16);
		case 0x16: return M->frame_lo;
		case 0x1A: return M->old_core ? 0xFFFF : 0x007F;
		case 0x1C: return M->old_core ? 0xFFFF : M->board;
		case 0x20: case 0x22: case 0x24: case 0x26:
			return M->old_core ? 0xFFFF : (uint16_t)("EMULATOR"[off - 0x20] << 8 | "EMULATOR"[off - 0x1F]);
		}
		break;
	case 0xE01000:
		switch (off) {
		case 0x00: return (uint16_t)M->kbd_count;
		case 0x02:
			if (!M->kbd_count) return 0;
			{
				uint16_t v = M->kbd_fifo[M->kbd_head];
				M->kbd_head = (M->kbd_head + 1) % 16;
				M->kbd_count--;
				return v;
			}
		case 0x04: return M->mouse_x;
		case 0x06: return M->mouse_y;
		case 0x08: return M->mouse_btn;
		case 0x0A: return M->mouse_wheel;
		case 0x0C: return M->old_core ? 0xFFFF : M->joy[0];
		case 0x0E: return M->old_core ? 0xFFFF : M->joy[1];
		case 0x10: return M->old_core ? 0xFFFF : M->btns;
		}
		break;
	case 0xE03000:
		snd_update();
		switch (off) {
		case 0x04: return (uint16_t)M->snd.count;
		case 0x0C: return M->snd.underrun;
		case 0x0E: return snd_esp_read(&M->snd);
		case 0x20: return snd_vstat(&M->snd);
		case 0x12: return (uint16_t)M->midi_count;
		}
		if (off >= 0x100 && off < 0x100 + 32 * SND_VOICES) return snd_voice_read(&M->snd, (off - 0x100) >> 5, off & 31);
		return 0;                           /* write-only registers */
	case 0xE04000:
		return off < 0x200 ? rtc_read(off >> 1) : 0xFFFF;
	case 0xE05000:
		if (net_update(machine_now_us())) raise(IRQ_NET);
		return off < 0x20 ? net_read(off) : 0;
	case 0xE06000: return M->old_core ? 0xFFFF : off < 0x20 ? link_read(off) : 0;
	case 0xE02000:
		switch (off) {
		case 0x00: return (uint16_t)(M->blk_lba >> 16);
		case 0x02: return (uint16_t)M->blk_lba;
		case 0x04: return (uint16_t)(M->blk_addr >> 16);
		case 0x06: return (uint16_t)M->blk_addr;
		case 0x08: return M->blk_count;
		case 0x0C: return (uint16_t)(M->blk_status | (disk_there() ? 4 : 0));
		case 0x10: return (uint16_t)((M->two_disks ? 0xFFFFFFFFu : M->med[0].present ? M->med[0].sectors : 0) >> 16);
		case 0x12: return (uint16_t)(M->two_disks ? 0xFFFFFFFFu : M->med[0].present ? M->med[0].sectors : 0);
		}
		break;
	case 0xE10000: case 0xE11000: {
		uint32_t o = a & 0xFFFF;
		if (o == 0x00) return M->mode;
		if (o == 0x02) {
			int h, v, lt; double lu;
			video_timing(M->mode_live, &h, &v, &lt, &lu);
			return (uint16_t)(M->line | (M->line >= v ? 0x8000 : 0));
		}
		if (o == 0x04) return (uint16_t)(M->backcol >> 16);
		if (o == 0x06) return (uint16_t)M->backcol;
		if (o == 0x08) return M->vram_bank;
		return 0;                           /* PALETTE, windows, sprites: write-only (docs/HW.md) */
	}
	case 0xE20000:
		return blit_reg_read(off);
	}
	return 0xFFFF;
}

static void set_hi(uint32_t *r, uint16_t v) { *r = (*r & 0xFFFF) | ((uint32_t)v << 16); }
static void set_lo(uint32_t *r, uint16_t v) { *r = (*r & 0xFFFF0000u) | v; }

/* the debug console's lines: "EMU MEDIA disk|sd2 swap|eject|insert" changes a medium (the tests) */
static void dbg_line_byte(int c)
{
	if (c != '\n') { if (M->dbg_len < (int)sizeof M->dbg_line - 1) M->dbg_line[M->dbg_len++] = (char)c; return; }
	M->dbg_line[M->dbg_len] = 0;
	M->dbg_len = 0;
	{                                       /* О9.8: a failed check ("... WRONG" / "WRONG ...", not "X END n WRONG") ends the run soon */
		static int want = -1;
		if (want < 0) want = getenv("MALVINA_EMU_STOP_WRONG") != 0;
		size_t l = strlen(M->dbg_line);
		if (want && !M->wrong_stop && ((l >= 5 && !strcmp(M->dbg_line + l - 5, "WRONG")) || strstr(M->dbg_line, "WRONG ") == M->dbg_line)
		    && !strstr(M->dbg_line, " END "))
			M->wrong_stop = M->frame + 30;
	}
	char d[8], w[8];
	if (sscanf(M->dbg_line, "EMU MEDIA %7s %7s", d, w) == 2 && (!strcmp(d, "disk") || !strcmp(d, "sd2")))
		blk_media(!strcmp(d, "sd2"), w);
	/* the tests' input (no effect on the board): "EMU KEYS 4 4u 225 ..." - HID codes, "u" released, all
	 * in the FIFO before the CPU sees the interrupt; "EMU MOUSE dx dy buttons wheel" */
	if (!strncmp(M->dbg_line, "EMU KEYS ", 9)) {
		char *p = M->dbg_line + 9, *e;
		for (long k; (k = strtol(p, &e, 0)), e != p; p = e) {
			int up = *e == 'u';
			if (up) e++;
			input_key((int)k, up);
		}
	}
	/* О25: "EMU JOY l r", "EMU BTN b", "EMU MIDI 90 3C 40 ...", "EMU SER 68 69 ..." (hex): the pads, the buttons, bytes of LINK */
	unsigned jl, jr;
	if (sscanf(M->dbg_line, "EMU JOY %x %x", &jl, &jr) == 2) input_joy(jl, jr);
	if (sscanf(M->dbg_line, "EMU BTN %x", &jl) == 1) { M->btns = (uint16_t)jl; raise(IRQ_INPUT); }
	for (int k = 0; k < 2; k++) {
		if (strncmp(M->dbg_line, k ? "EMU SER " : "EMU MIDI ", k ? 8 : 9)) continue;
		char *p = M->dbg_line + (k ? 8 : 9), *e;
		for (long b; (b = strtol(p, &e, 16)), e != p; p = e) link_put(k, (uint8_t)b);
		link_irq();
	}
	int sn;
	if (sscanf(M->dbg_line, "EMU SHOTS %d %199s", &sn, M->shots_prefix) == 2) { M->shots_n = sn; M->shots_k = 0; }
	int gn, gdx, gdy, gb;
	if (sscanf(M->dbg_line, "EMU GLIDE %d %d %d %d", &gn, &gdx, &gdy, &gb) == 4) {
		M->glide_n = gn; M->glide_dx = gdx; M->glide_dy = gdy; M->glide_b = gb; M->glide_k = 0; M->glide_trace = gn + 3;
	}
	int rest;                               /* О64: the PC's time goes on, the machine's stands: a server's answer is here */
	if (sscanf(M->dbg_line, "EMU REST %d", &rest) == 1 && rest > 0 && rest <= 1000) {
		struct timespec ts = { rest / 1000, rest % 1000 * 1000000L };
		nanosleep(&ts, 0);
	}
	int mdx, mdy, mbt, mwh;
	if (sscanf(M->dbg_line, "EMU MOUSE %d %d %d %d", &mdx, &mdy, &mbt, &mwh) == 4) input_mouse(mdx, mdy, mbt, mwh);
}

static int usb_open(void)               /* a program has /dev/usb: k_pub's usb_open */
{
	const uint8_t *k = M->sram + MV_KPUB;
	return !memcmp(k, "MVKP", 4) && (k[MV_KPUB_USB] | k[MV_KPUB_USB + 1] | k[MV_KPUB_USB + 2] | k[MV_KPUB_USB + 3]);
}

static void io_write(uint32_t a, uint16_t v)
{
	uint32_t blk = a & 0xFFF000, off = a & 0xFFF;
	switch (blk) {
	case 0xE00000:
		switch (off) {
		case 0x04: M->ctrl = v & 1; break;
		case 0x08: M->irq_stat &= ~v; link_irq(); machine_update_irq(); break;
		case 0x0A: M->irq_mask = v & 0xFF; machine_update_irq(); break;
		case 0x0C: M->timer_hi = v; break;             /* takes effect with the low word */
		case 0x0E:
			M->timer_us = (uint32_t)M->timer_hi << 16 | v;
			M->timer_next = (uint64_t)machine_now_us() + M->timer_us;
			break;
		case 0x18: case 0x19: {
			/* --usb-net: the bytes of a program with /dev/usb open are the port's, not the console's; a test's kernel
			 * program still speaks to the console with 45 in the high byte (the board takes the low one alone) */
			int own = usbnet_on() && v >> 8 == 0x45, port = usbnet_on() && !own && usb_open();
			if ((v & 0xFF) == 0x04 && !port) {        /* EOT: the emulator stops (no effect on the board) */
				if (!M->no_eot) malvina_stop();
				break;
			}
			if (M->dbg_period_us > 0 && !own) {      /* the board: kg_mcu2 port 0, 256 bytes, no FULL for the CPU */
				double now = machine_now_us();
				if (now >= M->dbg_next_us) { M->dbg_level = 0; M->dbg_next_us = now + M->dbg_period_us; }
				if (M->dbg_level >= 256) { M->dbg_lost++; break; }
				M->dbg_level++;
			}
			if (port) { usbnet_put((uint8_t)v); break; }
			fputc(v & 0xFF, stdout);
			fflush(stdout);
			dbg_line_byte(v & 0xFF);
			break;
		}
		}
		break;
	case 0xE03000:
		snd_update();
		switch (off) {
		case 0x00: M->snd.hi = v; break;
		case 0x02: snd_push(&M->snd, (uint32_t)M->snd.hi << 16 | v); break;
		case 0x06: M->snd.thresh = v; break;
		case 0x08: snd_ctrl(&M->snd, v); break;
		case 0x0A: M->snd.vol = (uint8_t)v; break;
		case 0x0E: snd_esp_write(&M->snd, v); break;
		case 0x10: midi_write((uint8_t)v); break;
		case 0x20: snd_vstat_clear(&M->snd, v); break;
		case 0x22: snd_vgo(&M->snd, v); break;
		default:
			if (off >= 0x100 && off < 0x100 + 32 * SND_VOICES) snd_voice_write(&M->snd, (off - 0x100) >> 5, off & 31, v);
		}
		break;
	case 0xE04000:
		if (off == 0x16 && (M->rtc[0x0B] & 0x80) && !(v & 0x80)) { M->rtc[0x0B] = (uint8_t)v; rtc_commit(); }
		else if (off < 0x200) M->rtc[off >> 1] = (uint8_t)v;
		break;
	case 0xE05000:
		if (off < 0x20) net_write(off, v);
		if (net_update(machine_now_us())) raise(IRQ_NET);
		break;
	case 0xE06000: if (!M->old_core && off < 0x20) link_write(off, v); break;
	case 0xE02000:
		switch (off) {
		case 0x00: set_hi(&M->blk_lba, v); break;
		case 0x02: set_lo(&M->blk_lba, v); break;
		case 0x04: set_hi(&M->blk_addr, v); break;
		case 0x06: set_lo(&M->blk_addr, v); break;
		case 0x08: M->blk_count = v; break;
		case 0x0A: if (!(M->blk_status & 1)) blk_cmd(v); break;
		}
		break;
	case 0xE10000: case 0xE11000: {
		uint32_t o = a & 0xFFFF;
		if (o == 0x00) M->mode = v & 1;
		else if (o == 0x04) set_hi(&M->backcol, v);
		else if (o == 0x06) set_lo(&M->backcol, v);
		else if (o == 0x08) M->vram_bank = v & 7;
		else if (o >= 0x400 && o < 0x800) {
			uint32_t p = M->palette[(o - 0x400) >> 2];
			if (o & 2) set_lo(&p, v); else set_hi(&p, v);
			pal_write((int)(o - 0x400) >> 2, p);
		} else if (o >= 0x1000 && o < 0x1000 + 0x20 * N_WIN) {
			win_t *w = &M->win[(o - 0x1000) >> 5];
			switch (o & 0x1F) {
			case 0x00: w->ctrl = v; break;
			case 0x02: w->x = (int16_t)v; break;
			case 0x04: w->y = (int16_t)v; break;
			case 0x06: w->w = v; break;
			case 0x08: w->h = v; break;
			case 0x0C: set_hi(&w->base, v); break;
			case 0x0E: set_lo(&w->base, v); break;
			case 0x10: w->stride = v; break;
			}
		} else if (o >= 0x1200 && o < 0x1240) {
			spr_t *s = &M->spr[(o - 0x1200) >> 4];
			switch (o & 0xF) {
			case 0x0: s->ctrl = v; break;
			case 0x2: s->x = (int16_t)v; break;
			case 0x4: s->y = (int16_t)v; break;
			case 0x8: set_hi(&s->base, v); break;
			case 0xA: set_lo(&s->base, v); break;
			}
		}
		break;
	}
	case 0xE20000:
		blit_reg_write(off, v);
		break;
	}
}

/* ---------------------------------------------------------------- bus */

static void bad(uint32_t a, const char *what)
{
	if (M->bad_access_reported < 8) {
		fprintf(stderr, "malvina: %s at unmapped %06X (pc %06X)\n", what, a, m68k_get_reg(NULL, M68K_REG_PPC));
		M->bad_access_reported++;
	}
}

static inline uint32_t vaddr(uint32_t a)
{
	m68ki_remaining_cycles -= M->vram_penalty;
	return ((uint32_t)M->vram_bank << 22) | (a - VWIN_BASE);
}

unsigned int m68k_read_memory_16(unsigned int a)
{
	a &= 0xFFFFFF;
	if (a < SRAM_SIZE) {
		if (M->ctrl & 1 && a < ROM_SIZE)
			return (unsigned)(M->rom[a] << 8 | M->rom[a + 1]);
		return (unsigned)(M->sram[a] << 8 | M->sram[a + 1]);
	}
	if (a >= ROM_BASE && a < ROM_BASE + ROM_SIZE)
		return (unsigned)(M->rom[a - ROM_BASE] << 8 | M->rom[a - ROM_BASE + 1]);
	if (a >= VWIN_BASE && a < VWIN_BASE + VWIN_SIZE) {
		uint32_t v = vaddr(a);
		return (unsigned)(M->vram[v] << 8 | M->vram[v + 1]);
	}
	if ((a & 0xF00000) == IO_BASE)
		return io_read(a & ~1u);
	bad(a, "read");
	return 0xFFFF;
}

unsigned int m68k_read_memory_8(unsigned int a)
{
	unsigned w = m68k_read_memory_16(a & ~1u);
	return (a & 1) ? (w & 0xFF) : (w >> 8);
}

unsigned int m68k_read_memory_32(unsigned int a)
{
	unsigned hi = m68k_read_memory_16(a);
	return hi << 16 | m68k_read_memory_16(a + 2);
}

void m68k_write_memory_8(unsigned int a, unsigned int v)
{
	a &= 0xFFFFFF;
	if (a < SRAM_SIZE) { M->sram[a] = (uint8_t)v; return; }
	if (a >= VWIN_BASE && a < VWIN_BASE + VWIN_SIZE) { M->vram[vaddr(a)] = (uint8_t)v; return; }
	if ((a & 0xFFFFFE) == 0xE00018) { io_write(a, (uint16_t)v); return; }   /* DEBUG takes bytes */
	if ((a & 0xF00000) == IO_BASE) return;   /* other registers: words only */
	if (a >= ROM_BASE && a < ROM_BASE + ROM_SIZE) return;
	bad(a, "write");
}

void m68k_write_memory_16(unsigned int a, unsigned int v)
{
	a &= 0xFFFFFF;
	if (a < SRAM_SIZE) { M->sram[a] = (uint8_t)(v >> 8); M->sram[a + 1] = (uint8_t)v; return; }
	if (a >= VWIN_BASE && a < VWIN_BASE + VWIN_SIZE) {
		uint32_t p = vaddr(a);
		M->vram[p] = (uint8_t)(v >> 8);
		M->vram[p + 1] = (uint8_t)v;
		return;
	}
	if ((a & 0xF00000) == IO_BASE) { io_write(a & ~1u, (uint16_t)v); machine_poll_events(); return; }
	if (a >= ROM_BASE && a < ROM_BASE + ROM_SIZE) return;
	bad(a, "write");
}

void m68k_write_memory_32(unsigned int a, unsigned int v)
{
	m68k_write_memory_16(a, v >> 16);
	m68k_write_memory_16(a + 2, v & 0xFFFF);
}

unsigned int m68k_read_disassembler_8(unsigned int a) { return m68k_read_memory_8(a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_memory_16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return m68k_read_memory_32(a); }
