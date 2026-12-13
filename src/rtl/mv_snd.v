`timescale 1ns / 1ps
`default_nettype none
/*
 mv_snd.v — SND (48 kHz stereo PCM FIFO + 2 voices) and MIDI out of Malvina (docs/HW.md, Ф5, О7.1); reference model
 src/emu/snd.c (snd_push / snd_ctrl / snd_frame / snd_voice_write / snd_vgo / snd_vstat_clear).

 One clock (clk = clk_cpu, 25 MHz). Registers (word index ra = offset >> 1 inside E03000):
   0 DATA hi (latched), 1 DATA lo (pushes the frame), 2 LEVEL (R), 3 THRESH, 4 CTRL, 5 VOL,
   6 UNDERRUN (R), 7 ESP (Н2.1: bit 0 mix the ESP32, R bit 15 its I2S frames come), 8 MIDI DATA, 9 MIDI STATUS (R), 10h VSTAT (R / W1C), 11h VGO (W),
   80h + 16 v + k: voice v (0..NV-1; the places of 2, 3 read 0, take no writes) (k: 0 ADDR hi, 1 ADDR lo, 2 LEN, 3 POS, 4 AVAIL (a write adds), 5 STEP, 6 VOLL, 7 VOLR,
   8 CTRL, 9 LOW; read: POS, AVAIL, VOLL, VOLR, CTRL, the rest 0).
 FIFO 1024 x 32 in block RAM. The read port addresses the head all the time; a frame written at the
 head is in its output 2 clocks later, so a frame is taken only when cnt_d2 (the count 2 clocks ago)
 says it is there. 48 kHz: + 48 modulo 25000 per clock.
 The tick (the 48 kHz clock): the FIFO's frame taken. Then the sequencer, voice by voice: a voice playing (on, not
 paused, AVAIL, LEN) latches what its frame needs (both frames' positions, the fraction, volumes, format) and steps
 (POS, AVAIL, LOW -> VSTAT, irq) in one clock (one step unit for all); its words read from the SRAM (mem_req / mem_ack, mv_soc: between the CPU's accesses),
 volume, interpolation, summed with the FIFO's frame; saturation, x (VOL + 1) >>> 8: out_l, out_r. One 18 x 18
 multiplier. Done well before the next tick (busy: the bench checks).
 The ESP32 (ZiFi32, Н2.1): I2S Philips 16 bit stereo 44.1 kHz (BCK 1.41 MHz) sampled in clk (2 flip-flops, BCK's
 rising edge), no clock of its own; a frame complete at the falling edge of LRCK (the last bit of the right one bit
 later): prev <= cur, cur <= it, ph <= 0. ph + 116 a clock (saturates at FFFF: 565 clocks, the ESP's 566.9). At the
 tick: the ESP's frame = prev + (((cur - prev) >> 1) * (ph >> 1)) >> 14 (the voices' interpolation), latched with
 ESP.0; summed before the saturation and VOL. ESP bit 15: a frame came in the last 63 ticks (~1.3 ms).
 MIDI: 16-byte FIFO, 8N1 at 31250 baud = 800 clocks a bit.
 Verilog-2001 for XST.
*/
module mv_snd (
	input  wire        clk,
	input  wire        rst,
	input  wire        reg_we,            // one clock: write of the word reg_d to register reg_a
	input  wire  [7:0] reg_a,
	input  wire [15:0] reg_d,
	output reg  [15:0] reg_q,             // combinational, by reg_a
	output reg         irq,               // one clock: the level went below THRESH, or a voice below LOW
	output reg  signed [15:0] out_l = 16'sd0,
	output reg  signed [15:0] out_r = 16'sd0,
	output reg         midi_tx = 1'b1,
	output reg         mem_req,           // a word of the SRAM wanted: held until mem_ack
	output reg  [20:0] mem_addr,          // its word address
	input  wire        mem_ack,           // one clock: mem_q is the word
	input  wire [15:0] mem_q,
	output wire        busy,              // the frame of the last tick still being made
	output wire        step_on,           // the bench: voice step_v steps in this clock
	output wire  [1:0] step_v,
	input  wire        i2s_bck,           // the ESP32's I2S (async pins)
	input  wire        i2s_lrck,
	input  wire        i2s_dat,
	output wire        esp_new            // the bench: an ESP frame taken in this clock
);

// ------------------------------------------------------------------ registers
reg [15:0] hi, thresh, underrun;
reg  [7:0] vol;
reg        play;

// ------------------------------------------------------------------ FIFO
reg [31:0] fifo [0:1023];
reg [31:0] fq;
reg  [9:0] wp, rp;
reg [10:0] cnt, cnt_d1, cnt_d2;
wire       push = reg_we && reg_a == 8'd1 && cnt != 11'd1024;
wire       flush = reg_we && reg_a == 8'd4 && reg_d[1];

always @(posedge clk) begin
	if (push) fifo[wp] <= {hi, reg_d};
	fq <= fifo[rp];
end

// 48 kHz
reg [14:0] acc;
wire       tick = acc >= 15'd24952;           // + 48, modulo 25000

reg        take;
reg signed [15:0] sl, sr;
reg  [7:0] vol_q;                       // VOL of this frame

// ------------------------------------------------------------------ voices: registers, the tick's step
localparam NV = 2;                      // voices (О7.1: 2, the Mini G full at 4)
localparam VW = 1;                      // log2 NV: the arrays' index
reg [21:0] v_addr  [0:NV-1];
reg [15:0] v_len   [0:NV-1], v_pos [0:NV-1], v_avail [0:NV-1], v_step [0:NV-1], v_low [0:NV-1], v_frac [0:NV-1];
reg  [8:0] v_voll  [0:NV-1], v_volr [0:NV-1];
reg  [3:0] v_ctrl  [0:NV-1];
reg  [3:0] vstat;
// the voice being made, latched at its step
reg [21:0] l_addr;
reg [15:0] l_pos0, l_pos1, l_frac;
reg  [8:0] l_voll, l_volr;
reg  [1:0] l_fmt;                       // {stereo, u8}

wire       vreg = reg_we && reg_a[7:6] == 2'b10;     // 80h..BFh
wire [1:0] wv = reg_a[5:4];
wire [3:0] wk = reg_a[3:0];
wire [VW-1:0] wvi = wv[VW-1:0];         // reads: gated by wv < NV

// the step: one unit, the sequencer's voice in its Q_VOICE clock (step_on / step_v). A CPU write to a voice counts
// before its step if it comes in an earlier clock, after it if in the same clock or later.
integer i;
wire       stepping;
wire [1:0] sv;
assign step_on = stepping; assign step_v = sv;
wire [VW-1:0] si = sv[VW-1:0];         // sv < NV while stepping
wire [15:0] m_pos = v_pos[si], m_len = v_len[si], m_avail = v_avail[si], m_step = v_step[si], m_frac = v_frac[si];
wire  [3:0] m_ctrl = v_ctrl[si];
wire [15:0] nx = m_pos + 16'd1 == m_len ? 16'd0 : m_pos + 16'd1;    // the next position
reg  [3:0] psnap;                      // the pause bits at the tick: VGO starts its voices on one frame
wire        act = m_ctrl[0] && !psnap[sv] && m_avail != 16'd0 && m_len != 16'd0;
wire [16:0] fr = {1'b0, m_frac} + (m_step == 16'd0 ? 17'h10000 : {1'b0, m_step});
wire        adv = stepping && act && fr[16];
wire        vcross = adv && v_low[si] != 16'd0 && m_avail == v_low[si];
always @(posedge clk) begin
	irq <= 1'b0;
	if (rst) begin
		vstat <= 4'd0; psnap <= 4'hF;
		for (i = 0; i < NV; i = i + 1) begin
			v_ctrl[i] <= 4'd0; v_avail[i] <= 16'd0; v_frac[i] <= 16'd0;
			v_addr[i] <= 22'd0; v_len[i] <= 16'd0; v_pos[i] <= 16'd0; v_step[i] <= 16'd0; v_low[i] <= 16'd0;
			v_voll[i] <= 9'd0; v_volr[i] <= 9'd0;
		end
	end else begin
		if (tick && play && cnt_d2 != 11'd0 && !flush && thresh != 16'd0 && {5'd0, cnt} >= thresh && {5'd0, cnt} - 16'd1 < thresh)
			irq <= 1'b1;
		if (tick) for (i = 0; i < NV; i = i + 1) psnap[i] <= v_ctrl[i][3];
		if (stepping) begin
			l_addr <= v_addr[si]; l_pos0 <= m_pos; l_pos1 <= m_avail > 16'd1 ? nx : m_pos;
			l_frac <= m_frac; l_voll <= v_voll[si]; l_volr <= v_volr[si]; l_fmt <= {m_ctrl[2], m_ctrl[1]};
		end
		if (vcross) irq <= 1'b1;
		for (i = 0; i < NV; i = i + 1) begin
			if (stepping && sv == i && act) v_frac[i] <= fr[15:0];
			if (reg_we && reg_a == 8'h10 && reg_d[i]) vstat[i] <= 1'b0;   // W1C; a crossing in the same clock wins
			if (vcross && sv == i) vstat[i] <= 1'b1;
			if (adv && sv == i) v_pos[i] <= nx;
			// the CPU's writes (after the step in the same clock; AVAIL's add and the step both count)
			if (vreg && wv == i) case (wk)
				4'd0: v_addr[i][21:16] <= reg_d[5:0];
				4'd1: v_addr[i][15:0] <= {reg_d[15:1], 1'b0};
				4'd2: v_len[i] <= reg_d;
				4'd3: if (!v_ctrl[i][0]) v_pos[i] <= reg_d;
				4'd5: v_step[i] <= reg_d;
				4'd6: v_voll[i] <= reg_d > 16'd256 ? 9'd256 : reg_d[8:0];
				4'd7: v_volr[i] <= reg_d > 16'd256 ? 9'd256 : reg_d[8:0];
				4'd8: begin
					if (!reg_d[0]) v_frac[i] <= 16'd0;
					v_ctrl[i] <= reg_d[3:0];
				end
				4'd9: v_low[i] <= reg_d;
				default: ;
			endcase
			if (reg_we && reg_a == 8'h11 && reg_d[i]) v_ctrl[i][3] <= 1'b0;            // VGO
			if (vreg && wv == i && wk == 4'd8 && !reg_d[0]) v_avail[i] <= 16'd0;
			else v_avail[i] <= v_avail[i] - {15'd0, adv && sv == i} + (vreg && wv == i && wk == 4'd4 ? reg_d : 16'd0);
		end
	end
end

// ------------------------------------------------------------------ the ESP32's I2S
reg  [2:0] e_bck;
reg  [1:0] e_lr, e_dat;
reg        e_lrd;                       // LRCK of the bit before
reg [15:0] e_shl, e_shr;
reg        esp_on;
reg signed [15:0] e_prl, e_prr, e_cul, e_cur;   // the frame before, the last frame
reg [15:0] e_ph;
reg  [5:0] e_quiet;                     // ticks since the last frame (63: none)
wire       e_rise = e_bck[1] && !e_bck[2];
wire       e_frame = e_rise && e_lrd && !e_lr[1];
assign esp_new = e_frame;
// latched at the tick for the sequencer
reg        eq_on;
reg signed [15:0] eq_pl, eq_pr;
reg signed [16:0] eq_dl, eq_dr;
reg [15:0] eq_ph;
always @(posedge clk) begin
	e_bck <= {e_bck[1:0], i2s_bck}; e_lr <= {e_lr[0], i2s_lrck}; e_dat <= {e_dat[0], i2s_dat};
	if (tick) begin
		eq_on <= esp_on; eq_pl <= e_prl; eq_pr <= e_prr; eq_ph <= e_ph;
		eq_dl <= {e_cul[15], e_cul} - {e_prl[15], e_prl};
		eq_dr <= {e_cur[15], e_cur} - {e_prr[15], e_prr};
	end
	if (rst) begin
		esp_on <= 1'b0; e_quiet <= 6'd63; e_lrd <= 1'b0;
		e_prl <= 16'sd0; e_prr <= 16'sd0; e_cul <= 16'sd0; e_cur <= 16'sd0; e_ph <= 16'hFFFF;
	end else begin
		if (reg_we && reg_a == 8'd7) esp_on <= reg_d[0];
		if (e_rise) begin
			e_lrd <= e_lr[1];
			if (e_lrd) e_shr <= {e_shr[14:0], e_dat[1]}; else e_shl <= {e_shl[14:0], e_dat[1]};
		end
		if (e_frame) begin
			e_prl <= e_cul; e_prr <= e_cur;
			e_cul <= e_shl; e_cur <= {e_shr[14:0], e_dat[1]};
			e_ph <= 16'd0; e_quiet <= 6'd0;
		end else begin
			e_ph <= e_ph > 16'd65419 ? 16'hFFFF : e_ph + 16'd116;
			if (tick && e_quiet != 6'd63) e_quiet <= e_quiet + 6'd1;
		end
	end
end

// ------------------------------------------------------------------ the sequencer: the frame of the tick
localparam Q_IDLE = 5'd0, Q_START = 5'd1, Q_VOICE = 5'd2, Q_ADDR = 5'd3, Q_FETCH = 5'd4, Q_M0 = 5'd5, Q_M1 = 5'd6,
           Q_M2 = 5'd7, Q_M3 = 5'd8, Q_M4 = 5'd9, Q_M5 = 5'd10, Q_M6 = 5'd11, Q_O0 = 5'd12, Q_O1 = 5'd13, Q_O2 = 5'd14,
           Q_E0 = 5'd15, Q_E1 = 5'd16, Q_E2 = 5'd17;
reg  [4:0] q;
reg  [2:0] v;                           // the voice (NV: done)
reg        fj;                          // frame 0 / 1 of the voice
reg        wi;                          // word 0 / 1 of the frame (S16 stereo)
reg        lane0, lane1;                // U8 mono: the byte (1 = low) of each frame's word
reg [15:0] w00, w01, w10, w11;          // frame 0 / 1, word 0 / 1
reg signed [20:0] suml, sumr;
reg signed [15:0] l0v, r0v, l1v;
reg signed [35:0] p;
assign busy = q != Q_IDLE;
assign stepping = q == Q_VOICE && v < NV;
assign sv = v[1:0];

wire [1:0] fmt = l_fmt;                             // {stereo, u8}
wire [1:0] sh = fmt == 2'b00 ? 2'd1 : fmt == 2'b11 ? 2'd1 : fmt == 2'b10 ? 2'd2 : 2'd0;   // log2 bytes a frame
wire [15:0] fpos = fj ? l_pos1 : l_pos0;
wire [21:0] fbyte = l_addr + ({6'd0, fpos} << sh);

// a frame's samples from its words
function [31:0] samples;                // {left, right}
	input [1:0] f; input [15:0] a, b; input lane;
	reg [7:0] x;
	begin
		x = lane ? a[7:0] : a[15:8];
		case (f)
		2'b00: samples = {a, a};                                            // S16 mono
		2'b10: samples = {a, b};                                            // S16 stereo
		2'b01: samples = {~x[7], x[6:0], 8'd0, ~x[7], x[6:0], 8'd0};        // U8 mono
		default: samples = {~a[15], a[14:8], 8'd0, ~a[7], a[6:0], 8'd0};    // U8 stereo
		endcase
	end
endfunction
wire [31:0] s0 = samples(fmt, w00, w01, lane0), s1 = samples(fmt, w10, w11, lane1);
wire signed [15:0] f0l = s0[31:16], f0r = s0[15:0], f1l = s1[31:16], f1r = s1[15:0];

// the multiplier: operands by the state, the product a clock later
wire signed [15:0] r1v_now = p[23:8];
wire signed [16:0] dl17 = {l1v[15], l1v} - {l0v[15], l0v};
reg  signed [15:0] r1v;
wire signed [16:0] dr17 = {r1v[15], r1v} - {r0v[15], r0v};
wire signed [15:0] satl = suml > 21'sd32767 ? 16'sd32767 : suml < -21'sd32768 ? -16'sd32768 : suml[15:0];
wire signed [15:0] satr = sumr > 21'sd32767 ? 16'sd32767 : sumr < -21'sd32768 ? -16'sd32768 : sumr[15:0];
reg  signed [17:0] ma, mb;
always @* begin
	ma = 18'sd0; mb = 18'sd0;
	case (q)
	Q_M0: begin ma = {{2{f0l[15]}}, f0l}; mb = {9'd0, l_voll}; end
	Q_M1: begin ma = {{2{f0r[15]}}, f0r}; mb = {9'd0, l_volr}; end
	Q_M2: begin ma = {{2{f1l[15]}}, f1l}; mb = {9'd0, l_voll}; end
	Q_M3: begin ma = {{2{f1r[15]}}, f1r}; mb = {9'd0, l_volr}; end
	Q_M4: begin ma = {{2{dl17[16]}}, dl17[16:1]}; mb = {3'd0, l_frac[15:1]}; end
	Q_M5: begin ma = {{2{dr17[16]}}, dr17[16:1]}; mb = {3'd0, l_frac[15:1]}; end
	Q_O0: begin ma = {{2{satl[15]}}, satl}; mb = {9'd0, {1'b0, vol_q} + 9'd1}; end
	Q_O1: begin ma = {{2{satr[15]}}, satr}; mb = {9'd0, {1'b0, vol_q} + 9'd1}; end
	Q_E0: begin ma = {{2{eq_dl[16]}}, eq_dl[16:1]}; mb = {3'd0, eq_ph[15:1]}; end
	Q_E1: begin ma = {{2{eq_dr[16]}}, eq_dr[16:1]}; mb = {3'd0, eq_ph[15:1]}; end
	default: ;
	endcase
end
always @(posedge clk) p <= ma * mb;

always @(posedge clk) begin
	if (rst) begin
		q <= Q_IDLE; mem_req <= 1'b0;
	end else case (q)
	Q_IDLE: if (tick) q <= Q_START;
	Q_START: begin                      // take / sl / sr / l_*: set at the tick
		suml <= take ? {{5{sl[15]}}, sl} : 21'sd0;
		sumr <= take ? {{5{sr[15]}}, sr} : 21'sd0;
		v <= 3'd0;
		q <= Q_VOICE;
	end
	Q_VOICE:                            // the voice steps (latched above) in this clock
		if (v == NV) q <= eq_on ? Q_E0 : Q_O0;
		else if (!act) v <= v + 3'd1;
		else begin fj <= 1'b0; q <= Q_ADDR; end
	Q_ADDR: begin
		mem_addr <= fbyte[21:1];
		if (fj) lane1 <= fbyte[0]; else lane0 <= fbyte[0];
		wi <= 1'b0;
		mem_req <= 1'b1;
		q <= Q_FETCH;
	end
	Q_FETCH:
		if (mem_ack) begin
			if (!fj && !wi) w00 <= mem_q;
			if (!fj && wi) w01 <= mem_q;
			if (fj && !wi) w10 <= mem_q;
			if (fj && wi) w11 <= mem_q;
			if (fmt == 2'b10 && !wi) begin wi <= 1'b1; mem_addr <= mem_addr + 21'd1; end   // S16 stereo: the right word
			else begin
				mem_req <= 1'b0;
				if (!fj) begin fj <= 1'b1; q <= Q_ADDR; end
				else q <= Q_M0;
			end
		end
	Q_M0: q <= Q_M1;
	Q_M1: begin l0v <= p[23:8]; q <= Q_M2; end
	Q_M2: begin r0v <= p[23:8]; q <= Q_M3; end
	Q_M3: begin l1v <= p[23:8]; q <= Q_M4; end
	Q_M4: begin r1v <= r1v_now; q <= Q_M5; end
	Q_M5: begin suml <= suml + {{5{l0v[15]}}, l0v} + {{3{p[35]}}, p[31:14]}; q <= Q_M6; end
	Q_M6: begin sumr <= sumr + {{5{r0v[15]}}, r0v} + {{3{p[35]}}, p[31:14]}; v <= v + 3'd1; q <= Q_VOICE; end
	Q_E0: q <= Q_E1;
	Q_E1: begin suml <= suml + {{5{eq_pl[15]}}, eq_pl} + {{3{p[35]}}, p[31:14]}; q <= Q_E2; end
	Q_E2: begin sumr <= sumr + {{5{eq_pr[15]}}, eq_pr} + {{3{p[35]}}, p[31:14]}; q <= Q_O0; end
	Q_O0: q <= Q_O1;
	Q_O1: begin out_l <= p[23:8]; q <= Q_O2; end
	Q_O2: begin out_r <= p[23:8]; q <= Q_IDLE; end
	default: q <= Q_IDLE;
	endcase
end

// ------------------------------------------------------------------ the FIFO's side of the tick
always @(posedge clk) begin
	cnt_d1 <= cnt; cnt_d2 <= cnt_d1;
	if (rst) begin
		hi <= 16'd0; thresh <= 16'd0; underrun <= 16'd0; vol <= 8'd255; play <= 1'b0;
		wp <= 10'd0; rp <= 10'd0; cnt <= 11'd0; cnt_d1 <= 11'd0; cnt_d2 <= 11'd0;
		acc <= 15'd0; take <= 1'b0;
	end else begin
		acc <= tick ? acc + 15'd48 - 15'd25000 : acc + 15'd48;
		if (reg_we) case (reg_a)
			8'd0: hi <= reg_d;
			8'd3: thresh <= reg_d;
			8'd4: play <= reg_d[0];
			8'd5: vol <= reg_d[7:0];
			default: ;
		endcase
		if (tick) begin
			take <= 1'b0;
			vol_q <= vol;
			if (play && cnt_d2 != 11'd0 && !flush) begin
				take <= 1'b1;
				sl <= fq[31:16]; sr <= fq[15:0];
				rp <= rp + 10'd1;
			end else if (play) underrun <= underrun + 16'd1;
		end
		// the count: push and take in the same clock cancel
		if (flush) begin
			cnt <= 11'd0; rp <= 10'd0; wp <= 10'd0;
		end else begin
			if (push) wp <= wp + 10'd1;
			cnt <= cnt + {10'd0, push} - {10'd0, tick && play && cnt_d2 != 11'd0};
		end
	end
end

// ------------------------------------------------------------------ MIDI out
reg  [7:0] mfifo [0:15];
reg  [3:0] mhead;
reg  [4:0] mcnt;                 // bytes waiting, with the one being sent
reg  [9:0] mdiv;
reg  [3:0] mbit;                 // 0 idle, 1..10 start, 8 data, stop
reg  [8:0] msh;
wire       mpush = reg_we && reg_a == 8'd8 && mcnt != 5'd16;
always @(posedge clk) begin
	if (mpush) mfifo[mhead + mcnt[3:0]] <= reg_d[7:0];
	if (rst) begin
		mhead <= 4'd0; mcnt <= 5'd0; mbit <= 4'd0; mdiv <= 10'd0; midi_tx <= 1'b1;
	end else begin
		mcnt <= mcnt + {4'd0, mpush} - {4'd0, mbit == 4'd10 && mdiv == 10'd799};
		if (mbit == 4'd0) begin
			if (mcnt != 5'd0) begin
				msh <= {1'b1, mfifo[mhead]};
				midi_tx <= 1'b0;            // start bit
				mbit <= 4'd1; mdiv <= 10'd0;
			end
		end else if (mdiv != 10'd799) mdiv <= mdiv + 10'd1;
		else begin
			mdiv <= 10'd0;
			if (mbit == 4'd10) begin
				mbit <= 4'd0;
				mhead <= mhead + 4'd1;
			end else begin
				midi_tx <= msh[0];
				msh <= {1'b1, msh[8:1]};
				mbit <= mbit + 4'd1;
			end
		end
	end
end

// ------------------------------------------------------------------ reads
reg [15:0] vq;
always @* begin
	case (wk)
	4'd3: vq = v_pos[wvi];
	4'd4: vq = v_avail[wvi];
	4'd6: vq = {7'd0, v_voll[wvi]};
	4'd7: vq = {7'd0, v_volr[wvi]};
	4'd8: vq = {12'd0, v_ctrl[wvi]};
	default: vq = 16'd0;                // ADDR, LEN, STEP, LOW: write-only
	endcase
	case (reg_a)
	8'd2: reg_q = {5'd0, cnt};
	8'd6: reg_q = underrun;
	8'd7: reg_q = {e_quiet != 6'd63, 14'd0, esp_on};
	8'd9: reg_q = {11'd0, mcnt};
	8'h10: reg_q = {12'd0, vstat};
	default: reg_q = reg_a[7:6] == 2'b10 && wv < NV ? vq : 16'd0;
	endcase
end

endmodule
`default_nettype wire
