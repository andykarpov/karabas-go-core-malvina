#!/bin/bash
# mv_io (LINK E06000) with the module's kg_l2_aux (Icarus), then mutants. ~2 s.
set -e
cd "$(dirname "$0")"; R=$PWD/../..; T=$(mktemp -d); trap 'rm -r -- "${T:?}"' EXIT
t() { iverilog -g2001 -o "$T/$2" tb_io.v "$1" $R/../modules/rtl/mcu/kg_l2_aux.v && timeout 20 vvp "$T/$2" > "$T/$2.txt"; grep -q ", 0 wrong" "$T/$2.txt"; }
t $R/rtl/mv_io.v ok || { tail -20 "$T/ok.txt"; echo "io: FAILED"; exit 1; }
tail -1 "$T/ok.txt"; n=0
m() { n=$((n+1)); sed "$2" $R/rtl/mv_io.v > "$T/m$n.v"; cmp -s $R/rtl/mv_io.v "$T/m$n.v" && { echo "io: '$1' changed nothing"; exit 1; }
	if t "$T/m$n.v" m$n 2>/dev/null; then echo "io: '$1' NOT caught"; exit 1; fi; }
m "no hold" "s/count < 11'd1020/1'b1/"
m "late hold" "s/count < 11'd1020/count < 11'd1024/"
m "an empty one read" "s/rd \&\& seen/rd/"
m "taken though not seen" "s/rd \&\& seen/rd \&\& count != 0/"
m "an old byte shown" "s/= m_vld ?/= m_count != 0 ?/"
m "any word reloads" "s/reload <= reg_d == 16'h4B47/reload <= 1'b1/"
m "the matrix left after a reset" "s/if (was_rst) begin/if (0) begin/"
m "the enables swapped" "s/en\[0\] \&\& m_count/en[1] \&\& m_count/"
m "the wrong one emptied" "s/flush \&\& reg_d\[8\]/flush \&\& reg_d[9]/"
echo "io: $n mutants caught"
