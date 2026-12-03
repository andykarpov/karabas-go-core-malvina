// Malvina GPU: mv_comp + mv_blit + mv_sdram, the 800 x 600 @ 60 display, the CPU side bridges.
// Three clocks of one PLL (related):
//   clk_cpu (25 MHz) the SoC ports: VRAM window, VIDEO / BLIT registers, vbl / blit_done pulses;
//   clk     (100 MHz) the GPU and the SDRAM;
//   clk_pix (40 MHz) the display timing and the output line buffer.
// CPU -> clk: clk_cpu edges are clk edges (the PLL divides one VCO), so the request toggles and their
// held address / data cross directly (timed by the tools); clk -> CPU likewise (a toggle register).
// clk_pix <-> clk: toggles through two flip-flops; the multi-bit values beside them hold for a line.
// Lines: line y is built into bank y[0] from hcount 800 of line y - 2 (that bank has just been shown)
// to hcount 0 of line y: 1312 pixel clocks = 3280 clocks of 100 MHz. A line done later than that is
// counted in late_lines (DEBUG on the board). The registers are latched at hcount 800 of line 625.
// Register reads (docs/HW.md): MODE, LINE, BACKCOL, BLIT STATUS; the others read 0 (VRAM_BANK lives in
// the SoC). Verilog-2001 for XST.
module mv_gpu (
	input             clk_cpu,
	input             clk,
	input             clk_pix,
	input             rst,            // clk domain (synchronised by the top)
	input             rst_pix,
	input             rst_cpu,

	// SoC (clk_cpu)
	input             vram_req,
	input             vram_we,
	input      [24:0] vram_addr,
	input      [15:0] vram_wdata,
	input       [1:0] vram_be,
	output reg        vram_ack,
	output reg [15:0] vram_rdata,
	input             gio_req,
	input             gio_we,
	input      [16:0] gio_addr,
	input      [15:0] gio_wdata,
	output reg        gio_ack,
	output reg [15:0] gio_rdata,
	output reg        vbl,
	output reg        blit_done,

	// display (clk_pix)
	output reg [23:0] rgb,
	output reg        hs,             // positive (800 x 600 @ 60)
	output reg        vs,
	output reg        de,

	// SDRAM pins (clk)
	output            sd_cs_n, sd_ras_n, sd_cas_n, sd_we_n,
	output      [1:0] sd_ba,
	output     [12:0] sd_a,
	output      [1:0] sd_dqm,
	output     [15:0] sd_dq_o,
	output            sd_dq_oe,
	input      [15:0] sd_dq_i,

	// debug (clk)
	output reg [15:0] late_lines,
	output            sd_ready
);

localparam H_ACT = 800, H_FP = 40, H_SYNC = 128, H_TOT = 1056;
localparam V_ACT = 600, V_FP = 1, V_SYNC = 4, V_TOT = 628;
localparam LATE_CLOCKS = 3280;

// ================================================================== display timing (clk_pix)
reg [10:0] hc;
reg  [9:0] vc;
reg        line_t, latch_t, vbl_t;    // toggles to clk / clk_cpu
reg  [9:0] line_y_p;                  // the line to build (holds for a line)
wire [10:0] vnext2 = vc + 10'd2 >= V_TOT ? vc + 10'd2 - V_TOT : vc + 10'd2;
always @(posedge clk_pix) begin
	if (rst_pix) begin
		hc <= 11'd0; vc <= 10'd0; line_t <= 1'b0; latch_t <= 1'b0; vbl_t <= 1'b0; line_y_p <= 10'd0;
	end else begin
		if (hc == H_TOT - 1) begin
			hc <= 11'd0;
			vc <= vc == V_TOT - 1 ? 10'd0 : vc + 10'd1;
			if (vc == V_ACT - 1) vbl_t <= ~vbl_t;          // the next line is the first of vblank
		end else hc <= hc + 11'd1;
		if (hc == H_ACT) begin
			if (vnext2 < V_ACT) begin line_y_p <= vnext2[9:0]; line_t <= ~line_t; end
			if (vc == V_TOT - 3) latch_t <= ~latch_t;
		end
	end
end
// output: the line buffer has one clock of latency
reg        de0, hs0, vs0;
wire [23:0] orgb;
always @(posedge clk_pix) begin
	de0 <= hc < H_ACT && vc < V_ACT;
	hs0 <= hc >= H_ACT + H_FP && hc < H_ACT + H_FP + H_SYNC;
	vs0 <= vc >= V_ACT + V_FP && vc < V_ACT + V_FP + V_SYNC;
	de <= de0; hs <= hs0; vs <= vs0;
	rgb <= de0 ? orgb : 24'd0;
end

// LINE register for the CPU: the line and bit 15 = blanking, with a toggle when it changes
reg [15:0] line_reg_p;
reg        line_reg_t;
always @(posedge clk_pix) if (hc == 11'd0) begin
	line_reg_p <= {vc >= V_ACT, 5'd0, vc};
	line_reg_t <= ~line_reg_t;
end

// ================================================================== GPU (clk)
reg  [2:0] s_line, s_latch;
always @(posedge clk) begin s_line <= {s_line[1:0], line_t}; s_latch <= {s_latch[1:0], latch_t}; end
wire line_ev = s_line[2] != s_line[1];
wire latch_ev = s_latch[2] != s_latch[1];

wire        c_req, c_ack, c_rvalid;
wire [24:0] c_addr;
wire  [9:0] c_len;
wire [15:0] c_rdata;
wire        b_req, b_we, b_ack, b_rvalid, b_wmask, b_wready, b_busy, b_done;
wire [24:0] b_addr;
wire  [8:0] b_len;
wire [15:0] b_rdata, b_wdata;
wire        line_busy, line_done, latch_busy;
reg         line_start, latch;
reg  [10:0] line_y;
reg         c_reg_we, b_reg_we;
reg  [11:0] c_reg_a;
reg   [3:0] b_reg_a;
reg  [15:0] reg_d;

mv_comp comp (
	.clk(clk), .rst(rst), .reg_we(c_reg_we), .reg_a(c_reg_a), .reg_d(reg_d), .latch(latch), .latch_busy(latch_busy),
	.mode(), .line_start(line_start), .line_y(line_y), .line_busy(line_busy), .line_done(line_done),
	.mem_req(c_req), .mem_addr(c_addr), .mem_len(c_len), .mem_ack(c_ack), .mem_rdata(c_rdata), .mem_rvalid(c_rvalid),
	.oclk(clk_pix), .obank(vc[0]), .ox(hc[9:0]), .orgb(orgb));

mv_blit blit (
	.clk(clk), .rst(rst), .reg_we(b_reg_we), .reg_a(b_reg_a), .reg_d(reg_d), .busy(b_busy), .done(b_done),
	.mem_req(b_req), .mem_we(b_we), .mem_addr(b_addr), .mem_len(b_len), .mem_ack(b_ack), .mem_rdata(b_rdata),
	.mem_rvalid(b_rvalid), .mem_wdata(b_wdata), .mem_wmask(b_wmask), .mem_wready(b_wready));

reg         p1_req, p1_we;
reg  [24:0] p1_addr;
reg  [15:0] p1_wdata;
reg   [1:0] p1_be;
wire        p1_ack;
wire [15:0] p1_rdata;
mv_sdram sdram (
	.clk(clk), .rst(rst), .ready(sd_ready),
	.p0_req(c_req), .p0_addr(c_addr), .p0_len(c_len), .p0_ack(c_ack), .p0_rdata(c_rdata), .p0_rvalid(c_rvalid),
	.p1_req(p1_req), .p1_we(p1_we), .p1_addr(p1_addr), .p1_wdata(p1_wdata), .p1_be(p1_be), .p1_ack(p1_ack), .p1_rdata(p1_rdata),
	.p2_req(b_req), .p2_we(b_we), .p2_addr(b_addr), .p2_len(b_len), .p2_ack(b_ack), .p2_rdata(b_rdata), .p2_rvalid(b_rvalid),
	.p2_wdata(b_wdata), .p2_wmask(b_wmask), .p2_wready(b_wready),
	.sd_cs_n(sd_cs_n), .sd_ras_n(sd_ras_n), .sd_cas_n(sd_cas_n), .sd_we_n(sd_we_n), .sd_ba(sd_ba), .sd_a(sd_a),
	.sd_dqm(sd_dqm), .sd_dq_o(sd_dq_o), .sd_dq_oe(sd_dq_oe), .sd_dq_i(sd_dq_i));

// ------------------------------------------------------------------ line scheduler
reg        line_pend, latch_pend;
reg  [9:0] line_y_q;
reg [11:0] age0, age1;                // clocks since the request of the line in bank 0 / 1
reg        run0, run1, done_bank;
always @(posedge clk) begin
	line_start <= 1'b0; latch <= 1'b0;
	if (rst) begin
		line_pend <= 1'b0; latch_pend <= 1'b0; late_lines <= 16'd0; run0 <= 1'b0; run1 <= 1'b0; done_bank <= 1'b0;
	end else begin
		if (latch_ev) latch_pend <= 1'b1;
		if (line_ev) begin
			line_pend <= 1'b1; line_y_q <= line_y_p;
			if (line_pend && late_lines != 16'hFFFF) late_lines <= late_lines + 16'd1;   // the previous one never started
			if (line_y_p[0]) begin age1 <= 12'd0; run1 <= 1'b1; end else begin age0 <= 12'd0; run0 <= 1'b1; end
			if (line_y_p == 10'd0) done_bank <= 1'b0;
		end
		if (run0 && age0 != 12'hFFF) age0 <= age0 + 12'd1;
		if (run1 && age1 != 12'hFFF) age1 <= age1 + 12'd1;
		if (latch_pend && !line_busy && !latch_busy && !latch) begin latch <= 1'b1; latch_pend <= 1'b0; end
		else if (line_pend && !latch_pend && !line_busy && !latch_busy && !latch && !line_start) begin
			line_start <= 1'b1; line_y <= {1'b0, line_y_q}; line_pend <= 1'b0;
		end
		if (line_done) begin
			done_bank <= ~done_bank;
			if (done_bank ? (age1 > LATE_CLOCKS) : (age0 > LATE_CLOCKS))
				if (late_lines != 16'hFFFF) late_lines <= late_lines + 16'd1;
			if (done_bank) run1 <= 1'b0; else run0 <= 1'b0;
		end
	end
end

// ------------------------------------------------------------------ CPU bridges (clk side)
reg        vr_t, vr_seen, va_t;        // VRAM: request toggle (clk_cpu), seen, ack toggle
reg        gr_t, gr_seen, ga_t;
reg        vr_busy;
reg [15:0] g_rd;
reg [15:0] vr_rd;
reg [15:0] line_rd;                    // LINE for the CPU (clk copy)
reg  [2:0] s_lt;
always @(posedge clk) begin
	s_lt <= {s_lt[1:0], line_reg_t};
	if (s_lt[2] != s_lt[1]) line_rd <= line_reg_p;
end
reg        mode_r;
reg [23:0] backcol_r;
always @(posedge clk) begin
	c_reg_we <= 1'b0; b_reg_we <= 1'b0;
	if (rst) begin
		vr_seen <= vr_t; va_t <= 1'b0; vr_busy <= 1'b0; p1_req <= 1'b0;
		gr_seen <= gr_t; ga_t <= 1'b0; mode_r <= 1'b0; backcol_r <= 24'd0;
	end else begin
		// VRAM window -> SDRAM p1
		if (vr_t != vr_seen && !vr_busy) begin
			vr_seen <= vr_t; vr_busy <= 1'b1;
			p1_req <= 1'b1; p1_we <= vram_we; p1_addr <= vram_addr; p1_wdata <= vram_wdata; p1_be <= vram_be;
		end
		if (p1_ack) begin p1_req <= 1'b0; vr_busy <= 1'b0; vr_rd <= p1_rdata; va_t <= ~va_t; end
		// registers: one clock
		if (gr_t != gr_seen) begin
			gr_seen <= gr_t;
			reg_d <= gio_wdata;
			if (gio_addr[16]) begin
				b_reg_a <= gio_addr[4:1]; b_reg_we <= gio_we;
				g_rd <= gio_addr[4:1] == 4'd1 ? {15'd0, b_busy} : 16'd0;
			end else begin
				c_reg_a <= gio_addr[12:1]; c_reg_we <= gio_we;
				if (gio_we) begin
					if (gio_addr[12:1] == 12'h000) mode_r <= gio_wdata[0];
					if (gio_addr[12:1] == 12'h002) backcol_r[23:16] <= gio_wdata[7:0];
					if (gio_addr[12:1] == 12'h003) backcol_r[15:0] <= gio_wdata;
				end
				case (gio_addr[12:1])
				12'h000: g_rd <= {15'd0, mode_r};
				12'h001: g_rd <= line_rd;
				12'h002: g_rd <= {8'd0, backcol_r[23:16]};
				12'h003: g_rd <= backcol_r[15:0];
				default: g_rd <= 16'd0;
				endcase
			end
			ga_t <= ~ga_t;
		end
	end
end

// blit_done -> toggle
reg bd_t;
always @(posedge clk) if (rst) bd_t <= 1'b0; else if (b_done) bd_t <= ~bd_t;

// ================================================================== CPU side (clk_cpu)
reg vr_pend, gr_pend, va_seen, ga_seen, bd_seen;
reg [2:0] s_vbl;
always @(posedge clk_cpu) begin
	vram_ack <= 1'b0; gio_ack <= 1'b0; vbl <= 1'b0; blit_done <= 1'b0;
	s_vbl <= {s_vbl[1:0], vbl_t};
	if (rst_cpu) begin
		vr_pend <= 1'b0; gr_pend <= 1'b0; vr_t <= 1'b0; gr_t <= 1'b0;
		va_seen <= 1'b0; ga_seen <= 1'b0; bd_seen <= 1'b0;
	end else begin
		if (!vram_req) vr_pend <= 1'b0;
		else if (!vr_pend) begin vr_pend <= 1'b1; vr_t <= ~vr_t; end
		if (va_t != va_seen) begin va_seen <= va_t; vram_ack <= 1'b1; vram_rdata <= vr_rd; end
		if (!gio_req) gr_pend <= 1'b0;
		else if (!gr_pend) begin gr_pend <= 1'b1; gr_t <= ~gr_t; end
		if (ga_t != ga_seen) begin ga_seen <= ga_t; gio_ack <= 1'b1; gio_rdata <= g_rd; end
		if (bd_t != bd_seen) begin bd_seen <= bd_t; blit_done <= 1'b1; end
		if (s_vbl[2] != s_vbl[1]) vbl <= 1'b1;
	end
end

endmodule
