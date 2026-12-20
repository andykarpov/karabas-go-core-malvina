`timescale 1ns / 1ps
`default_nettype wire

/*
 Malvina core for Karabas Mini before rev.G (HDMI, sigma-delta audio, PCM1808). Made by tools/mktops.py
 from karabas_minig_top.v (do not edit: change that one and run it): the same except the pins, the MCU link
 (MCU_SCK not on a clock pin), the audio (AUDIO_L / AUDIO_R), MIDI_CLK and no ESP32. Mini G: mv_soc (TG68K 68000, SRAM, boot ROM,
 SYS, INPUT, BLK) + mv_gpu (window compositor, blitter, SDRAM, 800 x 600 @ 60) with the board glue of
 karabas-go-modules. After the Mini G top of core-maximite.

 Clocks: one PLL, VCO 600 MHz (50 * 12): clk_mem 100 MHz (GPU, SDRAM; SDR_CLK = its inverse through an
 ODDR2, as core-sdram-test), clk_pix 40 MHz (800 x 600, OSD, HDMI), clk_hdmi / clk_hdmi_n 200 MHz, clk_cpu
 25 MHz (mv_soc, kg_mcu2, the audio: PCM1808 256 fs). FT_CLK_OUT = clk_pix / 5 = 8 MHz.
 SRAM: the address and the write data from mv_soc (valid for the whole access), /WE of the lanes and the
 MD drive from flip-flops on the falling edge: from the middle of the first clock to the middle of the last.
 Console: SYS.DEBUG -> port 0 of kg_mcu2 (the USB serial). Keyboard: the boot reports -> key events (mv_hid).
 Boot ROM: the "roms" of core.json (kind 0) into the ROM of mv_soc (bytes, big-endian words); the CPU is
 held in reset while it loads.
 The base set of the board: the ADC (PCM1808: the line in and the SAM2695) -> PCM5102 and HDMI (48 kHz),
 + the SND of the machine (mv_snd), the peaks of the mix to the mcu (AUX), MIDI_TX = the MIDI out of the
 machine (31250 baud, to the SAM2695), RTC = kg_mcu_rtc (E04000), FT_CLK_OUT 8 MHz; no tape
 (TAPE_OUT 0, no monitor); T3 (FLASH_CS_N) = 0.

 Soft switches (the index of the item in the osd of core.json): 0 Reset.
 DEBUG_ADDR = { sd_ready, 7'd0, the last console byte }, DEBUG_DATA = the late lines of the display.
*/

module karabas_mini_top (
	input wire CLK_50MHZ,

	inout wire UART_RX,
	inout wire UART_TX,
	inout wire UART_CTS,
	inout wire ESP_RESET_N,
	inout wire ESP_BOOT_N,

	output wire [20:0] MA,
	inout wire [15:0] MD,
	output wire [1:0] MWR_N,
	output wire [1:0] MRD_N,

	output wire [1:0] SDR_BA,
	output wire [12:0] SDR_A,
	output wire SDR_CLK,
	output wire [1:0] SDR_DQM,
	output wire SDR_WE_N,
	output wire SDR_CAS_N,
	output wire SDR_RAS_N,
	inout wire [15:0] SDR_DQ,

	output wire SD_CS_N,
	output wire SD_CLK,
	output wire SD_DI,
	input wire SD_DO,
	input wire SD_DET_N,

	input wire [7:0] VGA_R,
	input wire [7:0] VGA_G,
	input wire [7:0] VGA_B,
	input wire VGA_HS,
	input wire VGA_VS,

	output wire [3:0] TMDS_P,
	output wire [3:0] TMDS_N,

	output wire FT_SPI_CS_N,
	output wire FT_SPI_SCK,
	input wire FT_SPI_MISO,
	output wire FT_SPI_MOSI,
	input wire FT_INT_N,
	input wire FT_CLK,
	input wire FT_DE,
	input wire FT_AUDIO,
	input wire FT_DISP,
	output wire FT_RESET,
	output wire FT_CLK_OUT,

	output wire [2:0] WA,
	output wire [1:0] WCS_N,
	output wire WRD_N,
	output wire WWR_N,
	output wire WRESET_N,
	inout wire [15:0] WD,

	output wire TAPE_OUT,
	input wire TAPE_IN,

	output wire AUDIO_L,
	output wire AUDIO_R,

	output wire ADC_CLK,
	inout wire ADC_BCK,
	inout wire ADC_LRCK,
	input wire ADC_DOUT,

	input wire MCU_CS_N,
	input wire MCU_SCK,
	inout wire MCU_MOSI,
	output wire MCU_MISO,
	inout wire [3:0] MCU_IO, // [1] INT of link v2, [2] sd2 cs_n, [3] ft cs_n

	output wire MIDI_TX,

	output wire MIDI_CLK,
	output wire MIDI_RESET_N,

	output wire FLASH_CS_N,
	input wire FLASH_DO,
	output wire FLASH_DI,
	output wire FLASH_SCK,
	output wire FLASH_WP_N,
	output wire FLASH_HOLD_N
);

// ------------------------------------------------------------------ unused

assign WA = 3'b000;
assign WCS_N = 2'b11;
assign WRD_N = 1'b1;
assign WWR_N = 1'b1;
assign WRESET_N = 1'b1;
assign WD = 16'bz;

// NET (Н1.1): the ESP8266 on UART_RX / TX / CTS; no ESP32 (ZiFi32: a shield of Mini G only)
wire net_tx, net_cts, net_cs_n, net_sck, net_mosi;
assign UART_RX = 1'bz;
assign UART_TX = net_tx;
assign UART_CTS = net_cts;
assign ESP_RESET_N = 1'bz;
assign ESP_BOOT_N = 1'bz;

assign TAPE_OUT = 1'b0;
assign FT_RESET = 1'b1;
wire soc_midi_tx;
assign MIDI_TX = soc_midi_tx;     // MIDI out of the machine (mv_snd, 31250 baud) -> the SAM2695

// FLASH_CS_N (T3) is the SDRAM /CS of Mini G2 (rev G: tied low on the board): always selected
assign FLASH_CS_N = 1'b0;
assign FLASH_DI = 1'b1;
assign FLASH_SCK = 1'b0;
assign FLASH_WP_N = 1'b1;
assign FLASH_HOLD_N = 1'b1;

// ------------------------------------------------------------------ clocks

wire [5:0] pll_clk;
wire pll_locked;
kg_pll #(
	.CLKIN_PERIOD(20.0),
	.CLKFBOUT_MULT(12),      // VCO 600 MHz
	.CLKOUT0_DIVIDE(6),      // clk_mem 100 MHz
	.CLKOUT1_DIVIDE(15),     // clk_pix 40 MHz
	.CLKOUT2_DIVIDE(3),      // clk_hdmi 200 MHz
	.CLKOUT3_DIVIDE(3),      // clk_hdmi_n 200 MHz, 180 degrees
	.CLKOUT3_PHASE(180.0),
	.CLKOUT4_DIVIDE(24),     // clk_cpu 25 MHz
	.CLKOUT5_DIVIDE(50),     // clk_midi 12 MHz: MIDI_CLK of the SAM2695
	.BUFG_MASK(6'b111111)
) pll (
	.clk_in(CLK_50MHZ),
	.rst(1'b0),
	.clk_out(pll_clk),
	.locked(pll_locked)
);
wire clk_mem = pll_clk[0];
wire clk_pix = pll_clk[1];
wire clk_hdmi = pll_clk[2];
wire clk_hdmi_n = pll_clk[3];
wire clk_cpu = pll_clk[4];
wire clk_midi = pll_clk[5];

(* KEEP = "TRUE" *) wire areset_async = ~pll_locked;
wire areset_cpu, areset_mem, areset_pix;
kg_sync #(.W(1), .STAGES(2), .INIT(1'b1)) sync_areset_cpu (.clk(clk_cpu), .d(areset_async), .q(areset_cpu));
kg_sync #(.W(1), .STAGES(2), .INIT(1'b1)) sync_areset_mem (.clk(clk_mem), .d(areset_async), .q(areset_mem));
kg_sync #(.W(1), .STAGES(2), .INIT(1'b1)) sync_areset_pix (.clk(clk_pix), .d(areset_async), .q(areset_pix));

// SDR_CLK: clk_mem inverted (the SDRAM takes the commands in the middle of the clock)
ODDR2 oddr_sdr_clk (.Q(SDR_CLK), .C0(clk_mem), .C1(~clk_mem), .CE(1'b1), .D0(1'b0), .D1(1'b1), .R(1'b0), .S(1'b0));

// the SAM2695 synth: out of reset, its clock 12 MHz (output 5 of the PLL)
ODDR2 oddr_midi_clk (.Q(MIDI_CLK), .C0(clk_midi), .C1(~clk_midi), .CE(1'b1), .D0(1'b1), .D1(1'b0), .R(1'b0), .S(1'b0));
assign MIDI_RESET_N = 1'b1;

// FT_CLK_OUT: clk_pix / 5 = 8 MHz (high 2 of 5)
reg [2:0] ft_div = 3'd0;
reg ft_clk = 1'b0;
always @(posedge clk_pix) begin
	ft_div <= ft_div == 3'd4 ? 3'd0 : ft_div + 3'd1;
	ft_clk <= ft_div < 3'd2;
end
assign FT_CLK_OUT = ft_clk;

// ------------------------------------------------------------------ MCU

// MCU_SCK is not on a clock pin before rev.G (CLOCK_DEDICATED_ROUTE = FALSE in the ucf)
wire mcu_sck = MCU_SCK, mcu_sck_ibufg = MCU_SCK;

wire mcu_int;
assign MCU_IO[1] = mcu_int;
assign MCU_IO[0] = 1'bz;
assign MCU_IO[3:2] = 2'bzz;

wire [55:0] kbd;
wire kbd_wr;
wire [7:0] ms_x, ms_y, ms_z, ms_b;
wire ms_wr;
wire [1:0] ld_kind;
wire [7:0] ld_data;
wire [31:0] ld_addr;
wire ld_active, ld_wr;
wire [8*1-1:0] sw;
wire dvi_only;
wire ft_cs_n, ft_mosi, ft_spi_on, sd2_cs_n, sd2_mosi;
wire [15:0] dbg_addr;
reg [15:0] dbg_data = 16'd0;
wire osd_wr, osd_en, osd_zoom;
wire [11:0] osd_waddr;
wire [7:0] osd_wdata;
wire [23:0] osd_fg, osd_bg;
wire [1:0] osd_alpha, osd_place;
wire [4:0] osd_px, osd_ph;
wire [3:0] osd_py;
wire [5:0] osd_pw;
wire [3:0] port_in_full;
wire [31:0] port_out;             // LINK (mv_io), the pads, the buttons, the board
wire [3:0] port_out_wr;
wire [15:0] joy_l, joy_r;
wire joy_wr, midi_ready, ser_ready, pc_wr, mtx_wr, lnk_reload;
wire [5:0] btns;
wire [7:0] hw_id, pc_d;
wire [63:0] core_build;
wire [23:0] mtx_cmd;
wire [23:0] matrix_cmd;
wire matrix_cmd_wr;
wire [7:0] rtc_a, rtc_di, rtc_do;
wire rtc_cs, rtc_wr_n;
wire signed [15:0] pcm_l, pcm_r;
wire [7:0] sdc_img_mounted, sdc_byte_in_data, sdc_byte_out_data;
wire [63:0] sdc_img_size;
wire [8:0] sdc_byte_addr;
wire sdc_busy, sdc_done, sdc_error, sdc_byte_in_strobe;
wire soc_sdc_rd, soc_sdc_wr;
wire [31:0] soc_sdc_sector;
wire dbg_wr;
wire [7:0] dbg_byte;

kg_mcu2 #(
	.SW_N(1),
	.CS_FILTER(3),
	.CAPS(16'h0200),     // bit 9: MIDI in (port 2)
	.ENABLE_OSD(1),
	.ENABLE_IMG(1),      // slot 0: the disk of BLK
	.IMG_OUT_LATENCY(3), // the sector buffer of mv_soc: address registered here, byte sampled 3 edges later
	.ENABLE_RTC(1),      // the MC146818 registers of kg_mcu_rtc (rtc_mode 0): RTC E04000
	.ENABLE_PORTS(4'b0101), // port 0: the USB serial = SYS.DEBUG, LINK SER; port 2: USB MIDI = LINK MIDI
	.PORT_IN_AW(8),      // 256 bytes to the host
	.ENABLE_AUX(1),      // MATRIX_CMD: the audio peaks; DEBUG_*: the state of the core
	.ENABLE_FT(1),
	.ENABLE_SD2(1)
) mcu (
	.CLK(clk_cpu),
	.N_RESET(~areset_cpu),

	.MCU_SCK(mcu_sck),
	.MCU_MOSI(MCU_MOSI),
	.MCU_MISO(MCU_MISO),
	.MCU_SS(MCU_CS_N),
	.MCU_INT(mcu_int),
	.MCU_SPI_FT_SS(MCU_IO[3]),
	.MCU_SPI_SD2_SS(MCU_IO[2]),

	.SW(sw), .SW_WR(), .SW_INDEX(), .SW_VALUE(), .HW_ID(hw_id), .DVI_ONLY(dvi_only), .CORE_BUILD(core_build), .FW_BUILD(),
	.BUSY(), .BTNS(btns), .RELOAD_REQ(lnk_reload), .RELOAD_CORE(8'd0),

	.KBD(kbd), .KBD_WR(kbd_wr),
	.PS2_CODE(), .PS2_KIND(), .PS2_WR(),
	.MS_X(ms_x), .MS_Y(ms_y), .MS_Z(ms_z), .MS_B(ms_b), .MS_WR(ms_wr),
	.JOY_L(joy_l), .JOY_R(joy_r), .JOY_WR(joy_wr),
	.PS2_CMD(16'h0000), .PS2_CMD_WR(1'b0),

	.LD_KIND(ld_kind), .LD_SLOT(), .LD_SIZE(), .LD_EXT(), .LD_START(), .LD_ACTIVE(ld_active), .LD_END(),
	.LD_ADDR(ld_addr), .LD_DATA(ld_data), .LD_WR(ld_wr), .LD_READY(1'b1),

	.OSD_WR(osd_wr), .OSD_WADDR(osd_waddr), .OSD_WDATA(osd_wdata), .OSD_EN(osd_en),
	.OSD_FG(osd_fg), .OSD_BG(osd_bg), .OSD_ALPHA(osd_alpha), .OSD_PX(osd_px), .OSD_PY(osd_py),
	.OSD_PW(osd_pw), .OSD_PH(osd_ph), .OSD_PLACE(osd_place), .OSD_ZOOM(osd_zoom),

	.SDC_IMG_MOUNTED(sdc_img_mounted), .SDC_IMG_SIZE(sdc_img_size), .SDC_RD({ 7'd0, soc_sdc_rd }), .SDC_WR({ 7'd0, soc_sdc_wr }),
	.SDC_SECTOR(soc_sdc_sector), .SDC_BUSY(sdc_busy), .SDC_DONE(sdc_done), .SDC_ERROR(sdc_error), .SDC_SLOT(),
	.SDC_BYTE_IN_STROBE(sdc_byte_in_strobe), .SDC_BYTE_ADDR(sdc_byte_addr), .SDC_BYTE_IN_DATA(sdc_byte_in_data),
	.SDC_BYTE_OUT_DATA(sdc_byte_out_data), .IMG_WP(), .IMG_PHYS_WR(), .IMG_PHYS(), .IMG_FLUSH(),
	.FDD_CHNG_WR(), .FDD_CHNG(),
	.BK_MOUNT(), .BK_FLUSHED(), .BK_SLOT(3'd0), .BK_SIZE(), .BK_KIND(8'd0), .BK_RESULT(),
	.FDD_CHNG_REQ(1'b0), .FDD_CHNG_DS(2'd0), .IMG_ACTIVE(),
	.PORT_OUT_DATA(port_out), .PORT_OUT_WR(port_out_wr), .PORT_OUT_READY({ 1'b1, midi_ready, 1'b1, ser_ready }),
	.PORT_IN_DATA({ 8'd0, pc_d, 8'd0, dbg_byte }), .PORT_IN_WR({ 1'b0, pc_wr, 1'b0, dbg_wr }),
	.PORT_CFG(128'd0), .PORT_IN_FULL(port_in_full), .PORT_STAT(), .PORT_STAT_WR(),
	.RTC_A(rtc_a), .RTC_DI(rtc_di), .RTC_CS(rtc_cs), .RTC_WR_N(rtc_wr_n), .MATRIX_CMD(mtx_wr ? mtx_cmd : matrix_cmd), .MATRIX_CMD_WR(mtx_wr | matrix_cmd_wr),   // a lost peak: the next one in 42 ms

	.DEBUG_ADDR(dbg_addr), .DEBUG_DATA(dbg_data), .RTC_DO(rtc_do),

	.FT_SPI_ON(ft_spi_on), .FT_VGA_ON(), .FT_RESET(), .FT_SCK(), .FT_MOSI(ft_mosi), .FT_MISO(FT_SPI_MISO),
	.FT_CS_N(ft_cs_n),
	.SD2_SCK(), .SD2_MOSI(sd2_mosi), .SD2_MISO(SD_DO), .SD2_CS_N(sd2_cs_n)
);

assign FT_SPI_CS_N = ft_spi_on ? ft_cs_n : 1'b1;
assign FT_SPI_SCK = ft_spi_on ? mcu_sck_ibufg : 1'b0;     // the bus: the MCU's (FT812) only
assign FT_SPI_MOSI = ft_spi_on ? ft_mosi : 1'b0;
assign SD_CS_N = sd2_cs_n;
assign SD_DI = sd2_mosi;
assign SD_CLK = mcu_sck_ibufg;

wire sw_reset = sw[0*8];

// ------------------------------------------------------------------ input

wire ev_wr, ev_up, ms_ev;
wire [7:0] ev_code;
wire [15:0] ms_dx, ms_dy, ms_wheel;
wire [2:0] ms_btn;
mv_hid hid (
	.clk(clk_cpu), .rst(areset_cpu),
	.kbd(kbd), .kbd_wr(kbd_wr), .ev_wr(ev_wr), .ev_code(ev_code), .ev_up(ev_up),
	.ms_x(ms_x), .ms_y(ms_y), .ms_z(ms_z), .ms_b(ms_b), .ms_wr_i(ms_wr),
	.ms_wr(ms_ev), .ms_dx(ms_dx), .ms_dy(ms_dy), .ms_wheel(ms_wheel), .ms_btn(ms_btn)
);

// ------------------------------------------------------------------ boot ROM loader (kind 0)

reg [7:0] rom_hi;
reg rom_we = 1'b0;
reg [13:0] rom_wa;
reg [15:0] rom_wd;
always @(posedge clk_cpu) begin
	rom_we <= 1'b0;
	if (ld_wr && ld_kind == 2'd0) begin
		if (!ld_addr[0]) rom_hi <= ld_data;
		else begin rom_we <= ld_addr[31:15] == 17'd0; rom_wa <= ld_addr[14:1]; rom_wd <= { rom_hi, ld_data }; end
	end
end
wire rom_loading = ld_active && ld_kind == 2'd0;

// ------------------------------------------------------------------ the SoC

wire [20:0] sram_addr;
wire [15:0] sram_wdata;
wire sram_we, sram_cyc, sram_last;
wire [1:0] sram_be;
wire vram_req, vram_we, vram_ack, gio_req, gio_we, gio_ack, vbl, blit_done;
wire [24:0] vram_addr;
wire [15:0] vram_wdata, vram_rdata, gio_wdata, gio_rdata;
wire [1:0] vram_be;
wire [16:0] gio_addr;

mv_soc #(.CLK_MHZ(25), .WAIT(2)) soc (
	.clk(clk_cpu),
	.rst(areset_cpu | sw_reset | rom_loading), .rst_img(areset_cpu),
	.sram_addr(sram_addr), .sram_wdata(sram_wdata), .sram_rdata(MD), .sram_we(sram_we), .sram_be(sram_be),
	.sram_cyc(sram_cyc), .sram_last(sram_last),
	.rom_we(rom_we), .rom_addr(rom_wa), .rom_data(rom_wd),
	.vram_req(vram_req), .vram_we(vram_we), .vram_addr(vram_addr), .vram_wdata(vram_wdata), .vram_be(vram_be),
	.vram_ack(vram_ack), .vram_rdata(vram_rdata),
	.gio_req(gio_req), .gio_we(gio_we), .gio_addr(gio_addr), .gio_wdata(gio_wdata), .gio_ack(gio_ack), .gio_rdata(gio_rdata),
	.vbl(vbl), .blit_done(blit_done),
	.kbd_wr(ev_wr), .kbd_code(ev_code), .kbd_up(ev_up),
	.ms_wr(ms_ev), .ms_dx(ms_dx), .ms_dy(ms_dy), .ms_btn(ms_btn), .ms_wheel(ms_wheel),
	.img_mounted(sdc_img_mounted[0]), .img_size(sdc_img_size[40:0]),
	.sdc_rd(soc_sdc_rd), .sdc_wr(soc_sdc_wr), .sdc_sector(soc_sdc_sector),
	.sdc_busy(sdc_busy), .sdc_done(sdc_done), .sdc_error(sdc_error),
	.sdc_byte_in_strobe(sdc_byte_in_strobe), .sdc_byte_addr(sdc_byte_addr), .sdc_byte_in_data(sdc_byte_in_data),
	.sdc_byte_out_data(sdc_byte_out_data),
	.snd_l(pcm_l), .snd_r(pcm_r), .midi_tx(soc_midi_tx),
	.i2s_bck(1'b0), .i2s_lrck(1'b0), .i2s_dat(1'b0),
	.rtc_a(rtc_a), .rtc_di(rtc_di), .rtc_cs(rtc_cs), .rtc_wr_n(rtc_wr_n), .rtc_do(rtc_do),
	.uart_rx(UART_RX), .uart_tx(net_tx), .uart_cts(net_cts),
	.ft_busy(ft_spi_on), .spi_cs_n(net_cs_n), .spi_sck(net_sck), .spi_mosi(net_mosi), .spi_miso(1'b0),   // no ZiFi32: status 00, no answer, no module
	.dbg_wr(dbg_wr), .dbg_data(dbg_byte),
	.joy_l(joy_l), .joy_r(joy_r), .joy_wr(joy_wr), .btns(btns), .hw_id(hw_id), .build(core_build),
	.midi_d(port_out[23:16]), .midi_wr(port_out_wr[2]), .midi_ready(midi_ready),
	.pc_d(pc_d), .pc_wr(pc_wr), .pc_full(port_in_full[2]),
	.ser_d(port_out[7:0]), .ser_wr(port_out_wr[0]), .ser_ready(ser_ready), .dbg_full(port_in_full[0]),
	.mtx_cmd(mtx_cmd), .mtx_wr(mtx_wr), .reload(lnk_reload)
);

// SRAM pins: /WE and the MD drive from the middle of the first clock to the middle of the last
reg [1:0] mwr_n = 2'b11;
reg md_oe = 1'b0;
always @(negedge clk_cpu) begin
	mwr_n <= ~({2{sram_cyc && sram_we && !sram_last}} & sram_be);
	md_oe <= sram_cyc && sram_we && !sram_last;
end
assign MA = sram_addr;
assign MD = md_oe ? sram_wdata : 16'bz;
assign MWR_N = mwr_n;
assign MRD_N = { md_oe, md_oe };

// ------------------------------------------------------------------ GPU, display

wire [15:0] sdr_dq_o;
wire sdr_dq_oe, sdr_cs_n, sd_ready;
wire [15:0] late_lines;
assign SDR_DQ = sdr_dq_oe ? sdr_dq_o : 16'bz;
wire [23:0] vid_rgb;
wire vid_hs, vid_vs, vid_de;

mv_gpu gpu (
	.clk_cpu(clk_cpu), .clk(clk_mem), .clk_pix(clk_pix),
	.rst(areset_mem), .rst_pix(areset_pix), .rst_cpu(areset_cpu),
	.vram_req(vram_req), .vram_we(vram_we), .vram_addr(vram_addr), .vram_wdata(vram_wdata), .vram_be(vram_be),
	.vram_ack(vram_ack), .vram_rdata(vram_rdata),
	.gio_req(gio_req), .gio_we(gio_we), .gio_addr(gio_addr), .gio_wdata(gio_wdata), .gio_ack(gio_ack), .gio_rdata(gio_rdata),
	.vbl(vbl), .blit_done(blit_done),
	.rgb(vid_rgb), .hs(vid_hs), .vs(vid_vs), .de(vid_de),
	.sd_cs_n(sdr_cs_n), .sd_ras_n(SDR_RAS_N), .sd_cas_n(SDR_CAS_N), .sd_we_n(SDR_WE_N), .sd_ba(SDR_BA), .sd_a(SDR_A),
	.sd_dqm(SDR_DQM), .sd_dq_o(sdr_dq_o), .sd_dq_oe(sdr_dq_oe), .sd_dq_i(SDR_DQ),
	.late_lines(late_lines), .sd_ready(sd_ready)
);

// Н1.2 (user, 2026-12-12): no firmware OSD overlay on the picture - its ~195 slices went to NET (the chip was 97 %
// full, PAR did not close); the MCU's OSD commands still come (kg_l2_osd), they draw nothing. To bring it back:
// kg_l2_osd_overlay osd (.wclk(clk_cpu), .osd_*(osd_*), .icon_on(8'd0), .icon_act(8'd0), .clk(clk_pix),
//   .rgb_i(vid_rgb), .hs_i(vid_hs), .vs_i(vid_vs), .de_i(vid_de), .rgb_o(osd_rgb), .hs_o(osd_hs), ...).
wire [23:0] osd_rgb = vid_rgb;
wire osd_hs = vid_hs, osd_vs = vid_vs, osd_de = vid_de;

// ------------------------------------------------------------------ audio (clk_cpu = 25 MHz = 256 fs of the PCM1808)

wire signed [15:0] snd_l, snd_r;
mv_audio audio (
	.clk_a(clk_cpu),
	.reset(areset_cpu),
	.adc_bck(ADC_BCK),
	.adc_lrck(ADC_LRCK),
	.adc_dout(ADC_DOUT),
	.adc_gain(3'd4),
	.pcm_l(pcm_l),
	.pcm_r(pcm_r),
	.snd_l(snd_l),
	.snd_r(snd_r)
);
audio_peaks #(.PERIOD_BITS(20)) peaks (.clk(clk_cpu), .audio_l(snd_l), .audio_r(snd_r), .cmd_wr(matrix_cmd_wr), .cmd(matrix_cmd));
ODDR2 oddr_adc_clk (.Q(ADC_CLK), .C0(clk_cpu), .C1(~clk_cpu), .CE(1'b1), .D0(1'b1), .D1(1'b0), .R(1'b0), .S(1'b0));

// no I2S DAC on this board: sigma-delta outputs into an RC filter (offset binary)
kg_sigma_delta_dac dac_l (.clk(clk_cpu), .reset(areset_cpu), .din(snd_l ^ 16'h8000), .dout(AUDIO_L));
kg_sigma_delta_dac dac_r (.clk(clk_cpu), .reset(areset_cpu), .din(snd_r ^ 16'h8000), .dout(AUDIO_R));

// 48 kHz for hdmi_tx on clk_pix: + 6 per clock of 40 MHz, modulo 5000 (exact); snd_* are registers of
// clk_cpu of the same PLL (related: the paths are timed)
reg [12:0] aud_acc = 13'd0;
reg aud_stb = 1'b0;
reg [23:0] hdmi_l = 24'd0, hdmi_r = 24'd0;
always @(posedge clk_pix) begin
	aud_stb <= 1'b0;
	if (aud_acc >= 13'd4994) begin
		aud_acc <= aud_acc + 13'd6 - 13'd5000;
		aud_stb <= 1'b1;
		hdmi_l <= { snd_l, 8'd0 };
		hdmi_r <= { snd_r, 8'd0 };
	end else
		aud_acc <= aud_acc + 13'd6;
end

// ------------------------------------------------------------------ HDMI

reg dvi_only_p = 1'b0;
always @(posedge clk_pix)
	dvi_only_p <= dvi_only;

// positive syncs (800 x 600 at 60 Hz)
reg hdmi_hs = 1'b0, hdmi_vs = 1'b0, hdmi_de = 1'b0;
reg [23:0] hdmi_rgb = 24'd0;
always @(posedge clk_pix) begin
	hdmi_hs <= osd_hs;
	hdmi_vs <= osd_vs;
	hdmi_de <= osd_de;
	hdmi_rgb <= osd_rgb;
end

hdmi_tx #(.SAMPLE_FREQ(48000)) hdmi (
	.clk(clk_pix),
	.sclk(clk_hdmi),
	.sclk_n(clk_hdmi_n),
	.reset(areset_pix),
	.rgb(hdmi_rgb),
	.vsync(hdmi_vs),
	.hsync(hdmi_hs),
	.de(hdmi_de),
	.audio_en(~dvi_only_p),
	.audio_l(hdmi_l),
	.audio_r(hdmi_r),
	.audio_clk(aud_stb),
	.tx_clk_n(TMDS_N[3]),
	.tx_clk_p(TMDS_P[3]),
	.tx_d_n(TMDS_N[2:0]),
	.tx_d_p(TMDS_P[2:0])
);

// ------------------------------------------------------------------ debug

reg [7:0] last_out = 8'd0;
reg [15:0] late_cpu = 16'd0;
assign dbg_addr = { sd_ready, 7'd0, last_out };
always @(posedge clk_cpu) begin
	if (dbg_wr) last_out <= dbg_byte;
	late_cpu <= late_lines;            // clk_mem register, related clocks
	dbg_data <= late_cpu;
end

endmodule
