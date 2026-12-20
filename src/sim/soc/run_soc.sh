#!/bin/bash
# Ф2.1: the SoC (Verilator, TG68K netlist) with the ROMs of src/sw; checks like tests/run_f1.sh.
#   run_soc.sh            divtest + iotest_soc (output, disk image and frame vs the emulator); ~150k clocks/s
#   run_soc.sh link       О25: the pads, LINK (src/sw/test/linktest.c): TG68K = emulator, ~20 s
#   run_soc.sh sw         two user tasks switched by the timer interrupt (TG68K)
#   run_soc.sh exc        exceptions + user mode: TG68K vs emulator (report)
#   run_soc.sh kernel     the OS kernel's short test (О1): TG68K = emulator
#   run_soc.sh o3fs       dos's files through fs (О3, one disk): all ok on TG68K, the image clean, ~15 min
#   run_soc.sh ktest      the kernel's full test (О3.7: string.S): all ok on TG68K, the differences shown
#   run_soc.sh o2         the libc module + MVX2 programs (О2): TG68K = emulator
#   run_soc.sh o2proc     processes + the library registry (О2, sdk/tests/o2proc): TG68K = emulator, ~2.5 min
#   run_soc.sh loader     the boot ROM loader on TG68K: AUTORUN.MVX runs from a FAT image and returns
#   run_soc.sh build      only the SoC model (tb_soc; socemu runs it with the emulator's options: the О4 tests)
#   run_soc.sh llm        О19: Malvina Code's model, 2 steps on TG68K = host, microseconds a step (~3 min)
#   run_soc.sh sdk        only the SDK runtime tests (sdk/tests/rttest N=20, libctest 5 round trips, ~0.5 s
#                         of the machine): TG68K output = host output, bit for bit
set -e
cd "$(dirname "$0")"
R=$PWD/../..
B=$PWD/build
mkdir -p $B
make -s -C $R/emu >/dev/null
make -s -C $R/sw >/dev/null
$R/rtl/tg68k/gen_verilog.sh $B/tg68k.v
E=$R/emu/build
verilator --cc --exe --build -j 3 -O2 -Wno-fatal -Wno-WIDTH -Wno-UNUSED -Wno-UNOPTFLAT -O3 --x-assign fast --x-initial fast -DTG68_NETLIST --top-module mv_soc \
	--Mdir $B/obj -CFLAGS "-O3 -I$R/emu -I$R/emu/musashi -I$E" \
	-LDFLAGS "$E/machine.o $E/gpu.o $E/snd.o $E/net.o $E/esp8266.o $E/zifi32.o $E/m68kcpu.o $E/m68kops.o $E/m68kdasm.o $E/softfloat.o -lpng -lm" \
	$B/tg68k.v $R/rtl/mv_soc.v $R/rtl/mv_snd.v $R/rtl/mv_net.v $R/rtl/mv_io.v $PWD/tb_soc.cpp -o tb_soc >$B/verilate.log 2>&1 || { grep -m20 -i "error" $B/verilate.log; exit 1; }
SOC=$B/obj/tb_soc
EMU=$E/malvina-emu
SW=$R/sw/build
fail() { echo "FAIL: $*"; exit 1; }
[ "$1" = build ] && { echo "tb_soc: $SOC"; exit 0; }

if [ "$1" = llm ]; then                 # О19: Malvina Code's model (sdk/llm/code.mvl), 2 steps: TG68K = host, the time of a step
	make -s -C $R/../sdk $R/../build/sdk/crt0.o all >/dev/null
	SB=$R/../build/sdk; S=$R/../sdk
	CF="-m68000 -fno-pic -fno-pie -fno-stack-protector -fno-builtin -ffreestanding -O2 -DSPEED=2 -nostdinc -isystem $SB/picolibc/include -isystem $(m68k-linux-gnu-gcc -print-file-name=include) -I$S/include -iquote $S/apps/mcode"
	m68k-linux-gnu-gcc $CF -c -o $B/llmspeed.o $S/tests/o19llm/llmtest.c
	m68k-linux-gnu-gcc $CF -c -o $B/llm.o $S/apps/mcode/llm.c
	m68k-linux-gnu-gcc -m68000 -c -DMODEL="\"$S/llm/code.mvl\"" -o $B/llmblob.o $S/tests/o19llm/blob.S
	m68k-linux-gnu-ld -T $S/ld/mvx.ld -no-pie --build-id=none --no-warn-rwx-segments -z noexecstack \
		-o $B/llmspeed.elf $SB/crt0.o $B/llmspeed.o $B/llm.o $B/llmblob.o -L$SB/picolibc/lib -L$SB/lib --start-group -lmv -lc -lgcc --end-group
	python3 $S/tools/mkmvx.py $B/llmspeed.elf $B/llmspeed.mvx >/dev/null
	gcc -DHOST -DSPEED=2 -O2 -iquote $S/apps/mcode -DMODEL="\"$S/llm/code.mvl\"" -o $B/llmspeed_host $S/tests/o19llm/llmtest.c $S/apps/mcode/llm.c $S/tests/o19llm/blob.S
	want=$($B/llmspeed_host)
	out=$(nice -n 10 $SOC --load $B/llmspeed.mvx --frames 3000)
	echo "$out" | grep '^us \|^step '
	[[ $(echo "$out" | grep -v '^tb_soc\|^us ') == "$want" ]] && echo "llm: TG68K = host" || { echo "$out"; fail "llm: TG68K differs from the host"; }
	emu=$($EMU --load $B/llmspeed.mvx --frames 3000 --quiet)
	echo "$emu" | grep '^us ' | sed 's/^/emulator /'
	[[ $(echo "$emu" | grep -v '^us ') == "$want" ]] && echo "llm: emulator = host" || fail "llm: emulator differs"
	exit 0
fi

if [ "$1" = sdk ]; then
	make -s -C $R/../sdk $R/../build/sdk/crt0.o >/dev/null
	make -s -C $R/../sdk all >/dev/null
	SB=$R/../build/sdk
	m68k-linux-gnu-gcc -m68000 -fno-pic -fno-pie -fno-stack-protector -fno-builtin -ffreestanding -O2 -DN=20 \
		-nostdinc -isystem $(m68k-linux-gnu-gcc -print-file-name=include) -c -o $B/rttest20.o $R/../sdk/tests/rttest/rttest.c
	m68k-linux-gnu-ld -T $R/../sdk/ld/mvx.ld -no-pie --build-id=none --no-warn-rwx-segments -z noexecstack \
		-o $B/rttest20.elf $SB/crt0.o $B/rttest20.o -L$SB/picolibc/lib -L$SB/lib --start-group -lmv -lc -lgcc --end-group
	python3 $R/../sdk/tools/mkmvx.py $B/rttest20.elf $B/rttest20.mvx >/dev/null
	gcc -DHOST -DN=20 -O2 -ffp-contract=off -fno-builtin -o $B/rttest20_host $R/../sdk/tests/rttest/rttest.c
	want=$($B/rttest20_host)
	out=$(nice -n 10 $SOC --load $B/rttest20.mvx --frames 2000)
	echo "$out"
	[[ $(echo "$out" | grep -v '^tb_soc') == "$want" ]] && echo "rttest: TG68K = host" || fail "rttest: TG68K differs from the host"
	[[ $($EMU --load $B/rttest20.mvx --frames 2000 --quiet) == "$want" ]] && echo "rttest: emulator = host" || fail "rttest: emulator differs"
	# picolibc: printf / scanf / heap / setjmp / libm (5 %.17g round trips)
	m68k-linux-gnu-gcc -m68000 -fno-pic -fno-pie -fno-stack-protector -fno-builtin -ffreestanding -Os -DRT=5 \
		-nostdinc -isystem $SB/picolibc/include -isystem $(m68k-linux-gnu-gcc -print-file-name=include) \
		-c -o $B/libctest5.o $R/../sdk/tests/libctest/libctest.c 2>/dev/null
	m68k-linux-gnu-ld -T $R/../sdk/ld/mvx.ld -no-pie --build-id=none --no-warn-rwx-segments -z noexecstack \
		-o $B/libctest5.elf $SB/crt0.o $B/libctest5.o -L$SB/picolibc/lib -L$SB/lib --start-group -lmv -lc -lgcc --end-group
	python3 $R/../sdk/tools/mkmvx.py $B/libctest5.elf $B/libctest5.mvx >/dev/null
	gcc -O2 -fno-builtin -DRT=5 -o $B/libctest5_host $R/../sdk/tests/libctest/libctest.c -lm 2>/dev/null
	want=$($B/libctest5_host)
	out=$(nice -n 10 $SOC --load $B/libctest5.mvx --frames 2000)
	echo "$out" | tail -2
	[[ $(echo "$out" | grep -v '^tb_soc') == "$want" ]] && echo "libctest: TG68K = host" || { echo "$out" | diff - <(echo "$want"); fail "libctest: TG68K differs from the host"; }
	exit 0
fi

if [ "$1" = sw ]; then            # О0: two user-mode tasks switched by the timer, on TG68K
	make -s -C $R/../sdk $R/../build/sdk/swtest.mvx >/dev/null
	nice -n 10 $SOC --load $R/../build/sdk/swtest.mvx --frames 200 | grep -v '^tb_soc' | tee $B/sw_soc.txt
	grep -q "SWTEST OK" $B/sw_soc.txt
	exit $?
fi
if [ "$1" = o2 ]; then            # О2: libc module + MVX2 programs (sdk/tests/o2) on TG68K = the emulator
	K=$R/../build/o2/o2test.mvx
	make -s -C $R/../sdk o2test >/dev/null
	nice -n 10 $SOC --load $K --frames 20 | grep -v '^tb_soc' | grep -v '^Malvina OS kernel' | grep -v '^libc:' > $B/o2_soc.txt
	$EMU --load $K --frames 20 --quiet | grep -v '^Malvina OS kernel' | grep -v '^libc:' > $B/o2_emu.txt
	cat $B/o2_soc.txt
	grep -qx 'O2TEST END 0 WRONG' $B/o2_soc.txt || { echo "o2: FAILED on TG68K"; exit 1; }
	diff $B/o2_emu.txt $B/o2_soc.txt > /dev/null && echo "o2: TG68K = emulator" || { echo "o2: TG68K differs from the emulator:"; diff $B/o2_emu.txt $B/o2_soc.txt; exit 1; }
	exit 0
fi

if [ "$1" = o2proc ]; then        # О2: processes + library registry (sdk/tests/o2proc) on TG68K = the emulator
	K=$R/../build/o2proc/o2proc.mvx
	make -s -C $R/../sdk $K >/dev/null
	# 220 frames: the emulator ends at ~150 (full table of c: lt / ltv); the measured start of a program
	# (exec of args ... us) differs by the CPU's speed: left out of the comparison
	nice -n 10 $SOC --load $K --frames 220 | grep -v '^tb_soc' | grep -v '^Malvina OS kernel' > $B/o2proc_soc.txt
	$EMU --load $K --frames 220 --quiet | grep -v '^Malvina OS kernel' > $B/o2proc_emu.txt
	grep -v ' ok$' $B/o2proc_soc.txt | grep -v '^CRASH\|^  [ad]0-' || true
	grep -qx 'O2PROC END 0 WRONG' $B/o2proc_soc.txt || { echo "o2proc: FAILED on TG68K"; exit 1; }
	diff <(grep -v '^exec of args' $B/o2proc_emu.txt) <(grep -v '^exec of args' $B/o2proc_soc.txt) > /dev/null && echo "o2proc: TG68K = emulator ($(grep -c ' ok$' $B/o2proc_soc.txt) checks)" || { echo "o2proc: TG68K differs from the emulator:"; diff <(grep -v '^exec of args' $B/o2proc_emu.txt) <(grep -v '^exec of args' $B/o2proc_soc.txt); exit 1; }
	exit 0
fi
if [ "$1" = o3fs ]; then         # О3: dos's files through fs (sdk/tests/o3fs, one disk) on TG68K, ~15 min
	K=$R/../build/o3fs/o3fs.mvx
	make -s -C $R/../sdk $K $R/../build/o3fs/disk.img >/dev/null
	cp $R/../build/o3fs/disk.img $B/o3fs_soc.img
	cp $R/../build/o3fs/disk.img $B/o3fs_emu.img
	# 1400 frames: the emulator ends at ~1100; the cost lines differ by the CPU's speed
	nice -n 10 $SOC --load $K --disk $B/o3fs_soc.img --frames 1400 | grep -v '^tb_soc' | grep -v '^Malvina OS kernel' > $B/o3fs_soc.txt
	$EMU --load $K --disk $B/o3fs_emu.img --frames 1400 --quiet | grep -v '^Malvina OS kernel' > $B/o3fs_emu.txt
	grep -v ' ok$' $B/o3fs_soc.txt | grep -v '^cost' || true
	grep -qx 'O3FS END 0 WRONG' $B/o3fs_soc.txt && grep -qx 'KERNEL HALT 0' $B/o3fs_soc.txt || { echo "o3fs: FAILED on TG68K"; exit 1; }
	fsck.fat -n $B/o3fs_soc.img > /dev/null && echo "o3fs: the image TG68K wrote is clean" || { echo "o3fs: fsck of the TG68K image FAILED"; exit 1; }
	echo "o3fs: TG68K $(grep -c ' ok$' $B/o3fs_soc.txt) checks ok; lines that differ from the emulator (cost lines left out):"
	diff <(grep -v '^cost' $B/o3fs_emu.txt) <(grep -v '^cost' $B/o3fs_soc.txt) || true
	exit 0
fi
if [ "$1" = ktest ]; then        # О3.7: the kernel's full test (sdk/tests/ktest, incl. string.S) on TG68K
	K=$R/../build/sdk/os/ktest.mvx
	make -s -C $R/../sdk $K >/dev/null
	# 400 frames: the emulator ends at ~240; COST and time-measured lines differ by the CPU's speed
	nice -n 10 $SOC --load $K --frames 400 | grep -v '^tb_soc' | grep -v '^Malvina OS kernel' > $B/ktest_soc.txt
	$EMU --load $K --frames 400 --quiet | grep -v '^Malvina OS kernel' > $B/ktest_emu.txt
	grep -v ' ok$' $B/ktest_soc.txt | grep -v '^flood' || true
	grep -qx 'KTEST END 0 WRONG' $B/ktest_soc.txt || { echo "ktest: FAILED on TG68K"; exit 1; }
	echo "ktest: TG68K $(grep -c ' ok$' $B/ktest_soc.txt) checks ok; lines that differ from the emulator:"
	diff <(grep -v '^COST' $B/ktest_emu.txt) <(grep -v '^COST' $B/ktest_soc.txt) || true
	exit 0
fi
if [ "$1" = kernel ]; then       # О1: the OS kernel (sdk/tests/ktest/kshort.c) on TG68K = the emulator
	K=$R/../build/sdk/os/kshort.mvx
	make -s -C $R/../sdk $K >/dev/null
	nice -n 10 $SOC --load $K --frames 60 | grep -v '^tb_soc' | grep -v '^Malvina OS kernel' > $B/kernel_soc.txt
	$EMU --load $K --frames 60 --quiet | grep -v '^Malvina OS kernel' > $B/kernel_emu.txt
	cat $B/kernel_soc.txt
	grep -qx 'KSHORT END 0 WRONG' $B/kernel_soc.txt && grep -qx 'KERNEL HALT 0' $B/kernel_soc.txt || { echo "kernel: FAILED on TG68K"; exit 1; }
	diff $B/kernel_emu.txt $B/kernel_soc.txt > /dev/null && echo "kernel: TG68K = emulator" || { echo "kernel: TG68K differs from the emulator:"; diff $B/kernel_emu.txt $B/kernel_soc.txt; exit 1; }
	exit 0
fi

if [ "$1" = link ]; then
	TB_MTX=$B/link_mtx.txt TB_PC=$B/link_pc.txt nice -n 10 $SOC --rom $SW/linktest.rom --frames 30 --frame-div 8 | grep -v '^tb_soc' > $B/link_soc.txt || true
	$EMU --rom $SW/linktest.rom --frames 30 --quiet --matrix $B/link_mtx_emu.txt --midi-pc $B/link_pc_emu.txt > $B/link_emu.txt
	grep -q 'LINKTEST OK' $B/link_soc.txt && tail -1 $B/link_soc.txt | grep -qx 'EMU RELOAD' || { grep -v '^EMU' $B/link_soc.txt; fail "link on TG68K"; }
	diff $B/link_emu.txt $B/link_soc.txt > /dev/null && cmp $B/link_mtx_emu.txt $B/link_mtx.txt && cmp $B/link_pc_emu.txt $B/link_pc.txt || { diff $B/link_emu.txt $B/link_soc.txt; fail "link: TG68K differs from the emulator"; }
	echo "link: TG68K = emulator"
	exit 0
fi

if [ "$1" = exc ]; then           # О0: exceptions and user mode, TG68K vs the emulator (a report, not pass / fail)
	make -s -C $R/../sdk $R/../build/sdk/exctest.mvx >/dev/null
	SB=$R/../build/sdk
	nice -n 10 $SOC --load $SB/exctest.mvx --frames 200 | grep -v '^tb_soc' > $B/exc_soc.txt
	$EMU --load $SB/exctest.mvx --frames 200 --quiet > $B/exc_emu.txt
	diff $B/exc_emu.txt $B/exc_soc.txt > $B/exc.diff && echo "exctest: TG68K = emulator" || { echo "exctest: TG68K (>) differs from the emulator (<):"; cat $B/exc.diff; }
	exit 0
fi
if [ "$1" = loader ]; then        # Ф6.6: boot ROM loader -> FAT -> AUTORUN.MVX (hello) -> _exit -> the loader again
	make -s -C $R/../sdk loader all >/dev/null
	SB=$R/../build/sdk
	rm -f $B/loader.img; mkfs.fat -C -F 16 $B/loader.img 32768 >/dev/null
	MTOOLS_SKIP_CHECK=1 mcopy -i $B/loader.img $SB/hello.mvx ::AUTORUN.MVX
	MTOOLS_SKIP_CHECK=1 mcopy -i $B/loader.img $SB/timer.mvx ::timer.mvx
	out=$(nice -n 10 $SOC --rom $SB/loader_soc.rom --disk $B/loader.img --no-eot --frames ${FRAMES:-40} --frame-div 8 --final-shot $B/loader.png)
	echo "$out"
	[[ $out == *"Hello from Malvina!"*"pi = 3.141593"* ]] || fail "loader: AUTORUN did not run"
	[[ $out == *"the program returned, status 00000000"*"loader: programs"*"2 timer.mvx"* ]] || fail "loader: no return to the menu"
	echo "loader: TG68K ROM -> FAT -> program -> ROM OK"
	exit 0
fi

out=$(nice -n 10 $SOC --rom $SW/divtest.rom --frames 50)
echo "$out"; [[ $out == *"DIVTEST OK"* ]] || fail divtest
[[ $out == "$($EMU --rom $SW/divtest.rom --frames 50 --quiet)" ]] && echo "divtest: output = emulator" || fail "divtest output differs from the emulator"

python3 -I -c "open('$B/iotest.img','wb').write(bytes(((i*7 + j) & 255) for i in range(64) for j in range(512)))"
cp $B/iotest.img $B/iotest_emu.img
out=$(nice -n 10 $SOC --rom $SW/iotest_soc.rom --disk $B/iotest.img --script $R/../tests/iotest.script --frames 100 --frame-div 8 --final-shot $B/iotest.png)
echo "$out"; [[ $out == *"IOTEST OK"* ]] || fail iotest
$EMU --rom $SW/iotest_soc.rom --disk $B/iotest_emu.img --script $R/../tests/iotest.script --frames 100 --final-shot $B/iotest_emu.png --quiet >/dev/null
cmp -s $B/iotest.img $B/iotest_emu.img && echo "iotest: disk image = emulator" || fail "iotest disk image differs"
python3 -I -c "
from PIL import Image, ImageChops
a, b = (Image.open(f).convert('RGB') for f in ('$B/iotest.png', '$B/iotest_emu.png'))
raise SystemExit(0 if not ImageChops.difference(a, b).getbbox() else 1)" && echo "iotest: frame = emulator" || fail "iotest frame differs"
