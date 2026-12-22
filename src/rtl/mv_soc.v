// Malvina SoC without the GPU (docs/HW.md): TG68K (68000), SRAM, boot ROM (BRAM, OVL), SYS, INPUT, BLK,
// autovector interrupts; the VRAM window and the VIDEO / BLIT registers go out on two request ports.
// One clock (the CPU clock). Verilog-2001 for XST.
//
// Bus: an access of TG68K (busstate != 01 and no skipFetch) is decoded from addr_out and ends with clkena:
//   SRAM, ROM, SYS / INPUT / BLK, unmapped: after WAIT clocks (2: the address in clock 1, the data
//     registered at its end, taken in clock 2);
//   VRAM window, VIDEO / BLIT: a request held until ack (data with ack), then clkena the next clock.
// BLK moves sectors between the image (kg_l2_img sdc_* side, slot 0) and SRAM by DMA: the CPU waits
// (clkena 0) between its accesses while the DMA owns the SRAM.
module mv_soc #(
	parameter CLK_MHZ = 25,          // for the microsecond counter
	parameter WAIT = 2               // clocks per SRAM / ROM / register access (2 or 3)
) (
	input             clk,
	input             rst,
	input             rst_img,       // power-on reset only: the mounted disk outlives a reset of the machine

	// SRAM (4 MB x 16): address / write data valid for the whole access, sram_rdata registered here
	output     [20:0] sram_addr,     // word address
	output     [15:0] sram_wdata,
	input      [15:0] sram_rdata,
	output            sram_we,       // write this access (the top shapes the pulse)
	output      [1:0] sram_be,       // [1] upper byte (even address), [0] lower
	output            sram_cyc,      // an access is in progress
	output            sram_last,     // its last clock (write strobe end)

	// boot ROM loader (32 KB, words)
	input             rom_we,
	input      [13:0] rom_addr,
	input      [15:0] rom_data,

	// VRAM window (byte address in VRAM, 25 bits)
	output reg        vram_req,
	output reg        vram_we,
	output reg [24:0] vram_addr,
	output reg [15:0] vram_wdata,
	output reg  [1:0] vram_be,
	input             vram_ack,
	input      [15:0] vram_rdata,

	// VIDEO (E1xxxx) and BLIT (E2xxxx) registers: offset from E10000, words
	output reg        gio_req,
	output reg        gio_we,
	output reg [16:0] gio_addr,      // byte offset from E10000 (even)
	output reg [15:0] gio_wdata,
	input             gio_ack,
	input      [15:0] gio_rdata,

	// events of the display / GPU (one clock each)
	input             vbl,           // start of vblank: FRAME + 1, IRQ VBL
	input             blit_done,     // IRQ BLIT

	// input (one clock each)
	input             kbd_wr,
	input       [7:0] kbd_code,      // USB HID usage
	input             kbd_up,
	input             ms_wr,
	input      [15:0] ms_dx,
	input      [15:0] ms_dy,
	input       [2:0] ms_btn,
	input      [15:0] ms_wheel,

	// BLK: the image of slot 0 (kg_l2_img)
	input             img_mounted,   // one clock with img_size (0 = ejected)
	input      [40:0] img_size,      // bytes
	output reg        sdc_rd,
	output reg        sdc_wr,
	output reg [31:0] sdc_sector,
	input             sdc_busy,
	input             sdc_done,
	input             sdc_error,
	input             sdc_byte_in_strobe,
	input       [8:0] sdc_byte_addr,
	input       [7:0] sdc_byte_in_data,
	output      [7:0] sdc_byte_out_data,   // kg_l2_img OUT_LATENCY 3 (two registers after sdc_byte_addr)

	// debug console (SYS.DEBUG)
	// SND / MIDI (mv_snd inside), RTC (kg_mcu2 / kg_mcu_rtc: the MC146818 registers; rtc_do a clock after rtc_a)
	output signed [15:0] snd_l,
	output signed [15:0] snd_r,
	output            midi_tx,
	input             i2s_bck,             // the ESP32's sound (Н2.1, I2S 44.1 kHz; async pins, mv_snd samples them)
	input             i2s_lrck,
	input             i2s_dat,
	output      [7:0] rtc_a,
	output      [7:0] rtc_di,
	output            rtc_cs,
	output            rtc_wr_n,
	input       [7:0] rtc_do,

	// NET (mv_net inside): the ESP8266 UART, the ESP32 SPI on the FT bus (ft_busy: the MCU owns it)
	input             uart_rx,
	output            uart_tx,
	output            uart_cts,
	input             ft_busy,
	output            spi_cs_n,
	output            spi_sck,
	output            spi_mosi,
	input             spi_miso,

	output reg        dbg_wr,
	output reg  [7:0] dbg_data,

	// the pads {Mode Z Y X C B A Start Right Left Down Up, connected}, the buttons, the board (kg_mcu2); LINK (mv_io)
	input      [15:0] joy_l,
	input      [15:0] joy_r,
	input             joy_wr,
	input       [5:0] btns,
	input       [7:0] hw_id,
	input      [63:0] build,         // ASCII
	input       [7:0] midi_d,
	input             midi_wr,
	output            midi_ready,
	output      [7:0] pc_d,
	output            pc_wr,
	input             pc_full,
	input       [7:0] ser_d,
	input             ser_wr,
	output            ser_ready,
	input             dbg_full,
	output     [23:0] mtx_cmd,
	output            mtx_wr,
	output            reload
);

// ------------------------------------------------------------------ CPU
wire [31:0] a32;
wire [15:0] dw;
wire        n_wr, n_uds, n_lds, skip;
wire  [1:0] bs;
reg  [15:0] di;
reg         ce;
reg   [2:0] ipl_n;

// the generics of the 68000; the Verilator netlist (src/rtl/tg68k/gen_verilog.sh) has them built in
TG68KdotC_Kernel
`ifndef TG68_NETLIST
#(
	.SR_Read(0), .VBR_Stackframe(0), .extAddr_Mode(0), .MUL_Mode(0), .DIV_Mode(0),
	.BitField(0), .BarrelShifter(0), .MUL_Hardware(1)
)
`endif
cpu (
	.clk(clk), .nReset(!rst), .clkena_in(ce), .data_in(di), .IPL(ipl_n), .IPL_autovector(1'b1),
	.berr(1'b0), .CPU(2'b00),
	.addr_out(a32), .data_write(dw), .nWr(n_wr), .nUDS(n_uds), .nLDS(n_lds), .busstate(bs),
	.longword(), .nResetOut(), .FC(), .clr_berr(), .skipFetch(skip), .regin_out(), .CACR_out(), .VBR_out()
);

wire [23:0] a = a32[23:0];
`ifdef TG68_NETLIST
// simulation: the address of the last instruction fetch (src/sim/soc profile)
reg [23:0] prof_pc /*verilator public_flat_rd*/;
always @(posedge clk) if (bs == 2'b00 && ce) prof_pc <= a;
`endif
wire        acc = bs != 2'b01 && !skip;       // a bus cycle
wire        wr = bs == 2'b11;

// regions
reg  ovl;
wire r_sram  = a[23:22] == 2'b00;
wire r_rom   = a[23:16] == 8'hF0 && a[15] == 1'b0 || r_sram && ovl && a[21:15] == 7'd0 && !wr;
wire r_vram  = a[23:22] == 2'b10;
wire r_gio   = a[23:20] == 4'hE && (a[19:16] == 4'h1 || a[19:16] == 4'h2);
wire r_sys   = a[23:12] == 12'hE00;
wire r_inp   = a[23:12] == 12'hE01;
wire r_blk   = a[23:12] == 12'hE02;
wire r_snd   = a[23:12] == 12'hE03;
wire r_rtc   = a[23:12] == 12'hE04;
wire r_net   = a[23:12] == 12'hE05;
wire r_lnk   = a[23:12] == 12'hE06;
wire r_ext   = r_vram || r_gio;
wire r_sramw = r_sram && !r_rom;               // SRAM proper (OVL reads go to the ROM)

// ------------------------------------------------------------------ bus timing
// О7.1: the SND voices' word reads (mv_snd mem_req): 2 clocks like a BLK word, between the CPU's accesses, before BLK
// (BLK gives the SRAM back at a word's end while they want it: a voice must have its words within its frame)
wire        snd_req;
wire [20:0] snd_maddr;
reg         snd_own, snd_ph, snd_ack;
reg  [15:0] snd_mq;
wire        snd_want = snd_req && !snd_own && !snd_ack;
reg  [1:0] cnt;
reg        dma_own;
reg        ext_issued, ext_done;
reg [15:0] ext_q;
// О5.8: the DMA takes the SRAM between the CPU's accesses, never in the first clock of a CPU write: the board's
// /WE goes low in the middle of that clock (karabas_minig_top.v), and the address must not move under it
// (it did: random writes all over the SRAM while the disk worked)
wire       dma_may = cnt == 2'd0 && !ext_issued && !(acc && wr && r_sramw);
wire       net_wait;                            // NET: SPI_DATA / SPI_DATA16 while a transfer runs
wire       fixed_end = cnt == (r_rtc ? WAIT : WAIT - 1) && !net_wait;   // RTC: + 1 clock (rtc_do a clock after rtc_a)

always @* begin
	if (dma_own || snd_own) ce = 1'b0;
	else if (!acc) ce = 1'b1;
	else if (r_ext) ce = ext_done;
	else ce = fixed_end;
end

always @(posedge clk) begin
	if (rst || dma_own || snd_own || !acc || r_ext) cnt <= 2'd0;
	else if (net_wait) cnt <= cnt;
	else cnt <= fixed_end ? 2'd0 : cnt + 2'd1;
end

// ------------------------------------------------------------------ ROM
reg [15:0] rom [0:16383];
reg [15:0] rom_q;
always @(posedge clk) begin
	if (rom_we) rom[rom_addr] <= rom_data;
	rom_q <= rom[a[14:1]];
end

// ------------------------------------------------------------------ SRAM (CPU or DMA)
reg [15:0] sram_q;
always @(posedge clk) sram_q <= sram_rdata;
reg  [20:0] dma_addr;
reg   [7:0] dma_k;               // word of the sector
reg   [7:0] sbq_hi, sbq_lo;      // the buffer word of dma_k
reg         dma_we, dma_cyc;
reg         dma_ph;          // DMA word clock 0 / 1
assign sram_addr  = snd_own ? snd_maddr : dma_own ? dma_addr : a[21:1];
assign sram_wdata = dma_own ? {sbq_hi, sbq_lo} : dw;      // DMA: the buffer word of dma_k, valid in clock 1
assign sram_we    = snd_own ? 1'b0 : dma_own ? dma_we : wr && r_sramw;
assign sram_be    = snd_own || dma_own ? 2'b11 : {!n_uds, !n_lds};
assign sram_cyc   = snd_own ? 1'b1 : dma_own ? dma_cyc : acc && r_sramw;
assign sram_last  = snd_own ? snd_ph : dma_own ? dma_ph : fixed_end;

always @(posedge clk) begin
	snd_ack <= 1'b0;
	if (rst) begin
		snd_own <= 1'b0; snd_ph <= 1'b0;
	end else if (!snd_own) begin
		if (snd_want && dma_may && !dma_own) begin snd_own <= 1'b1; snd_ph <= 1'b0; end
	end else begin
		snd_ph <= 1'b1;
		if (snd_ph) begin snd_own <= 1'b0; snd_ph <= 1'b0; snd_ack <= 1'b1; snd_mq <= sram_q; end   // sram_q: the word of clock 0
	end
end

// ------------------------------------------------------------------ SYS
localparam IRQ_INPUT = 0, IRQ_BLK = 1, IRQ_VBL = 2, IRQ_BLIT = 3, IRQ_TIMER = 4, IRQ_SND = 5, IRQ_NET = 6, IRQ_LINK = 7;
reg  [7:0] irq_stat, irq_mask;
reg [31:0] timer_us, timer_left, us, frame;
reg [15:0] us_lo, frame_lo, timer_hi;   // long registers: low words latched by the high-word read / write
reg  [7:0] us_pre;
reg  [2:0] vram_bank;
wire       us_tick = us_pre == CLK_MHZ - 1;
wire       at_end = ce && acc;                 // the clock that ends this access
wire       io_wr = at_end && wr;
wire       io_rd = at_end && !wr;
wire       timer_ev = us_tick && timer_us != 32'd0 && timer_left <= 32'd1;
reg        raise_blk;
wire       snd_irq;
wire       net_irq;
wire       lnk_irq;
reg  [5:0] btns_was;
wire [7:0] irq_set = {lnk_irq, net_irq, snd_irq, timer_ev, blit_done, vbl, raise_blk, kbd_wr || ms_wr || joy_wr || btns != btns_was};
wire [7:0] irq_clr = io_wr && r_sys && a[11:0] == 12'h008 && !n_uds && !n_lds ? dw[7:0] : 8'd0;

// interrupt level: the highest pending source
wire [7:0] pend = irq_stat & irq_mask;
always @(posedge clk)
	ipl_n <= ~(pend[IRQ_TIMER] || pend[IRQ_SND] ? 3'd6 : pend[IRQ_BLIT] ? 3'd5 : pend[IRQ_VBL] ? 3'd4 :
	           pend[IRQ_BLK] || pend[IRQ_NET] || pend[IRQ_LINK] ? 3'd3 : pend[IRQ_INPUT] ? 3'd2 : 3'd0);

// ------------------------------------------------------------------ SND / MIDI, RTC
wire [15:0] snd_q;
mv_snd snd (
	.clk(clk), .rst(rst),
	.reg_we(io_wr && r_snd && !n_uds && !n_lds && a[11:9] == 3'd0), .reg_a(a[8:1]), .reg_d(dw), .reg_q(snd_q),
	.irq(snd_irq), .out_l(snd_l), .out_r(snd_r), .midi_tx(midi_tx),
	.mem_req(snd_req), .mem_addr(snd_maddr), .mem_ack(snd_ack), .mem_q(snd_mq), .busy(),
	.step_on(), .step_v(), .i2s_bck(i2s_bck), .i2s_lrck(i2s_lrck), .i2s_dat(i2s_dat), .esp_new()
);
wire [15:0] net_q;
wire        net_spi_wait;
mv_net net (
	.clk(clk), .rst(rst),
	.reg_we(io_wr && r_net && !n_uds && !n_lds && a[11:5] == 7'd0), .reg_rd(io_rd && r_net && a[11:5] == 7'd0),
	.reg_a(a[4:1]), .reg_d(dw), .reg_q(net_q), .irq(net_irq), .spi_wait(net_spi_wait),
	.uart_rx(uart_rx), .uart_tx(uart_tx), .uart_cts(uart_cts),
	.ft_busy(ft_busy), .spi_cs_n(spi_cs_n), .spi_sck(spi_sck), .spi_mosi(spi_mosi), .spi_miso(spi_miso)
);
wire [15:0] lnk_q;
mv_io link (
	.clk(clk), .rst(rst),
	.reg_we(io_wr && r_lnk && !n_uds && !n_lds && a[11:5] == 7'd0), .reg_rd(io_rd && r_lnk && a[11:5] == 7'd0),
	.reg_a(a[4:1]), .reg_d(dw), .reg_q(lnk_q), .irq(lnk_irq),
	.midi_d(midi_d), .midi_wr(midi_wr), .midi_ready(midi_ready), .pc_d(pc_d), .pc_wr(pc_wr), .pc_full(pc_full),
	.ser_d(ser_d), .ser_wr(ser_wr), .ser_ready(ser_ready), .dbg_full(dbg_full),
	.mtx_cmd(mtx_cmd), .mtx_wr(mtx_wr), .reload(reload)
);
assign net_wait = acc && r_net && a[11:5] == 7'd0 && (a[4:1] == 4'd8 || a[4:1] == 4'd9) && net_spi_wait;
assign rtc_a = a[8:1];
assign rtc_di = dw[7:0];
assign rtc_cs = r_rtc && acc;
assign rtc_wr_n = !(io_wr && r_rtc && !n_lds);

// ------------------------------------------------------------------ INPUT
reg [15:0] kfifo [0:15];
reg  [3:0] k_head;
reg  [4:0] k_count;
reg [15:0] ms_x, ms_y, ms_w;
reg  [2:0] ms_b;
wire       kbd_pop = io_rd && r_inp && a[11:0] == 12'h002 && k_count != 5'd0;

// ------------------------------------------------------------------ BLK
reg [31:0] b_lba, b_addr, b_sectors;
reg [15:0] b_count;
reg        b_busy, b_err, b_disk;

// the disk of the MCU (a mount comes as a one-clock pulse): kept over a reset of the machine
always @(posedge clk) begin
	if (rst_img) begin
		b_disk <= 1'b0; b_sectors <= 32'd0;
	end else if (img_mounted) begin
		b_disk <= img_size != 41'd0;
		b_sectors <= img_size[40:9];
	end
end

// register reads (decoded in the access, registered at the end of each clock)
reg [15:0] io_mux;
always @* begin
	io_mux = 16'hFFFF;
	if (r_sys) case (a[11:0])
		12'h000: io_mux = 16'h4D56;
		12'h002: io_mux = 16'h0001;
		12'h004: io_mux = {15'd0, ovl};
		12'h008: io_mux = {8'd0, irq_stat};
		12'h00A: io_mux = {8'd0, irq_mask};
		12'h00C: io_mux = timer_us[31:16];
		12'h00E: io_mux = timer_us[15:0];
		12'h010: io_mux = us[31:16];          // the high word latches the low word (us_lo)
		12'h012: io_mux = us_lo;
		12'h014: io_mux = frame[31:16];
		12'h016: io_mux = frame_lo;
		12'h01A: io_mux = 16'h007F;           // FEATURES; FFFF on the cores before it
		12'h01C: io_mux = {8'd0, hw_id};
		12'h020: io_mux = build[63:48];
		12'h022: io_mux = build[47:32];
		12'h024: io_mux = build[31:16];
		12'h026: io_mux = build[15:0];
		default: ;
	endcase
	if (r_snd) io_mux = a[11:9] == 3'd0 ? snd_q : 16'd0;
	if (r_rtc) io_mux = a[11:9] == 3'd0 ? {8'd0, rtc_do} : 16'hFFFF;
	if (r_net) io_mux = a[11:5] == 7'd0 ? net_q : 16'd0;
	if (r_lnk) io_mux = a[11:5] == 7'd0 ? lnk_q : 16'd0;
	if (r_inp) case (a[11:0])
		12'h000: io_mux = {11'd0, k_count};
		12'h002: io_mux = k_count != 5'd0 ? kfifo[k_head] : 16'd0;
		12'h004: io_mux = ms_x;
		12'h006: io_mux = ms_y;
		12'h008: io_mux = {13'd0, ms_b};
		12'h00A: io_mux = ms_w;
		12'h00C: io_mux = joy_l;
		12'h00E: io_mux = joy_r;
		12'h010: io_mux = {10'd0, btns};
		default: ;
	endcase
	if (r_blk) case (a[11:0])
		12'h000: io_mux = b_lba[31:16];
		12'h002: io_mux = b_lba[15:0];
		12'h004: io_mux = b_addr[31:16];
		12'h006: io_mux = b_addr[15:0];
		12'h008: io_mux = b_count;
		12'h00C: io_mux = {13'd0, b_disk, b_err, b_busy};
		12'h010: io_mux = b_sectors[31:16];
		12'h012: io_mux = b_sectors[15:0];
		default: ;
	endcase
	// VIDEO.VRAM_BANK lives here too (the CPU window); the GPU sees the write as well
	if (a[23:0] == 24'hE10008) io_mux = {13'd0, vram_bank};
end
reg [15:0] io_q;
always @(posedge clk) io_q <= io_mux;

// CPU data in
always @* begin
	if (r_ext && a[23:0] != 24'hE10008) di = ext_q;
	else if (r_rom) di = rom_q;
	else if (r_sramw) di = sram_q;
	else di = io_q;
end

// ------------------------------------------------------------------ external requests
always @(posedge clk) begin
	if (rst) begin
		vram_req <= 1'b0; gio_req <= 1'b0;
		ext_issued <= 1'b0; ext_done <= 1'b0;
	end else begin
		if (at_end) ext_done <= 1'b0;
		if (acc && r_ext && !ext_issued && !ext_done && !dma_own) begin
			ext_issued <= 1'b1;
			if (r_vram) begin
				vram_req <= 1'b1; vram_we <= wr;
				vram_addr <= {vram_bank, a[21:0]};
				vram_wdata <= dw; vram_be <= {!n_uds, !n_lds};
			end else begin
				gio_req <= 1'b1; gio_we <= wr;
				gio_addr <= {a[17], a[15:1], 1'b0};     // E1xxxx -> 0xxxx, E2xxxx -> 1xxxx
				gio_wdata <= dw;
			end
		end
		if (vram_req && vram_ack) begin vram_req <= 1'b0; ext_q <= vram_rdata; ext_done <= 1'b1; ext_issued <= 1'b0; end
		if (gio_req && gio_ack) begin gio_req <= 1'b0; ext_q <= gio_rdata; ext_done <= 1'b1; ext_issued <= 1'b0; end
	end
end

// ------------------------------------------------------------------ registers, events
reg [3:0] dma_st;
always @(posedge clk) begin
	dbg_wr <= 1'b0;
	btns_was <= btns;
	if (rst) begin
		ovl <= 1'b1;
		dbg_data <= 8'd0;
		irq_stat <= 8'd0; irq_mask <= 8'd0;
		timer_us <= 32'd0; timer_left <= 32'd0;
		us <= 32'd0; us_pre <= 8'd0; frame <= 32'd0;
		k_head <= 4'd0; k_count <= 5'd0;
		ms_x <= 16'd0; ms_y <= 16'd0; ms_w <= 16'd0; ms_b <= 3'd0;
		vram_bank <= 3'd0;
	end else begin
		// microseconds, timer
		us_pre <= us_tick ? 8'd0 : us_pre + 8'd1;
		if (us_tick) begin
			us <= us + 32'd1;
			if (timer_us != 32'd0) timer_left <= timer_ev ? timer_us : timer_left - 32'd1;
		end
		if (vbl) frame <= frame + 32'd1;
		// О39: the low words latched in the clock that registers the high word (io_q): not at the access's end, a clock
		// later (a read at the carry was 65536 us behind: the high word old, the low new; the OS took it for a wrap)
		if (acc && !wr && !ce && r_sys && a[11:0] == 12'h010) us_lo <= us[15:0];
		if (acc && !wr && !ce && r_sys && a[11:0] == 12'h014) frame_lo <= frame[15:0];
		irq_stat <= (irq_stat & ~irq_clr) | irq_set;
		// input
		if (kbd_pop) begin k_head <= k_head + 4'd1; end
		if (kbd_wr) begin
			if (k_count - {4'd0, kbd_pop} < 5'd16)
				kfifo[k_head + k_count[3:0]] <= {kbd_up, 7'd0, kbd_code};   // the tail does not move on a pop
		end
		k_count <= k_count - {4'd0, kbd_pop} + {4'd0, kbd_wr && (k_count - {4'd0, kbd_pop} < 5'd16)};
		if (ms_wr) begin
			ms_x <= ms_x + ms_dx; ms_y <= ms_y + ms_dy; ms_b <= ms_btn; ms_w <= ms_w + ms_wheel;
		end
		// register writes (words; SYS.DEBUG also bytes)
		if (io_wr && r_sys) begin
			if (a[11:1] == 11'h00C && (!n_uds || !n_lds)) begin
				dbg_wr <= 1'b1;
				dbg_data <= !n_lds ? dw[7:0] : dw[15:8];      // a word: its low byte (as the emulator)
			end
			if (!n_uds && !n_lds) case (a[11:0])
				12'h004: ovl <= dw[0];
				12'h00A: irq_mask <= dw[7:0];
				12'h00C: timer_hi <= dw;                      // takes effect with the low word
				12'h00E: begin timer_us <= {timer_hi, dw}; timer_left <= {timer_hi, dw}; end
				default: ;
			endcase
		end
		if (io_wr && a[23:0] == 24'hE10008 && !n_uds && !n_lds) vram_bank <= dw[2:0];
	end
end

// ------------------------------------------------------------------ BLK registers and DMA
// sector buffer: 256 words, port A = DMA (words), port B = kg_l2_img (bytes, big-endian: byte 0 = high)
reg  [7:0] sb_hi [0:255], sb_lo [0:255];
reg  [7:0] sbb_hi, sbb_lo;
reg        sbb_lane;
wire       sb_wa = dma_own && !dma_we && dma_ph;          // SRAM word read -> buffer (sram_q: registered in clock 0)
always @(posedge clk) begin
	// port A
	if (sb_wa) begin sb_hi[dma_k] <= sram_q[15:8]; sb_lo[dma_k] <= sram_q[7:0]; end
	sbq_hi <= sb_hi[dma_k]; sbq_lo <= sb_lo[dma_k];
	// port B
	if (sdc_byte_in_strobe && !sdc_byte_addr[0]) sb_hi[sdc_byte_addr[8:1]] <= sdc_byte_in_data;
	if (sdc_byte_in_strobe && sdc_byte_addr[0]) sb_lo[sdc_byte_addr[8:1]] <= sdc_byte_in_data;
	sbb_hi <= sb_hi[sdc_byte_addr[8:1]]; sbb_lo <= sb_lo[sdc_byte_addr[8:1]];
	sbb_lane <= sdc_byte_addr[0];
end
reg [7:0] sdc_out_q;
always @(posedge clk) sdc_out_q <= sbb_lane ? sbb_lo : sbb_hi;
assign sdc_byte_out_data = sdc_out_q;

localparam D_IDLE = 4'd0, D_RQ = 4'd1, D_WAIT = 4'd2, D_TOSRAM = 4'd3, D_FROMSRAM = 4'd4, D_NEXT = 4'd5, D_END = 4'd6,
           D_PRE = 4'd8;
reg        d_write;              // command: 1 read, 2 write
reg [15:0] d_left;
reg        d_taken;
wire [32:0] lba_end = {1'b0, b_lba} + {17'd0, b_count};
wire [32:0] adr_end = {1'b0, b_addr} + {8'd0, b_count, 9'd0};

always @(posedge clk) begin
	raise_blk <= 1'b0;
	if (rst) begin
		b_busy <= 1'b0; b_err <= 1'b0;
		dma_st <= D_IDLE; dma_own <= 1'b0; dma_cyc <= 1'b0; dma_ph <= 1'b0; dma_we <= 1'b0;
		sdc_rd <= 1'b0; sdc_wr <= 1'b0;
	end else begin
		if (io_wr && r_blk && !n_uds && !n_lds) case (a[11:0])
			12'h000: b_lba[31:16] <= dw;
			12'h002: b_lba[15:0] <= dw;
			12'h004: b_addr[31:16] <= dw;
			12'h006: b_addr[15:0] <= dw;
			12'h008: b_count <= dw;
			12'h00A: if (!b_busy) begin
				b_err <= 1'b0;
				if (!b_disk || (dw != 16'd1 && dw != 16'd2) || lba_end > {1'b0, b_sectors} ||
				    adr_end > 33'h400000 || b_addr[0]) begin
					b_err <= 1'b1;
					raise_blk <= 1'b1;
				end else if (b_count == 16'd0) raise_blk <= 1'b1;
				else begin
					b_busy <= 1'b1;
					d_write <= dw == 16'd2;
					d_left <= b_count;
					sdc_sector <= b_lba;
					dma_addr <= b_addr[21:1];
					dma_st <= dw == 16'd2 ? D_PRE : D_RQ;
				end
			end
			default: ;
		endcase
		case (dma_st)
		D_IDLE: ;
		D_PRE: begin           // write: SRAM -> buffer first
			dma_k <= 8'd0;
			dma_st <= D_FROMSRAM;
		end
		D_FROMSRAM: begin      // 2 clocks a word, after the CPU's access
			if (!dma_own) begin
				if (dma_may && !snd_want && !snd_own) begin dma_own <= 1'b1; dma_cyc <= 1'b1; dma_we <= 1'b0; dma_ph <= 1'b0; end
			end else begin
				dma_ph <= !dma_ph;
				if (dma_ph) begin
					dma_addr <= dma_addr + 21'd1;
					dma_k <= dma_k + 8'd1;
					if (dma_k == 8'd255) begin dma_own <= 1'b0; dma_cyc <= 1'b0; dma_st <= D_RQ; end
					else if (snd_want) begin dma_own <= 1'b0; dma_cyc <= 1'b0; end      // the voices first
				end
			end
		end
		D_RQ: begin
			d_taken <= 1'b0;
			if (d_write) sdc_wr <= 1'b1; else sdc_rd <= 1'b1;
			dma_st <= D_WAIT;
		end
		D_WAIT: begin
			if (sdc_busy && !d_taken) begin d_taken <= 1'b1; sdc_rd <= 1'b0; sdc_wr <= 1'b0; end
			if (d_taken && sdc_done) begin
				if (sdc_error) begin
					b_err <= 1'b1;
					dma_st <= D_END;
				end else if (d_write) dma_st <= D_NEXT;
				else begin dma_k <= 8'd0; dma_addr <= dma_addr; dma_st <= D_TOSRAM; end
			end
		end
		D_TOSRAM: begin        // buffer -> SRAM: the buffer word read in the first clock of the word
			if (!dma_own) begin
				if (dma_may && !snd_want && !snd_own) begin dma_own <= 1'b1; dma_cyc <= 1'b1; dma_we <= 1'b1; dma_ph <= 1'b0; end
			end else begin
				dma_ph <= !dma_ph;
				if (dma_ph) begin
					dma_addr <= dma_addr + 21'd1;
					dma_k <= dma_k + 8'd1;
					if (dma_k == 8'd255) begin dma_own <= 1'b0; dma_cyc <= 1'b0; dma_we <= 1'b0; dma_st <= D_NEXT; end
					else if (snd_want) begin dma_own <= 1'b0; dma_cyc <= 1'b0; dma_we <= 1'b0; end   // the voices first
				end
			end
		end
		D_NEXT: begin
			sdc_sector <= sdc_sector + 32'd1;
			d_left <= d_left - 16'd1;
			if (d_left == 16'd1) dma_st <= D_END;
			else begin dma_k <= 8'd0; dma_st <= d_write ? D_FROMSRAM : D_RQ; end
		end
		D_END: begin
			b_busy <= 1'b0;
			raise_blk <= 1'b1;
			dma_st <= D_IDLE;
		end
		default: dma_st <= D_IDLE;
		endcase
	end
end

endmodule
