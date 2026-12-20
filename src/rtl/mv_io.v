`timescale 1ns / 1ps
`default_nettype wire

/*
 mv_io.v — LINK E06000 of Malvina (docs/HW.md): what the MCU passes besides the keyboard, the mouse and the disk.
 Registers (word offsets in reg_a):
   0 MIDI_COUNT (R), 1 MIDI_DATA (R, takes a byte; bit 8 = there was one), 2 MIDI_PC (W, a byte to the PC),
   3 STATUS (R: 0 the bytes to the PC are full, 1 DEBUG is full), 4 SER_COUNT (R), 5 SER_DATA (R as MIDI_DATA),
   7 CTRL (RW: 0 MIDI, 1 SER raise the interrupt; W 8, 9 empty them), 8 MTX_CTL, 9 MTX_PIXEL, 10 MTX_ROW (W), 11 RELOAD (W 4B47).
 The received bytes wait in two block RAM FIFOs of 1024; a full one holds the MCU back (*_ready). irq: a level, while an
 enabled FIFO has bytes. Matrix words go out as the frames of kg_l2_aux (60 CTL, 61 PIXEL, 62 BITPLAN); a reset of the
 machine gives the matrix back to the level meter. Verilog-2001 for XST.
*/
module mv_io (
	input             clk,
	input             rst,

	input             reg_we,
	input             reg_rd,
	input       [3:0] reg_a,
	input      [15:0] reg_d,
	output reg [15:0] reg_q,
	output            irq,

	input       [7:0] midi_d,
	input             midi_wr,
	output            midi_ready,
	output reg  [7:0] pc_d,
	output reg        pc_wr,
	input             pc_full,
	input       [7:0] ser_d,
	input             ser_wr,
	output            ser_ready,
	input             dbg_full,

	output reg [23:0] mtx_cmd,
	output reg        mtx_wr,
	output reg        reload
);

reg  [1:0] en;
reg        was_rst;
wire       flush = reg_we && reg_a == 4'd7;
wire [10:0] m_count, s_count;
wire  [7:0] m_q, s_q;

mv_io_fifo midi_f (.clk(clk), .rst(rst || flush && reg_d[8]), .d(midi_d), .wr(midi_wr), .ready(midi_ready),
	.rd(reg_rd && reg_a == 4'd1), .q(m_q), .count(m_count));
mv_io_fifo ser_f (.clk(clk), .rst(rst || flush && reg_d[9]), .d(ser_d), .wr(ser_wr), .ready(ser_ready),
	.rd(reg_rd && reg_a == 4'd5), .q(s_q), .count(s_count));

assign irq = en[0] && m_count != 11'd0 || en[1] && s_count != 11'd0;

always @* case (reg_a)
	4'd0: reg_q = {5'd0, m_count};
	4'd1: reg_q = m_count != 11'd0 ? {8'd1, m_q} : 16'd0;
	4'd3: reg_q = {14'd0, dbg_full, pc_full};
	4'd4: reg_q = {5'd0, s_count};
	4'd5: reg_q = s_count != 11'd0 ? {8'd1, s_q} : 16'd0;
	4'd7: reg_q = {14'd0, en};
	default: reg_q = 16'd0;
endcase

always @(posedge clk) begin
	pc_wr <= 1'b0;
	mtx_wr <= 1'b0;
	reload <= 1'b0;
	was_rst <= rst;
	if (rst) en <= 2'd0;
	else begin
		if (was_rst) begin mtx_wr <= 1'b1; mtx_cmd <= 24'h600009; end   // clear, the level meter
		if (reg_we) case (reg_a)
			4'd2:  begin pc_d <= reg_d[7:0]; pc_wr <= 1'b1; end
			4'd7:  en <= reg_d[1:0];
			4'd8:  begin mtx_wr <= 1'b1; mtx_cmd <= {16'h6000, reg_d[7:0]}; end
			4'd9:  begin mtx_wr <= 1'b1; mtx_cmd <= {8'h61, reg_d}; end
			4'd10: begin mtx_wr <= 1'b1; mtx_cmd <= {8'h62, reg_d}; end
			4'd11: reload <= reg_d == 16'h4B47;
			default: ;
		endcase
	end
end
endmodule

// 1024 bytes in block RAM; q = the head, two clocks after it came or after the read of the one before (the CPU never
// reads a register twice without another bus cycle between)
module mv_io_fifo (
	input             clk,
	input             rst,
	input       [7:0] d,
	input             wr,
	output            ready,
	input             rd,
	output reg  [7:0] q,
	output reg [10:0] count
);
reg [7:0] mem [0:1023];
reg [9:0] head, tail;
wire      pop = rd && count != 11'd0;
wire      push = wr && !count[10];
assign ready = count < 11'd1020;        // a byte may be on its way (kg_l2_port)
always @(posedge clk) begin
	if (push) mem[tail] <= d;
	q <= mem[head];
	if (rst) begin head <= 10'd0; tail <= 10'd0; count <= 11'd0; end
	else begin
		if (pop) head <= head + 10'd1;
		if (push) tail <= tail + 10'd1;
		count <= count + {10'd0, push} - {10'd0, pop};
	end
end
endmodule
