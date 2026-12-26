#!/bin/bash
# The parts on TG68K (Verilator): frames to build/*.png, "lines lost" and "sound gaps" must be 0.
#   shots.sh 5           the clocks of gen.c's steps (nm build/w5/build/malvdemo.elf names them)
#   shots.sh 1 | 2 | 3 | 4 | 6 | 7 | 8 | 9   6 the bobs; 7 the torus; 8 the logo; 9 the finale; 1 the tape (the last 60 bytes of the pixels, the crash); 2 the bars, with a taste of each of
#                        gen.c's steps in the lines left; 3 the plasma; 4 the tunnel (3, 4: the pictures made on the PC)
# Each in a directory of its own (build/w<n>): they may run at once.
set -e
cd "$(dirname "$0")/.."
DEMO=$PWD; SDK=$(cd ../sdk && pwd); SOC=$(cd ../src/sim/soc && pwd)/build/obj/tb_soc
[ -x $SOC ] || ../src/sim/soc/run_soc.sh build >/dev/null
P=$1; shift
D="-DTEST -DPART=$P -DLANG=${LANG_EN:-0}"; X=        # LANG_EN=1: the English texts
[ $P = 1 ] && D="$D -DSKIP=${SKIP:-4700}"
[ $P = 3 ] || [ $P = 4 ] && { [ build/img.bin -nt gen.c ] || tests/genhost.sh; X=tests/img.S; }
W=$DEMO/build/w$P
mkdir -p "$W/build/tests" "$W/build/art"
for f in *.c *.h *.S Makefile art tests; do ln -sfn "$DEMO/$f" "$W/$f"; done
[ -z "$X" ] || ln -sfn "$DEMO/build/img.bin" "$W/build/img.bin"
cd "$W"; rm -f build/*.o build/*/*.o build/*.png
rm -f build/malvdemo.mvx; make SDK="$SDK" DEFS="$D" SRCS_EXTRA="$X" 2>&1 | grep -E 'warning|error|mvx:' || true
[ -f build/malvdemo.mvx ] || { echo "shots: part $P does not build"; exit 1; }
TB_GIO=2 TB_VRAM=3 nice -n 10 $SOC --load build/malvdemo.mvx --frames ${FRAMES:-$([ $P = 1 ] && echo 400 || echo 130)} --wav build/t.wav "$@" < /dev/null | tee build/o.txt     # (it waits for an open stdin in the background)
grep -q '^demo: lines lost' build/o.txt || { echo "shots: part $P did not end"; exit 1; }
[ $P = 5 ] || cp build/f*.png "$DEMO/build/"
