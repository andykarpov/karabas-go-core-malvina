#!/bin/bash
# Д0: raster.mvx on TG68K (Verilator) with the GPU bridges' real latency: every pixel against the formula.
#   run.sh          the kernel as it is (~30 s)
#   run.sh sweep    the delays 8..28: where the clean range ends (~3 min)
set -e
cd "$(dirname "$0")"
R=$PWD/../../..
nice -n 19 $R/src/sim/soc/run_soc.sh build >/dev/null
one() {
	rm -f build/main.o
	make -s CFLAGS_EXTRA="$1" >/dev/null
	TB_GIO=2 TB_VRAM=3 nice -n 10 $R/src/sim/soc/build/obj/tb_soc --load build/raster.mvx --frames 60 --final-shot build/frame.png 2>/dev/null
	python3 check.py build/frame.png
}
if [ "$1" = sweep ]; then
	for d in 8 12 16 20 24 28; do echo "delay $d"; one -DDELAY=$d || true; done
	rm -f build/main.o
else
	one ""
fi
