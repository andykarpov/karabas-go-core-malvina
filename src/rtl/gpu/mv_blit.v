// Malvina blitter (docs/HW.md BLIT, "Пиксельная арифметика"); destination RGB565.
// Works by rows in chunks of up to 256 pixels: read the source chunk, read the destination chunk
// (ops that blend), compute into an output buffer, write it back; skipped pixels (COPY_KEY key,
// BLEND / GLYPH alpha 0) are written with mask = 1 (SDRAM DQM high, memory unchanged).
// COPY with dst > src runs rows bottom-up and chunks right to left (overlap = memmove).
// Verilog-2001 for XST.
module mv_blit (
	input             clk,
	input             rst,
	// registers: word index = (byte offset from E20000) >> 1
	input             reg_we,
	input       [3:0] reg_a,
	input      [15:0] reg_d,
	output reg        busy,
	output reg        done,           // one clock at the end (IRQ BLIT)
	// memory: one burst at a time; read data in order, write data taken on mem_wready
	output reg        mem_req,
	output reg        mem_we,
	output reg [24:0] mem_addr,
	output reg  [8:0] mem_len,        // words, 1..256
	input             mem_ack,
	input      [15:0] mem_rdata,
	input             mem_rvalid,
	output     [15:0] mem_wdata,
	output            mem_wmask,      // 1 = do not write this word
	input             mem_wready
);

// ------------------------------------------------------------------ registers
reg [24:0] r_src, r_dst;
reg [15:0] r_sstride, r_dstride, r_w, r_h, r_key;
reg [31:0] r_color, r_color2;
reg  [2:0] op;

always @(posedge clk) if (reg_we) case (reg_a)
	4'h2: r_src[24:16] <= reg_d[8:0];   4'h3: r_src[15:0] <= reg_d;
	4'h4: r_dst[24:16] <= reg_d[8:0];   4'h5: r_dst[15:0] <= reg_d;
	4'h6: r_sstride <= reg_d;           4'h7: r_dstride <= reg_d;
	4'h8: r_w <= reg_d;                 4'h9: r_h <= reg_d;
	4'hA: r_color[31:16] <= reg_d;      4'hB: r_color[15:0] <= reg_d;
	4'hC: r_color2[31:16] <= reg_d;     4'hD: r_color2[15:0] <= reg_d;
	4'hE: r_key <= reg_d;
	default: ;
endcase

localparam OP_FILL = 3'd1, OP_COPY = 3'd2, OP_KEY = 3'd3, OP_BLEND = 3'd4, OP_GLYPH = 3'd5, OP_GRAD = 3'd6;

function [8:0] a256; input [7:0] a; a256 = {1'b0, a} + {8'd0, a[7]}; endfunction

wire [7:0] ca = r_color[31:24], cr = r_color[23:16], cg = r_color[15:8], cb = r_color[7:0];
wire       use_src = op == OP_COPY || op == OP_KEY || op == OP_BLEND || op == OP_GLYPH;
wire       use_dst = op == OP_BLEND || op == OP_GLYPH || (op == OP_FILL && ca != 8'hFF);

// ------------------------------------------------------------------ state
localparam S_IDLE = 4'd0, S_DIV = 4'd1, S_ROW0 = 4'd2, S_ROW = 4'd3, S_CHUNK = 4'd4, S_RDS = 4'd5,
           S_RDD = 4'd6, S_CALC = 4'd7, S_NEXT = 4'd9, S_MEM = 4'd10;
reg  [3:0] st, st_ret;
reg        back;
reg [15:0] y, cx;            // row counter (0..H-1 in processing order), chunk start pixel
reg  [8:0] n;                // pixels in this chunk
reg [24:0] srow, drow;       // byte address of the current rows
reg        godd;             // GLYPH: chunk source starts at an odd byte
reg [15:0] grow_y;           // GRADV: real row index (always top-down)

// buffers
reg [15:0] sbuf [0:255], dbuf [0:255];
reg [16:0] obuf [0:255];
reg  [8:0] wk;               // word index while reading / writing
reg  [8:0] wleft;            // words left in the burst - 1
reg        wlast;            // wleft == 0

// ------------------------------------------------------------------ GRADV step: ((c2 - c1) << 16) / max(H - 1, 1), toward zero
reg  [1:0] dch;              // channel being divided
reg  [4:0] dbit;
reg [23:0] dq, drem_q;       // quotient, |dividend| shifted out
reg [16:0] drem;
reg        dneg;
reg signed [24:0] gstep [0:2];
reg        [23:0] gacc [0:2];   // c1 << 16 + step * y (always >= 0)
reg  [15:0] gdiv;            // max(H - 1, 1), set at the start
reg  [23:0] gq [0:2];
reg   [2:0] gneg;
wire  [7:0] c1_ch = dch == 2'd0 ? cr : dch == 2'd1 ? cg : cb;
wire  [7:0] c2_ch = dch == 2'd0 ? r_color2[23:16] : dch == 2'd1 ? r_color2[15:8] : r_color2[7:0];
wire        c_neg = c2_ch < c1_ch;
wire  [7:0] c_mag = c_neg ? c1_ch - c2_ch : c2_ch - c1_ch;
wire [16:0] drem_sh = {drem[15:0], drem_q[23]};
wire        dbitv = drem_sh >= {1'b0, gdiv};
wire [23:0] dq_n = {dq[22:0], dbitv};

// ------------------------------------------------------------------ compute pipeline
reg  [8:0] ck;               // next pixel to compute
reg        c_run;
reg        p1_v, p2_v, p3_v;
reg  [8:0] p1_k, p2_k, p3_k;
reg [15:0] p1_s, p1_d;
reg  [7:0] p1_byte;
// read side (BRAM, registered)
wire [8:0] g_byte = {1'b0, ck[8:1]} + {8'd0, godd};     // GLYPH byte index of pixel ck
reg  [7:0] s_addr;
always @* s_addr = op == OP_GLYPH ? g_byte[8:1] : ck[7:0];
reg        p0_lo_d, p0_lo_byte_d;      // GLYPH: nibble / byte of the pixel being read
always @(posedge clk) begin
	p1_s <= sbuf[s_addr];
	p1_d <= dbuf[ck[7:0]];
end

// pixel colours: expand dst 565
function [7:0] e5; input [4:0] v; e5 = {v, v[4:2]}; endfunction
function [7:0] e6; input [5:0] v; e6 = {v, v[5:4]}; endfunction
wire [7:0] dr8 = e5(p1_d[15:11]), dg8 = e6(p1_d[10:5]), db8 = e5(p1_d[4:0]);

// stage 2: source colour and alpha
reg  [7:0] p2_r, p2_g, p2_b, p2_a, p2_dr, p2_dg, p2_db;
reg        p2_skip;
reg [15:0] p2_raw;
wire [3:0] a4g_sel = (p0_lo_byte_d ? (p0_lo_d ? p1_s[3:0] : p1_s[7:4]) : (p0_lo_d ? p1_s[11:8] : p1_s[15:12]));
wire [16:0] ga_m = {a4g_sel, a4g_sel} * a256(ca);        // (a4*17) * A(ca)

// stage 3: mix
reg  [8:0] p3_k9;
wire signed [9:0] mdr = {2'b0, p2_r} - {2'b0, p2_dr};
wire signed [9:0] mdg = {2'b0, p2_g} - {2'b0, p2_dg};
wire signed [9:0] mdb = {2'b0, p2_b} - {2'b0, p2_db};
wire  [8:0] kk = a256(p2_a);
wire signed [19:0] mmr = mdr * $signed({1'b0, kk});
wire signed [19:0] mmg = mdg * $signed({1'b0, kk});
wire signed [19:0] mmb = mdb * $signed({1'b0, kk});
// stage 3 registers the products (100 MHz: sub + multiply, then add + write in stage 4)
reg  [7:0] p3_mr, p3_mg, p3_mb, p3_dr, p3_dg, p3_db, p3_r, p3_g, p3_b;
reg        p3_skip;
reg [15:0] p3_raw;
wire [7:0] xr = p3_dr + p3_mr, xg = p3_dg + p3_mg, xb = p3_db + p3_mb;

// GRADV dither for the pixel (row grow_y, column cx + k)
reg  [3:0] bay;
wire [15:0] gx = cx + {7'd0, p1_k};
always @* case ({grow_y[1:0], gx[1:0]})
	4'h0: bay = 4'd0;  4'h1: bay = 4'd8;  4'h2: bay = 4'd2;  4'h3: bay = 4'd10;
	4'h4: bay = 4'd12; 4'h5: bay = 4'd4;  4'h6: bay = 4'd14; 4'h7: bay = 4'd6;
	4'h8: bay = 4'd3;  4'h9: bay = 4'd11; 4'hA: bay = 4'd1;  4'hB: bay = 4'd9;
	4'hC: bay = 4'd15; 4'hD: bay = 4'd7;  4'hE: bay = 4'd13; default: bay = 4'd5;
endcase
wire [7:0] gv_r = gacc[0][23:16], gv_g = gacc[1][23:16], gv_b = gacc[2][23:16];
wire [8:0] tr = {1'b0, gv_r} + {6'd0, bay[3:1]};
wire [8:0] tg = {1'b0, gv_g} + {7'd0, bay[3:2]};
wire [8:0] tb = {1'b0, gv_b} + {6'd0, bay[3:1]};
wire [7:0] dr_c = tr[8] ? 8'd255 : tr[7:0], dg_c = tg[8] ? 8'd255 : tg[7:0], db_c = tb[8] ? 8'd255 : tb[7:0];

always @(posedge clk) begin
	// stage 1: RAM data of pixel ck issued last clock
	p1_v <= c_run; p1_k <= ck;
	p0_lo_d <= ck[0];
	p0_lo_byte_d <= g_byte[0];
	// stage 1 -> 2
	p2_v <= p1_v; p2_k <= p1_k;
	p2_dr <= dr8; p2_dg <= dg8; p2_db <= db8;
	p2_skip <= 1'b0;
	p2_raw <= p1_s;
	case (op)
	OP_FILL: begin p2_r <= cr; p2_g <= cg; p2_b <= cb; p2_a <= ca; end
	OP_BLEND: begin
		p2_r <= {p1_s[11:8], p1_s[11:8]}; p2_g <= {p1_s[7:4], p1_s[7:4]}; p2_b <= {p1_s[3:0], p1_s[3:0]};
		p2_a <= {p1_s[15:12], p1_s[15:12]};
		p2_skip <= p1_s[15:12] == 4'd0;
	end
	OP_GLYPH: begin
		p2_r <= cr; p2_g <= cg; p2_b <= cb; p2_a <= ga_m[15:8];
		p2_skip <= a4g_sel == 4'd0;
	end
	OP_KEY: p2_skip <= p1_s == r_key;
	OP_GRAD: begin p2_r <= dr_c; p2_g <= dg_c; p2_b <= db_c; p2_a <= 8'hFF; end
	default: ;
	endcase
	// stage 2 -> 3: the products
	p3_v <= p2_v; p3_k <= p2_k;
	p3_mr <= mmr[15:8]; p3_mg <= mmg[15:8]; p3_mb <= mmb[15:8];
	p3_dr <= p2_dr; p3_dg <= p2_dg; p3_db <= p2_db;
	p3_r <= p2_r; p3_g <= p2_g; p3_b <= p2_b;
	p3_skip <= p2_skip; p3_raw <= p2_raw;
	// stage 3 -> 4: output word
	if (p3_v) case (op)
	OP_COPY, OP_KEY: obuf[p3_k[7:0]] <= {p3_skip, p3_raw};
	OP_GRAD: obuf[p3_k[7:0]] <= {1'b0, p3_r[7:3], p3_g[7:2], p3_b[7:3]};
	OP_FILL: obuf[p3_k[7:0]] <= ca == 8'hFF ? {1'b0, cr[7:3], cg[7:2], cb[7:3]} : {1'b0, xr[7:3], xg[7:2], xb[7:3]};
	default: obuf[p3_k[7:0]] <= {p3_skip, xr[7:3], xg[7:2], xb[7:3]};
	endcase
end

// write data: BRAM read one word ahead
reg  [8:0] wnext;
reg [16:0] wword;
always @(posedge clk) wword <= obuf[wnext[7:0]];
assign mem_wdata = wword[15:0];
assign mem_wmask = wword[16];

// ------------------------------------------------------------------ main FSM
wire [15:0] last_cx = {r_w[15:8] - {7'd0, r_w[7:0] == 8'd0}, 8'd0};   // start of the last chunk ((W-1) & ~255)
wire [15:0] h_m1 = r_h - 16'd1;
wire [24:0] glyph_b = srow + {10'd0, cx[15:1]};
wire  [8:0] gbytes = ({1'b0, n} + 10'd1) >> 1;                  // A4 bytes of the chunk (cx even)
wire  [9:0] gwords = ({1'b0, gbytes} + {9'd0, glyph_b[0]} + 10'd1) >> 1;
reg  [31:0] mul_s, mul_d;
integer gi;

always @(posedge clk) begin
	done <= 1'b0;
	if (rst) begin
		st <= S_IDLE;
		busy <= 1'b0;
		mem_req <= 1'b0;
		c_run <= 1'b0;
	end else begin
		case (st)
		S_IDLE: if (reg_we && reg_a == 4'h0) begin
			op <= reg_d[2:0];
			if (reg_d[2:0] == 3'd0 || reg_d[2:0] == 3'd7 || r_w == 16'd0 || r_h == 16'd0) done <= 1'b1;
			else begin
				busy <= 1'b1;
				back <= reg_d[2:0] == OP_COPY && r_dst > r_src || reg_d[2:0] == OP_KEY && r_dst > r_src;
				dch <= 2'd0; dbit <= 5'd0; drem <= 17'd0;
				gdiv <= r_h > 16'd1 ? r_h - 16'd1 : 16'd1;
				st <= reg_d[2:0] == OP_GRAD ? S_DIV : S_ROW0;
			end
		end
		S_DIV: begin      // restoring division of |c2 - c1| << 16 by gdiv, 24 steps per channel
			if (dbit == 5'd0) begin
				drem_q <= {c_mag, 16'd0};
				drem <= 17'd0;
				dneg <= c_neg;
				dbit <= 5'd1;
			end else begin
				drem_q <= {drem_q[22:0], 1'b0};
				drem <= dbitv ? drem_sh - {1'b0, gdiv} : drem_sh;
				dq <= dq_n;
				dbit <= dbit + 5'd1;
				if (dbit == 5'd24) begin
					dbit <= 5'd0;
					gq[dch] <= dq_n;
					gneg[dch] <= dneg;
					gacc[dch] <= {c1_ch, 16'd0};
					dch <= dch + 2'd1;
					if (dch == 2'd2) st <= S_ROW0;
				end
			end
		end
		S_ROW0: begin
			for (gi = 0; gi < 3; gi = gi + 1)
				gstep[gi] <= gneg[gi] ? -$signed({1'b0, gq[gi]}) : $signed({1'b0, gq[gi]});
			mul_s <= h_m1 * r_sstride;
			mul_d <= h_m1 * r_dstride;
			y <= 16'd0;
			grow_y <= 16'd0;
			st <= S_ROW;
		end
		S_ROW: begin
			srow <= back ? r_src + mul_s[24:0] : r_src;
			drow <= back ? r_dst + mul_d[24:0] : r_dst;
			cx <= back ? last_cx : 16'd0;
			st <= S_CHUNK;
		end
		S_CHUNK: begin
			// chunk size and source read
			n <= back ? (cx == last_cx ? r_w - last_cx : 9'd256) : (r_w - cx > 16'd256 ? 9'd256 : r_w - cx);
			st <= S_RDS;
		end
		S_RDS: begin
			if (!use_src) st <= S_RDD;
			else begin
				wk <= 9'd0;
				mem_we <= 1'b0;
				if (op == OP_GLYPH) begin
					godd <= glyph_b[0];
					mem_addr <= {glyph_b[24:1], 1'b0};
					mem_len <= gwords[8:0];
					wleft <= gwords[8:0] - 9'd1; wlast <= gwords[8:0] == 9'd1;
				end else begin
					mem_addr <= srow + {8'd0, cx, 1'b0};
					mem_len <= n;
					wleft <= n - 9'd1; wlast <= n == 9'd1;
				end
				mem_req <= 1'b1;
				st <= S_MEM; st_ret <= S_RDD;
			end
		end
		S_RDD: begin
			if (!use_dst) begin st <= S_CALC; ck <= 9'd0; c_run <= 1'b1; end
			else begin
				wk <= 9'd0;
				mem_we <= 1'b0;
				mem_addr <= drow + {8'd0, cx, 1'b0};
				mem_len <= n;
				wleft <= n - 9'd1; wlast <= n == 9'd1;
				mem_req <= 1'b1;
				st <= S_MEM; st_ret <= S_CALC;
			end
		end
		S_MEM: begin       // wait for ack, then the burst
			if (mem_ack) mem_req <= 1'b0;
			if (!mem_req || mem_ack) begin
				if (mem_we ? mem_wready : mem_rvalid) begin
					wk <= wk + 9'd1;
					wleft <= wleft - 9'd1;
					wlast <= wleft == 9'd1;
					if (wlast) begin
						st <= st_ret;
						if (st_ret == S_CALC) begin ck <= 9'd0; c_run <= 1'b1; end
					end
				end
			end
		end
		S_CALC: begin
			if (!c_run && !p1_v && !p2_v && !p3_v) begin
				wk <= 9'd0;
				mem_we <= 1'b1;
				mem_addr <= drow + {8'd0, cx, 1'b0};
				mem_len <= n;
				wleft <= n - 9'd1; wlast <= n == 9'd1;
				mem_req <= 1'b1;
				st <= S_MEM; st_ret <= S_NEXT;
			end
		end
		S_NEXT: begin
			mem_we <= 1'b0;
			if (back ? cx != 16'd0 : cx + 16'd256 < r_w) begin
				cx <= back ? cx - 16'd256 : cx + 16'd256;
				st <= S_CHUNK;
			end else if (y != h_m1) begin
				y <= y + 16'd1;
				srow <= back ? srow - {9'd0, r_sstride} : srow + {9'd0, r_sstride};
				drow <= back ? drow - {9'd0, r_dstride} : drow + {9'd0, r_dstride};
				cx <= back ? last_cx : 16'd0;
				grow_y <= grow_y + 16'd1;
				for (gi = 0; gi < 3; gi = gi + 1) gacc[gi] <= gacc[gi] + gstep[gi][23:0];
				st <= S_CHUNK;
			end else begin
				st <= S_IDLE;
				busy <= 1'b0;
				done <= 1'b1;
			end
		end
		default: st <= S_IDLE;
		endcase

		// compute issue
		if (c_run) begin
			ck <= ck + 9'd1;
			if (ck + 9'd1 == n) c_run <= 1'b0;
		end
	end
end

// buffer writes from reads, write pointer
always @(posedge clk) begin
	if (st == S_MEM && !mem_we && mem_rvalid && (!mem_req || mem_ack)) begin
		if (st_ret == S_RDD) sbuf[wk[7:0]] <= mem_rdata;
		else dbuf[wk[7:0]] <= mem_rdata;
	end
end
always @* wnext = (st == S_MEM && mem_we && mem_wready) ? wk + 9'd1 : (st == S_MEM && mem_we) ? wk : 9'd0;

endmodule
