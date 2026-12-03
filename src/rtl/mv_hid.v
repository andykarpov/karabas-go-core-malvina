// USB boot keyboard reports (kg_mcu2 KBD = {key6 .. key1, modifiers}) -> key events for mv_soc:
// one event per changed key, usage code + up flag (modifiers as usages E0-E7). A report is compared
// with the previous one in 20 steps (8 modifiers, 6 old keys gone, 6 new keys come); a report that comes
// during the steps waits (the mcu sends at most ~1 per ms). Mouse: kg_mcu2 deltas sign-extended.
// Verilog-2001 for XST.
module mv_hid (
	input             clk,
	input             rst,
	input      [55:0] kbd,
	input             kbd_wr,
	output reg        ev_wr,
	output reg  [7:0] ev_code,
	output reg        ev_up,
	input       [7:0] ms_x, ms_y, ms_z, ms_b,
	input             ms_wr_i,
	output reg        ms_wr,
	output reg [15:0] ms_dx, ms_dy, ms_wheel,
	output reg  [2:0] ms_btn
);

reg [55:0] prev, cur, pend;
reg        pend_v, busy;
reg  [4:0] step;

// key k (1..6) of a report
function [7:0] key;
	input [55:0] r;
	input  [2:0] k;
	case (k)
	3'd0: key = r[15:8];  3'd1: key = r[23:16]; 3'd2: key = r[31:24];
	3'd3: key = r[39:32]; 3'd4: key = r[47:40]; default: key = r[55:48];
	endcase
endfunction
function has;
	input [55:0] r;
	input  [7:0] c;
	has = r[15:8] == c || r[23:16] == c || r[31:24] == c || r[39:32] == c || r[47:40] == c || r[55:48] == c;
endfunction

wire [2:0] k = step < 5'd14 ? step - 5'd8 : step - 5'd14;
wire [7:0] kold = key(prev, k), knew = key(cur, k);

always @(posedge clk) begin
	ev_wr <= 1'b0;
	ms_wr <= 1'b0;
	if (ms_wr_i) begin
		ms_wr <= 1'b1;
		ms_dx <= {{8{ms_x[7]}}, ms_x}; ms_dy <= {{8{ms_y[7]}}, ms_y}; ms_wheel <= {{8{ms_z[7]}}, ms_z};
		ms_btn <= ms_b[2:0];
	end
	if (rst) begin
		prev <= 56'd0; pend_v <= 1'b0; busy <= 1'b0;
	end else begin
		if (kbd_wr) begin pend <= kbd; pend_v <= 1'b1; end
		if (!busy) begin
			if (pend_v && !kbd_wr) begin
				pend_v <= 1'b0;
				if (pend[15:8] != 8'h01) begin cur <= pend; busy <= 1'b1; step <= 5'd0; end   // 01 = rollover: dropped
			end
		end else begin
			if (step < 5'd8) begin                       // modifiers
				if (prev[step] != cur[step]) begin ev_wr <= 1'b1; ev_code <= 8'hE0 + step; ev_up <= prev[step]; end
			end else if (step < 5'd14) begin             // old keys gone (0 and 1 = no key / rollover)
				if (kold > 8'd3 && !has(cur, kold)) begin ev_wr <= 1'b1; ev_code <= kold; ev_up <= 1'b1; end
			end else begin                               // new keys
				if (knew > 8'd3 && !has(prev, knew)) begin ev_wr <= 1'b1; ev_code <= knew; ev_up <= 1'b0; end
			end
			if (step == 5'd19) begin busy <= 1'b0; prev <= cur; end
			step <= step + 5'd1;
		end
	end
end

endmodule
