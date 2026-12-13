`timescale 1ns / 1ps
`default_nettype none
/*
 mv_net.v — NET of Malvina (docs/HW.md, Н1.1): a UART to the ESP8266 and an SPI master to the ESP32 (ZiFi32);
 reference model src/emu/net.c (net_write / net_read / net_tick).

 One clock (clk = clk_cpu, 25 MHz). Registers (word index ra = offset >> 1 inside E05000):
   0 TX (W), 1 RX (R, pops: reg_rd), 2 RX_COUNT, 3 TX_COUNT, 4 DIV, 5 CTRL (W), 6 RX_LOST, 7 RX_THRESH,
   8 SPI_DATA, 9 SPI_DATA16, 10 SPI_CTRL.
 UART 8N1, DIV clocks a bit. RX FIFO 2048 x 8 in block RAM: its read port addresses the head all the time (the next
 one in the clock of a pop: two reads in a row of mv_soc see the next byte), a byte written at the head is in its
 output a clock later, so RX tells "a byte" (and pops) by the count of 2 clocks ago.
 CTS = 1 (stop) while more than 1792 bytes wait. RX: the line synchronised (2 flops), a start bit is a 0 seen at
 half a bit after the falling edge, then the bits in their middles; a stop bit 0 still gives the byte.
 SPI mode 0, MSB first: SCK low between transfers; MOSI set in the low half, MISO taken at the end of the high
 half (the clock that drives SCK low: ZiFi32 changes MISO after the falling edge). Half a bit = DIV + 1 clocks.
 A transfer waits while ft_busy (the MCU owns the FT bus). spi_wait: the CPU access to SPI_DATA / SPI_DATA16 must
 wait (a transfer runs, or ended a clock ago: the read register of mv_soc is a clock late).
 Verilog-2001 for XST.
*/
module mv_net (
	input  wire        clk,
	input  wire        rst,
	input  wire        reg_we,            // one clock: write of the word reg_d to register reg_a
	input  wire        reg_rd,            // one clock: the end of a read of register reg_a (RX pops)
	input  wire  [3:0] reg_a,
	input  wire [15:0] reg_d,
	output reg  [15:0] reg_q,             // combinational, by reg_a
	output wire        irq,               // one clock: a byte came and RX_COUNT >= RX_THRESH != 0
	output wire        spi_wait,
	// ESP8266
	input  wire        uart_rx,
	output reg         uart_tx = 1'b1,
	output wire        uart_cts,
	// ESP32 on the FT bus
	input  wire        ft_busy,
	output reg         spi_cs_n = 1'b1,
	output reg         spi_sck = 1'b0,
	output reg         spi_mosi = 1'b0,
	input  wire        spi_miso
);

// ------------------------------------------------------------------ registers
reg  [15:0] div = 16'd217;
reg  [15:0] rx_lost, rx_thresh;
reg   [3:0] spi_div = 4'd3;
reg         spi_cs;

// ------------------------------------------------------------------ RX FIFO
reg   [7:0] rxm [0:2047];
reg  [10:0] rx_head, rx_tail;
reg  [11:0] rx_cnt, rx_cnt_d1, rx_cnt_d2;
reg   [7:0] rx_q;
wire        rx_have = rx_cnt_d2 != 12'd0;
wire        rx_pop = reg_rd && reg_a == 4'd1 && rx_have;
reg         rx_push;
reg   [7:0] rx_byte;
always @(posedge clk) begin
	if (rx_push && rx_cnt != 12'd2048) rxm[rx_tail] <= rx_byte;
	rx_q <= rxm[rx_pop ? rx_head + 11'd1 : rx_head];
end
wire rx_clr = reg_we && reg_a == 4'd5 && reg_d[0];
always @(posedge clk) begin
	if (rst || rx_clr) begin
		rx_head <= 11'd0; rx_tail <= 11'd0; rx_cnt <= 12'd0; rx_cnt_d1 <= 12'd0; rx_cnt_d2 <= 12'd0;
		if (rst) rx_lost <= 16'd0;
	end else begin
		if (rx_push && rx_cnt == 12'd2048) rx_lost <= rx_lost + 16'd1;
		if (rx_push && rx_cnt != 12'd2048) rx_tail <= rx_tail + 11'd1;
		if (rx_pop) rx_head <= rx_head + 11'd1;
		rx_cnt <= rx_cnt + (rx_push && rx_cnt != 12'd2048 ? 12'd1 : 12'd0) - (rx_pop ? 12'd1 : 12'd0);
		rx_cnt_d1 <= rx_cnt - (rx_pop ? 12'd1 : 12'd0);
		rx_cnt_d2 <= rx_cnt_d1 - (rx_pop ? 12'd1 : 12'd0);
	end
end
assign uart_cts = rx_cnt > 12'd1792;
reg irq_r;
always @(posedge clk) irq_r <= !rst && rx_push && rx_cnt != 12'd2048 && rx_thresh != 16'd0 && {4'd0, rx_cnt} + 16'd1 >= rx_thresh;
assign irq = irq_r;

// ------------------------------------------------------------------ UART RX
reg   [1:0] rxs = 2'b11;
reg         rx_busy;
reg  [15:0] rx_t;
reg   [3:0] rx_n;
reg   [7:0] rx_sh;
always @(posedge clk) begin
	rxs <= {rxs[0], uart_rx};
	rx_push <= 1'b0;
	if (rst) begin
		rx_busy <= 1'b0;
	end else if (!rx_busy) begin
		if (!rxs[1]) begin rx_busy <= 1'b1; rx_t <= {1'b0, div[15:1]}; rx_n <= 4'd0; end
	end else if (rx_t > 16'd1) begin
		rx_t <= rx_t - 16'd1;
	end else begin
		rx_t <= div;
		if (rx_n == 4'd0) begin
			if (rxs[1]) rx_busy <= 1'b0;            // a glitch, no start bit
			rx_n <= 4'd1;
		end else if (rx_n != 4'd9) begin
			rx_sh <= {rxs[1], rx_sh[7:1]};
			rx_n <= rx_n + 4'd1;
		end else begin
			rx_byte <= rx_sh; rx_push <= 1'b1;
			rx_busy <= 1'b0;                         // the stop bit's middle: wait for the next start
		end
	end
end

// ------------------------------------------------------------------ TX FIFO + UART TX
// Н1.2: the FIFO in block RAM (was LUTRAM: 64 of them; Mini G is 96 % full): its read port reads the head a
// clock late - enough, a byte goes out in 10 x DIV >= 80 clocks; a byte written at the head (into an empty FIFO)
// waits a clock: the read of that clock was of the old one.
reg   [7:0] txm [0:255];
reg   [7:0] tx_rd;                             // txm[tx_head]
reg         tx_wh;                             // the last clock wrote at the head: tx_rd is old
reg   [7:0] tx_head, tx_tail;
reg   [8:0] tx_q;                              // bytes in the FIFO (not the one going out)
reg         tx_busy;
reg  [15:0] tx_t;
reg   [3:0] tx_n;
reg   [8:0] tx_sh;
wire  [8:0] tx_cnt = tx_q + {8'd0, tx_busy};
wire        tx_push = reg_we && reg_a == 4'd0 && tx_cnt != 9'd256;   // 256 with the byte going out
wire        tx_clr = reg_we && reg_a == 4'd5 && reg_d[1];
wire        tx_end = tx_busy && tx_t <= 16'd1 && tx_n == 4'd9;   // the last clock of the stop bit
wire        tx_take = (!tx_busy || tx_end) && tx_q != 9'd0 && !tx_clr && !tx_wh;   // back to back: 10 x DIV
always @(posedge clk) begin
	if (tx_push) txm[tx_tail] <= reg_d[7:0];
	tx_rd <= txm[tx_head];
end
always @(posedge clk) tx_wh <= tx_push && tx_tail == tx_head;
always @(posedge clk) begin
	if (rst) begin
		tx_head <= 8'd0; tx_tail <= 8'd0; tx_q <= 9'd0; tx_busy <= 1'b0; uart_tx <= 1'b1;
	end else begin
		if (tx_clr) begin
			tx_head <= tx_tail; tx_q <= 9'd0;      // the byte going out goes out
		end else begin
			if (tx_push) tx_tail <= tx_tail + 8'd1;
			if (tx_take) tx_head <= tx_head + 8'd1;
			tx_q <= tx_q + (tx_push ? 9'd1 : 9'd0) - (tx_take ? 9'd1 : 9'd0);
		end
		if (tx_take) begin
			tx_busy <= 1'b1; tx_sh <= {1'b1, tx_rd};
			uart_tx <= 1'b0; tx_t <= div; tx_n <= 4'd0;
		end else if (tx_busy) begin
			if (tx_t > 16'd1) tx_t <= tx_t - 16'd1;
			else begin
				tx_t <= div;
				if (tx_n == 4'd9) tx_busy <= 1'b0;          // the stop bit done
				else begin uart_tx <= tx_sh[0]; tx_sh <= {1'b1, tx_sh[8:1]}; tx_n <= tx_n + 4'd1; end
			end
		end
	end
end

// ------------------------------------------------------------------ SPI
reg         sp_busy, sp_busy_d, sp_go, sp16;
reg  [15:0] sp_out, sp_in;
reg   [4:0] sp_n;                              // bits left
reg   [3:0] sp_t;
reg         miso_r;
always @(posedge clk) miso_r <= spi_miso;    // the IOB flop: MISO of this clock
wire sp_wr = reg_we && (reg_a == 4'd8 || reg_a == 4'd9);
always @(posedge clk) begin
	sp_busy_d <= sp_busy || sp_go;
	if (rst) begin
		sp_busy <= 1'b0; sp_go <= 1'b0; spi_sck <= 1'b0; spi_cs <= 1'b0; spi_cs_n <= 1'b1;
		spi_div <= 4'd3; sp_in <= 16'd0;
	end else begin
		spi_cs_n <= !spi_cs;
		if (reg_we && reg_a == 4'd10) begin spi_cs <= reg_d[0]; spi_div <= reg_d[11:8]; end
		if (sp_wr) begin                     // mv_soc holds the CPU while spi_wait: no write during a transfer
			sp_go <= 1'b1; sp16 <= reg_a == 4'd9;
			sp_out <= reg_a == 4'd9 ? reg_d : {reg_d[7:0], 8'd0};
		end
		if (sp_go && !sp_busy && !ft_busy) begin
			sp_go <= 1'b0; sp_busy <= 1'b1;
			sp_n <= sp16 ? 5'd16 : 5'd8; sp_t <= spi_div; sp_in <= 16'd0;
			spi_mosi <= sp_out[15]; spi_sck <= 1'b0;
		end
		if (sp_busy) begin
			if (sp_t != 4'd0) sp_t <= sp_t - 4'd1;
			else begin
				sp_t <= spi_div;
				if (!spi_sck) spi_sck <= 1'b1;
				else begin
					spi_sck <= 1'b0;
					sp_in <= {sp_in[14:0], miso_r};
					sp_out <= {sp_out[14:0], 1'b0};
					spi_mosi <= sp_out[14];
					sp_n <= sp_n - 5'd1;
					if (sp_n == 5'd1) sp_busy <= 1'b0;
				end
			end
		end
	end
end
assign spi_wait = sp_busy || sp_go || sp_busy_d;

// ------------------------------------------------------------------ register writes, reads
always @(posedge clk) begin
	if (rst) begin
		div <= 16'd217; rx_thresh <= 16'd0;
	end else if (reg_we) begin
		if (reg_a == 4'd4) div <= reg_d < 16'd8 ? 16'd8 : reg_d;
		if (reg_a == 4'd7) rx_thresh <= reg_d;
	end
end

always @* begin
	case (reg_a)
	4'd1:  reg_q = rx_have ? {8'h80, rx_q} : 16'd0;
	4'd2:  reg_q = {4'd0, rx_cnt};
	4'd3:  reg_q = {7'd0, tx_cnt};
	4'd4:  reg_q = div;
	4'd6:  reg_q = rx_lost;
	4'd7:  reg_q = rx_thresh;
	4'd8:  reg_q = {8'd0, sp_in[7:0]};
	4'd9:  reg_q = sp_in;
	4'd10: reg_q = {sp_busy || sp_go, 3'd0, spi_div, 7'd0, spi_cs};
	default: reg_q = 16'd0;
	endcase
end

endmodule
