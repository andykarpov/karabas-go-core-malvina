// Malvina window compositor (docs/HW.md VIDEO, "Пиксельная арифметика").
// Builds one output line per line_start into a double line buffer (bank = line_y[0]):
//   SETUP    per window: covers this line?, shadow K, row address; sprites: fetch their line
//   CLASSIFY 1 px/clock: top layer L1, layer L2 under a translucent L1, nearest shadows sh1 / sh2;
//            runs of equal L1 / L2 go to two FIFOs -> the fetch engine reads only visible pixels
//   BLEND    1 px/clock: expand formats, darken(L2, sh2), mix(L1, ., a), darken(., sh1), sprite;
//            runs on line N while line N + 1 is set up and classified (line_busy = classify side,
//            line_done = line N is in the output buffer)
// One clock domain (clk = memory clock, ~100 MHz); the output buffer has its own read clock.
// Verilog-2001 for XST.
module mv_comp #(
	parameter NWIN = 8            // windows 0 .. NWIN - 1 (registers of the others written, never shown)
) (
	input             clk,
	input             rst,
	// CPU registers of the VIDEO block: word index = (byte offset from E10000) >> 1
	input             reg_we,
	input      [11:0] reg_a,
	input      [15:0] reg_d,
	input             latch,          // end of vblank: CPU copies -> live
	output            latch_busy,
	output reg        mode,           // live MODE: 0 = 800, 1 = 640 pixels
	// line build
	input             line_start,
	input      [10:0] line_y,
	output reg        line_busy,
	output reg        line_done,
	// memory read port: len words from addr (byte, even) returned in order
	output reg        mem_req,
	output reg [24:0] mem_addr,
	output reg  [9:0] mem_len,
	input             mem_ack,
	input      [15:0] mem_rdata,
	input             mem_rvalid,
	// output line buffer
	input             oclk,
	input             obank,
	input       [9:0] ox,
	output reg [23:0] orgb
);

// ------------------------------------------------------------------ registers

// window registers, CPU copy and live copy: index {window, field}; fields 0 ctrl 1 x 2 y 3 w 4 h
// 5 base hi 6 base lo 7 stride
reg [15:0] wram_cpu [0:127];
reg [15:0] wram_live [0:127];
reg  [2:0] wfield;
reg        wfield_ok;
always @* begin
	wfield_ok = 1'b1;
	case (reg_a[3:0])
	4'd0: wfield = 3'd0;  4'd1: wfield = 3'd1;  4'd2: wfield = 3'd2;  4'd3: wfield = 3'd3;
	4'd4: wfield = 3'd4;  4'd6: wfield = 3'd5;  4'd7: wfield = 3'd6;  4'd8: wfield = 3'd7;
	default: begin wfield = 3'd0; wfield_ok = 1'b0; end
	endcase
end

reg  [7:0] spr_ctrl_c [0:3];
reg [15:0] spr_x_c [0:3], spr_y_c [0:3], spr_bh_c [0:3], spr_bl_c [0:3];
reg        spr_en [0:3];
reg [15:0] spr_x [0:3], spr_y [0:3];
reg [24:0] spr_base [0:3];
reg [23:0] backcol_c, backcol;
reg        mode_c;

// palette: two copies (L1 and L2 read in the same clock), written by the CPU
reg  [7:0] pal_r1 [0:255], pal_r2 [0:255];
reg [15:0] pal_gb1 [0:255], pal_gb2 [0:255];

always @(posedge clk) begin
	if (reg_we) begin
		if (reg_a == 12'h000) mode_c <= reg_d[0];
		if (reg_a == 12'h002) backcol_c[23:16] <= reg_d[7:0];
		if (reg_a == 12'h003) backcol_c[15:0] <= reg_d;
		if (reg_a[11:9] == 3'b001) begin                     // 0x200-0x3FF: palette
			if (!reg_a[0]) begin pal_r1[reg_a[8:1]] <= reg_d[7:0]; pal_r2[reg_a[8:1]] <= reg_d[7:0]; end
			else begin pal_gb1[reg_a[8:1]] <= reg_d; pal_gb2[reg_a[8:1]] <= reg_d; end
		end
		if (reg_a[11:8] == 4'h8 && wfield_ok)                // 0x800-0x8FF: windows
			wram_cpu[{reg_a[7:4], wfield}] <= reg_d;
		if (reg_a[11:5] == 7'b1001000) begin                 // 0x900-0x91F: sprites
			case (reg_a[2:0])
			3'd0: spr_ctrl_c[reg_a[4:3]] <= reg_d[7:0];
			3'd1: spr_x_c[reg_a[4:3]] <= reg_d;
			3'd2: spr_y_c[reg_a[4:3]] <= reg_d;
			3'd4: spr_bh_c[reg_a[4:3]] <= reg_d;
			3'd5: spr_bl_c[reg_a[4:3]] <= reg_d;
			default: ;
			endcase
		end
	end
end

// latch: copy the window RAM (NWIN x 8 clocks) and the small registers
reg [7:0] lcnt;              // 1..128 while copying word lcnt - 1
assign latch_busy = lcnt != 8'd0 || latch;
integer si;
// the word copied: lcnt - 1 in registers of its own (О7.1: the subtractor on the address of 64 LUT RAMs was the slowest
// path of clk_mem), one for the read of wram_cpu and one for the write of wram_live
(* equivalent_register_removal = "no" *) reg [6:0] lidx_r, lidx_w;
always @(posedge clk) begin
	if (rst) lcnt <= 8'd0;
	else if (latch) begin
		lcnt <= 8'd1;
		lidx_r <= 7'd0; lidx_w <= 7'd0;
		backcol <= backcol_c;
		mode <= mode_c;
		for (si = 0; si < 4; si = si + 1) begin
			spr_en[si] <= spr_ctrl_c[si][0];
			spr_x[si] <= spr_x_c[si];
			spr_y[si] <= spr_y_c[si];
			spr_base[si] <= {spr_bh_c[si][8:0], spr_bl_c[si]};
		end
	end else if (lcnt != 8'd0) begin
		lcnt <= lcnt == NWIN * 8 ? 8'd0 : lcnt + 8'd1;
		lidx_r <= lidx_r + 7'd1; lidx_w <= lidx_w + 7'd1;
	end
	if (lcnt != 8'd0)
		wram_live[lidx_w] <= wram_cpu[lidx_r];
end

// ------------------------------------------------------------------ helpers

function [3:0] pe16;          // index of the lowest set bit
	input [15:0] m;
	integer k;
	begin
		pe16 = 4'd0;
		for (k = 15; k >= 0; k = k - 1)
			if (m[k]) pe16 = k[3:0];
	end
endfunction

function [8:0] a256;          // alpha 0..255 -> 0..256
	input [7:0] a;
	a256 = {1'b0, a} + {8'd0, a[7]};
endfunction

function [8:0] shtab;         // shadow falloff by distance
	input [3:0] d;
	case (d)
	4'd0: shtab = 9'd256; 4'd1: shtab = 9'd230; 4'd2: shtab = 9'd198; 4'd3: shtab = 9'd164;
	4'd4: shtab = 9'd130; 4'd5: shtab = 9'd98;  4'd6: shtab = 9'd70;  4'd7: shtab = 9'd45;
	4'd8: shtab = 9'd25;  4'd9: shtab = 9'd10;  default: shtab = 9'd0;
	endcase
endfunction

// ------------------------------------------------------------------ per-line window state

// compared every pixel (flip-flops)
reg signed [13:0] wx_f [0:15];
reg signed [13:0] wend_f [0:15];
reg        [15:0] covy_f, shy_f, trans_f;
// read by index (distributed RAM)
reg  [8:0] k_r [0:15];
reg [24:0] row_r [0:15];
reg [13:0] wx_r [0:15], wend_r [0:15];
reg  [1:0] fmt_r [0:15];
reg  [7:0] alpha_r [0:15];

localparam S_IDLE = 3'd0, S_SETW = 3'd1, S_SETS = 3'd2, S_CLASS = 3'd3;
reg  [2:0] st;
reg [10:0] y;
reg        bank;
wire [9:0] hmax = mode ? 10'd639 : 10'd799;

// setup of one window: read its 8 words (async), then compute in 3 clocks
reg  [3:0] sw;              // window
reg  [3:0] sstep;
reg [15:0] f_ctrl, f_x, f_y, f_w, f_h, f_bh, f_bl, f_stride;
wire [15:0] wword = wram_live[{sw, sstep[2:0]}];
reg signed [13:0] dyw;
reg        [24:0] row_prod;
reg         [8:0] k_part;
reg         [3:0] dy;
wire signed [13:0] sx = {{2{f_x[11]}}, f_x[11:0]};
wire signed [13:0] sy = {{2{f_y[11]}}, f_y[11:0]};
wire        [10:0] ww = f_w[10:0], hh = f_h[10:0];
wire               wvalid = f_ctrl[0] && ww != 11'd0 && hh != 11'd0;
wire signed [13:0] hh_s = {3'd0, hh};
wire [16:0] kp_w = shtab(dy) * 8'd102;                 // 9 x 8 bits
wire [17:0] ka_w = k_part * a256(f_ctrl[15:8]);         // 9 x 9 bits

// ------------------------------------------------------------------ classify pipeline

reg  [9:0] px;              // next pixel to classify
reg        cls_run, cls_flush;
// C1
reg        c1_v, c1_last;
reg  [9:0] c1_px;
reg [15:0] c1_cov, c1_shx;
// C2
reg        c2_v, c2_last;
reg  [9:0] c2_px;
reg  [3:0] c2_l1, c2_l2, c2_s1, c2_s2;
reg        c2_l1v, c2_l2v, c2_s1v, c2_s2v, c2_tr;
// C3
reg        c3_v;
reg  [9:0] c3_px;
reg  [3:0] c3_l1, c3_l2;
reg        c3_l1v, c3_l2v, c3_s1v, c3_s2v;
reg  [3:0] c3_d1, c3_d2;     // distance to the shadow core (the table is read in C3: 100 MHz)
reg  [8:0] c3_k1, c3_k2;
// C4
reg        c4_v;
reg  [9:0] c4_px;
reg [27:0] c4_word;

// per-pixel coverage (combinational from px)
wire signed [13:0] px_s  = {4'd0, px};
reg  signed [13:0] px_p1, px_m8;   // px + 1, px - 8 kept with px (100 MHz)
reg  [15:0] cov_c, shx_c;
integer ci;
always @* begin
	for (ci = 0; ci < 16; ci = ci + 1) begin
		cov_c[ci] = ci < NWIN && covy_f[ci] && px_s >= wx_f[ci] && px_s < wend_f[ci];
		shx_c[ci] = ci < NWIN && shy_f[ci] && px_p1 >= wx_f[ci] && px_m8 <= wend_f[ci];  // x in [wx-1, wend+8]
	end
end

// C1 -> C1b masks by prefix OR (no encoders): pre[i] = some window above i covers
function [15:0] preor; input [15:0] m; integer k; begin
	preor[0] = 1'b0;
	for (k = 1; k < 16; k = k + 1) preor[k] = preor[k - 1] | m[k - 1];
end endfunction
wire [15:0] pre1_c = preor(c1_cov);
wire [15:0] cov2_c = c1_cov & pre1_c;                  // covering windows below L1
wire [15:0] pre2_c = preor(cov2_c);
wire        tr_c = |(c1_cov & ~pre1_c & trans_f);      // L1 is translucent
wire [15:0] s1m_c = c1_shx & ~pre1_c & ~c1_cov;         // shadows above L1
wire [15:0] s2m_c = c1_shx & pre1_c & ~pre2_c & ~cov2_c; // shadows between L1 and L2
reg         c1b_v, c1b_last, c1b_tr;
reg   [9:0] c1b_px;
reg  [15:0] c1b_cov, c1b_cov2, c1b_s1m, c1b_s2m;

wire [17:0] st1_w = shtab(c3_d1) * c3_k1;
wire [17:0] st2_w = shtab(c3_d2) * c3_k2;
// C2 -> C3: distance to the shadow core [wx + 8, wend - 1]
wire signed [13:0] c2_pxs = {4'd0, c2_px};
wire signed [13:0] x0a = $signed(wx_r[c2_s1]) + 14'sd8, x1a = $signed(wend_r[c2_s1]) - 14'sd1;
wire signed [13:0] x0b = $signed(wx_r[c2_s2]) + 14'sd8, x1b = $signed(wend_r[c2_s2]) - 14'sd1;
wire signed [13:0] dxa = c2_pxs < x0a ? x0a - c2_pxs : c2_pxs > x1a ? c2_pxs - x1a : 14'sd0;
wire signed [13:0] dxb = c2_pxs < x0b ? x0b - c2_pxs : c2_pxs > x1b ? c2_pxs - x1b : 14'sd0;

// runs for the fetch engine: FIFOs of {window, x start, count}
reg [23:0] fq1 [0:15], fq2 [0:15];
reg  [4:0] fq1_n, fq2_n;
reg  [3:0] fq1_w, fq1_r, fq2_w, fq2_r;
reg        run1_v, run2_v;
reg  [3:0] run1_win, run2_win;
reg  [9:0] run1_xs, run1_n, run2_xs, run2_n;
wire       fq_room = fq1_n < 5'd11 && fq2_n < 5'd11;
reg        fq1_pop, fq2_pop;
// pushes this clock (for the counts)
wire push1 = (c2_v && (c2_px == 10'd0 || !run1_v || {c2_l1v, c2_l1} != {1'b1, run1_win}) && run1_v && c2_px != 10'd0)
             || (cls_flush && run1_v);
wire push2 = (c2_v && (c2_px == 10'd0 || !run2_v || {c2_l2v, c2_l2} != {1'b1, run2_win}) && run2_v && c2_px != 10'd0)
             || (cls_flush && run2_v);



// control word of a pixel: {l1v, l1, l2v, l2, st1, st2}
reg [27:0] ctl_ram [0:2047];

// ------------------------------------------------------------------ fetch engine

reg  [2:0] fe;               // 0 idle, 1 address, 4 length, 2 request, 3 data
reg [24:0] fe_byte_r;
reg  [1:0] fe_fmt;
reg  [1:0] fe_tag;           // 0 L1, 1 L2, 2 sprite
reg  [3:0] fe_win;
reg  [1:0] fe_spr;
reg  [9:0] fe_xs, fe_n, fe_words;
reg  [9:0] fe_k;             // pixel index of the next word (non-CLUT) / word index (CLUT)
reg        fe_clut, fe_odd;
reg  [3:0] spr_pend;         // sprites still to fetch for this line
reg  [4:0] spr_dy [0:3];
reg  [3:0] spr_on;           // sprite on this line
reg        spr_load;

// source pixels: [tag][bank] RAMs, address {line bank, x >> 1}
reg [15:0] src10 [0:1023], src11 [0:1023], src20 [0:1023], src21 [0:1023];
reg [15:0] sprm0 [0:63], sprm1 [0:63], sprm2 [0:63], sprm3 [0:63];   // {line bank, x}

wire [10:0] fe_k2 = {fe_k, 1'b0};
wire signed [11:0] khi = $signed({1'b0, fe_k2}) - $signed({11'd0, fe_odd});   // CLUT: pixel of the high byte
wire signed [11:0] klo = khi + 12'sd1;
wire        hi_ok = khi >= 0 && khi < $signed({2'b0, fe_n});
wire        lo_ok = klo >= 0 && klo < $signed({2'b0, fe_n});
wire  [9:0] p_hi = fe_xs + khi[9:0];
wire  [9:0] p_lo = fe_xs + klo[9:0];
wire  [9:0] p_rgb = fe_xs + fe_k;

wire [10:0] off_x = fe_xs - wx_r[fe_win][10:0];
wire [24:0] fe_byte = row_r[fe_win] + (fmt_r[fe_win] == 2'd1 ? {14'd0, off_x} : {13'd0, off_x, 1'b0});

always @(posedge clk) begin
	fq1_pop <= 1'b0;
	fq2_pop <= 1'b0;
	if (rst) begin
		fe <= 3'd0;
		mem_req <= 1'b0;
	end else case (fe)
	3'd0: if (spr_pend != 4'd0) begin
			fe_tag <= 2'd2;
			fe_spr <= spr_pend[0] ? 2'd0 : spr_pend[1] ? 2'd1 : spr_pend[2] ? 2'd2 : 2'd3;
			fe <= 3'd1;
		end else if (fq1_n != 5'd0 && !fq1_pop) begin
			{fe_win, fe_xs, fe_n} <= fq1[fq1_r];
			fq1_pop <= 1'b1;
			fe_tag <= 2'd0;
			fe <= 3'd1;
		end else if (fq2_n != 5'd0 && !fq2_pop) begin
			{fe_win, fe_xs, fe_n} <= fq2[fq2_r];
			fq2_pop <= 1'b1;
			fe_tag <= 2'd1;
			fe <= 3'd1;
		end
	3'd1: begin
		fe_k <= 10'd0;
		if (fe_tag == 2'd2) begin
			mem_addr <= spr_base[fe_spr] + {15'd0, spr_dy[fe_spr], 6'd0};
			mem_len <= 10'd32;
			fe_words <= 10'd32;
			fe_clut <= 1'b0;
			spr_pend[fe_spr] <= 1'b0;
			mem_req <= 1'b1;
			fe <= 3'd2;
		end else begin
			fe_byte_r <= fe_byte;               // the address first, the length a clock later (100 MHz)
			fe_fmt <= fmt_r[fe_win];
			fe <= 3'd4;
		end
	end
	3'd4: begin
		fe_clut <= fe_fmt == 2'd1;
		fe_odd <= fe_fmt == 2'd1 && fe_byte_r[0];
		mem_addr <= {fe_byte_r[24:1], 1'b0};
		if (fe_fmt == 2'd1) begin
			mem_len <= ({1'b0, fe_n} + {10'd0, fe_byte_r[0]} + 11'd1) >> 1;
			fe_words <= ({1'b0, fe_n} + {10'd0, fe_byte_r[0]} + 11'd1) >> 1;
		end else begin
			mem_len <= fe_n;
			fe_words <= fe_n;
		end
		mem_req <= 1'b1;
		fe <= 3'd2;
	end
	3'd2: if (mem_ack) begin
		mem_req <= 1'b0;
		fe <= 3'd3;
	end
	3'd3: if (mem_rvalid) begin
		fe_k <= fe_k + 10'd1;
		if (fe_words == 10'd1) fe <= 3'd0;
		fe_words <= fe_words - 10'd1;
	end
	default: fe <= 3'd0;
	endcase
	if (line_start && st == S_IDLE) spr_pend <= 4'd0;
	if (spr_load) spr_pend <= spr_on;
end

// source RAM writes
wire        wr_on = fe == 3'd3 && mem_rvalid;
wire        w_l1 = wr_on && fe_tag == 2'd0, w_l2 = wr_on && fe_tag == 2'd1;
// bank 0 / bank 1 write: CLUT high / low byte go to the banks of their pixel parity
wire        hi_b = p_hi[0], lo_b = p_lo[0];
wire        we_b0 = fe_clut ? (hi_ok && !hi_b) || (lo_ok && !lo_b) : !p_rgb[0];
wire        we_b1 = fe_clut ? (hi_ok && hi_b) || (lo_ok && lo_b) : p_rgb[0];
wire  [9:0] pa_b0 = fe_clut ? (!hi_b ? p_hi : p_lo) : p_rgb;
wire  [9:0] pa_b1 = fe_clut ? (hi_b ? p_hi : p_lo) : p_rgb;
wire [15:0] d_b0 = fe_clut ? {8'd0, !hi_b ? mem_rdata[15:8] : mem_rdata[7:0]} : mem_rdata;
wire [15:0] d_b1 = fe_clut ? {8'd0, hi_b ? mem_rdata[15:8] : mem_rdata[7:0]} : mem_rdata;

always @(posedge clk) begin
	if (w_l1 && we_b0) src10[{bank, pa_b0[9:1]}] <= d_b0;
	if (w_l1 && we_b1) src11[{bank, pa_b1[9:1]}] <= d_b1;
	if (w_l2 && we_b0) src20[{bank, pa_b0[9:1]}] <= d_b0;
	if (w_l2 && we_b1) src21[{bank, pa_b1[9:1]}] <= d_b1;
	if (wr_on && fe_tag == 2'd2) begin
		case (fe_spr)
		2'd0: sprm0[{bank, fe_k[4:0]}] <= mem_rdata;
		2'd1: sprm1[{bank, fe_k[4:0]}] <= mem_rdata;
		2'd2: sprm2[{bank, fe_k[4:0]}] <= mem_rdata;
		default: sprm3[{bank, fe_k[4:0]}] <= mem_rdata;
		endcase
	end
end

// ------------------------------------------------------------------ blend pipeline

reg  [9:0] bx;               // next pixel to blend
reg        b_run;
reg        b_busy;             // a line is being blended (bank b_bank) while the next one is classified
reg        b_bank;
reg  [3:0] b_spr_on;
reg        b0_v, b1_v, b2_v, b3_v, b4_v, b5_v, b6_v;
reg  [9:0] b0_x, b1_x, b2_x, b3_x, b4_x, b5_x, b6_x;
// stage 1: RAM outputs
reg [27:0] b1_ctl;
reg [15:0] b1_s10, b1_s11, b1_s20, b1_s21;
always @(posedge clk) begin
	b1_ctl <= ctl_ram[{b_bank, bx}];
	b1_s10 <= src10[{b_bank, bx[9:1]}];
	b1_s11 <= src11[{b_bank, bx[9:1]}];
	b1_s20 <= src20[{b_bank, bx[9:1]}];
	b1_s21 <= src21[{b_bank, bx[9:1]}];
end
wire        b1_l1v = b1_ctl[27], b1_l2v = b1_ctl[22];
wire  [3:0] b1_l1 = b1_ctl[26:23], b1_l2 = b1_ctl[21:18];
wire [15:0] b1_p1 = b1_x[0] ? b1_s11 : b1_s10;
wire [15:0] b1_p2 = b1_x[0] ? b1_s21 : b1_s20;
// stage 2: palette, window format
reg  [7:0] b2_pr1, b2_pr2;
reg [15:0] b2_pgb1, b2_pgb2;
always @(posedge clk) begin
	b2_pr1 <= pal_r1[b1_p1[7:0]];  b2_pgb1 <= pal_gb1[b1_p1[7:0]];
	b2_pr2 <= pal_r2[b1_p2[7:0]];  b2_pgb2 <= pal_gb2[b1_p2[7:0]];
end
reg [15:0] b2_p1, b2_p2;
reg  [1:0] b2_f1, b2_f2;
reg  [7:0] b2_al;
reg        b2_l1v, b2_l2v;
reg  [8:0] b2_st1, b2_st2;
// sprites: topmost pixel with alpha > 0
reg [15:0] b2_spx, b3_spx, b4_spx, b5_spx;
reg        b2_sph, b3_sph, b4_sph, b5_sph;

function [7:0] x565r; input [15:0] p; x565r = {p[15:11], p[15:13]}; endfunction
function [7:0] x565g; input [15:0] p; x565g = {p[10:5], p[10:9]}; endfunction
function [7:0] x565b; input [15:0] p; x565b = {p[4:0], p[4:2]}; endfunction
function [7:0] x4;    input [3:0] v;  x4 = {v, v}; endfunction

// stage 3: colours of L1 / L2, alpha of L1
reg  [7:0] b3_r1, b3_g1, b3_b1, b3_r2, b3_g2, b3_b2, b3_a;
reg  [8:0] b3_st1, b3_st2;
// stage 4: L2 darkened, k
reg  [7:0] b4_r1, b4_g1, b4_b1, b4_r2, b4_g2, b4_b2;
reg  [8:0] b4_k, b4_st1;
// stage 5: mixed
reg  [7:0] b5_r, b5_g, b5_b;
reg  [8:0] b5_st1;
// stage 6: darkened by sh1
reg  [7:0] b6_r, b6_g, b6_b;
reg [15:0] b6_spx;
reg        b6_sph;
reg [23:0] out_ram [0:2047];
reg        b7_v;
reg  [9:0] b7_x;
reg [23:0] b7_rgb;

wire signed [13:0] bx_s = {4'd0, b1_x};
reg  [15:0] spx_c;
reg         sph_c;
reg  [15:0] sp_pix [0:3];
reg  [3:0]  sp_hit;
integer sk;
always @* begin
	for (sk = 0; sk < 4; sk = sk + 1) sp_hit[sk] = 1'b0;
	sp_pix[0] = sprm0[{b_bank, bx_s[4:0] - spr_x[0][4:0]}];
	sp_pix[1] = sprm1[{b_bank, bx_s[4:0] - spr_x[1][4:0]}];
	sp_pix[2] = sprm2[{b_bank, bx_s[4:0] - spr_x[2][4:0]}];
	sp_pix[3] = sprm3[{b_bank, bx_s[4:0] - spr_x[3][4:0]}];
	for (sk = 0; sk < 4; sk = sk + 1)
		sp_hit[sk] = b_spr_on[sk] && bx_s >= $signed(spr_x[sk][13:0]) && bx_s < $signed(spr_x[sk][13:0]) + 14'sd32
		             && sp_pix[sk][15:12] != 4'd0;
	sph_c = |sp_hit;
	spx_c = sp_hit[0] ? sp_pix[0] : sp_hit[1] ? sp_pix[1] : sp_hit[2] ? sp_pix[2] : sp_pix[3];
end

wire [8:0] ka = a256(b2_al);
wire [11:0] a4x17 = {4'd0, b2_p1[15:12], b2_p1[15:12]};
wire [16:0] a_argb = ka * a4x17[7:0];

// darken / mix helpers as expressions
function [7:0] dk; input [7:0] c; input [8:0] s; reg [16:0] m; begin m = c * s; dk = c - m[15:8]; end endfunction

wire signed [9:0] dr = {2'b0, b4_r1} - {2'b0, b4_r2};
wire signed [9:0] dg = {2'b0, b4_g1} - {2'b0, b4_g2};
wire signed [9:0] db = {2'b0, b4_b1} - {2'b0, b4_b2};
wire signed [19:0] mr = dr * $signed({1'b0, b4_k});
wire signed [19:0] mg = dg * $signed({1'b0, b4_k});
wire signed [19:0] mb = db * $signed({1'b0, b4_k});
wire  [8:0] spk = a256({b6_spx[15:12], b6_spx[15:12]});
wire signed [9:0] sr_d = {2'b0, b6_spx[11:8], b6_spx[11:8]} - {2'b0, b6_r};
wire signed [9:0] sg_d = {2'b0, b6_spx[7:4], b6_spx[7:4]} - {2'b0, b6_g};
wire signed [9:0] sb_d = {2'b0, b6_spx[3:0], b6_spx[3:0]} - {2'b0, b6_b};
wire signed [19:0] smr = sr_d * $signed({1'b0, spk});
wire signed [19:0] smg = sg_d * $signed({1'b0, spk});
wire signed [19:0] smb = sb_d * $signed({1'b0, spk});
wire [7:0] o_r = b6_sph ? b6_r + smr[15:8] : b6_r;
wire [7:0] o_g = b6_sph ? b6_g + smg[15:8] : b6_g;
wire [7:0] o_b = b6_sph ? b6_b + smb[15:8] : b6_b;

always @(posedge clk) begin
	// stage 2
	b2_v <= b1_v; b2_x <= b1_x;
	b2_p1 <= b1_p1; b2_p2 <= b1_p2;
	b2_f1 <= fmt_r[b1_l1]; b2_f2 <= fmt_r[b1_l2];
	b2_al <= alpha_r[b1_l1];
	b2_l1v <= b1_l1v; b2_l2v <= b1_l2v;
	b2_st1 <= b1_ctl[17:9]; b2_st2 <= b1_ctl[8:0];
	b2_spx <= spx_c; b2_sph <= sph_c;
	// stage 3
	b3_v <= b2_v; b3_x <= b2_x;
	if (!b2_l1v) begin
		b3_r1 <= backcol[23:16]; b3_g1 <= backcol[15:8]; b3_b1 <= backcol[7:0]; b3_a <= 8'd255;
	end else case (b2_f1)
	2'd1: begin b3_r1 <= b2_pr1; b3_g1 <= b2_pgb1[15:8]; b3_b1 <= b2_pgb1[7:0]; b3_a <= b2_al; end
	2'd2: begin b3_r1 <= x4(b2_p1[11:8]); b3_g1 <= x4(b2_p1[7:4]); b3_b1 <= x4(b2_p1[3:0]); b3_a <= a_argb[15:8]; end
	default: begin b3_r1 <= x565r(b2_p1); b3_g1 <= x565g(b2_p1); b3_b1 <= x565b(b2_p1); b3_a <= b2_al; end
	endcase
	if (!b2_l2v) begin
		b3_r2 <= backcol[23:16]; b3_g2 <= backcol[15:8]; b3_b2 <= backcol[7:0];
	end else case (b2_f2)
	2'd1: begin b3_r2 <= b2_pr2; b3_g2 <= b2_pgb2[15:8]; b3_b2 <= b2_pgb2[7:0]; end
	2'd2: begin b3_r2 <= x4(b2_p2[11:8]); b3_g2 <= x4(b2_p2[7:4]); b3_b2 <= x4(b2_p2[3:0]); end
	default: begin b3_r2 <= x565r(b2_p2); b3_g2 <= x565g(b2_p2); b3_b2 <= x565b(b2_p2); end
	endcase
	b3_st1 <= b2_st1; b3_st2 <= b2_st2;
	b3_spx <= b2_spx; b3_sph <= b2_sph;
	// stage 4: darken(L2, sh2), k = A(a)
	b4_v <= b3_v; b4_x <= b3_x;
	b4_r1 <= b3_r1; b4_g1 <= b3_g1; b4_b1 <= b3_b1;
	b4_r2 <= dk(b3_r2, b3_st2); b4_g2 <= dk(b3_g2, b3_st2); b4_b2 <= dk(b3_b2, b3_st2);
	b4_k <= a256(b3_a);
	b4_st1 <= b3_st1;
	b4_spx <= b3_spx; b4_sph <= b3_sph;
	// stage 5: mix = d + ((s - d) * k >>> 8)
	b5_v <= b4_v; b5_x <= b4_x;
	b5_r <= b4_r2 + mr[15:8]; b5_g <= b4_g2 + mg[15:8]; b5_b <= b4_b2 + mb[15:8];
	b5_st1 <= b4_st1;
	b5_spx <= b4_spx; b5_sph <= b4_sph;
	// stage 6: darken(., sh1)
	b6_v <= b5_v; b6_x <= b5_x;
	b6_r <= dk(b5_r, b5_st1); b6_g <= dk(b5_g, b5_st1); b6_b <= dk(b5_b, b5_st1);
	b6_spx <= b5_spx; b6_sph <= b5_sph;
	// stage 7: sprite mix; stage 8: write
	b7_v <= b6_v; b7_x <= b6_x; b7_rgb <= {o_r, o_g, o_b};
	if (b7_v) out_ram[{b_bank, b7_x}] <= b7_rgb;
end

always @(posedge oclk)
	orgb <= out_ram[{obank, ox}];

// ------------------------------------------------------------------ main FSM

integer wi;
always @(posedge clk) begin
	line_done <= 1'b0;
	c4_v <= 1'b0;
	if (rst) begin
		st <= S_IDLE;
		line_busy <= 1'b0;
		cls_run <= 1'b0; cls_flush <= 1'b0;
		c1_v <= 1'b0; c1b_v <= 1'b0; c2_v <= 1'b0; c3_v <= 1'b0;
		b_run <= 1'b0;
		b_busy <= 1'b0;
		b0_v <= 1'b0; b1_v <= 1'b0;
		fq1_n <= 5'd0; fq2_n <= 5'd0; fq1_w <= 4'd0; fq1_r <= 4'd0; fq2_w <= 4'd0; fq2_r <= 4'd0;
		run1_v <= 1'b0; run2_v <= 1'b0;
	end else begin
		// FIFO pops from the fetch engine
		if (fq1_pop) begin fq1_r <= fq1_r + 4'd1; end
		if (fq2_pop) begin fq2_r <= fq2_r + 4'd1; end

		case (st)
		S_IDLE: if (line_start) begin
			st <= S_SETW;
			line_busy <= 1'b1;
			y <= line_y;
			bank <= line_y[0];
			sw <= 4'd0;
			sstep <= 4'd0;
		end
		S_SETW: begin
			sstep <= sstep + 4'd1;
			case (sstep)
			4'd0: f_ctrl <= wword;  4'd1: f_x <= wword;  4'd2: f_y <= wword;  4'd3: f_w <= wword;
			4'd4: f_h <= wword;     4'd5: f_bh <= wword; 4'd6: f_bl <= wword; 4'd7: f_stride <= wword;
			4'd8: begin
				dyw <= $signed({3'd0, y}) - sy;
			end
			4'd9: begin
				// dy distance to the shadow core rows [wy + 10, wy + h + 1]
				dy <= dyw < 14'sd10 ? 4'd10 - dyw[3:0] : dyw > hh_s + 14'sd1 ? dyw[3:0] - hh[3:0] - 4'd1 : 4'd0;
				row_prod <= {f_bh[8:0], f_bl} + dyw[10:0] * f_stride;
			end
			4'd10: k_part <= kp_w[16:8];
			4'd11: begin
				covy_f[sw] <= wvalid && dyw >= 14'sd0 && dyw < hh_s;
				shy_f[sw] <= wvalid && f_ctrl[3] && dyw >= 14'sd1 && dyw <= hh_s + 14'sd10;
				trans_f[sw] <= f_ctrl[2:1] == 2'd2 || f_ctrl[15:8] != 8'hFF;
				wx_f[sw] <= sx;
				wend_f[sw] <= sx + {3'd0, ww};
				wx_r[sw] <= sx;
				wend_r[sw] <= sx + {3'd0, ww};
				k_r[sw] <= ka_w[16:8];
				row_r[sw] <= row_prod;
				fmt_r[sw] <= f_ctrl[2:1];
				alpha_r[sw] <= f_ctrl[15:8];
				sstep <= 4'd0;
				sw <= sw + 4'd1;
				if (sw == NWIN - 1) st <= S_SETS;
			end
			default: ;
			endcase
		end
		S_SETS: begin
			for (wi = 0; wi < 4; wi = wi + 1) begin
				spr_on[wi] <= spr_en[wi] && $signed({3'd0, y}) >= $signed(spr_y[wi][13:0]) &&
				              $signed({3'd0, y}) < $signed(spr_y[wi][13:0]) + 14'sd32;
				spr_dy[wi] <= y[4:0] - spr_y[wi][4:0];
			end
			st <= S_CLASS;
			px <= 10'd0; px_p1 <= 14'sd1; px_m8 <= -14'sd8;
			cls_run <= 1'b1;
		end
		// line classified and fetched: hand it to the blend side (when that is free) and take the next line
		S_CLASS: if (!spr_load && !cls_run && !c1_v && !c1b_v && !c2_v && !c3_v && !c4_v && cls_flush == 1'b0 && fe == 3'd0 &&
		             fq1_n == 5'd0 && fq2_n == 5'd0 && spr_pend == 4'd0 && !fq1_pop && !fq2_pop && !b_busy) begin
			st <= S_IDLE;
			line_busy <= 1'b0;
			b_bank <= bank;
			b_spr_on <= spr_on;
			b_busy <= 1'b1;
			bx <= 10'd0;
			b_run <= 1'b1;
		end
		default: st <= S_IDLE;
		endcase
		if (b_busy && !b_run && !b1_v && !b2_v && !b3_v && !b4_v && !b5_v && !b6_v && !b7_v) begin
			b_busy <= 1'b0;
			line_done <= 1'b1;
		end

		spr_load <= st == S_SETS;
		// ---- classify: C0 -> C1
		c1_v <= cls_run && fq_room;
		c1_last <= px == hmax;
		c1_px <= px;
		c1_cov <= cov_c;
		c1_shx <= shx_c;
		if (cls_run && fq_room) begin
			if (px == hmax) begin cls_run <= 1'b0; end
			px <= px + 10'd1; px_p1 <= px_p1 + 14'sd1; px_m8 <= px_m8 + 14'sd1;
		end
		// C1 -> C1b
		c1b_v <= c1_v; c1b_last <= c1_v && c1_last; c1b_px <= c1_px;
		c1b_cov <= c1_cov; c1b_cov2 <= cov2_c; c1b_tr <= tr_c;
		c1b_s1m <= s1m_c; c1b_s2m <= s2m_c;
		// C1b -> C2
		c2_v <= c1b_v; c2_last <= c1b_last; c2_px <= c1b_px;
		c2_l1 <= pe16(c1b_cov); c2_l1v <= |c1b_cov; c2_tr <= c1b_tr;
		c2_l2 <= pe16(c1b_cov2); c2_l2v <= |c1b_cov2 && c1b_tr;
		c2_s1 <= pe16(c1b_s1m); c2_s1v <= |c1b_s1m;
		c2_s2 <= pe16(c1b_s2m); c2_s2v <= c1b_tr && |c1b_s2m;
		// C2 -> C3
		c3_v <= c2_v; c3_px <= c2_px;
		c3_l1 <= c2_l1; c3_l1v <= c2_l1v; c3_l2 <= c2_l2; c3_l2v <= c2_l2v;
		c3_s1v <= c2_s1v; c3_s2v <= c2_s2v;
		c3_d1 <= dxa[3:0]; c3_k1 <= k_r[c2_s1];
		c3_d2 <= dxb[3:0]; c3_k2 <= k_r[c2_s2];
		// C3 -> C4 -> RAM
		c4_v <= c3_v; c4_px <= c3_px;
		c4_word <= {c3_l1v, c3_l1, c3_l2v, c3_l2,
		            c3_s1v ? st1_w[16:8] : 9'd0,
		            c3_s2v ? st2_w[16:8] : 9'd0};
		if (c4_v) ctl_ram[{bank, c4_px}] <= c4_word;

		// runs at C2
		cls_flush <= 1'b0;
		if (c2_v) begin
			if (c2_px == 10'd0 || !run1_v || {c2_l1v, c2_l1} != {1'b1, run1_win}) begin
				if (run1_v && c2_px != 10'd0) begin
					fq1[fq1_w] <= {run1_win, run1_xs, run1_n};
					fq1_w <= fq1_w + 4'd1;
				end
				run1_v <= c2_l1v; run1_win <= c2_l1; run1_xs <= c2_px; run1_n <= 10'd1;
			end else run1_n <= run1_n + 10'd1;
			if (c2_px == 10'd0 || !run2_v || {c2_l2v, c2_l2} != {1'b1, run2_win}) begin
				if (run2_v && c2_px != 10'd0) begin
					fq2[fq2_w] <= {run2_win, run2_xs, run2_n};
					fq2_w <= fq2_w + 4'd1;
				end
				run2_v <= c2_l2v; run2_win <= c2_l2; run2_xs <= c2_px; run2_n <= 10'd1;
			end else run2_n <= run2_n + 10'd1;
			if (c2_last) cls_flush <= 1'b1;
		end
		if (cls_flush) begin
			if (run1_v) begin fq1[fq1_w] <= {run1_win, run1_xs, run1_n}; fq1_w <= fq1_w + 4'd1; end
			if (run2_v) begin fq2[fq2_w] <= {run2_win, run2_xs, run2_n}; fq2_w <= fq2_w + 4'd1; end
			run1_v <= 1'b0; run2_v <= 1'b0;
		end
		// FIFO counts
		fq1_n <= fq1_n + {4'd0, push1} - {4'd0, fq1_pop};
		fq2_n <= fq2_n + {4'd0, push2} - {4'd0, fq2_pop};

		// ---- blend: B0 (addresses) -> B1
		b1_v <= b_run;
		b1_x <= bx;
		if (b_run) begin
			if (bx == hmax) b_run <= 1'b0;
			bx <= bx + 10'd1;
		end
	end
end

`ifdef MV_DEBUG
parameter DBG_Y = 0;
always @(posedge clk) begin
	if (y == DBG_Y && c4_v && c4_px < 3)
		$display("C4 px %0d l1v %b l1 %0d l2v %b l2 %0d st1 %0d st2 %0d", c4_px, c4_word[27], c4_word[26:23], c4_word[22], c4_word[21:18], c4_word[17:9], c4_word[8:0]);
	if (y == DBG_Y && fe == 3'd4)
		$display("FE tag %0d win %0d xs %0d n %0d byte %h clut %b", fe_tag, fe_win, fe_xs, fe_n, fe_byte, fmt_r[fe_win] == 2'd1);
	if (y == DBG_Y && b3_v && b3_x < 3)
		$display("B3 x %0d c1 %h%h%h a %0d c2 %h%h%h st %0d %0d", b3_x, b3_r1, b3_g1, b3_b1, b3_a, b3_r2, b3_g2, b3_b2, b3_st1, b3_st2);
	if (y == DBG_Y && b1_v && b1_x < 3)
		$display("B1 x %0d p1 %h p2 %h", b1_x, b1_p1, b1_p2);
end
`endif
endmodule
