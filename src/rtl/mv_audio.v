`timescale 1ns / 1ps
`default_nettype none
/*
 mv_audio.v (karabas: after mm_audio.v of core-maximite / doom_audio.v of core-doom)

 The sound of the board: the line in and the MIDI synth SAM2695 through the PCM1808 ADC (slave mode:
 ADC_CLK = clk_a = 256 fs, fs 97.7 kHz from i2s_transceiver), x adc_gain / 2, saturated to 16 bits for
 the PCM5102, HDMI and the peaks, plus the machine's own SND (Ф5).
*/
module mv_audio (
	input wire clk_a,                     // 25 MHz
	input wire reset,
	output wire adc_bck,
	output wire adc_lrck,
	input wire adc_dout,
	input wire [2:0] adc_gain,            // x adc_gain / 2
	input wire signed [15:0] pcm_l,       // the machine's SND (mv_snd), added with saturation
	input wire signed [15:0] pcm_r,
	output reg signed [15:0] snd_l = 16'sd0,
	output reg signed [15:0] snd_r = 16'sd0
);

wire [23:0] adc_l24, adc_r24;
i2s_transceiver adc (
	.reset_n(~reset),
	.mclk(clk_a),
	.sclk(adc_bck),
	.ws(adc_lrck),
	.sd_tx(),
	.sd_rx(adc_dout),
	.l_data_tx(24'b0),
	.r_data_tx(24'b0),
	.l_data_rx(adc_l24),
	.r_data_rx(adc_r24)
);
wire signed [15:0] adc_l = adc_l24[23:8];
wire signed [15:0] adc_r = adc_r24[23:8];
wire signed [19:0] mix_l = ((adc_l * $signed({ 1'b0, adc_gain })) >>> 1) + pcm_l;
wire signed [19:0] mix_r = ((adc_r * $signed({ 1'b0, adc_gain })) >>> 1) + pcm_r;
always @(posedge clk_a) begin
	snd_l <= (mix_l > 20'sd32767) ? 16'sh7FFF : (mix_l < -20'sd32768) ? 16'sh8000 : mix_l[15:0];
	snd_r <= (mix_r > 20'sd32767) ? 16'sh7FFF : (mix_r < -20'sd32768) ? 16'sh8000 : mix_r[15:0];
end

endmodule
`default_nettype wire
