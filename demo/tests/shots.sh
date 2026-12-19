#!/bin/bash
# The parts on TG68K (Verilator): frames to build/*.png, "lines lost" and "sound gaps" must be 0.
#   shots.sh 1 | 2      part 1 (the tape, the last 60 bytes of the pixels, the crash) | part 2 (the bars)
set -e
cd "$(dirname "$0")/.."
SOC=../src/sim/soc/build/obj/tb_soc
[ -x $SOC ] || ../src/sim/soc/run_soc.sh build >/dev/null
P=$1; shift
D="-DTEST -DPART=$P"; [ $P = 1 ] && D="$D -DSKIP=${SKIP:-4700}"
rm -rf build/t$P; mkdir -p build
rm -f build/*.o build/malvdemo.*
make DEFS="$D" 2>&1 | grep -E 'warning|error|mvx:' || true
cp build/malvdemo.mvx build/t$P.mvx
TB_GIO=2 TB_VRAM=3 nice -n 10 $SOC --load build/t$P.mvx --frames ${FRAMES:-400} --wav build/t$P.wav "$@"
rm -f build/*.o build/malvdemo.*
