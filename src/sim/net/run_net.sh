#!/bin/bash
# Н1.1: mv_net (UART to the ESP8266, SPI to the ESP32) on Verilator, seconds.
#   run_net.sh             the bench
#   run_net.sh --mutants   the bench against broken copies of mv_net.v (each must fail)
set -e
cd "$(dirname "$0")"
mkdir -p build
RTL=$PWD/../../rtl/mv_net.v
build() {   # $1 = the RTL file, $2 = the build dir
	verilator --cc --exe --build -j 3 -Wno-fatal -Wno-WIDTH -Wno-UNUSED --top-module mv_net --Mdir "$2" \
		-CFLAGS -O1 "$1" $PWD/tb_net.cpp -o tb_net >"$2.log" 2>&1 || { tail -30 "$2.log"; exit 1; }
}
if [ "$1" != "--mutants" ]; then
	build "$RTL" build/net
	build/net/tb_net
	exit 0
fi
# each: a sed of mv_net.v that must make the bench fail
MUT=(
	"s/rx_cnt > 12'd1792/rx_cnt > 12'd1791/"
	"s/rx_t <= {1'b0, div\[15:1\]}/rx_t <= div/"
	"s/if (rx_push \&\& rx_cnt == 12'd2048) rx_lost <= rx_lost + 16'd1;//"
	"s/tx_cnt != 9'd256;/tx_q != 9'd256;/"
	"s/if (tx_n == 4'd9) tx_busy <= 1'b0;/if (tx_n == 4'd8) tx_busy <= 1'b0;/"
	"s/tx_head <= tx_tail; tx_q <= 9'd0;/tx_head <= tx_tail; tx_q <= 9'd0; tx_busy <= 1'b0;/"
	"s/wire        rx_have = rx_cnt_d2 != 12'd0;/wire        rx_have = rx_cnt != 12'd0;/"
	"s/{4'd0, rx_cnt} + 16'd1 >= rx_thresh/{4'd0, rx_cnt} >= rx_thresh/"
	"s/if (rxs\[1\]) rx_busy <= 1'b0;            \/\/ a glitch/if (1'b0) rx_busy <= 1'b0;/"
	"s/spi_mosi <= sp_out\[14\];/spi_mosi <= sp_out[15];/"
	"s/if (sp_go \&\& !sp_busy \&\& !ft_busy) begin/if (sp_go \&\& !sp_busy) begin/"
	"s/assign spi_wait = sp_busy || sp_go || sp_busy_d;/assign spi_wait = sp_busy;/"
	"s/reg_d < 16'd8 ? 16'd8 : reg_d/reg_d/"
	"s/sp_n <= sp16 ? 5'd16 : 5'd8;/sp_n <= 5'd8;/"
	"s/ \&\& !tx_clr \&\& !tx_wh;/ \&\& !tx_clr;/"
	"s/tx_wh <= tx_push \&\& tx_tail == tx_head;/tx_wh <= 1'b0;/"
)
n=0; bad=0
for m in "${MUT[@]}"; do
	n=$((n + 1)); f=build/mut$n.v
	sed "$m" "$RTL" > "$f"
	if cmp -s "$RTL" "$f"; then echo "mutant $n: sed changed nothing: $m"; bad=1; continue; fi
	if ( build "$PWD/$f" build/mut$n >/dev/null 2>&1 && build/mut$n/tb_net >/dev/null 2>&1 ); then
		echo "mutant $n NOT caught: $m"; bad=1
	fi
done
[ $bad = 0 ] && echo "mv_net mutants: $n caught"
exit $bad
