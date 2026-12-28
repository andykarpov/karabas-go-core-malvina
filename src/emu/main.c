/* Malvina emulator: headless, frames to PNG. Never opens a window.
 *
 *   malvina-emu --rom boot.bin [--disk img] [--frames N] [--mhz F] [--shot N:file.png]...
 *               [--matrix out.txt] [--midi-pc out.txt] [--board N] [--old-core]  (О25: the matrix' frames, MIDI to the PC,
 *                BOARD 1 Go / 2 Mini / 3 Mini G, a core without FEATURES)
 *               [--script file] [--stats] [--quiet] [--wav out.wav] [--midi out.txt]
 * --wav      the SND output (48 kHz stereo 16 bit, after VOL); --midi  the MIDI bytes sent, one hex per line
 * --esp-log file   the AT lines sent to the ESP8266 (net.c, esp8266.c); --esp-net SSID  the network in its flash
 *            ("" = none; default simnet): joined after a reset; its links are sockets of this PC
 * --esp-faults N   1: every 5th AT command after CIPMUX=1 answers "busy p..."; 2: no module, silent (the net server's tests); 4: SNTP never syncs
 * --usb-net HOST:PORT   /dev/usb is a TCP server of this PC (usbnet.c), while a program has the port open; the console stays here
 * --zifi           the ZiFi32 (ESP32) on the SPI of NET (zifi32.c, Н1.4); --zifi-net SSID its network (simnet);
 * --zifi-faults N  1: it restarts at the 5th STREAM_READ of a stream, 2: an older firmware (no asynchronous HTTP); --zifi-log file: its commands and URLs
 * --zifi-state N   1: joined at the start; 2: keeps the network (AP_CONNECT without a name joins it)
 * --zifi-module S  О70: the loaded module (LOAD_ELF) is the program at the Unix socket S of this PC
 * --zifi-pcm file  Н2.2: the WAV frames its player plays (raw 16-bit stereo, 44.1 kHz, after its volume)
 *
 * --mhz      68000-equivalent clock: Musashi counts 68000 cycles; TG68K on the SRAM (2 clocks per
 *            word) does a 68000 cycle budget about 2.1x faster per clock (docs/PLAN.md Ф0.2), so
 *            28 MHz TG68K ~ 58 MHz here (default).
 * --blit-cost S[,R[,O]]   the blitter S times slower a pixel, R us more a row, O us more an operation (docs/PLAN.md О57.4: fitted to the board)
 * --final-shot file.png   the frame on screen when the run ends (frames or EOT)
 * --script   lines "<frame> key down|up <hid>", "<frame> mouse <dx> <dy> <buttons> [wheel]",
 *            "<frame> joy <l> <r>" (hex, MV_JOY_*: what both pads hold), "<frame> shot <file.png>"; '#' comments. Events are applied at the start of the frame.
 * --load prog.mvx   a program (sdk/tools/mkmvx.py) copied into SRAM; the CPU starts at its entry
 *            (no loader run; --rom is then optional). As the ROM loader does it: SR 2700, SP = its stack top.
 * --window [--scale N]   (build/malvina-emu-win) the screen in a window at the board's speed, live
 *            keyboard / mouse / sound (win.c); runs until the window is closed unless --frames is given
 * --gdb PORT    gdb remote stub on 127.0.0.1:PORT (gdb.c): starts stopped, waits for gdb-multiarch
 * --prof file   instructions executed per address (SRAM and ROM), written at the end as lines
 *            "<hex address> <count>"; sdk/tools/prof.py turns it into a table per function.
 * --prof-cycles file   as --prof, but the count is the CPU clocks of the instructions at the address (the time)
 * --prof-task NAME     with --prof / --prof-cycles: only while the OS's running task (K_PUB->cur at 0x408, its
 *            name in the last 32 bytes of task_size at 0x406) is called NAME (wm, fs, ...): one task's own profile
 * --prof-calls HEX     with --prof / --prof-cycles: the calls of the function at HEX by their return address,
 *            "calls <hex return address> <count>" lines at the end of the file
 * --no-eot                EOT does not stop the run (a program returning to the boot ROM loader)
 * --debug-fifo MS         SYS.DEBUG as on the board: a 256-byte FIFO the MCU empties every MS ms; a byte
 *            written into a full one is lost, "DEBUG FIFO: N bytes lost" on stderr at the end (О2)
 * --blk-cut N            a power cut after N sector writes to the disk (those reach it, the next do not):
 *            "BLK CUT after N sector writes" on stderr, exit code 3. N = -1: no cut, "BLK WRITES <count>"
 *            on stderr at the end (О3: tests/o3fs/cut.sh)
 * --sd2 file|none        the two-disk mode of BLK (docs/HW.md, О3.6): SD2 behind the image at 80000000,
 *            the service sector at FFFFFFFE, SECTORS = FFFFFFFF; "none": no card
 * debug console lines "EMU KEYS 4 4u ..." (HID codes, u = released, all in the FIFO at once) and
 *            "EMU MOUSE dx dy buttons wheel": the tests' input (О4.3); "EMU SHOTS n prefix": the next n
 *            frames to prefix_000.png ... (О4.4); "EMU GLIDE n dx dy buttons": the mouse moves
 *            dx, dy with the buttons once a frame, just after each of the next n latches; each latch (n + 3)
 *            prints "GLIDE k S0 en x y base .. S3 .. W0 en x y .. W7 .." as latched (О4.5)
 *            "EMU REST ms": the machine stands so long of the PC's time (a server on the PC answers meanwhile)
 * --disk-alt / --sd2-alt file   another medium (up to 3 each): the debug console line "EMU MEDIA disk|sd2
 *            swap|eject|insert" puts in the next one / takes the medium out / puts it back (its counter + 1,
 *            its writes refused until the service sector is read, docs/HW.md)
 * --blk-latched           start with the write latch set on both disks, as an OS leaves it
 *            when a medium changed before a machine reset (the latch outlives the reset)
 * Exit code: 0; the ROM may stop the run early by writing 0x04 (EOT) to SYS.DEBUG.
 */
#include <stdlib.h>
#include <string.h>
#include "malvina.h"
#include "net.h"
#include "gdb.h"
#ifdef WITH_SDL
#include "win.h"
#endif
#include "musashi/m68k.h"

machine_t *M;

typedef struct { int frame; char kind; int a, b, c, d; char file[256]; } ev_t;
static ev_t *evs; static int n_evs, cap_evs;

static void add_ev(ev_t e)
{
	if (n_evs == cap_evs) {
		cap_evs = cap_evs ? cap_evs * 2 : 64;
		evs = realloc(evs, (size_t)cap_evs * sizeof *evs);
	}
	evs[n_evs++] = e;
}

static void load_script(const char *path)
{
	FILE *f = fopen(path, "r");
	if (!f) { perror(path); exit(1); }
	char line[512];
	while (fgets(line, sizeof line, f)) {
		char *h = strchr(line, '#');
		if (h) *h = 0;
		ev_t e; memset(&e, 0, sizeof e);
		char kind[16], arg[256];
		int n = sscanf(line, "%d %15s %255s", &e.frame, kind, arg);
		if (n < 2) continue;
		if (!strcmp(kind, "key")) {
			e.kind = 'k';
			sscanf(line, "%*d %*s %255s %i", arg, &e.a);
			e.b = !strcmp(arg, "up");
		} else if (!strcmp(kind, "mouse")) {
			e.kind = 'm';
			e.d = 0;
			sscanf(line, "%*d %*s %d %d %i %d", &e.a, &e.b, &e.c, &e.d);
		} else if (!strcmp(kind, "joy")) {
			e.kind = 'j';
			sscanf(line, "%*d %*s %x %x", (unsigned *)&e.a, (unsigned *)&e.b);
		} else if (!strcmp(kind, "shot")) {
			e.kind = 's';
			snprintf(e.file, sizeof e.file, "%s", arg);
		} else {
			fprintf(stderr, "script: unknown '%s'\n", kind);
			exit(1);
		}
		add_ev(e);
	}
	fclose(f);
}

static int stop_requested;

/* --prof: executed instructions per word address (SRAM 0..4 MB, ROM F00000..) */
static uint32_t *prof_sram, *prof_rom;
static int prof_cyc;                    /* --prof-cycles: clocks, not instructions */
static uint32_t *prof_last;             /* the counter of the instruction before */
static uint64_t prof_t;                 /* and the clock it began at */
static uint32_t prof_fn = 0xFFFFFFFFu, *prof_calls;   /* --prof-calls: by the return address (SRAM) */
static const char *prof_task;           /* --prof-task */
static int prof_task_on(void)
{
	const uint8_t *k = M->sram + 0x400;
	uint32_t cur = (uint32_t)k[8] << 24 | (uint32_t)k[9] << 16 | (uint32_t)k[10] << 8 | k[11];
	uint32_t ts = (uint32_t)k[6] << 8 | k[7];
	if (!cur || ts < 32 || cur + ts > SRAM_SIZE) return 0;
	return !strncmp((const char *)M->sram + cur + ts - 32, prof_task, 32);
}
void malvina_instr_hook(unsigned int pc)
{
	if (!prof_sram) return;
	if (pc == prof_fn) {
		uint32_t ra = m68k_read_memory_32(m68k_get_reg(NULL, M68K_REG_SP)) & 0xFFFFFF;
		if (ra < SRAM_SIZE) prof_calls[ra >> 1]++;
	}
	uint32_t *c = 0;
	if (pc < SRAM_SIZE) c = &prof_sram[pc >> 1];
	else if ((pc & 0xFF8000) == 0xF00000) c = &prof_rom[(pc & (ROM_SIZE - 1)) >> 1];
	if (prof_task && !prof_task_on()) c = 0;
	if (!prof_cyc) { if (c) (*c)++; return; }
	uint64_t t = M->cycle_base + (uint64_t)m68k_cycles_run();
	if (prof_last) *prof_last += (uint32_t)(t - prof_t);    /* waits for an IRQ fall on the one before */
	prof_last = c; prof_t = t;
}
static void prof_write(const char *path)
{
	FILE *f = fopen(path, "w");
	if (!f) { perror(path); return; }
	for (uint32_t i = 0; i < SRAM_SIZE / 2; i++) if (prof_sram[i]) fprintf(f, "%06x %u\n", i * 2, prof_sram[i]);
	for (uint32_t i = 0; i < ROM_SIZE / 2; i++) if (prof_rom[i]) fprintf(f, "%06x %u\n", 0xF00000 + i * 2, prof_rom[i]);
	if (prof_calls) for (uint32_t i = 0; i < SRAM_SIZE / 2; i++) if (prof_calls[i]) fprintf(f, "calls %06x %u\n", i * 2, prof_calls[i]);
	fclose(f);
}

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* .mvx: 32-byte header ('MVX1', load, entry, size, bss, stack top), then the image */
static int load_mvx(const char *path, uint32_t *entry, uint32_t *stack)
{
	FILE *f = fopen(path, "rb");
	if (!f) { perror(path); return 1; }
	uint8_t h[32];
	if (fread(h, 1, 32, f) != 32 || memcmp(h, "MVX1", 4)) { fprintf(stderr, "%s: not a .mvx\n", path); fclose(f); return 1; }
	uint32_t load = be32(h + 4), size = be32(h + 12), bss = be32(h + 16);
	if (load < 0x400 || (uint64_t)load + size + bss > SRAM_SIZE) { fprintf(stderr, "%s: does not fit the SRAM\n", path); fclose(f); return 1; }
	if (fread(M->sram + load, 1, size, f) != size) { fprintf(stderr, "%s: short\n", path); fclose(f); return 1; }
	fclose(f);
	*entry = be32(h + 8); *stack = be32(h + 20);
	return 0;
}

int main(int argc, char **argv)
{
	const char *rom = NULL, *disk = NULL, *sd2 = NULL, *media[2][4] = { { 0 } }, *final_shot = NULL, *wav = NULL, *midi = NULL, *prog = NULL, *prof = NULL;
	int frames = 60, stats = 0, gdb_port = 0, window = 0, scale = 1, frames_given = 0;
	M = calloc(1, sizeof *M);
	M->board = 3;
	M->mhz = 58.0;
	M->vram_penalty = 8;
	for (int i = 1; i < argc; i++) {
		const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
		if (!strcmp(a, "--rom") && v) { rom = v; i++; }
		else if (!strcmp(a, "--disk") && v) { disk = v; i++; }
		else if ((!strcmp(a, "--disk-alt") || !strcmp(a, "--sd2-alt")) && v) {
			int d = a[2] == 's', k = 1;
			while (k < 4 && media[d][k]) k++;
			if (k == 4) { fprintf(stderr, "%s: at most 3\n", a); return 1; }
			media[d][k] = v;
			i++;
		}
		else if (!strcmp(a, "--sd2") && v) { sd2 = v; i++; }
		else if (!strcmp(a, "--blk-latched")) M->med[0].latch = M->med[1].latch = 1;
		else if (!strcmp(a, "--frames") && v) { frames = atoi(v); frames_given = 1; i++; }
#ifdef WITH_SDL
		else if (!strcmp(a, "--window")) window = 1;
		else if (!strcmp(a, "--scale") && v) { scale = atoi(v) < 1 ? 1 : atoi(v); i++; }
#endif
		else if (!strcmp(a, "--mhz") && v) { M->mhz = atof(v); i++; }
		else if (!strcmp(a, "--script") && v) { load_script(v); i++; }
		else if (!strcmp(a, "--shot") && v) {
			ev_t e; memset(&e, 0, sizeof e);
			if (sscanf(v, "%d:%255s", &e.frame, e.file) != 2) { fprintf(stderr, "--shot N:file.png\n"); return 1; }
			e.kind = 's';
			add_ev(e);
			i++;
		}
		else if (!strcmp(a, "--final-shot") && v) { final_shot = v; i++; }
		else if (!strcmp(a, "--stats")) stats = 1;
		else if (!strcmp(a, "--quiet")) M->quiet = 1;
		else if (!strcmp(a, "--no-eot")) M->no_eot = 1;
		else if (!strcmp(a, "--blit-cost") && v) { extern double blit_slow, blit_row_us, blit_op_us; sscanf(v, "%lf,%lf,%lf", &blit_slow, &blit_row_us, &blit_op_us); i++; }
		else if (!strcmp(a, "--rtc-stop") && v) { M->rtc_stop_s = atof(v); i++; }
		else if (!strcmp(a, "--rtc-jump") && v) { if (sscanf(v, "%ld@%lf", &M->rtc_jump_s, &M->rtc_jump_at) != 2) M->rtc_jump_at = 0; i++; }
		else if (!strcmp(a, "--us-tear") && v) { M->us_tear_us = (uint32_t)atoi(v); i++; }
		else if (!strcmp(a, "--rtc-late") && v) { M->rtc_late_us = atof(v) * 1000; i++; }
		else if (!strcmp(a, "--rtc") && v) { M->rtc_at = v; i++; }
		else if (!strcmp(a, "--debug-fifo") && v) { M->dbg_period_us = atof(v) * 1000; i++; }
		else if (!strcmp(a, "--blk-cut") && v) { M->blk_cut = atol(v); i++; }
		else if (!strcmp(a, "--wav") && v) { wav = v; i++; }
		else if (!strcmp(a, "--midi") && v) { midi = v; i++; }
		else if (!strcmp(a, "--midi-pc") && v) { M->midi_pc = fopen(v, "w"); i++; }
		else if (!strcmp(a, "--usb-net") && v) { if (usbnet_set(v)) { fprintf(stderr, "--usb-net HOST:PORT\n"); return 1; } i++; }
		else if (!strcmp(a, "--matrix") && v) { M->matrix_log = fopen(v, "w"); i++; }
		else if (!strcmp(a, "--board") && v) { M->board = (uint16_t)atoi(v); i++; }
		else if (!strcmp(a, "--old-core")) M->old_core = 1;
		else if (!strcmp(a, "--esp-log") && v) { FILE *f = fopen(v, "w"); if (!f) { perror(v); return 1; } esp_set_log(f); i++; }
		else if (!strcmp(a, "--esp-net") && v) { esp_set_net(v); i++; }
		else if (!strcmp(a, "--esp-faults") && v) { esp_set_faults(atoi(v)); i++; }
		else if (!strcmp(a, "--zifi")) zifi_set(1);
		else if (!strcmp(a, "--zifi-net") && v) { zifi_set_net(v); i++; }
		else if (!strcmp(a, "--zifi-faults") && v) { zifi_set_faults(atoi(v)); i++; }
		else if (!strcmp(a, "--zifi-module") && v) { zifi_set_module(v); i++; }
		else if (!strcmp(a, "--zifi-state") && v) { zifi_set_state(atoi(v)); i++; }
		else if (!strcmp(a, "--zifi-log") && v) { FILE *f = fopen(v, "w"); if (!f) { perror(v); return 1; } zifi_set_log(f); i++; }
		else if (!strcmp(a, "--zifi-pcm") && v) { FILE *f = fopen(v, "wb"); if (!f) { perror(v); return 1; } zifi_set_pcm(f); i++; }
		else if (!strcmp(a, "--load") && v) { prog = v; i++; }
		else if (!strcmp(a, "--prof") && v) { prof = v; i++; }
		else if (!strcmp(a, "--prof-cycles") && v) { prof = v; prof_cyc = 1; i++; }
		else if (!strcmp(a, "--prof-task") && v) { prof_task = v; i++; }
		else if (!strcmp(a, "--prof-calls") && v) { prof_fn = (uint32_t)strtoul(v, NULL, 16); i++; }
		else if (!strcmp(a, "--gdb") && v) { gdb_port = atoi(v); i++; }
		else { fprintf(stderr, "usage: see the head of src/emu/main.c\n"); return 1; }
	}
	if (!rom && !prog) { fprintf(stderr, "--rom or --load is required\n"); return 1; }
	FILE *f;
	if (rom) {
		f = fopen(rom, "rb");
		if (!f) { perror(rom); return 1; }
		size_t rn = fread(M->rom, 1, ROM_SIZE, f);
		if (!feof(f) && fgetc(f) != EOF) { fprintf(stderr, "%s: larger than %u bytes\n", rom, ROM_SIZE); return 1; }
		fclose(f);
		(void)rn;
	}
	uint32_t prog_entry = 0, prog_stack = 0;
	if (prog && load_mvx(prog, &prog_entry, &prog_stack)) return 1;
	media[0][0] = disk;
	media[1][0] = sd2 && strcmp(sd2, "none") ? sd2 : NULL;
	M->two_disks = sd2 != NULL;
	for (int d = 0; d < 2; d++)
		for (int k = 0; k < 4; k++) {
			if (!media[d][k]) continue;
			if (!(M->med[d].f[k] = fopen(media[d][k], "r+b"))) { perror(media[d][k]); return 1; }
			if (!k) { M->med[d].present = 1; fseeko(M->med[d].f[0], 0, SEEK_END); M->med[d].sectors = (uint32_t)(ftello(M->med[d].f[0]) / 512); }
		}

	if (prof) { prof_sram = calloc(SRAM_SIZE / 2, 4); prof_rom = calloc(ROM_SIZE / 2, 4); }
	if (prof && prof_fn != 0xFFFFFFFFu) prof_calls = calloc(SRAM_SIZE / 2, 4);
	if (wav) snd_open_wav(wav);
	if (midi) M->midi_out = fopen(midi, "w");
	rtc_init();
	m68k_init();
	m68k_set_cpu_type(M68K_CPU_TYPE_68000);
	machine_reset();
	if (prog) {
		m68k_set_reg(M68K_REG_SR, 0x2700);
		m68k_set_reg(M68K_REG_SP, prog_stack);
		m68k_set_reg(M68K_REG_PC, prog_entry);
	}

	if (gdb_port && gdb_listen(gdb_port)) return 1;
#ifdef WITH_SDL
	if (window && win_open(scale)) return 1;
	if (window && !frames_given) frames = 0x7FFFFFFF;
#else
	(void)window; (void)scale; (void)frames_given;
#endif
	static uint8_t rgb[1024 * 768 * 3];
	uint64_t busy_cycles = 0;
	extern int (*pal_cycles)(void);
	pal_cycles = m68k_cycles_run;
	for (M->frame = 0; M->frame < (uint32_t)frames && !stop_requested; ) {
		for (int i = 0; i < n_evs; i++) {
			if (evs[i].frame != (int)M->frame) continue;
			if (evs[i].kind == 'k') input_key(evs[i].a, evs[i].b);
			if (evs[i].kind == 'm') input_mouse(evs[i].a, evs[i].b, evs[i].c, evs[i].d);
			if (evs[i].kind == 'j') input_joy((unsigned)evs[i].a, (unsigned)evs[i].b);
		}
		int H, V, lt; double lu;
		video_timing(M->mode_live, &H, &V, &lt, &lu);
		double cyc_line = lu * M->mhz, carry = 0;
		M->line_cyc = cyc_line;
		for (M->line = 0; M->line < lt; M->line++) {
			if (M->line == V) {               /* start of vblank: shots of the frame just shown, IRQ */
				for (int i = 0; i < n_evs; i++)
					if (evs[i].kind == 's' && evs[i].frame == (int)M->frame) {
						int w, h;
						video_render(rgb, &w, &h);
						if (png_write(evs[i].file, rgb, w, h)) { perror(evs[i].file); return 1; }
					}
				if (M->shots_n > 0) {         /* "EMU SHOTS": this frame as the program left it */
					int w, h;
					char f[256];
					snprintf(f, sizeof f, "%s_%03d.png", M->shots_prefix, M->shots_k++);
					M->shots_n--;
					video_render(rgb, &w, &h);
					if (png_write(f, rgb, w, h)) { perror(f); return 1; }
				}
				M->irq_stat |= IRQ_VBL;
				machine_update_irq();
			}
			carry += cyc_line;
			int c = (int)carry;
			carry -= c;
			int ran = gdb_port ? gdb_execute(c) : m68k_execute(c);
			M->cycle_base += (uint64_t)ran;
			busy_cycles += (uint64_t)ran;
			machine_poll_events();
			if (stop_requested) break;        /* EOT: not one more instruction (the code after it may restart) */
		}
		video_latch();                        /* end of vblank: registers written in VBL show next frame */
		if (M->glide_trace > 0) {             /* "EMU GLIDE": what was latched, then the next step of the mouse */
			printf("GLIDE %d", M->glide_k++);
			for (int i = 0; i < N_SPR; i++) printf(" S%d %u %d %d %06X", i, M->spr_live[i].ctrl & 1, M->spr_live[i].x, M->spr_live[i].y, M->spr_live[i].base);
			for (int i = 0; i < N_WIN; i++) printf(" W%d %u %d %d", i, M->win_live[i].ctrl & 1, M->win_live[i].x, M->win_live[i].y);
			printf("\n");
			fflush(stdout);
			M->glide_trace--;
		}
		if (M->glide_n > 0) { input_mouse(M->glide_dx, M->glide_dy, M->glide_b, 0); M->glide_n--; }
		M->frame++;
#ifdef WITH_SDL
		if (window) {
			int w, h;
			snd_update();
			video_render(rgb, &w, &h);
			if (!win_frame(rgb, w, h, lt * lu)) break;
		}
#endif
		if (stop_requested) break;
		if (M->wrong_stop && M->frame >= M->wrong_stop) { fprintf(stderr, "emu: stopped after the first WRONG (MALVINA_EMU_STOP_WRONG)\n"); break; }
	}
	if (final_shot) {                         /* the frame shown at the stop (latched registers) */
		int w, h;
		video_render(rgb, &w, &h);
		if (png_write(final_shot, rgb, w, h)) { perror(final_shot); return 1; }
	}
	gdb_finish();
#ifdef WITH_SDL
	if (window) {                             /* the program ended: its last frame stays until the window is closed */
		int w, h, H, V, lt; double lu;
		video_render(rgb, &w, &h);
		video_timing(M->mode_live, &H, &V, &lt, &lu);
		win_ended();
		while (stop_requested && win_frame(rgb, w, h, lt * lu)) { }
		win_close();
	}
#endif
	snd_update();
	snd_close();
	if (prof) prof_write(prof);
	if (stats) {
		fprintf(stderr, "malvina: %u frames, %.1f MHz 68000-eq, %.3f s emulated\n",
		        M->frame, M->mhz, (double)M->cycle_base / M->mhz / 1e6);
		static const char *names[7] = { "", "fill", "copy", "copy_key", "blend", "glyph", "gradv" };
		for (int i = 1; i < 7; i++)
			if (M->blit_px[i])
				fprintf(stderr, "  blit %-8s %10llu px\n", names[i], (unsigned long long)M->blit_px[i]);
	}
	if (M->dbg_lost) fprintf(stderr, "DEBUG FIFO: %llu bytes lost\n", M->dbg_lost);
	if (M->blk_cut < 0) fprintf(stderr, "BLK WRITES %ld\n", M->blk_written);
	return 0;
}

/* SYS.DEBUG 0x04 = stop (called from machine.c through stdout hook) */
void malvina_stop(void) { stop_requested = 1; m68k_end_timeslice(); }
