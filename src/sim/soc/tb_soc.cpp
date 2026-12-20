// Ф2.1: mv_soc (TG68K netlist, SYS / INPUT / BLK in RTL) runs the ROMs of src/sw; the VIDEO / BLIT
// registers, VRAM and the frames come from the emulator's C model (src/emu machine.c / gpu.c), the disk
// from a model of kg_l2_img (slot 0). Frame timing as the emulator: VBL at the first blank line, the
// registers latched at the end of the frame.
//   tb_soc --rom f.rom | --load prog.mvx [--disk img] [--frames N] [--script s] [--final-shot f.png] [--mhz 25] [--frame-div N] [--no-eot] [--wav out.wav]
// Prints SYS.DEBUG; stops on EOT (0x04) or after the frames.
// --load: the .mvx image (sdk/tools/mkmvx.py) put into the SRAM, the ROM = a stub: SSP = the program's
// stack top, PC = F00008: jmp <entry> (what the ROM loader does after reading the file).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include "Vmv_soc.h"
#include "Vmv_soc___024root.h"
#include "verilated.h"
extern "C" {
#include "malvina.h"
unsigned int m68k_read_memory_16(unsigned int a);
void m68k_write_memory_16(unsigned int a, unsigned int v);
}

machine_t *M;
extern "C" void malvina_stop(void) {}
extern "C" void malvina_instr_hook(unsigned int) {}     // the emulator's --prof hook (Musashi calls it)

static Vmv_soc *t;
static uint8_t rtc_ram[256] = { 0x37, 0, 0x45, 0, 0x12, 0, 4, 3, 0x12, 0x26, 0x20, 0x02, 0, 0x80 };  // MCU-set: BCD 24 h
static uint64_t clocks;
static uint8_t *sram;
static double mhz = 25.0;
static FILE *disk;
static uint32_t disk_sectors;
static int stopped, no_eot;   // --no-eot: a program returning to the boot ROM loader
static int frame_div = 1;      // shorter frames (lines) for faster runs: the ROMs only wait for frames

// kg_l2_img model: a request is taken after a few clocks, the data come after LAT clocks
static int sd_state, sd_wait, sd_k, sd_we;
static uint32_t sd_lba;
static uint8_t sd_buf[512];
enum { SD_LAT = 3000 };
static int sd_jitter = getenv("TB_SD_JITTER") != 0;   /* the MCU's latency varies on the board: + 0..96 clocks */
static uint32_t sd_seed = 1;

static void sd_comb()       // inputs that depend on the state before the edge
{
	t->sdc_byte_in_strobe = 0;
	t->sdc_done = 0;
	t->sdc_error = 0;
	t->sdc_busy = sd_state != 0;
	if (sd_state == 2 && !sd_we && sd_wait == 0) {
		t->sdc_byte_in_strobe = 1; t->sdc_byte_addr = sd_k; t->sdc_byte_in_data = sd_buf[sd_k];
	}
	if (sd_state == 2 && sd_we && sd_wait == 0) t->sdc_byte_addr = sd_k < 512 ? sd_k : 511;
	if (sd_state == 3) { t->sdc_done = 1; t->sdc_error = 0; }
}

static void sd_edge(int wout_valid, uint8_t wout)
{
	switch (sd_state) {
	case 0:
		if (t->sdc_rd || t->sdc_wr) {
			sd_we = t->sdc_wr; sd_lba = t->sdc_sector; sd_state = 1; sd_wait = 20;
		}
		break;
	case 1:
		if (--sd_wait == 0) {
			if (!sd_we) { fseek(disk, (long)sd_lba * 512, SEEK_SET); if (fread(sd_buf, 512, 1, disk) != 1) memset(sd_buf, 0, 512); }
			sd_state = 2; sd_wait = SD_LAT; sd_k = 0;
			if (sd_jitter) { sd_seed = sd_seed * 1103515245u + 12345u; sd_wait += (int)((sd_seed >> 16) % 97); }   /* О5.8: TB_SD_JITTER */
		}
		break;
	case 2:
		if (sd_wait > 0) { sd_wait--; break; }
		if (!sd_we) { if (++sd_k == 512) sd_state = 3; }
		else {
			// the byte of address k is read 2 edges after the address is driven here = kg_l2_img
			// OUT_LATENCY 3 (it registers the address first): IMG_OUT_LATENCY(3) of the Mini G top
			if (wout_valid) sd_buf[sd_k - 2] = wout;
			if (++sd_k == 514) { fseek(disk, (long)sd_lba * 512, SEEK_SET); fwrite(sd_buf, 512, 1, disk); fflush(disk); sd_state = 3; }
		}
		break;
	case 3:
		sd_state = 0;
		break;
	}
}

// the tests' console lines, as the emulator takes them (src/emu/machine.c, main.c): "EMU KEYS 4 4u ...",
// "EMU MOUSE dx dy buttons wheel" - into the RTL INPUT ports, one per clock from the next clock on;
// "EMU SHOTS n prefix" - the next n frames at the start of the blanking; "EMU GLIDE n dx dy buttons"
struct pev { char kind; int a, b, c, d; };
static std::vector<pev> pend;
static char dline[1024];
static FILE *mtx_log, *pc_log;
static int dlen;
static int shots_n, shots_k, glide_n, glide_dx, glide_dy, glide_b, glide_k, glide_trace;
static char shots_prefix[200];
static void emu_line(const char *l)
{
	if (!strncmp(l, "EMU KEYS ", 9)) {
		const char *p = l + 9;
		char *e;
		for (long k; (k = strtol(p, &e, 0)), e != p; p = e) {
			int up = *e == 'u';
			if (up) e++;
			pend.push_back({ 'k', (int)k, up, 0, 0 });
		}
	}
	unsigned jl, jr;                // О25: the pads, the buttons, LINK's bytes, 0..40 clocks apart (a byte may come at any clock of a read)
	if (sscanf(l, "EMU JOY %x %x", &jl, &jr) == 2) pend.push_back({ 'j', (int)jl, (int)jr, 0, 0 });
	if (sscanf(l, "EMU BTN %x", &jl) == 1) pend.push_back({ 'b', (int)jl, 0, 0, 0 });
	static uint32_t rnd = 1;
	for (int k = 0; k < 2; k++) {
		if (strncmp(l, k ? "EMU SER " : "EMU MIDI ", k ? 8 : 9)) continue;
		const char *p = l + (k ? 8 : 9);
		char *e;
		for (long v; (v = strtol(p, &e, 16)), e != p; p = e) {
			rnd = rnd * 1103515245 + 12345;
			for (uint32_t g = (rnd >> 16) % 41; g; g--) pend.push_back({ 'w', 0, 0, 0, 0 });
			pend.push_back({ k ? 's' : 'i', (int)v, 0, 0, 0 });
		}
	}
	int n, a, b, c;
	if (sscanf(l, "EMU SHOTS %d %199s", &n, shots_prefix) == 2) { shots_n = n; shots_k = 0; }
	if (sscanf(l, "EMU GLIDE %d %d %d %d", &n, &a, &b, &c) == 4) { glide_n = n; glide_dx = a; glide_dy = b; glide_b = c; glide_k = 0; glide_trace = n + 3; }
	int w;
	if (sscanf(l, "EMU MOUSE %d %d %d %d", &a, &b, &c, &w) == 4) pend.push_back({ 'm', a, b, c, w });
}

// external request ports: answered after a few clocks
static int vr_wait, gr_wait;
// Д0: the real mv_gpu bridges (run_disp.sh ... pal): TB_GIO=2 TB_VRAM=3; the defaults are slower (older tests' timing)
static int gio_lat = getenv("TB_GIO") ? atoi(getenv("TB_GIO")) : 3, vram_lat = getenv("TB_VRAM") ? atoi(getenv("TB_VRAM")) : 4;

static FILE *prof;
static unsigned long we_moves;
// --wav: the SND output (snd_l / snd_r) once a 48 kHz tick (mv_snd's accumulator followed here): the frame before it
static FILE *wav;
static uint32_t wav_frames, wav_acc;
static void wav_header()
{
	uint32_t data = wav_frames * 4, riff = 36 + data;
	uint8_t h[44] = { 'R','I','F','F', 0,0,0,0, 'W','A','V','E', 'f','m','t',' ', 16,0,0,0, 1,0, 2,0,
		0x80,0xBB,0,0, 0x00,0xEE,0x02,0, 4,0, 16,0, 'd','a','t','a', 0,0,0,0 };
	for (int i = 0; i < 4; i++) { h[4 + i] = (uint8_t)(riff >> 8 * i); h[40 + i] = (uint8_t)(data >> 8 * i); }
	fseek(wav, 0, SEEK_SET);
	fwrite(h, 1, 44, wav);
	fseek(wav, 0, SEEK_END);
}
static void tick()
{
	if (wav) {
		if (t->rst) wav_acc = 0;
		else if (wav_acc >= 24952) {
			uint16_t l = (uint16_t)t->snd_l, r = (uint16_t)t->snd_r;
			uint8_t b[4] = { (uint8_t)l, (uint8_t)(l >> 8), (uint8_t)r, (uint8_t)(r >> 8) };
			fwrite(b, 1, 4, wav);
			wav_frames++;
			wav_acc = wav_acc + 48 - 25000;
		} else wav_acc += 48;
	}
	// combinational inputs from the outputs before the edge (registers only: valid after the last edge)
	t->sram_rdata = (uint16_t)(sram[(t->sram_addr * 2) & (SRAM_SIZE - 2)] << 8 | sram[(t->sram_addr * 2 + 1) & (SRAM_SIZE - 1)]);
	sd_comb();
	t->vram_ack = 0; t->gio_ack = 0;
	if (t->vram_req) {
		if (vr_wait == 0) vr_wait = vram_lat;
		else if (--vr_wait == 0) {
			uint32_t a = t->vram_addr & (VRAM_SIZE - 2);
			if (t->vram_we) {
				if (t->vram_be & 2) M->vram[a] = (uint8_t)(t->vram_wdata >> 8);
				if (t->vram_be & 1) M->vram[a + 1] = (uint8_t)t->vram_wdata;
			} else t->vram_rdata = (uint16_t)(M->vram[a] << 8 | M->vram[a + 1]);
			t->vram_ack = 1;
		}
	}
	if (t->gio_req) {
		if (gr_wait == 0) gr_wait = gio_lat;
		else if (--gr_wait == 0) {
			uint32_t a = 0xE10000u + t->gio_addr;
			M->cycle_base = (uint64_t)((double)clocks * M->mhz / mhz);
			if (t->gio_we) m68k_write_memory_16(a, t->gio_wdata);
			else t->gio_rdata = (uint16_t)m68k_read_memory_16(a);
			t->gio_ack = 1;
		}
	}
	// О5.8: the board's /WE is a flip-flop on the falling edge (karabas_minig_top.v): low from the middle of
	// this clock to the middle of the next if it samples a write here; the SRAM address must not move under it
	int we_pin = t->sram_cyc && t->sram_we && !t->sram_last;
	uint32_t we_addr = t->sram_addr;
	t->clk = 0; t->eval();
	int wout_valid = sd_state == 2 && sd_we && sd_wait == 0 && sd_k >= 2;
	uint8_t wout = t->sdc_byte_out_data;
	// SRAM write at the end of its access
	if (t->sram_cyc && t->sram_we && t->sram_last) {
		uint32_t a = (t->sram_addr * 2) & (SRAM_SIZE - 2);
		if (t->sram_be & 2) sram[a] = (uint8_t)(t->sram_wdata >> 8);
		if (t->sram_be & 1) sram[a + 1] = (uint8_t)t->sram_wdata;
	}
	int rtc_a = t->rtc_a, rtc_w = !t->rtc_wr_n, rtc_d = t->rtc_di;
	t->clk = 1; t->eval();
	if (we_pin && t->sram_addr != we_addr) {
		if (we_moves++ < 5) fprintf(stderr, "tb_soc: SRAM address %06x -> %06x under /WE low (clock %llu, dma %d)\n",
		                            we_addr * 2, t->sram_addr * 2, (unsigned long long)clocks, t->rootp->mv_soc__DOT__dma_own);
	}
	sd_edge(wout_valid, wout);
	// kg_mcu_rtc: 256 x 8, the core writes with rtc_wr_n low, rtc_do a clock after rtc_a
	if (rtc_w) rtc_ram[rtc_a] = (uint8_t)rtc_d;
	t->rtc_do = rtc_ram[rtc_a];
	if (t->mtx_wr && mtx_log) fprintf(mtx_log, "%02X %04X\n", t->mtx_cmd >> 16, t->mtx_cmd & 0xFFFF);
	if (t->pc_wr && pc_log) fprintf(pc_log, "%02X\n", t->pc_d);
	if (t->reload && !stopped) { printf("EMU RELOAD\n"); stopped = 1; }
	if (t->dbg_wr) {
		if (t->dbg_data == 4 && !no_eot) stopped = 1;
		else {
			putchar(t->dbg_data); fflush(stdout);
			if (t->dbg_data == '\n') { dline[dlen] = 0; emu_line(dline); dlen = 0; }
			else if (dlen < (int)sizeof dline - 1) dline[dlen++] = (char)t->dbg_data;
		}
	}
	clocks++;
	if (prof && (clocks & 63) == 0) fprintf(prof, "%x\n", t->rootp->mv_soc__DOT__prof_pc);
}

struct ev_t { int frame; char kind; int a, b, c, d; };

int main(int argc, char **argv)
{
	const char *rom = 0, *dpath = 0, *script = 0, *shot = 0, *prog = 0;
	int frames = 60;
	for (int i = 1; i < argc; i += 2) {
		if (!strcmp(argv[i], "--no-eot")) { no_eot = 1; i--; continue; }   // a flag without a value
		if (i + 1 >= argc) break;
		if (!strcmp(argv[i], "--rom")) rom = argv[i + 1];
		else if (!strcmp(argv[i], "--load")) prog = argv[i + 1];
		else if (!strcmp(argv[i], "--disk")) dpath = argv[i + 1];
		else if (!strcmp(argv[i], "--frames")) frames = atoi(argv[i + 1]);
		else if (!strcmp(argv[i], "--script")) script = argv[i + 1];
		else if (!strcmp(argv[i], "--final-shot")) shot = argv[i + 1];
		else if (!strcmp(argv[i], "--mhz")) mhz = atof(argv[i + 1]);
		else if (!strcmp(argv[i], "--frame-div")) frame_div = atoi(argv[i + 1]);
		else if (!strcmp(argv[i], "--wav")) { wav = fopen(argv[i + 1], "wb"); if (wav) wav_header(); }
	}
	if (getenv("TB_PROF")) prof = fopen(getenv("TB_PROF"), "w");
	M = (machine_t *)calloc(1, sizeof *M);
	M->mhz = mhz; M->quiet = 1;
	sram = (uint8_t *)calloc(1, SRAM_SIZE);
	std::vector<ev_t> evs;
	if (script) {
		FILE *f = fopen(script, "r");
		char l[256];
		while (fgets(l, sizeof l, f)) {
			ev_t e = {}; char w[16], u[16];
			if (l[0] == '#') continue;
			if (sscanf(l, "%d key %15s %d", &e.frame, u, &e.a) == 3) { e.kind = 'k'; e.b = !strcmp(u, "up"); evs.push_back(e); }
			else if (sscanf(l, "%d mouse %d %d %d %d", &e.frame, &e.a, &e.b, &e.c, &e.d) >= 4) { e.kind = 'm'; evs.push_back(e); }
			(void)w;
		}
		fclose(f);
	}
	t = new Vmv_soc;
	t->rst = 1; t->rst_img = 1;
	t->hw_id = 3; t->build = 0x454D554C41544F52ull;     // "EMULATOR", as the emulator
	if (getenv("TB_MTX")) mtx_log = fopen(getenv("TB_MTX"), "w");
	if (getenv("TB_PC")) pc_log = fopen(getenv("TB_PC"), "w");
	t->uart_rx = 1; t->spi_miso = 1; t->ft_busy = 0;   // NET: an idle line, no ESP32
	// the boot ROM through the loader port
	uint8_t rb[32768] = { 0 };
	size_t rn = 0;
	if (rom) {
		FILE *f = fopen(rom, "rb");
		if (!f) { perror(rom); return 1; }
		rn = fread(rb, 1, sizeof rb, f);
		fclose(f);
	} else if (prog) {
		FILE *f = fopen(prog, "rb");
		uint8_t h[32];
		if (!f || fread(h, 1, 32, f) != 32 || memcmp(h, "MVX1", 4)) { fprintf(stderr, "%s: not a .mvx\n", prog); return 1; }
		auto be = [&](int o) { return (uint32_t)h[o] << 24 | (uint32_t)h[o + 1] << 16 | (uint32_t)h[o + 2] << 8 | h[o + 3]; };
		uint32_t load = be(4), entry = be(8), size = be(12), stack = be(20);
		if (load + size > SRAM_SIZE || fread(sram + load, 1, size, f) != size) { fprintf(stderr, "%s: bad image\n", prog); return 1; }
		fclose(f);
		const uint8_t stub[14] = { (uint8_t)(stack >> 24), (uint8_t)(stack >> 16), (uint8_t)(stack >> 8), (uint8_t)stack,
			0x00, 0xF0, 0x00, 0x08, 0x4E, 0xF9, (uint8_t)(entry >> 24), (uint8_t)(entry >> 16), (uint8_t)(entry >> 8), (uint8_t)entry };
		memcpy(rb, stub, sizeof stub);
		rn = sizeof stub;
	} else { fprintf(stderr, "--rom or --load\n"); return 1; }
	for (size_t i = 0; i < (rn + 1) / 2; i++) {
		t->rom_we = 1; t->rom_addr = (uint16_t)i; t->rom_data = (uint16_t)(rb[2 * i] << 8 | rb[2 * i + 1]);
		tick();
	}
	t->rom_we = 0;
	memcpy(M->rom, rb, sizeof rb);
	tick(); tick();
	t->rst = 0; t->rst_img = 0;
	if (dpath) {
		disk = fopen(dpath, "r+b");
		fseek(disk, 0, SEEK_END);
		disk_sectors = (uint32_t)(ftell(disk) / 512);
		t->img_mounted = 1; t->img_size = (uint64_t)disk_sectors * 512; tick(); t->img_mounted = 0;
	}
	static uint8_t rgb[1024 * 768 * 3];
	uint32_t frame;
	for (frame = 0; frame < (uint32_t)frames && !stopped; frame++) {
		for (auto &e : evs) {
			if (e.frame != (int)frame) continue;
			if (e.kind == 'k') { t->kbd_wr = 1; t->kbd_code = e.a; t->kbd_up = e.b; tick(); t->kbd_wr = 0; }
			if (e.kind == 'm') {
				t->ms_wr = 1; t->ms_dx = (uint16_t)e.a; t->ms_dy = (uint16_t)e.b; t->ms_btn = e.c; t->ms_wheel = (uint16_t)e.d;
				tick(); t->ms_wr = 0;
			}
		}
		int H, V, lt; double lu;
		video_timing(M->mode_live, &H, &V, &lt, &lu);
		double carry = 0;
		for (M->line = 0; M->line < lt && !stopped; M->line++) {
			if (M->line == V) {
				if (shots_n > 0) {      // "EMU SHOTS": this frame as the program left it (as the emulator)
					int w, h;
					char f[256];
					snprintf(f, sizeof f, "%s_%03d.png", shots_prefix, shots_k++);
					shots_n--;
					video_render(rgb, &w, &h);
					png_write(f, rgb, w, h);
				}
				t->vbl = 1; tick(); t->vbl = 0;
			}
			carry += lu * mhz / frame_div;
			int c = (int)carry; carry -= c;
			for (int k = 0; k < c && !stopped; k++) {
				M->line_pos = (double)k / c;
				if (!pend.empty()) {    // the tests' input, one event a clock
					pev e = pend.front();
					pend.erase(pend.begin());
					if (e.kind == 'k') { t->kbd_wr = 1; t->kbd_code = e.a; t->kbd_up = e.b; }
					else if (e.kind == 'j') { t->joy_l = e.a; t->joy_r = e.b; t->joy_wr = 1; }
					else if (e.kind == 'b') t->btns = e.a;
					else if (e.kind == 'i' || e.kind == 's') {
						if (!(e.kind == 'i' ? t->midi_ready : t->ser_ready)) { pend.insert(pend.begin(), e); tick(); continue; }
						if (e.kind == 'i') { t->midi_d = e.a; t->midi_wr = 1; } else { t->ser_d = e.a; t->ser_wr = 1; }
					} else if (e.kind == 'm') { t->ms_wr = 1; t->ms_dx = (uint16_t)e.a; t->ms_dy = (uint16_t)e.b; t->ms_btn = e.c; t->ms_wheel = (uint16_t)e.d; }
					tick();
					t->kbd_wr = 0; t->ms_wr = 0; t->joy_wr = 0; t->midi_wr = 0; t->ser_wr = 0;
					continue;
				}
				tick();
				if ((k & 255) == 0) {           // blitter end from the model
					int was = M->blit_busy;
					M->cycle_base = (uint64_t)((double)clocks * M->mhz / mhz);
					machine_poll_events();
					if (was && !M->blit_busy) { t->blit_done = 1; tick(); t->blit_done = 0; }
				}
			}
		}
		video_latch();
		if (glide_trace > 0) {          // "EMU GLIDE": what was latched, then the next step of the mouse
			printf("GLIDE %d", glide_k++);
			for (int i = 0; i < N_SPR; i++) printf(" S%d %u %d %d %06X", i, M->spr_live[i].ctrl & 1, M->spr_live[i].x, M->spr_live[i].y, M->spr_live[i].base);
			for (int i = 0; i < N_WIN; i++) printf(" W%d %u %d %d", i, M->win_live[i].ctrl & 1, M->win_live[i].x, M->win_live[i].y);
			printf("\n");
			fflush(stdout);
			glide_trace--;
		}
		if (glide_n > 0) { pend.push_back({ 'm', glide_dx, glide_dy, glide_b, 0 }); glide_n--; }
	}
	if (shot) {
		int w, h;
		video_render(rgb, &w, &h);
		png_write(shot, rgb, w, h);
	}
	fprintf(stderr, "tb_soc: %u frames, %llu clocks (%.3f s at %.0f MHz)%s\n", frame, (unsigned long long)clocks,
	        clocks / mhz / 1e6, mhz, stopped ? ", EOT" : "");
	if (we_moves) fprintf(stderr, "tb_soc: the SRAM address moved under /WE low %lu times\n", we_moves);
	if (wav) { wav_header(); fclose(wav); }
	return 0;
}
