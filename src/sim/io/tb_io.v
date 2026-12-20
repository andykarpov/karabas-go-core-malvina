// mv_io (LINK) + kg_l2_aux: the FIFOs (order, full, flush, a read of an empty one, writes and reads in one clock),
// the interrupt, the matrix frames as the mcu reads them, the bytes to the PC, the reload, the matrix after a reset.
`timescale 1ns / 1ps
module tb_io;
reg clk = 0, rst = 1, we = 0, rd = 0;
always #20 clk = ~clk;
reg [3:0] a = 0; reg [15:0] wd = 0; wire [15:0] q; wire irq;
reg [7:0] md = 0, sd = 0; reg mw = 0, sw = 0; wire mr, sr;
wire [7:0] pd; wire pw, rel, mtw; wire [23:0] mtc;
mv_io io (.clk(clk), .rst(rst), .reg_we(we), .reg_rd(rd), .reg_a(a), .reg_d(wd), .reg_q(q), .irq(irq),
	.midi_d(md), .midi_wr(mw), .midi_ready(mr), .pc_d(pd), .pc_wr(pw), .pc_full(1'b1),
	.ser_d(sd), .ser_wr(sw), .ser_ready(sr), .dbg_full(1'b0), .mtx_cmd(mtc), .mtx_wr(mtw), .reload(rel));
reg sel = 0, rq = 0; reg [7:0] cmd = 8'h01; reg [9:0] m = 0; wire [7:0] aq; wire airq;
kg_l2_aux aux (.clk(clk), .sel(sel), .cmd(cmd), .rq(rq), .rq_m(m), .q(aq), .irq(airq), .matrix_cmd(mtc), .matrix_cmd_wr(mtw),
	.debug_addr(16'd0), .debug_data(16'd0));
integer bad = 0, checks = 0, pcs = 0, rels = 0, k, j, sent, got, held;
reg [7:0] last_pc; reg [15:0] v; reg [7:0] pic [0:32];
always @(posedge clk) begin if (pw) begin pcs = pcs + 1; last_pc = pd; end if (rel) rels = rels + 1; end
task chk; input [255:0] what; input integer g, w; begin checks = checks + 1; if (g !== w) begin bad = bad + 1; $display("%0s: %0d, not %0d", what, g, w); end end endtask
task wr; input [3:0] r; input [15:0] d; begin @(negedge clk); a = r; wd = d; we = 1; @(negedge clk); we = 0; end endtask
task get; input [3:0] r; begin @(negedge clk); a = r; #19 v = q; @(negedge clk); rd = 1; @(negedge clk); rd = 0; end endtask   // mv_soc: seen at the end of clock 0, taken in clock 1
task aux_read; begin
	for (j = 0; j < 33; j = j + 1) begin @(negedge clk); sel = 1; cmd = 8'h01; rq = 1; m = j + 1; #1 pic[j] = aq; @(posedge clk); end
	@(negedge clk); sel = 0; rq = 0;
end endtask
initial begin
	repeat (3) @(negedge clk); rst = 0; repeat (4) @(negedge clk);
	aux_read; chk("after the reset: the meter", pic[0] & 8, 8);
	get(0); chk("empty", v, 0); get(1); chk("a read of an empty one", v, 0); chk("no interrupt", irq, 0);
	// 3 bytes, 00 among them
	@(negedge clk); md = 8'h90; mw = 1; @(negedge clk); md = 8'h00; @(negedge clk); md = 8'h7F; @(negedge clk); mw = 0;
	repeat (2) @(negedge clk);
	chk("irq off", irq, 0); wr(7, 1); @(negedge clk); chk("irq on", irq, 1);
	get(0); chk("count", v, 3); get(1); chk("b0", v, 16'h190); get(1); chk("b1", v, 16'h100); get(1); chk("b2", v, 16'h17F);
	get(1); chk("none left", v, 0); chk("irq gone", irq, 0);
	// a byte that comes around a read of an empty one: seen then or at the next read, never lost, never an old one
	for (k = 0; k < 6; k = k + 1) begin
		fork
			begin repeat (k) @(negedge clk); md = 8'hA0 + k; mw = 1; @(negedge clk); mw = 0; end
			begin repeat (2) @(negedge clk); get(1); end
		join
		got = v[8];
		if (v[8]) chk("race: the byte", v, 16'h1A0 + k);
		else begin repeat (3) @(negedge clk); get(1); chk("race: the byte after", v, 16'h1A0 + k); end
		get(0); chk("race: then none", v, 0);
	end
	// to the brim: the source stops on ready, one late byte as kg_l2_port
	sent = 0; held = 0;
	for (k = 0; k < 1100; k = k + 1) begin @(negedge clk); sw = held; if (held) begin sd = sent * 7; sent = sent + 1; end held = sr; end
	@(negedge clk); sw = held; if (held) begin sd = sent * 7; sent = sent + 1; end @(negedge clk); sw = 0;
	chk("held back, no loss", sent >= 1020 && sent <= 1024, 1);
	get(4); chk("ser count", v, sent); chk("midi not touched", io.m_count, 0); chk("ser irq off", irq, 0);
	wr(7, 2); @(negedge clk); chk("ser irq", irq, 1);
	// reads with writes going on
	got = 0; held = 0;
	fork
		begin : wrs for (k = 0; k < 3000; k = k + 1) begin @(negedge clk); sw = held; if (held) begin sd = sent * 7; sent = sent + 1; end held = sr && (k % 5 != 0); end @(negedge clk); sw = held; if (held) begin sd = sent * 7; sent = sent + 1; end @(negedge clk); sw = 0; end
		for (got = 0; got < 1500; got = got + 1) begin get(5); if (v !== {8'd1, 8'd0} + ((got * 7) & 255)) begin bad = bad + 1; $display("ser %0d: %h", got, v); end end
	join
	while (got < sent) begin get(5); if (v !== 16'h100 + ((got * 7) & 255)) begin bad = bad + 1; $display("ser %0d: %h", got, v); end got = got + 1; end
	get(4); chk("all taken", v, 0);
	@(negedge clk); md = 1; mw = 1; sd = 2; sw = 1; @(negedge clk); mw = 0; sw = 0; wr(7, 16'h0103); get(0); chk("midi emptied", v, 0); get(4); chk("ser kept", v, 1); get(7); chk("ctrl", v, 3);
	wr(2, 16'h55); wr(2, 16'h56); repeat (3) @(negedge clk); chk("to the pc", pcs * 256 + last_pc, 512 + 8'h56); get(3); chk("status", v, 1);
	wr(8, 1); wr(9, 16'h0001); wr(9, 16'h7F03); wr(9, 16'h1302); wr(10, 16'h1981); wr(8, 16'h0056); repeat (3) @(negedge clk);
	aux_read;
	chk("drawing, brightness 5", pic[0], 8'h54); chk("0,0 red", pic[1], 1); chk("15,7 green", pic[1 + 31], 8'h80);
	chk("3,1 yellow r", pic[1 + 1], 8); chk("3,1 yellow g", pic[1 + 9], 8); chk("row 25", pic[1 + 25], 8'h81); chk("others dark", pic[1 + 2] | pic[1 + 16], 0);
	wr(11, 16'h1234); wr(11, 16'h4B47); repeat (3) @(negedge clk); chk("reload by its word only", rels, 1);
	@(negedge clk); rst = 1; repeat (2) @(negedge clk); rst = 0; repeat (4) @(negedge clk);
	aux_read; chk("reset: the meter again", pic[0] & 8, 8); chk("  dark", pic[1] | pic[2] | pic[32] | pic[26], 0); get(4); chk("  empty", v, 0); get(7); chk("  ctrl 0", v, 0);
	$display("io: %0d checks, %0d wrong", checks, bad); $finish;
end
endmodule
