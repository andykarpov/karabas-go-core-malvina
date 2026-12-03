`timescale 1ns / 1ps
`default_nettype none
/*
 mv_snd.v — SND (48 kHz stereo PCM FIFO) and MIDI out of Malvina (docs/HW.md, Ф5); reference model
 src/emu/snd.c (snd_push / snd_ctrl / snd_frame).

 One clock (clk = clk_cpu, 25 MHz). Registers (word index ra = offset >> 1 inside E03000):
   0 DATA hi (latched), 1 DATA lo (pushes the frame), 2 LEVEL (R), 3 THRESH, 4 CTRL, 5 VOL,
   6 UNDERRUN (R), 8 MIDI DATA, 9 MIDI STATUS (R).
 FIFO 1024 x 32 in block RAM. The read port addresses the head all the time; a frame written at the
 head is in its output 2 clocks later, so a frame is taken only when cnt_d2 (the count 2 clocks ago)
 says it is there. 48 kHz: + 48 modulo 25000 per clock. Output = sample x (VOL + 1) >>> 8, one
 multiplier for both channels. MIDI: 16-byte FIFO, 8N1 at 31250 baud = 800 clocks a bit.
 Verilog-2001 for XST.
*/
module mv_snd (
	input  wire        clk,
	input  wire        rst,
	input  wire        reg_we,            // one clock: write of the word reg_d to register reg_a
	input  wire  [3:0] reg_a,
	input  wire [15:0] reg_d,
	output reg  [15:0] reg_q,             // combinational, by reg_a
	output reg         irq,               // one clock: the level went below THRESH
	output reg  signed [15:0] out_l = 16'sd0,
	output reg  signed [15:0] out_r = 16'sd0,
	output reg         midi_tx = 1'b1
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
wire       push = reg_we && reg_a == 4'd1 && cnt != 11'd1024;
wire       flush = reg_we && reg_a == 4'd4 && reg_d[1];

always @(posedge clk) begin
	if (push) fifo[wp] <= {hi, reg_d};
	fq <= fifo[rp];
end

// 48 kHz
reg [14:0] acc;
wire       tick = acc >= 15'd24952;           // + 48, modulo 25000

// output pipeline: t1 take / underrun, t2 left x vol, t3 right x vol
reg        t1, t2, take, take_d;
always @(posedge clk) take_d <= take;
reg signed [15:0] sl, sr;
wire signed [15:0] mop = t1 ? sl : sr;
reg  [7:0] vol_q;                       // VOL of this frame (both channels)
wire signed [24:0] mres = mop * $signed({1'b0, vol_q} + 10'sd1);

always @(posedge clk) begin
	irq <= 1'b0;
	cnt_d1 <= cnt; cnt_d2 <= cnt_d1;
	if (rst) begin
		hi <= 16'd0; thresh <= 16'd0; underrun <= 16'd0; vol <= 8'd255; play <= 1'b0;
		wp <= 10'd0; rp <= 10'd0; cnt <= 11'd0; cnt_d1 <= 11'd0; cnt_d2 <= 11'd0;
		acc <= 15'd0; t1 <= 1'b0; t2 <= 1'b0; take <= 1'b0;
		out_l <= 16'sd0; out_r <= 16'sd0;
	end else begin
		acc <= tick ? acc + 15'd48 - 15'd25000 : acc + 15'd48;
		if (reg_we) case (reg_a)
			4'd0: hi <= reg_d;
			4'd3: thresh <= reg_d;
			4'd4: play <= reg_d[0];
			4'd5: vol <= reg_d[7:0];
			default: ;
		endcase
		// t0: the tick
		t1 <= tick;
		take <= 1'b0;
		if (tick && play && cnt_d2 != 11'd0 && !flush) begin
			take <= 1'b1;
			sl <= fq[31:16]; sr <= fq[15:0]; vol_q <= vol;
			rp <= rp + 10'd1;
			if (thresh != 16'd0 && {5'd0, cnt} >= thresh && {5'd0, cnt} - 16'd1 < thresh) irq <= 1'b1;
		end else if (tick && play) underrun <= underrun + 16'd1;
		// the count: push and take in the same clock cancel
		if (flush) begin
			cnt <= 11'd0; rp <= 10'd0; wp <= 10'd0;
		end else begin
			if (push) wp <= wp + 10'd1;
			cnt <= cnt + {10'd0, push} - {10'd0, tick && play && cnt_d2 != 11'd0};
		end
		// t1: left (or silence), t2: right
		t2 <= t1;
		if (t1) out_l <= take ? mres[23:8] : 16'sd0;
		if (t2) out_r <= take_d ? mres[23:8] : 16'sd0;
	end
end

// ------------------------------------------------------------------ MIDI out
reg  [7:0] mfifo [0:15];
reg  [3:0] mhead;
reg  [4:0] mcnt;                 // bytes waiting, with the one being sent
reg  [9:0] mdiv;
reg  [3:0] mbit;                 // 0 idle, 1..10 start, 8 data, stop
reg  [8:0] msh;
wire       mpush = reg_we && reg_a == 4'd8 && mcnt != 5'd16;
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
always @* begin
	case (reg_a)
	4'd2: reg_q = {5'd0, cnt};
	4'd6: reg_q = underrun;
	4'd9: reg_q = {11'd0, mcnt};
	default: reg_q = 16'd0;
	endcase
end

endmodule
`default_nettype wire
