// Ф2.2 test top: mv_comp + mv_blit + the CPU window on mv_sdram (one clock), SDRAM pins out to the C++ model.
module mv_gpu_tb (
	input             clk,
	input             rst,
	output            ready,
	// compositor
	input             c_reg_we,
	input      [11:0] c_reg_a,
	input      [15:0] c_reg_d,
	input             latch,
	output            latch_busy,
	input             line_start,
	input      [10:0] line_y,
	output            line_busy,
	output            line_done,
	input             oclk,
	input             obank,
	input       [9:0] ox,
	output     [23:0] orgb,
	// blitter
	input             b_reg_we,
	input       [3:0] b_reg_a,
	input      [15:0] b_reg_d,
	output            b_busy,
	output            b_done,
	// CPU window
	input             p1_req,
	input             p1_we,
	input      [24:0] p1_addr,
	input      [15:0] p1_wdata,
	input       [1:0] p1_be,
	output            p1_ack,
	output     [15:0] p1_rdata,
	// SDRAM
	output            sd_cs_n, sd_ras_n, sd_cas_n, sd_we_n,
	output      [1:0] sd_ba,
	output     [12:0] sd_a,
	output      [1:0] sd_dqm,
	output     [15:0] sd_dq_o,
	output            sd_dq_oe,
	input      [15:0] sd_dq_i
);
wire        c_req, c_ack, c_rvalid;
wire [24:0] c_addr;
wire  [9:0] c_len;
wire [15:0] c_rdata;
wire        b_req, b_we, b_ack, b_rvalid, b_wmask, b_wready;
wire [24:0] b_addr;
wire  [8:0] b_len;
wire [15:0] b_rdata, b_wdata;

mv_comp comp (
	.clk(clk), .rst(rst), .reg_we(c_reg_we), .reg_a(c_reg_a), .reg_d(c_reg_d), .latch(latch), .latch_busy(latch_busy),
	.mode(), .line_start(line_start), .line_y(line_y), .line_busy(line_busy), .line_done(line_done),
	.mem_req(c_req), .mem_addr(c_addr), .mem_len(c_len), .mem_ack(c_ack), .mem_rdata(c_rdata), .mem_rvalid(c_rvalid),
	.oclk(oclk), .obank(obank), .ox(ox), .orgb(orgb));

mv_blit blit (
	.clk(clk), .rst(rst), .reg_we(b_reg_we), .reg_a(b_reg_a), .reg_d(b_reg_d), .busy(b_busy), .done(b_done),
	.mem_req(b_req), .mem_we(b_we), .mem_addr(b_addr), .mem_len(b_len), .mem_ack(b_ack), .mem_rdata(b_rdata),
	.mem_rvalid(b_rvalid), .mem_wdata(b_wdata), .mem_wmask(b_wmask), .mem_wready(b_wready));

mv_sdram #(.INIT_CLOCKS(16'd200)) sdram (
	.clk(clk), .rst(rst), .ready(ready),
	.p0_req(c_req), .p0_addr(c_addr), .p0_len(c_len), .p0_ack(c_ack), .p0_rdata(c_rdata), .p0_rvalid(c_rvalid),
	.p1_req(p1_req), .p1_we(p1_we), .p1_addr(p1_addr), .p1_wdata(p1_wdata), .p1_be(p1_be), .p1_ack(p1_ack), .p1_rdata(p1_rdata),
	.p2_req(b_req), .p2_we(b_we), .p2_addr(b_addr), .p2_len(b_len), .p2_ack(b_ack), .p2_rdata(b_rdata), .p2_rvalid(b_rvalid),
	.p2_wdata(b_wdata), .p2_wmask(b_wmask), .p2_wready(b_wready),
	.sd_cs_n(sd_cs_n), .sd_ras_n(sd_ras_n), .sd_cas_n(sd_cas_n), .sd_we_n(sd_we_n), .sd_ba(sd_ba), .sd_a(sd_a),
	.sd_dqm(sd_dqm), .sd_dq_o(sd_dq_o), .sd_dq_oe(sd_dq_oe), .sd_dq_i(sd_dq_i));
endmodule
