// Malvina SDRAM controller (MT48LC16M16A2: x16, 4 banks x 8192 rows x 512 columns = 32 MB), one clock
// (~100 MHz, CAS latency 2, burst length 1). Three ports:
//   p0 compositor: read bursts (mv_comp mem_*), highest priority
//   p1 CPU window: one word, read or write with byte enables
//   p2 blitter:    read or write bursts (mv_blit mem_*), write data taken on wready, mask = DQM
// A burst request is taken at once (ack) and served in chunks: up to the end of a row and at most
// MAX_CHUNK words, ACTIVE + one READ / WRITE per clock + PRECHARGE; between chunks the ports are
// arbitrated again (p0 > p1 > p2); a blitter chunk ends early (after the word in flight) when the compositor
// or the CPU waits, so the display never waits for more than ~one blitter word + PRECHARGE + ACTIVE.
// Refresh (all banks idle between chunks): one AUTO REFRESH every REF_CLOCKS, before any chunk.
// Byte address: bank a[24:23], row a[22:10], column a[9:1].
// Pins: commands / address / write data are registered here (the top puts them in IOBs); read data
// sd_dq_i are registered here each clock and used RD_LAT clocks after the READ left the registers.
// Verilog-2001 for XST.
module mv_sdram #(
	parameter INIT_CLOCKS = 16'd20000,   // 200 us at 100 MHz
	parameter REF_CLOCKS = 11'd760,      // 7.6 us (8192 rows / 64 ms = 7.8 us)
	parameter RD_LAT = 3,                // READ command edge -> data in sd_dq_q (CL 2 + input register)
	parameter MAX_CHUNK = 10'd128,
	parameter T_RCD = 2, T_RP = 2, T_RAS = 5, T_WR = 2, T_RFC = 7   // clocks; T_RCD >= 2
) (
	input             clk,
	input             rst,
	output reg        ready,

	// p0: compositor
	input             p0_req,
	input      [24:0] p0_addr,
	input       [9:0] p0_len,
	output reg        p0_ack,
	output     [15:0] p0_rdata,
	output reg        p0_rvalid,

	// p1: CPU window
	input             p1_req,
	input             p1_we,
	input      [24:0] p1_addr,
	input      [15:0] p1_wdata,
	input       [1:0] p1_be,
	output reg        p1_ack,          // one clock: done (read data with it)
	output reg [15:0] p1_rdata,

	// p2: blitter
	input             p2_req,
	input             p2_we,
	input      [24:0] p2_addr,
	input       [8:0] p2_len,
	output reg        p2_ack,
	output     [15:0] p2_rdata,
	output reg        p2_rvalid,
	input      [15:0] p2_wdata,
	input             p2_wmask,
	output            p2_wready,

	// SDRAM pins (registered)
	output reg        sd_cs_n,
	output reg        sd_ras_n,
	output reg        sd_cas_n,
	output reg        sd_we_n,
	output reg  [1:0] sd_ba,
	output reg [12:0] sd_a,
	output reg  [1:0] sd_dqm,
	output reg [15:0] sd_dq_o,
	output reg        sd_dq_oe,
	input      [15:0] sd_dq_i
);

localparam C_NOP = 3'b111, C_ACT = 3'b011, C_RD = 3'b101, C_WR = 3'b100, C_PRE = 3'b010, C_REF = 3'b001, C_MRS = 3'b000;

// ------------------------------------------------------------------ port state
reg        b0, b2;                 // a burst of p0 / p2 is in progress
reg [23:0] w0, w2;                 // its next word address
reg  [9:0] n0, n2;                 // words left
reg        we2;
reg        p1_busy;                // the CPU request is being served (until its ack)

// ------------------------------------------------------------------ refresh timer
reg [10:0] rcnt;
reg        ref_due;
always @(posedge clk) begin
	if (rst || !ready) begin rcnt <= 11'd0; ref_due <= 1'b0; end
	else begin
		rcnt <= rcnt == REF_CLOCKS - 1 ? 11'd0 : rcnt + 11'd1;
		if (rcnt == REF_CLOCKS - 1) ref_due <= 1'b1;
		if (st == S_REF) ref_due <= 1'b0;
	end
end

// ------------------------------------------------------------------ main FSM
localparam S_INIT = 4'd0, S_IDLE = 4'd1, S_ACT = 4'd2, S_RW = 4'd3, S_PRE = 4'd4, S_WAIT = 4'd5, S_REF = 4'd6,
           S_I_PRE = 4'd7, S_I_REF1 = 4'd8, S_I_REF2 = 4'd9, S_I_MRS = 4'd10;
reg  [3:0] st, st_next;
reg [15:0] wt;                     // wait counter
reg  [1:0] cur;                    // port of this chunk: 0, 1, 2
reg [23:0] cw;                     // word address of the next command
reg  [9:0] cc;                     // words issued in the chunk
reg        cwe;
reg  [3:0] ras_t;                  // clocks since ACTIVE (for tRAS)

// read tags: which port a READ belongs to, delivered RD_LAT clocks later
reg [RD_LAT:0] tg_v;
reg [2*RD_LAT+1:0] tg_p;
reg [15:0] sd_dq_q;
always @(posedge clk) sd_dq_q <= sd_dq_i;
wire [1:0] tag_out = tg_p[2*RD_LAT+1:2*RD_LAT];
reg [15:0] rd_r;                   // read data of p0 / p2, with their rvalid
assign p0_rdata = rd_r;
assign p2_rdata = rd_r;

wire issue_rw = st == S_RW;
wire p1_rq = p1_req && !p1_busy && !p1_ack;
assign p2_wready = issue_rw && cur == 2'd2 && cwe;

always @(posedge clk) begin
	p0_ack <= 1'b0; p1_ack <= 1'b0; p2_ack <= 1'b0;
	p0_rvalid <= 1'b0; p2_rvalid <= 1'b0;
	// read data delivery
	tg_v <= {tg_v[RD_LAT-1:0], 1'b0};
	tg_p <= {tg_p[2*RD_LAT-1:0], 2'b00};
	if (tg_v[RD_LAT]) begin
		case (tag_out)
		2'd0: p0_rvalid <= 1'b1;
		2'd1: begin p1_ack <= 1'b1; p1_busy <= 1'b0; end
		default: p2_rvalid <= 1'b1;
		endcase
		rd_r <= sd_dq_q;
		p1_rdata <= sd_dq_q;
	end
	// command registers: NOP unless set below
	{sd_ras_n, sd_cas_n, sd_we_n} <= C_NOP;
	sd_cs_n <= 1'b0;
	sd_dq_oe <= 1'b0;
	if (rst) begin
		st <= S_INIT; wt <= INIT_CLOCKS; ready <= 1'b0;
		b0 <= 1'b0; b2 <= 1'b0; p1_busy <= 1'b0;
		tg_v <= 0;
		sd_cs_n <= 1'b1;
		sd_dqm <= 2'b11;
	end else begin
		// take burst requests (ack at once)
		if (p0_req && !b0 && !p0_ack) begin b0 <= 1'b1; w0 <= p0_addr[24:1]; n0 <= p0_len; p0_ack <= 1'b1; end
		if (p2_req && !b2 && !p2_ack) begin b2 <= 1'b1; w2 <= p2_addr[24:1]; n2 <= {1'b0, p2_len}; we2 <= p2_we; p2_ack <= 1'b1; end
		if (ras_t != 4'hF) ras_t <= ras_t + 4'd1;

		case (st)
		S_INIT: if (wt == 16'd0) st <= S_I_PRE; else wt <= wt - 16'd1;
		S_I_PRE: begin
			{sd_ras_n, sd_cas_n, sd_we_n} <= C_PRE; sd_a[10] <= 1'b1;
			wt <= T_RP; st <= S_WAIT; st_next <= S_I_REF1;
		end
		S_I_REF1: begin {sd_ras_n, sd_cas_n, sd_we_n} <= C_REF; wt <= T_RFC; st <= S_WAIT; st_next <= S_I_REF2; end
		S_I_REF2: begin {sd_ras_n, sd_cas_n, sd_we_n} <= C_REF; wt <= T_RFC; st <= S_WAIT; st_next <= S_I_MRS; end
		S_I_MRS: begin
			// mode: burst length 1, sequential, CAS latency 2, single writes
			{sd_ras_n, sd_cas_n, sd_we_n} <= C_MRS; sd_ba <= 2'b00; sd_a <= 13'b000_0_00_010_0_000;
			wt <= 16'd2; st <= S_WAIT; st_next <= S_IDLE;
		end
		S_WAIT: begin
			if (wt <= 16'd1) begin st <= st_next; if (st_next == S_IDLE) ready <= 1'b1; end
			wt <= wt - 16'd1;
		end
		S_IDLE: begin
			if (ref_due) begin
				{sd_ras_n, sd_cas_n, sd_we_n} <= C_REF;
				st <= S_REF;
			end else if (b0 || p1_rq || b2) begin
				// ACTIVE of the chosen port
				cc <= 10'd0;
				if (b0) begin cur <= 2'd0; cw <= w0; cwe <= 1'b0; end
				else if (p1_rq) begin cur <= 2'd1; cw <= p1_addr[24:1]; cwe <= p1_we; p1_busy <= 1'b1; end
				else begin cur <= 2'd2; cw <= w2; cwe <= we2; end
				{sd_ras_n, sd_cas_n, sd_we_n} <= C_ACT;
				sd_ba <= b0 ? w0[23:22] : p1_rq ? p1_addr[24:23] : w2[23:22];
				sd_a <= b0 ? w0[21:9] : p1_rq ? p1_addr[22:10] : w2[21:9];
				ras_t <= 4'd1;
				wt <= T_RCD - 2;               // ACTIVE -> READ / WRITE = T_RCD clocks (T_RCD >= 2)
				st <= S_ACT;
			end
		end
		S_REF: begin wt <= T_RFC - 1; st <= S_WAIT; st_next <= S_IDLE; end
		S_ACT: if (wt == 16'd0) st <= S_RW; else wt <= wt - 16'd1;
		S_RW: begin
			// one READ / WRITE per clock
			{sd_ras_n, sd_cas_n, sd_we_n} <= cwe ? C_WR : C_RD;
			sd_a <= {4'b0000, cw[8:0]};          // A10 = 0: no auto precharge
			if (cwe) begin
				sd_dq_oe <= 1'b1;
				if (cur == 2'd1) begin sd_dq_o <= p1_wdata; sd_dqm <= ~p1_be; end
				else begin sd_dq_o <= p2_wdata; sd_dqm <= {2{p2_wmask}}; end
			end else begin
				sd_dqm <= 2'b00;
				tg_v[0] <= 1'b1;
				tg_p[1:0] <= cur;
			end
			cw <= cw + 24'd1;
			cc <= cc + 10'd1;
			case (cur)
			2'd0: begin w0 <= w0 + 24'd1; n0 <= n0 - 10'd1; if (n0 == 10'd1) b0 <= 1'b0; end
			2'd2: begin w2 <= w2 + 24'd1; n2 <= n2 - 10'd1; if (n2 == 10'd1) b2 <= 1'b0; end
			default: if (cwe) begin p1_ack <= 1'b1; p1_busy <= 1'b0; end   // a CPU write is done when issued
			endcase
			// chunk end: the CPU word, the last word of the burst, the row end, MAX_CHUNK, or the blitter gives way
			if (cur == 2'd1 || (cur == 2'd0 ? n0 == 10'd1 : n2 == 10'd1) || cw[8:0] == 9'h1FF || cc == MAX_CHUNK - 1 ||
			    (cur == 2'd2 && (b0 || p1_rq))) begin
				st <= S_PRE;
				wt <= cwe ? T_WR : 16'd0;
			end
		end
		S_PRE: begin      // tWR after a write, tRAS since ACTIVE, then PRECHARGE (this bank)
			if (wt != 16'd0) wt <= wt - 16'd1;
			else if (ras_t >= T_RAS) begin
				{sd_ras_n, sd_cas_n, sd_we_n} <= C_PRE;
				sd_a[10] <= 1'b0;
				wt <= T_RP - 1;
				st <= S_WAIT; st_next <= S_IDLE;
			end
		end
		default: st <= S_IDLE;
		endcase
	end
end

endmodule
