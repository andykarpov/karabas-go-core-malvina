#!/bin/bash
# mv_snd: SND FIFO / volume / threshold IRQ / underruns, the 4 voices (rings in a 4 MB memory, SRAM port with random
# delays) vs src/emu/snd.c, MIDI out (Verilator, seconds).
#   run_snd.sh [frames] [seed]     the bench
#   run_snd.sh --mutants           the bench against broken copies of mv_snd.v (each must fail; ~1 min)
set -e
cd "$(dirname "$0")"
mkdir -p build
E=$PWD/../../emu
RTL=$PWD/../../rtl/mv_snd.v
build() {   # $1 = the RTL file, $2 = the build dir
	verilator --cc --exe --build -j 3 -Wno-fatal -Wno-WIDTH -Wno-UNUSED --top-module mv_snd --Mdir "$2" \
		-CFLAGS "-O2 -I$E" "$1" $PWD/tb_snd.cpp $E/snd.c -o tb_snd >"$2.log" 2>&1 || { tail -30 "$2.log"; exit 1; }
}
if [ "$1" != "--mutants" ]; then
	build "$RTL" build/snd
	build/snd/tb_snd "$@"
	exit 0
fi
n=0
mutant() {   # $1 = what, $2 = sed script
	sed "$2" "$RTL" > build/m.v
	cmp -s "$RTL" build/m.v && { echo "snd mutant '$1' changed nothing"; exit 1; }
	build build/m.v build/m
	if build/m/tb_snd 3000 1 > build/m.out 2>&1; then echo "snd mutant '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "interpolation: the difference not halved" "s/ma = {{2{dl17\[16\]}}, dl17\[16:1\]};/ma = {{2{dl17[15]}}, dl17[15:0]};/"
mutant "interpolation cut to 16 bits"             "s/suml <= suml + {{5{l0v\[15\]}}, l0v} + {{3{p\[35\]}}, p\[31:14\]};/suml <= suml + {{5{l0v[15] ^ p[29]}}, l0v + p[29:14]};/"
mutant "U8 mono: the other byte"                  "s/x = lane ? a\[7:0\] : a\[15:8\];/x = lane ? a[15:8] : a[7:0];/"
mutant "S16 stereo: the right word = the left"     "s/wi <= 1'b1; mem_addr <= mem_addr + 21'd1;/wi <= 1'b1;/"
mutant "the next frame read with AVAIL 1"         "s/l_pos1 <= m_avail > 16'd1 ? nx : m_pos;/l_pos1 <= nx;/"
mutant "LOW: one late"                            "s/m_avail == v_low\[si\];/m_avail == v_low[si] + 16'd1;/"
mutant "off: the fraction kept"                   "s/if (!reg_d\[0\]) v_frac\[i\] <= 16'd0;/;/"
mutant "LEN read back"                           "s/default: vq = 16'd0;                \/\/ ADDR/4'd2: vq = v_len[wvi]; default: vq = 16'd0;                \/\/ ADDR/"
mutant "VGO: the live pause bit, not the tick's"   "s/wire        act = m_ctrl\[0\] \&\& !psnap\[sv\]/wire        act = m_ctrl[0] \&\& !m_ctrl[3]/"
mutant "VGO ignored"                              "s/if (reg_we \&\& reg_a == 8'h11 \&\& reg_d\[i\]) v_ctrl\[i\]\[3\] <= 1'b0;/;/"
mutant "AVAIL: an add lost in a step"             "s/else v_avail\[i\] <= v_avail\[i\] - {15'd0, adv \&\& sv == i} + (vreg/else if (adv \&\& sv == i) v_avail[i] <= v_avail[i] - 16'd1; else v_avail[i] <= v_avail[i] + (vreg/"
mutant "no saturation"                            "s/wire signed \[15:0\] satl = suml > 21'sd32767 ? 16'sd32767 : suml < -21'sd32768 ? -16'sd32768 : suml\[15:0\];/wire signed [15:0] satl = suml[15:0];/"
mutant "volume 256 a bit low"                     "s/4'd6: v_voll\[i\] <= reg_d > 16'd256 ? 9'd256 : reg_d\[8:0\];/4'd6: v_voll[i] <= reg_d > 16'd255 ? 9'd255 : reg_d[8:0];/"
mutant "the address: no wrap at 4 MB"             "s/wire \[21:0\] fbyte = l_addr + ({6'd0, fpos} << sh);/wire [21:0] fbyte = l_addr + ({6'd0, fpos} << sh) \& 22'h1FFFFF;/"
mutant "VSTAT: W1C ignored"                       "s/if (reg_we \&\& reg_a == 8'h10 \&\& reg_d\[i\]) vstat\[i\] <= 1'b0;/;/"
mutant "ESP: the frame at LRCK's rise"           "s/wire       e_frame = e_rise \&\& e_lrd \&\& !e_lr\[1\];/wire       e_frame = e_rise \&\& !e_lrd \&\& e_lr[1];/"
mutant "ESP: the right's last bit lost"          "s/e_cur <= {e_shr\[14:0\], e_dat\[1\]};/e_cur <= e_shr;/"
mutant "ESP: sampled at BCK's fall"              "s/wire       e_rise = e_bck\[1\] \&\& !e_bck\[2\];/wire       e_rise = !e_bck[1] \&\& e_bck[2];/"
mutant "ESP: the phase step 115"                 "s/e_ph + 16'd116;/e_ph + 16'd115;/"
mutant "ESP: the phase wraps"                    "s/e_ph <= e_ph > 16'd65419 ? 16'hFFFF : e_ph + 16'd116;/e_ph <= e_ph + 16'd116;/"
mutant "ESP: no interpolation (the last frame)"  "s/eq_pl <= e_prl;/eq_pl <= e_cul;/"
mutant "ESP: the difference in 16 bits"          "s/eq_dl <= {e_cul\[15\], e_cul} - {e_prl\[15\], e_prl};/eq_dl <= {e_cul - e_prl};/"
mutant "ESP: the live ESP.0, not the tick's"     "s/if (v == NV) q <= eq_on ? Q_E0 : Q_O0;/if (v == NV) q <= esp_on ? Q_E0 : Q_O0;/"
mutant "ESP: right = left"                       "s/Q_E1: begin ma = {{2{eq_dr\[16\]}}, eq_dr\[16:1\]};/Q_E1: begin ma = {{2{eq_dl[16]}}, eq_dl[16:1]};/"
mutant "ESP: bit 15 never falls"                 "s/if (tick \&\& e_quiet != 6'd63) e_quiet <= e_quiet + 6'd1;/;/"
mutant "ESP: on after reset"                     "s/esp_on <= 1'b0; e_quiet/esp_on <= 1'b1; e_quiet/"
echo "snd: $n mutants of mv_snd.v caught"
