# Malvina SDK (Ф6). make          -> build/sdk/*.mvx of the examples
#                   make check    -> every example run in the emulator, its DEBUG output = examples/*/expect.txt
CROSS   ?= m68k-linux-gnu-
CC      := $(CROSS)gcc
LD      := $(CROSS)ld
AR      := $(CROSS)ar
ROOT    := $(abspath ..)
B       := $(ROOT)/build/sdk
EMU     := $(ROOT)/src/emu/build/malvina-emu
# plain 68000 code, no host (glibc / Linux) defaults
ARCH    := -m68000 -fno-pic -fno-pie -fno-stack-protector -fno-builtin -ffreestanding -U_FORTIFY_SOURCE -U__linux__ -Ulinux
PICO    := $(B)/picolibc
CFLAGS  := $(ARCH) -Os -Wall -Wextra -Iinclude -Ifs -Ithird_party/fatfs-R0.16 -nostdinc -isystem $(PICO)/include -isystem $(shell $(CC) -print-file-name=include)
LDFLAGS := -T ld/mvx.ld -no-pie --build-id=none --no-warn-rwx-segments -z noexecstack

.DEFAULT_GOAL := all
MVSRC   := sys video gfx input snd blk rtc stdio
MVOBJ   := $(patsubst %,$(B)/mv/%.o,$(MVSRC)) $(B)/mv/font_ui.o $(B)/mv/font_bold.o
LIBMV   := $(B)/lib/libmv.a
LIBMVFS := $(B)/lib/libmvfs.a
FSOBJ   := $(B)/fs/posix.o $(B)/fs/diskio.o $(B)/fs/fattime.o $(B)/fs/ff.o $(B)/fs/ffunicode.o
LIBGCC  := $(B)/lib/libgcc.a
EXAMPLES := $(notdir $(wildcard examples/*))

# ---------------------------------------------------------------- libgcc for the plain 68000 (Ф6.2)
# Ubuntu's m68k libgcc is 68020+: ours = 32-bit mul / div from gcc 13.3.0 lb1sf68.S (asm), long double
# (96-bit, through double) from its fpgnulib.c with EXTFLOAT, and compiler-rt 18.1.8 for the 64-bit
# integers and float / double except division (rt/divdf3.c, divsf3.c, bit by bit: compiler-rt's is
# 4-8x slower on the 68000) (exact IEEE: lb1sf68's own soft float loses the sign of zero, gives
# NaN for inf / x and for float overflow, and fpgnulib turns inf into finite numbers: tests/rttest).
# Linked as -lgcc from $(B)/lib.
GCCRT   := third_party/gcc-13.3.0
CRT     := third_party/compiler-rt-18.1.8
LB1     := mulsi3 udivsi3 divsi3 umodsi3 modsi3
CRTSRC  := udivmoddi4 divmoddi4 ashldi3 ashrdi3 lshrdi3 negdi2 cmpdi2 \
           ucmpdi2 ctzdi2 popcountsi2 popcountdi2 ffsdi2 floatdidf floatdisf floatundidf \
           floatundisf fixdfdi fixsfdi fixunsdfdi fixunssfdi fixunsdfsi fixunssfsi bswapsi2 bswapdi2 \
           adddf3 addsf3 subdf3 subsf3 muldf3 mulsf3 comparedf2 comparesf2 extendsfdf2 \
           truncdfsf2 floatsidf floatsisf floatunsidf floatunsisf fixdfsi fixsfsi negdf2 negsf2 fp_mode
RTOBJ   := $(patsubst %,$(B)/rt/lb1_%.o,$(LB1)) $(B)/rt/xfgnulib.o $(B)/rt/mv_divdf3.o $(B)/rt/mv_divsf3.o $(B)/rt/mv_divdi3.o $(B)/rt/mv_muldi3.o \
           $(patsubst %,$(B)/rt/crt_%.o,$(CRTSRC))
RTFLAGS := $(ARCH) -O2 -nostdinc -D_LIBC_LIMITS_H_ -isystem $(shell $(CC) -print-file-name=include) \
           -isystem $(shell $(CC) -print-file-name=include-fixed)

$(B)/rt $(B)/lib:
	mkdir -p $@
$(B)/rt/lb1_%.o: $(GCCRT)/lb1sf68.S | $(B)/rt
	$(CC) $(ARCH) -DL_$* -c -o $@ $<
$(B)/rt/xfgnulib.o: $(GCCRT)/fpgnulib.c | $(B)/rt
	$(CC) $(RTFLAGS) -DEXTFLOAT -c -o $@ $<
$(B)/rt/mv_%.o: rt/%.c | $(B)/rt
	$(CC) $(RTFLAGS) -Wall -Wextra -c -o $@ $<
$(B)/rt/crt_%.o: $(CRT)/%.c | $(B)/rt
	$(CC) $(RTFLAGS) -w -c -o $@ $<
$(LIBGCC): $(RTOBJ) | $(B)/lib
	rm -f $@
	$(CROSS)ar rcs $@ $^


all: $(LIBGCC) $(LIBMV) $(LIBMVFS) $(patsubst %,$(B)/%.mvx,$(EXAMPLES))

$(B):
	mkdir -p $@

$(B)/crt0.o: crt/crt0.S | $(B)
	$(CC) $(ARCH) -c -o $@ $<

# one example = examples/<name>/*.c
.SECONDEXPANSION:
$(B)/%.elf: $(B)/crt0.o $$(wildcard examples/%/*.c) ld/mvx.ld $(LIBMV) $(LIBMVFS) $(LIBGCC) | $(B)
	$(CC) $(CFLAGS) -c -o $(B)/$*.o $(wildcard examples/$*/*.c)
	$(LD) $(LDFLAGS) -o $@ $(B)/crt0.o $(B)/$*.o $(LIBS)

$(B)/%.mvx: $(B)/%.elf tools/mkmvx.py
	python3 tools/mkmvx.py $< $@ --cross $(CROSS)

$(EMU):
	$(MAKE) -C $(ROOT)/src/emu

# О9.8: make check - every test without its mutants (minutes: each step); make mutants - the tests with the
# mutants of the files changed against master (tests/mutlist.sh; MUT_ALL=1: all of them, before a release / on the
# user's word), a caught mutant's emulator stopping at its first WRONG. CHECK_J tests at a time (2-3: the rules).
CHECK_TESTS := ktest gdbtest loadtest heaptest libctable o2mutants o2proc importcheck o3fs o3cut \
	o3sd2 o3board o4gfx o4wm o4ev o4bake o4drag o4font o4deco o4desk \
	o4menu o6menu o6sys o6dock o6clock o4tab o4ui o6ui o6vol \
	o6locale o6files o6settings o6en o6long o7snd o7midi o7img o7ui o7mod \
	o7view o7play o7set o7vol o8mvp o51pak loadertest o8boot o47diag o9sc o9mc b1calc b1watch b1note b1clock b1paint b1mon b1chars b1shot b1mines b1cards b1fifteen b2load b3less n1net n1sock n1tlsc n1zifi o70mod o70share o70ftp o70ssh o70trace o72telega n2play n23play n30full n32audius n33audius n34own o6icons o24pkg o24core o24cat n15net n16cmd n16irc o37burrow o59web o59tiles o5pipe \
	o5pty o5vt o5term o5lua o5shlang o5sh o5cmdhost o5cmd o10lang o10basic o10ui o11lua o11lang o11ui o18mcode o19llm o21games o21ships o21durak o21chess o21checkers o21corners o21gomoku o21nardy o21tictac o22boot o23state o25dev o25app o26auto o27look o28power o31about o31start o31sys o31inst o39bar o41weather o42dock o46plasma o46videotex o49bbs o65news o64mesh o67tnfs o67zx o68mail o53rip o54nap apptemplatetest
CHECK_J ?= 1
check: all $(EMU)
	tools/check_examples.sh
	python3 tools/docsync.py ../docs/SDK.md && echo "docs/SDK.md: code = the files"
	python3 tools/bookcheck.py && python3 tools/bookcheck.py --selftest
	@$(MAKE) -s apicheck
	@$(MAKE) -s catcheck
	@python3 tests/mutscan.py
	@python3 tests/themescan.py --selftest && python3 tests/themescan.py
	@MUTANTS=0 $(MAKE) -s -j$(CHECK_J) -O check-tests
	@if pkg-config --exists sdl2; then $(ROOT)/src/emu/wintest.sh; else echo "wintest: no SDL2, skipped"; fi
# each test through tests/skiprun.py (skipped when its inputs did not change since its last green run; CHECK_FORCE=1
# runs all); its prerequisites first, by this make (checkdeps.mk: run-<test> needs what <test> needs)
ifndef CHECK_DEPS_GEN
$(B)/checkdeps.mk: Makefile tests/checkdeps.py $(wildcard tests/*/ tests/*/*/)   # dirs: a file added / removed changes $(wildcard)
	@mkdir -p $(B) && python3 tests/checkdeps.py $@ $(MAKE) $(CHECK_TESTS)
-include $(B)/checkdeps.mk
else
checkdeps-none: ;
endif
check-tests: $(addprefix run-,$(CHECK_TESTS))
$(addprefix run-,$(CHECK_TESTS)): run-%:
	@python3 tests/skiprun.py $(B)/stamps $* $(MAKE) -s $*
mutants: all $(EMU)
	@python3 tests/mutscan.py
	@if [ -n "$(MUT_ALL)" ]; then echo "mutants: all (MUT_ALL)"; \
	   MUTANTS=1 MALVINA_EMU_STOP_WRONG=1 $(MAKE) -s -j$(CHECK_J) -O check-tests; \
	 else r=0; tests/mutlist.sh $(B)/mutlist.txt || r=$$?; \
	   case $$r in 0) MUT_CHANGED=$(B)/mutlist.txt MUTANTS=1 MALVINA_EMU_STOP_WRONG=1 $(MAKE) -s -j$(CHECK_J) -O check-tests ;; \
	   2) MUTANTS=1 MALVINA_EMU_STOP_WRONG=1 $(MAKE) -s -j$(CHECK_J) -O check-tests ;; 3) ;; *) exit 1 ;; esac; fi
.PHONY: check-tests mutants $(addprefix run-,$(CHECK_TESTS))

# О13: the book (docs/book) -> build/book/malvina-ru.pdf, malvina-en.pdf (pandoc + Chrome); bookcheck - in make check,
# its --selftest: each kind of damage to a copy of the book is caught
book:
	tools/mkbook.sh $(BUILD)
bookcheck:
	python3 tools/bookcheck.py && python3 tools/bookcheck.py --selftest
.PHONY: book bookcheck

# О0: the OS interface (os/include, os/lib/*.def): ABI rules, mklib, gcc and vbcc compile it, same layouts
apicheck: $(PICO)/lib/libc.a
	@if [ ! -x $(VBCC) ]; then echo "apicheck: no vbcc ($(VBCC)), skipped"; exit 0; fi; \
	python3 tools/apicheck.py $(ROOT)/build/o0/os $(VBCC) $(PICO)/include tests/abitest/vbcc
.PHONY: apicheck

.PHONY: all check

# ---------------------------------------------------------------- libgcc test: host output = target output
# (crt0 needs libc + libmv for the start and the end: __libc_init_array, exit, _exit)
$(B)/rttest.mvx: tests/rttest/rttest.c $(B)/crt0.o $(LIBGCC) $(LIBMV) ld/mvx.ld
	$(CC) $(CFLAGS) -O2 -c -o $(B)/rttest.o $<
	$(LD) $(LDFLAGS) -o $(B)/rttest.elf $(B)/crt0.o $(B)/rttest.o -L$(PICO)/lib -L$(B)/lib --start-group -lmv -lc -lgcc --end-group
	python3 tools/mkmvx.py $(B)/rttest.elf $@ --cross $(CROSS)
$(B)/rttest_host: tests/rttest/rttest.c | $(B)
	gcc -DHOST -O2 -ffp-contract=off -fno-builtin -o $@ $<
rttest: $(B)/rttest.mvx $(B)/rttest_host $(EMU)
	@$(B)/rttest_host > $(B)/rttest_host.txt
	@timeout 300 $(EMU) --load $(B)/rttest.mvx --frames 100000 --quiet > $(B)/rttest_emu.txt
	@if cmp -s $(B)/rttest_host.txt $(B)/rttest_emu.txt; then echo "rttest OK (emulator = host)"; \
	 else echo "rttest FAIL"; diff $(B)/rttest_host.txt $(B)/rttest_emu.txt; exit 1; fi
.PHONY: rttest

# ---------------------------------------------------------------- picolibc (Ф6.3)
$(PICO)/lib/libc.a: picolibc/build.sh picolibc/cross-malvina.txt
	picolibc/build.sh
	touch $@   # install keeps the old time: else every make ran build.sh (О9.8: tests at once)

# ---------------------------------------------------------------- libmv, the hardware layer (Ф6.4)
$(B)/mv:
	mkdir -p $@
$(B)/mv/%.o: libmv/%.c include/mv.h include/mv/hw.h $(PICO)/lib/libc.a | $(B)/mv
	$(CC) $(CFLAGS) -O2 -c -o $@ $<
$(B)/mv/font_%.o: $(ROOT)/src/sw/fonts/font_%.c libmv/font.h | $(B)/mv
	$(CC) $(CFLAGS) -Ilibmv -c -o $@ $<
$(LIBMV): $(MVOBJ) | $(B)/lib
	rm -f $@
	$(CROSS)ar rcs $@ $^
# ---------------------------------------------------------------- libmvfs: FAT files (Ф6.5), FatFs + POSIX calls
FATFS   := third_party/fatfs-R0.16
FSFLAGS := $(CFLAGS) -O2 -Ifs -I$(FATFS) -w
$(B)/fs:
	mkdir -p $@
$(B)/fs/%.o: fs/%.c fs/ffconf.h include/mv.h $(PICO)/lib/libc.a | $(B)/fs
	$(CC) $(FSFLAGS) -c -o $@ $<
$(B)/fs/%.o: $(FATFS)/%.c fs/ffconf.h | $(B)/fs
	$(CC) $(FSFLAGS) -c -o $@ $<
$(LIBMVFS): $(FSOBJ) | $(B)/lib
	rm -f $@
	$(CROSS)ar rcs $@ $^
# a program: crt0, its objects, then libmvfs, libmv, libc, libgcc
LIBS    = -L$(PICO)/lib -L$(B)/lib --start-group -lmvfs -lmv -lc -lgcc --end-group

$(B)/libctest.mvx: tests/libctest/libctest.c $(B)/crt0.o $(LIBMV) $(LIBGCC) ld/mvx.ld
	$(CC) $(CFLAGS) -fno-builtin -c -o $(B)/libctest.o $<
	$(LD) $(LDFLAGS) -o $(B)/libctest.elf $(B)/crt0.o $(B)/libctest.o $(LIBS)
	python3 tools/mkmvx.py $(B)/libctest.elf $@ --cross $(CROSS)
libctest: $(B)/libctest.mvx $(EMU)
	@gcc -O2 -fno-builtin -o $(B)/libctest_host tests/libctest/libctest.c -lm
	@$(B)/libctest_host > $(B)/libctest_host.txt
	@timeout 300 $(EMU) --load $(B)/libctest.mvx --frames 100000 --quiet > $(B)/libctest_emu.txt
	@if cmp -s $(B)/libctest_host.txt $(B)/libctest_emu.txt; then echo "libctest OK (emulator = host)"; \
	 else echo "libctest FAIL"; diff $(B)/libctest_host.txt $(B)/libctest_emu.txt; exit 1; fi
.PHONY: libctest

# ---------------------------------------------------------------- libmv clipping (tests/cliptest)
$(B)/cliptest.mvx: tests/cliptest/cliptest.c $(B)/crt0.o $(LIBMV) $(LIBGCC) ld/mvx.ld
	$(CC) $(CFLAGS) -c -o $(B)/cliptest.o $<
	$(LD) $(LDFLAGS) -o $(B)/cliptest.elf $(B)/crt0.o $(B)/cliptest.o $(LIBS)
	python3 tools/mkmvx.py $(B)/cliptest.elf $@ --cross $(CROSS)
cliptest: $(B)/cliptest.mvx $(EMU)
	@timeout 120 $(EMU) --load $< --frames 3000 --quiet | tee $(B)/cliptest.txt; grep -q "CLIPTEST OK" $(B)/cliptest.txt
.PHONY: cliptest

# ---------------------------------------------------------------- files (tests/fstest): Malvina writes, the host reads
$(B)/fstest.mvx: tests/fstest/fstest.c $(B)/crt0.o $(LIBMV) $(LIBMVFS) $(LIBGCC) ld/mvx.ld
	$(CC) $(CFLAGS) -Ifs -I$(FATFS) -c -o $(B)/fstest.o $<
	$(LD) $(LDFLAGS) -o $(B)/fstest.elf $(B)/crt0.o $(B)/fstest.o $(LIBS)
	python3 tools/mkmvx.py $(B)/fstest.elf $@ --cross $(CROSS)
fstest: $(B)/fstest.mvx $(EMU)
	@for fat in 16 32; do tests/fstest/run_fstest.sh $$fat > $(B)/fstest$$fat.txt || { cat $(B)/fstest$$fat.txt; exit 1; }; \
	  tail -1 $(B)/fstest$$fat.txt; done
.PHONY: fstest
# О2: the pace of the board's console (tests/dbgrate); in the emulator with its FIFO model the analyzer
# must see the paced phases up to 32 B/ms whole and the faster ones lose (a check of the program itself)
$(B)/dbgrate.mvx: tests/dbgrate/dbgrate.c $(B)/crt0.o $(LIBMV) $(LIBGCC) ld/mvx.ld
	$(CC) $(CFLAGS) -c -o $(B)/dbgrate.o $<
	$(LD) $(LDFLAGS) -o $(B)/dbgrate.elf $(B)/crt0.o $(B)/dbgrate.o $(LIBS)
	python3 tools/mkmvx.py $(B)/dbgrate.elf $@ --cross $(CROSS) >/dev/null
dbgrate: $(B)/dbgrate.mvx $(EMU)
	@$(EMU) --load $< --frames 900 --quiet --debug-fifo 8 > $(B)/dbgrate.txt 2>/dev/null
	@python3 tests/dbgrate/analyze.py $(B)/dbgrate.txt
.PHONY: dbgrate

# ---------------------------------------------------------------- the boot ROM: the program loader (Ф6.6)
# src/sw/loader: loader.c + a read-only FatFs (its own ffconf.h) + libmv, in 32 KB of ROM
LDR     := ../src/sw/loader
LDROBJ  := $(B)/loader/crt0.o $(B)/loader/loader.o $(B)/loader/ff.o $(B)/loader/ffunicode.o $(B)/loader/diskio.o \
           $(B)/loader/mvp.o $(B)/loader/bootfont.o
LDRINC  := -I$(LDR) -Ios/gfx -Ios/pics       # О8: the boot screen (os/gfx/mvp.c, os/pics/bootlook.h, bootfont.c)
$(B)/loader:
	mkdir -p $@
$(B)/loader/crt0.o: ../src/sw/crt0.S | $(B)/loader
	$(CC) $(ARCH) -c -o $@ $<
$(B)/loader/loader.o: $(LDR)/loader.c $(LDR)/ffconf.h include/mv.h include/mv/hw.h os/gfx/mvp.h os/pics/bootlook.h $(PICO)/lib/libc.a | $(B)/loader
	$(CC) $(LDRINC) $(CFLAGS) -ffunction-sections -fdata-sections -c -o $@ $<
$(B)/loader/mvp.o: os/gfx/mvp.c os/gfx/mvp.h | $(B)/loader
	$(CC) $(LDRINC) $(CFLAGS) -O2 -ffunction-sections -fdata-sections -c -o $@ $<
$(B)/loader/bootfont.o: os/pics/bootfont.c libmv/font.h | $(B)/loader
	$(CC) -Ilibmv $(CFLAGS) -ffunction-sections -fdata-sections -c -o $@ $<
$(B)/loader/diskio.o: fs/diskio.c $(LDR)/ffconf.h | $(B)/loader
	$(CC) -I$(LDR) $(CFLAGS) -ffunction-sections -fdata-sections -c -o $@ $<
$(B)/loader/%.o: $(FATFS)/%.c $(LDR)/ffconf.h | $(B)/loader
	$(CC) -I$(LDR) $(CFLAGS) -ffunction-sections -fdata-sections -w -c -o $@ $<
$(B)/loader.rom: $(LDROBJ) $(LDR)/loader.ld $(LIBMV) $(LIBGCC)
	$(LD) -T $(LDR)/loader.ld -no-pie --build-id=none --no-warn-rwx-segments -z noexecstack --gc-sections \
	  -Map=$(B)/loader.map -o $(B)/loader.elf $(LDROBJ) -L$(PICO)/lib -L$(B)/lib --start-group -lmv -lc -lgcc --end-group
	$(CROSS)objcopy -O binary $(B)/loader.elf $@
	@s=$$(stat -c %s $@); echo "loader.rom: $$s bytes of 32768"; test $$s -le 32768
# from LDM_SRC into LDM_OUT.rom (О28: the mutants of tests/o28power)
loader-mut:
	$(CC) -I$(LDR) $(LDRINC) $(CFLAGS) -ffunction-sections -fdata-sections -c -o $(LDM_OUT).o $(LDM_SRC)
	$(LD) -T $(LDR)/loader.ld -no-pie --build-id=none --no-warn-rwx-segments -z noexecstack --gc-sections \
	  -o $(LDM_OUT).elf $(subst $(B)/loader/loader.o,$(LDM_OUT).o,$(LDROBJ)) -L$(PICO)/lib -L$(B)/lib --start-group -lmv -lc -lgcc --end-group
	$(CROSS)objcopy -O binary $(LDM_OUT).elf $(LDM_OUT).rom
.PHONY: loader-mut
# the same for the RTL SoC simulation (~150k clocks/s): 20 ms to press Esc instead of a second
$(B)/loader/loader_soc.o: $(LDR)/loader.c $(LDR)/ffconf.h include/mv.h include/mv/hw.h os/gfx/mvp.h os/pics/bootlook.h $(PICO)/lib/libc.a | $(B)/loader
	$(CC) $(LDRINC) $(CFLAGS) -DAUTORUN_US=20000 -ffunction-sections -fdata-sections -c -o $@ $<
$(B)/loader_soc.rom: $(subst loader.o,loader_soc.o,$(LDROBJ)) $(LDR)/loader.ld $(LIBMV) $(LIBGCC)
	$(LD) -T $(LDR)/loader.ld -no-pie --build-id=none --no-warn-rwx-segments -z noexecstack --gc-sections \
	  -o $(B)/loader_soc.elf $(subst loader.o,loader_soc.o,$(LDROBJ)) -L$(PICO)/lib -L$(B)/lib --start-group -lmv -lc -lgcc --end-group
	$(CROSS)objcopy -O binary $(B)/loader_soc.elf $@
loader: $(B)/loader.rom $(B)/loader_soc.rom
# О31: the starter, /AUTORUN.MVX of the image: the image's system or the newer one on SD2 (os/start, os/include/os/sysslot.h)
STO := $(B)/start
STH := os/start/ffconf.h os/start/startfont.h os/include/os/sysslot.h os/include/os/sd2svc.h os/pics/bootlook.h include/mv.h include/mv/hw.h
STC  = $(CC) -Ios/start -Ios/include -Ios/pics -Ilibmv $(CFLAGS) -Werror -ffunction-sections -fdata-sections
STF := $(STO)/startfont.o $(STO)/diskio.o $(STO)/ff.o $(STO)/ffunicode.o
$(STO)/%.o: os/start/%.c $(STH) $(PICO)/lib/libc.a
	@mkdir -p $(STO)
	$(STC) -c -o $@ $<
$(STO)/ff.o $(STO)/ffunicode.o: $(STO)/%.o: $(FATFS)/%.c os/start/ffconf.h
	@mkdir -p $(STO)
	$(CC) -Ios/start $(CFLAGS) -ffunction-sections -fdata-sections -w -c -o $@ $<
STL  = $(LD) $(subst ld/mvx.ld,ld/start.ld,$(LDFLAGS)) --gc-sections -u __mvx_bootpic
$(STO)/start.mvx: $(STO)/start.o $(STF) $(B)/crt0.o $(LIBMV) $(LIBGCC) ld/start.ld tools/mkmvx.py
	$(STL) -o $(STO)/start.elf $(B)/crt0.o $(STO)/start.o $(STF) -L$(PICO)/lib -L$(B)/lib --start-group -lmv -lc -lgcc --end-group
	python3 tools/mkmvx.py $(STO)/start.elf $@ --cross $(CROSS)
# from STM_SRC into STM_OUT.mvx (the mutants of tests/o31start)
start-mut:
	$(STC) -c -o $(STM_OUT).o $(STM_SRC)
	$(STL) -o $(STM_OUT).elf $(B)/crt0.o $(STM_OUT).o $(STF) -L$(PICO)/lib -L$(B)/lib --start-group -lmv -lc -lgcc --end-group
	python3 tools/mkmvx.py $(STM_OUT).elf $(STM_OUT).mvx --cross $(CROSS)
.PHONY: start-mut
$(STO)/probe.mvx: tests/o31start/probe.c $(B)/crt0.o $(LIBMV) $(LIBGCC) ld/mvx.ld include/mv/hw.h tools/mkmvx.py
	@mkdir -p $(STO)
	$(CC) $(CFLAGS) -c -o $(STO)/probe.o $<
	$(LD) $(LDFLAGS) -u __mvx_bootpic -o $(STO)/probe.elf $(B)/crt0.o $(STO)/probe.o -L$(PICO)/lib -L$(B)/lib --start-group -lmv -lc -lgcc --end-group
	python3 tools/mkmvx.py $(STO)/probe.elf $@ --cross $(CROSS)
o31start: $(STO)/start.mvx $(STO)/probe.mvx $(B)/loader.rom os/pics/Boot.mvp $(EMU) $(wildcard tests/o31start/*)
	@tests/o31start/run.sh $(STO) $(EMU) $(B)/loader.rom
.PHONY: o31start
$(B)/exit7.mvx: ../tests/loader/exit7.c $(B)/crt0.o $(LIBMV) $(LIBMVFS) $(LIBGCC) ld/mvx.ld
	$(CC) $(CFLAGS) -c -o $(B)/exit7.o $<
	$(LD) $(LDFLAGS) -o $(B)/exit7.elf $(B)/crt0.o $(B)/exit7.o $(LIBS)
	python3 tools/mkmvx.py $(B)/exit7.elf $@ --cross $(CROSS) >/dev/null
# О0: exceptions and user mode (emulator here; run_soc.sh exc compares TG68K)
$(B)/exctest.mvx: tests/exctest/exctest.c tests/exctest/exc.S $(B)/crt0.o $(LIBMV) $(LIBGCC) ld/mvx.ld
	$(CC) $(CFLAGS) -c -o $(B)/exctest.o tests/exctest/exctest.c
	$(CC) $(ARCH) -c -o $(B)/exc.o tests/exctest/exc.S
	$(LD) $(LDFLAGS) -o $(B)/exctest.elf $(B)/crt0.o $(B)/exctest.o $(B)/exc.o $(LIBS)
	python3 tools/mkmvx.py $(B)/exctest.elf $@ --cross $(CROSS) >/dev/null
exctest: $(B)/exctest.mvx $(EMU)
	@$(EMU) --load $< --frames 100 --quiet
.PHONY: exctest
# О0: gcc <-> vbcc calls (vbcc: build/vbcc-dl, see docs/OS-PLAN.md 3.3); skipped without vbcc
VBCC ?= $(ROOT)/build/vbcc-dl/src/vbcc/bin/vbccm68k
abitest: $(B)/crt0.o $(LIBMV) $(LIBGCC) ld/mvx.ld $(EMU) tests/abitest/abitest.c tests/abitest/abi_v.c tests/abitest/abi_regs.S
	@if [ ! -x $(VBCC) ]; then echo "abitest: no vbcc ($(VBCC)), skipped"; exit 0; fi; \
	set -e; \
	$(VBCC) -quiet -cpu=68000 -gas -elf -O=1 tests/abitest/abi_v.c -o=$(B)/abi_v.s; \
	$(VBCC) -quiet -cpu=68000 -gas -elf -O=1 -Itests/abitest/vbcc -I$(PICO)/include tests/abitest/hdr.c -o=$(B)/abi_hdr.s; \
	echo "vbcc + picolibc headers: compiled"; \
	$(CC) $(ARCH) -c -o $(B)/abi_v.o $(B)/abi_v.s; \
	$(CC) $(ARCH) -c -o $(B)/abi_regs.o tests/abitest/abi_regs.S; \
	$(CC) $(CFLAGS) -c -o $(B)/abitest.o tests/abitest/abitest.c; \
	$(LD) $(LDFLAGS) -o $(B)/abitest.elf $(B)/crt0.o $(B)/abitest.o $(B)/abi_v.o $(B)/abi_regs.o $(LIBS); \
	python3 tools/mkmvx.py $(B)/abitest.elf $(B)/abitest.mvx --cross $(CROSS) >/dev/null; \
	$(EMU) --load $(B)/abitest.mvx --frames 100 --quiet
.PHONY: abitest
# О0: one libc for all tasks (picolibc with TLS, its own build in build/o0)
TLSPICO := $(ROOT)/build/o0/picolibc-tls
tlstest: $(B)/crt0.o $(LIBMV) $(LIBGCC) $(EMU) tests/tlstest/tlstest.c tests/tlstest/exc_print.c tests/tlstest/tls.ld
	@[ -f $(TLSPICO)/lib/libc.a ] || tests/tlstest/build_picolibc_tls.sh
	@$(CC) -m68000 -O2 -nostdinc -isystem /usr/lib/gcc-cross/m68k-linux-gnu/13/include -I$(TLSPICO)/include -Iinclude \
		-ffreestanding -fno-pic -fno-stack-protector -c -o $(B)/tlstest.o tests/tlstest/tlstest.c
	@$(CC) $(CFLAGS) -c -o $(B)/tls_exc.o tests/tlstest/exc_print.c
	@$(LD) -T tests/tlstest/tls.ld -no-pie --build-id=none --no-warn-rwx-segments -z noexecstack -o $(B)/tlstest.elf \
		$(B)/crt0.o $(B)/tls_exc.o $(B)/tlstest.o -L$(B)/lib -L$(TLSPICO)/lib --start-group -lmv -lc -lgcc --end-group
	@python3 tools/mkmvx.py $(B)/tlstest.elf $(B)/tlstest.mvx --cross $(CROSS) >/dev/null
	@$(EMU) --load $(B)/tlstest.mvx --frames 60 --quiet
.PHONY: tlstest
# О0: two user-mode tasks switched by the timer (run_soc.sh sw: the same on TG68K)
$(B)/swtest.mvx: tests/swtest/swtest.c tests/swtest/sw.S $(B)/crt0.o $(LIBMV) $(LIBGCC) ld/mvx.ld
	$(CC) $(CFLAGS) -c -o $(B)/swtest.o tests/swtest/swtest.c
	$(CC) $(ARCH) -c -o $(B)/sw.o tests/swtest/sw.S
	$(LD) $(LDFLAGS) -o $(B)/swtest.elf $(B)/crt0.o $(B)/swtest.o $(B)/sw.o $(LIBS)
	python3 tools/mkmvx.py $(B)/swtest.elf $@ --cross $(CROSS) >/dev/null
# О5.8 trapirq: TRAP #0 from user mode against TIMER at every phase (the board's panics); run_soc.sh trapirq
TRAPIRQ_N ?= 3000
$(B)/trapirq.mvx: tests/trapirq/trapirq.c tests/trapirq/ts.S $(B)/crt0.o $(LIBMV) $(LIBGCC) ld/mvx.ld
	$(CC) $(CFLAGS) -DN=$(TRAPIRQ_N) -c -o $(B)/trapirq.o tests/trapirq/trapirq.c
	$(CC) $(ARCH) -c -o $(B)/ts.o tests/trapirq/ts.S
	$(LD) $(LDFLAGS) -o $(B)/trapirq.elf $(B)/crt0.o $(B)/trapirq.o $(B)/ts.o $(LIBS)
	python3 tools/mkmvx.py $(B)/trapirq.elf $@ --cross $(CROSS) >/dev/null
swtest: $(B)/swtest.mvx $(EMU)
	@$(EMU) --load $< --frames 100 --quiet
.PHONY: swtest
# О0: OS libraries through load-time binding: def -> header / table / import symbols (mklib.py),
# a program of gcc + vbcc halves, bind.py does what the MVX2 loader will do
LT := $(ROOT)/build/o0/linktest
linktest: $(B)/crt0.o $(LIBMV) $(LIBGCC) $(EMU) tools/mklib.py tools/bind.py $(wildcard tests/linktest/*)
	@[ -x $(VBCC) ] || { echo "linktest: no vbcc ($(VBCC))"; exit 1; }
	@python3 tools/mklib.py tests/linktest/demo.def $(LT) >/dev/null
	@$(CC) $(CFLAGS) -I$(LT) -c -o $(LT)/prog.o tests/linktest/prog.c
	@$(VBCC) -quiet -cpu=68000 -gas -elf -O=1 -I$(LT) tests/linktest/prog_v.c -o=$(LT)/prog_v.s
	@$(CC) $(ARCH) -c -o $(LT)/prog_v.o $(LT)/prog_v.s
	@$(LD) -T tests/linktest/prog0.ld -no-pie --build-id=none --no-warn-rwx-segments -z noexecstack --emit-relocs \
		-o $(LT)/prog.elf $(B)/crt0.o $(LT)/prog.o $(LT)/prog_v.o $(LT)/demo_imports.ld $(LIBS)
	@$(CC) $(CFLAGS) -I$(LT) -c -o $(LT)/demo_lib.o tests/linktest/demo_lib.c
	@$(CC) $(ARCH) -c -o $(LT)/demo_table.o $(LT)/demo_table.S
	@$(LD) -T tests/linktest/lib.ld --defsym LIBBASE=0 --emit-relocs \
		--build-id=none --no-warn-rwx-segments -z noexecstack -o $(LT)/demo_lib.elf $(LT)/demo_table.o $(LT)/demo_lib.o $(LIBGCC)
	@for base in 0x10000 0x23400; do \
		python3 tools/bind.py $(LT)/prog.elf $(LT)/demo_lib.elf $(LT)/demo.imp $(LT)/linktest.mvx --base $$base --cross $(CROSS) && \
		$(EMU) --load $(LT)/linktest.mvx --frames 60 --quiet > $(LT)/out.txt; \
		grep -E "WRONG$$" $(LT)/out.txt; \
		[ "$$(grep -c . $(LT)/out.txt)" = 14 ] && [ "$$(grep -cx 'LINKTEST END 0 WRONG' $(LT)/out.txt)" = 1 ] || \
			{ echo "linktest: FAILED at base $$base"; cat $(LT)/out.txt; exit 1; }; \
	done
	@tests/linktest/bindcheck.sh $(LT) $(CROSS)
	@tests/linktest/lockcheck.sh
.PHONY: linktest
# О0: a vbcc half using picolibc (printf, varargs on the draft stdarg.h) and the vbcc runtime helpers
vlibctest: $(B)/crt0.o $(LIBMV) $(LIBGCC) $(EMU) tests/abitest/vlibc.c tests/abitest/vlibc_main.c os/libc/vbcc_rt.S
	@[ -x $(VBCC) ] || { echo "vlibctest: no vbcc ($(VBCC))"; exit 1; }
	@$(VBCC) -quiet -cpu=68000 -gas -elf -O=1 -Itests/abitest/vbcc -I$(PICO)/include tests/abitest/vlibc.c -o=$(B)/vlibc.s
	@$(CC) $(ARCH) -Wa,--register-prefix-optional -c -o $(B)/vlibc.o $(B)/vlibc.s
	@$(CC) $(ARCH) -c -o $(B)/vbcc_rt.o os/libc/vbcc_rt.S
	@$(CC) $(CFLAGS) -c -o $(B)/vlibc_main.o tests/abitest/vlibc_main.c
	@$(LD) $(LDFLAGS) -o $(B)/vlibctest.elf $(B)/crt0.o $(B)/vlibc_main.o $(B)/vlibc.o $(B)/vbcc_rt.o $(LIBS)
	@python3 tools/mkmvx.py $(B)/vlibctest.elf $(B)/vlibctest.mvx --cross $(CROSS) >/dev/null
	@$(EMU) --load $(B)/vlibctest.mvx --frames 60 --quiet
.PHONY: vlibctest
$(B)/bootpic.mvx: ../tests/loader/bootpic.c $(B)/crt0.o $(LIBMV) $(LIBMVFS) $(LIBGCC) ld/mvx.ld tools/mkmvx.py
	$(CC) $(CFLAGS) -c -o $(B)/bootpic.o $<
	$(LD) $(LDFLAGS) -o $(B)/bootpic.elf $(B)/crt0.o $(B)/bootpic.o $(LIBS)
	python3 tools/mkmvx.py $(B)/bootpic.elf $@ --cross $(CROSS) >/dev/null
loadertest: $(B)/loader.rom $(B)/exit7.mvx $(B)/bootpic.mvx os/pics/Boot.mvp all $(EMU)
	@../tests/loader/run_loader.sh
.PHONY: loader loadertest

# ---------------------------------------------------------------- the project template (Ф6.7), built outside the SDK tree
templatetest: $(LIBMV) $(LIBMVFS) $(LIBGCC) $(B)/crt0.o $(EMU)
	@rm -rf $(B)/tpl && mkdir -p $(B)/tpl && cp template/* $(B)/tpl/
	@printf '30 key down 4\n31 key up 4\n' > $(B)/tpl/key.script
	@$(MAKE) -s -C $(B)/tpl SDK=$(CURDIR) >/dev/null
	@out=$$($(EMU) --load $(B)/tpl/build/myprog.mvx --frames 100 --quiet --script $(B)/tpl/key.script --final-shot $(B)/tpl/frame.png); \
	 if [ "$$out" = "$$(printf 'myprog: waiting for a key\nmyprog: key '"'"'a'"'"', bye')" ]; then echo "template OK"; \
	 else echo "template FAIL:"; echo "$$out"; exit 1; fi
	@$(MAKE) -s -C $(B)/tpl SDK=$(CURDIR) disk >/dev/null && MTOOLS_SKIP_CHECK=1 mdir -b -i $(B)/tpl/build/disk.img :: | grep -q AUTORUN.MVX && echo "template disk OK"
.PHONY: templatetest

# ---------------------------------------------------------------- О1: the kernel of Malvina OS
# os/kernel (supervisor) + os/exec (the exec library, user mode; its header from os/lib/exec.def),
# linked with a test as the first task (k_init_task) into one .mvx: the MVX2 loader comes in О2.
KB      := $(B)/os
KSRC    := os/kernel/entry.S os/kernel/diag.c os/kernel/kfont.c os/kernel/task.c os/kernel/mem.c os/kernel/obj.c os/kernel/kdebug.c os/kernel/boot.c os/kernel/drv.c os/kernel/string.S os/exec/stubs.S os/exec/exec.c \
           os/exec/libs.c os/exec/proc.c os/exec/pack.c os/exec/mvx2load.c os/dos/fs.c os/dos/dos.c
KHDR    := os/kernel/kernel.h os/kernel/kfont.h os/kernel/kcalls.h $(wildcard os/include/os/*.h) include/mv/hw.h
KCFLAGS := $(CFLAGS) -O2 -g -Werror -Wno-missing-field-initializers --param=min-pagesize=0 -Ios/include -Ios/kernel -I$(KB)   # min-pagesize: struct k_pub at 0x400 is not a null pointer
$(KB)/exec.h: os/lib/exec.def tools/mklib.py
	@mkdir -p $(KB)
	@python3 tools/mklib.py $< $(KB) >/dev/null
# dos: published (os/lib/dos.lock, О3); every slot has its function (the later ones: MV_ENOSYS, os/dos/dos.c)
$(KB)/dos.h: os/lib/dos.def os/lib/dos.lock tools/mklib.py
	@mkdir -p $(KB)
	@python3 tools/mklib.py $< $(KB) >/dev/null
$(KB)/%.o: os/kernel/%.c $(KHDR) $(KB)/exec.h
	$(CC) $(KCFLAGS) -c -o $@ $<
$(KB)/%.o: os/kernel/%.S os/kernel/kcalls.h $(KB)/exec.h
	$(CC) $(ARCH) -c -o $@ $<
$(KB)/exec_c.o: os/exec/exec.c $(KHDR) $(KB)/exec.h
	$(CC) $(KCFLAGS) -c -o $@ $<
$(KB)/exec_s.o: os/exec/stubs.S os/kernel/kcalls.h $(KB)/exec.h
	$(CC) $(ARCH) -c -o $@ $<
$(KB)/mvx2info.o: $(KB)/locale.h
$(KB)/%.o: os/exec/%.c os/exec/libs.h os/exec/mvx2load.h os/exec/pack.h os/exec/sock.h $(KHDR) $(KB)/exec.h $(KB)/dos.h
	$(CC) $(KCFLAGS) -Ios/exec -c -o $@ $<
$(KB)/dos_table.o: $(KB)/dos.h
	$(CC) $(ARCH) -c -o $@ $(KB)/dos_table.S
# gfx (О4.1; published О6.5: os/lib/gfx.lock): a built-in library, every slot written (26 mv_image_save: MV_ENOSYS)
$(KB)/gfx.h: os/lib/gfx.def os/lib/gfx.lock tools/mklib.py
	@mkdir -p $(KB)
	@python3 tools/mklib.py $< $(KB) >/dev/null
$(KB)/gfx_table.o: $(KB)/gfx.h
	$(CC) $(ARCH) -c -o $@ $(KB)/gfx_table.S
$(KB)/gfx.o: os/gfx/gfx.c $(KHDR) $(KB)/exec.h $(KB)/gfx.h
	$(CC) $(KCFLAGS) -c -o $@ $<
# О7.3 images (OS-API 65): image.c (BMP, PNG, JPEG), our inflate, TJpgDec R0.03
TJPGD   := third_party/tjpgd-R0.03
$(KB)/image.o: os/gfx/image.c os/gfx/inflate.h $(TJPGD)/tjpgd.h $(TJPGD)/tjpgdcnf.h $(KHDR) $(KB)/exec.h $(KB)/gfx.h $(KB)/dos.h
	$(CC) $(KCFLAGS) -I$(TJPGD) -c -o $@ $<
$(KB)/inflate.o: os/gfx/inflate.c os/gfx/inflate.h $(KHDR)
	$(CC) $(KCFLAGS) -c -o $@ $<
# Б1.4 mv_image_save: PNG by our deflate (fixed codes; tests/o7img: on the PC against zlib too)
$(KB)/imgsave.o: os/gfx/imgsave.c os/gfx/deflate.h $(KHDR) $(KB)/exec.h $(KB)/gfx.h $(KB)/dos.h
	$(CC) $(KCFLAGS) -c -o $@ $<
$(KB)/deflate.o: os/gfx/deflate.c os/gfx/deflate.h
	$(CC) $(KCFLAGS) -c -o $@ $<
$(KB)/mvp.o: os/gfx/mvp.c os/gfx/mvp.h           # О8: the wallpaper (wm); -O2: the 68000 unpacks 960 KB
	$(CC) $(KCFLAGS) -O2 -c -o $@ $<
$(KB)/tjpgd.o: $(TJPGD)/tjpgd.c $(TJPGD)/tjpgd.h $(TJPGD)/tjpgdcnf.h
	$(CC) $(KCFLAGS) -Wno-error -c -o $@ $<
# wm (О4.2): the window server task and a built-in library (windows, events, cursor, the desktop, menus, Alt+Tab, the clipboard)
$(KB)/wm.h: os/lib/wm.def os/lib/wm.lock tools/mklib.py   # published О6.5 (19 mv_screen_mode: MV_ENOSYS)
	@mkdir -p $(KB)
	@python3 tools/mklib.py $< $(KB) >/dev/null
$(KB)/wm_table.o: $(KB)/wm.h
	$(CC) $(ARCH) -c -o $@ $(KB)/wm_table.S
$(KB)/wm.o: os/wm/wm.c $(wildcard os/wm/*.h) apps/weather/wxcore.h os/ui/look.h os/ui/dark.h $(KHDR) $(KB)/exec.h $(KB)/gfx.h $(KB)/wm.h $(KB)/locale.h $(KB)/snd.h os/include/l10n.h os/include/theme.h
	$(CC) $(KCFLAGS) -Ios/wm -c -o $@ $<
# ui (О4.7, OS-API 51): a built-in library, run in the caller's process (os/ui; look.h from docs/sketches/o4_ui.py --c)
$(KB)/ui.h: os/lib/ui.def os/lib/ui.lock tools/mklib.py   # published О6.5
	@mkdir -p $(KB)
	@python3 tools/mklib.py $< $(KB) >/dev/null
$(KB)/ui_table.o: $(KB)/ui.h
	$(CC) $(ARCH) -c -o $@ $(KB)/ui_table.S
$(KB)/ui.o: os/ui/ui.c os/ui/look.h os/ui/dark.h apps/files/ficons.h os/include/l10n.h os/include/theme.h $(KHDR) $(KB)/exec.h $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/dos.h $(KB)/locale.h
	$(CC) $(KCFLAGS) -c -o $@ $<
# locale (О5.7, OS-API 59; published О6.5: os/lib/locale.lock): every slot has its function (10, 11: MV_ENOSYS)
$(KB)/locale.h: os/lib/locale.def os/lib/locale.lock tools/mklib.py
	@mkdir -p $(KB)
	@python3 tools/mklib.py $< $(KB) >/dev/null
# snd (О7.1, OS-API 62; published О7.5: os/lib/snd.lock): a built-in library and the mixer task (os/snd)
$(KB)/snd.h: os/lib/snd.def os/lib/snd.lock tools/mklib.py
	@mkdir -p $(KB)
	@python3 tools/mklib.py $< $(KB) >/dev/null
$(KB)/snd_table.o: $(KB)/snd.h
	$(CC) $(ARCH) -c -o $@ $(KB)/snd_table.S
$(KB)/snd.o: os/snd/snd.c $(KHDR) $(KB)/exec.h $(KB)/snd.h $(KB)/dos.h
	$(CC) $(KCFLAGS) -c -o $@ $<
# net (Н1.2; published: os/lib/net.lock): a built-in library and the net task (os/net: the AT engine of the ESP8266, the
# ZiFi32, sockets as streams)
$(KB)/net.h: os/lib/net.def os/lib/net.lock tools/mklib.py
	@mkdir -p $(KB)
	@python3 tools/mklib.py $< $(KB) >/dev/null
$(KB)/net_table.o: $(KB)/net.h
	$(CC) $(ARCH) -c -o $@ $(KB)/net_table.S
$(KB)/net.o: os/net/net.c os/exec/sock.h $(KHDR) $(KB)/exec.h $(KB)/dos.h $(KB)/net.h
	$(CC) $(KCFLAGS) -c -o $@ $<
$(KB)/locale_table.o: $(KB)/locale.h
	$(CC) $(ARCH) -c -o $@ $(KB)/locale_table.S
$(KB)/locale.o: os/locale/locale.c $(KHDR) $(KB)/locale.h $(KB)/exec.h $(KB)/dos.h
	$(CC) $(KCFLAGS) -c -o $@ $<
# dos's fs task (О3): FatFs with the OS's own ffconf.h (os/dos), in the kernel image
DOSHDR  := os/dos/fs.h os/dos/pkg.h os/dos/sysup.h os/dos/ffconf.h $(FATFS)/ff.h $(FATFS)/diskio.h
# (-Ios/dos first: CFLAGS has -Ifs, the SDK's own ffconf.h - one volume, 8 locks, no exFAT)
$(KB)/%.o: os/dos/%.c $(DOSHDR) os/exec/libs.h $(KHDR) $(KB)/exec.h $(KB)/dos.h
	$(CC) -Ios/dos $(KCFLAGS) -Ios/exec -I$(FATFS) -c -o $@ $<
$(KB)/ff.o: $(FATFS)/ff.c $(DOSHDR)
	$(CC) -Ios/dos $(KCFLAGS) -I$(FATFS) -w -c -o $@ $<
$(KB)/ffunicode.o: $(FATFS)/ffunicode.c $(DOSHDR)
	$(CC) -Ios/dos $(KCFLAGS) -I$(FATFS) -w -c -o $@ $<
KOBJ    := $(KB)/entry.o $(KB)/diag.o $(KB)/kfont.o $(KB)/task.o $(KB)/mem.o $(KB)/obj.o $(KB)/boot.o $(KB)/kdebug.o $(KB)/exec_c.o $(KB)/exec_s.o \
           $(KB)/exec_table.o $(KB)/libs.o $(KB)/proc.o $(KB)/fd.o $(KB)/stream.o $(KB)/pack.o $(KB)/mvx2load.o $(KB)/mvx2info.o $(KB)/dos_table.o \
           $(KB)/drv.o $(KB)/fs.o $(KB)/dos.o $(KB)/pkg.o $(KB)/sysup.o $(KB)/ff.o $(KB)/ffunicode.o $(KB)/string.o $(KB)/gfx_table.o $(KB)/gfx.o $(KB)/image.o $(KB)/inflate.o $(KB)/imgsave.o $(KB)/deflate.o $(KB)/mvp.o $(KB)/tjpgd.o $(KB)/wm_table.o $(KB)/wm.o \
           $(KB)/ui_table.o $(KB)/ui.o $(KB)/locale_table.o $(KB)/locale.o $(KB)/snd_table.o $(KB)/snd.o $(KB)/net_table.o $(KB)/net.o
$(KB)/exec_table.o: $(KB)/exec.h
	$(CC) $(ARCH) -c -o $@ $(KB)/exec_table.S
# the vbcc half of ktest: exec from vbcc code (+ the helper shim of tests/abitest)
$(KB)/kv.o: tests/ktest/kv.c $(KB)/exec.h $(KHDR)
	@[ -x $(VBCC) ] || { echo "ktest: no vbcc ($(VBCC))"; exit 1; }
	$(VBCC) -quiet -c99 -cpu=68000 -gas -elf -O=1 -Itests/abitest/vbcc -I$(PICO)/include -Ios/include -I$(KB) $< -o=$(KB)/kv.s
	$(CC) $(ARCH) -Wa,--register-prefix-optional -c -o $@ $(KB)/kv.s
$(KB)/vbcc_rt.o: os/libc/vbcc_rt.S
	$(CC) $(ARCH) -c -o $@ $<
$(KB)/ktest.mvx: tests/ktest/ktest.c $(KOBJ) $(KB)/kv.o $(KB)/vbcc_rt.o $(KHDR) $(LIBGCC) ld/mvx.ld
	$(CC) $(KCFLAGS) -c -o $(KB)/ktest.o $<
	$(LD) $(LDFLAGS) -o $(KB)/ktest.elf $(KOBJ) $(KB)/ktest.o $(KB)/kv.o $(KB)/vbcc_rt.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(KB)/ktest.elf $@ --cross $(CROSS) >/dev/null
$(KB)/kshort.mvx: tests/ktest/kshort.c $(KOBJ) $(KHDR) $(LIBGCC) ld/mvx.ld
	$(CC) $(KCFLAGS) -c -o $(KB)/kshort.o $<
	$(LD) $(LDFLAGS) -o $(KB)/kshort.elf $(KOBJ) $(KB)/kshort.o -L$(B)/lib --start-group -lgcc --end-group
	python3 tools/mkmvx.py $(KB)/kshort.elf $@ --cross $(CROSS) >/dev/null
ktest: $(KB)/ktest.mvx $(EMU)
	@tests/ktest/run.sh $(KB) $(EMU) $(CROSS) "$(KCFLAGS)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(KB)/ktest.o $(KB)/kv.o $(KB)/vbcc_rt.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: ktest
# О1.2: a live gdb-multiarch session against the emulator's gdb stub, on the kernel test
gdbtest: $(KB)/ktest.mvx $(EMU)
	@tests/gdbtest/run.sh $(EMU) $(KB)/ktest.elf $(KB)/ktest.mvx $(KB)
.PHONY: gdbtest
# О2: the MVX2 converter + loader on the PC (golden = bind.py, damaged files under ASan)
loadtest: linktest tools/mkmvx2.py tools/mvxelf.py os/exec/mvx2load.c os/exec/mvx2load.h tests/o2/loadhost.c tests/o2/loadtest.sh
	@tests/o2/loadtest.sh $(LT) $(ROOT)/build/o2/loadtest $(CROSS) $(LIBGCC)
.PHONY: loadtest
# О2: the heap of a process (os/libc/malloc.c) on the host, ASan, with mutations
heaptest: os/libc/malloc.c os/libc/heap.h tests/heaptest/heaptest.c tests/heaptest/host/exec.h tests/heaptest/run.sh
	@tests/heaptest/run.sh $(ROOT)/build/heaptest
.PHONY: heaptest
# О2.1 slice: the libc module (TLS picolibc as MVX2) + programs of gcc and vbcc loaded by mvx2load.c
# inside the kernel image; four tasks at once must keep their own libc state
O2 := $(ROOT)/build/o2
# tests/o2/mutants.sh builds mutated copies (O2SRC=..., LIBCSRC=...)
O2SRC ?= tests/o2
# the c library of the OS: picolibc built for it (sdk/picolibc/build_os.sh: TLS, __MALVINA_OS patches)
# + os/libc (TLS pointer, the process's stdio / exit / heap, POSIX calls on dos); tools/libcguard.py:
# no writable data shared by processes by mistake
LIBCSRC ?= os/libc
LIBCGUARD ?= python3 tools/libcguard.py   # tests/o2proc/libc_mutants.sh: off, to see the run catch them too
OSPICO := $(B)/picolibc-os
# О31: a program's version in its file is the catalogue's ("show" of packages/<id>/package.txt): the window "About" shows it
PKGVER = $(shell sed -n "s/^show //p" packages/$(1)/package.txt)
OSCFLAGS := $(ARCH) -Os -Wall -Wextra -nostdinc -isystem $(OSPICO)/include -isystem $(shell $(CC) -print-file-name=include) -D__MALVINA_OS
O2LD := $(LD) -T ld/os_mvx2.ld --emit-relocs --build-id=none --no-warn-rwx-segments -z noexecstack
$(OSPICO)/lib/libc.a: picolibc/build_os.sh picolibc/cross-malvina.txt $(wildcard picolibc/patches/*.patch)
	picolibc/build_os.sh
# os/libc: its own objects (the glue, the heap, the clock calls) and the static part of programs
# (libcstatic.a: static.c + picolibc's getopt / getsubopt, linked next to crt0)
LIBCOWN := tp tls proc posix malloc time
LIBCOBJ := $(foreach f,$(LIBCOWN),$(O2)/libc_$(f).o) $(O2)/libc_vbcc_rt.o
$(O2)/libc_tp.o: $(LIBCSRC)/tp.S
	@mkdir -p $(O2)
	$(CC) $(ARCH) -Ios/include -c -o $@ $<
# vbcc's helpers (_divs, _ieeeaddd ...) on libgcc: slots of c, as libgcc's own (programs link neither)
$(O2)/libc_vbcc_rt.o: $(LIBCSRC)/vbcc_rt.S
	@mkdir -p $(O2)
	$(CC) $(ARCH) -c -o $@ $<
$(O2)/libc_%.o: $(LIBCSRC)/%.c $(OSPICO)/lib/libc.a $(KB)/exec.h $(KB)/dos.h
	@mkdir -p $(O2)
	$(CC) $(OSCFLAGS) -Werror -D_LIBC --param=min-pagesize=0 -I$(B)/picolibc-os-src/libc/stdio -Ios/include -I$(KB) -c -o $@ $<
$(O2)/libc_proc.o $(O2)/libc_malloc.o: $(LIBCSRC)/heap.h
# Н1.2: + sock.c (BSD sockets on the net library: a program that calls them links $(KB)/net_imports.ld)
$(O2)/libc_sock.o: $(KB)/net.h os/include/sys/socket.h os/include/netdb.h os/include/netinet/in.h os/include/arpa/inet.h
$(O2)/libcstatic.a: $(O2)/libc_static.o $(O2)/libc_sock.o $(OSPICO)/lib/libc.a
	rm -f $@ && cd $(O2) && $(AR) x $(OSPICO)/lib/libc.a libc_stdlib_getopt.c.o libc_stdlib_getsubopt.c.o
	$(AR) rcs $@ $(O2)/libc_static.o $(O2)/libc_sock.o $(O2)/libc_stdlib_getopt.c.o $(O2)/libc_stdlib_getsubopt.c.o
# the same for programs of vbcc: static.c by vbcc (a struct of 16 bytes comes back another way than
# at gcc: lldiv, imaxdiv), getopt as it is
$(O2)/libcstaticv.a: $(LIBCSRC)/static.c $(LIBCSRC)/sock.c $(O2)/libcstatic.a
	$(VBCC) -quiet -c99 -cpu=68000 -gas -elf -O=1 -D__MALVINA_OS -Itests/abitest/vbcc -I$(OSPICO)/include $< -o=$(O2)/libc_staticv.s
	$(CC) $(ARCH) -Wa,--register-prefix-optional -c -o $(O2)/libc_staticv.o $(O2)/libc_staticv.s
	$(VBCC) -quiet -c99 -cpu=68000 -gas -elf -O=1 -D__MALVINA_OS -Itests/abitest/vbcc -Ios/include -I$(KB) -I$(OSPICO)/include $(LIBCSRC)/sock.c -o=$(O2)/libc_sockv.s
	$(CC) $(ARCH) -Wa,--register-prefix-optional -c -o $(O2)/libc_sockv.o $(O2)/libc_sockv.s
	rm -f $@ && $(AR) rcs $@ $(O2)/libc_staticv.o $(O2)/libc_sockv.o $(O2)/libc_stdlib_getopt.c.o $(O2)/libc_stdlib_getsubopt.c.o
# the table of c, made from picolibc (tools/libcsort.py: every function of the headers is a slot, in
# the static part or out with a reason; the ABI rules on the real types); report: c.def.txt
LIBCSORTARGS = --lock os/lib/c.lock --libc $(OSPICO)/lib/libc.a --libgcc $(LIBGCC) --own $(LIBCOBJ) \
	--helpers $(LIBGCC) $(O2)/libc_vbcc_rt.o \
	--static $(O2)/libcstatic.a --imp $(KB)/exec_imports.ld $(KB)/dos_imports.ld --ld ld/os_mvx2.ld \
	--inc $(OSPICO)/include --cross $(CROSS)
# CDEF_FROM=<c.def>: that table instead (the mutants of os/libc keep the real one)
$(O2)/c.def: $(LIBCOBJ) $(LIBGCC) $(O2)/libcstatic.a $(LIBCSRC)/table.txt $(OSPICO)/lib/libc.a $(KB)/exec.h $(KB)/dos.h tools/libcsort.py tools/libcguard.py
ifdef CDEF_FROM
	cp $(CDEF_FROM) $@
else
	python3 tools/libcsort.py --def $@ --rules $(LIBCSRC)/table.txt $(LIBCSORTARGS)
endif
# tools/libcsort.py refuses broken tables (no struct8, no complex rule ...)
libctable: $(O2)/c.def tests/o2/libcsort_check.sh
	@tests/o2/libcsort_check.sh $(LIBCSORTARGS)
.PHONY: libctable
$(O2)/c.imp: $(O2)/c.def tools/mklib.py
	@python3 tools/mklib.py $< $(O2) --lock os/lib/c.lock >/dev/null
$(O2)/c.mvx: $(O2)/c.imp $(LIBCOBJ) $(OSPICO)/lib/libc.a tools/mkmvx2.py tools/libcguard.py ld/os_mvx2.ld
	$(CC) $(ARCH) -Ios/include -c -o $(O2)/c_table.o $(O2)/c_table.S
	$(O2LD) -e 0 -o $(O2)/c.elf $(O2)/c_table.o $(LIBCOBJ) \
	  $(KB)/exec_imports.ld $(KB)/dos_imports.ld --start-group $(OSPICO)/lib/libc.a $(LIBGCC) --end-group
	$(LIBCGUARD) $(O2)/c.elf --cross $(CROSS)
	python3 tools/mkmvx2.py $(O2)/c.elf $@ --lib 7 --tls --resident --imp $(KB)/exec.imp --imp $(KB)/dos.imp --name c --cross $(CROSS) >/dev/null
$(O2)/pg.mvx: $(O2SRC)/jobprog.c $(O2)/c.imp $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	$(CC) $(CFLAGS) -c -o $(O2)/pg.o $<
	$(O2LD) -o $(O2)/pg.elf $(O2)/pg.o $(O2)/c_imports.ld $(KB)/exec_imports.ld
	python3 tools/mkmvx2.py $(O2)/pg.elf $@ --imp $(O2)/c.imp --imp $(KB)/exec.imp --name jobprog-gcc --cross $(CROSS) >/dev/null
$(O2)/pv.mvx: $(O2SRC)/jobprog.c $(O2)/c.imp $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	@[ -x $(VBCC) ] || { echo "o2test: no vbcc ($(VBCC))"; exit 1; }
	$(VBCC) -quiet -c99 -cpu=68000 -gas -elf -O=1 $< -o=$(O2)/pv.s
	$(CC) $(ARCH) -Wa,--register-prefix-optional -c -o $(O2)/pv.o $(O2)/pv.s
	$(O2LD) -o $(O2)/pv.elf $(O2)/pv.o $(O2)/c_imports.ld $(KB)/exec_imports.ld
	python3 tools/mkmvx2.py $(O2)/pv.elf $@ --imp $(O2)/c.imp --imp $(KB)/exec.imp --name jobprog-vbcc --cross $(CROSS) >/dev/null
$(O2)/o2test.mvx: $(O2SRC)/o2main.c $(O2SRC)/blobs.S $(O2)/c.mvx $(O2)/pg.mvx $(O2)/pv.mvx $(KOBJ) $(KHDR) ld/mvx.ld
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O2)/o2main.o $(O2SRC)/o2main.c
	$(CC) $(ARCH) -DO2_LIBC='"$(O2)/c.mvx"' -DO2_PG='"$(O2)/pg.mvx"' -DO2_PV='"$(O2)/pv.mvx"' -c -o $(O2)/blobs.o $(O2SRC)/blobs.S
	$(LD) $(LDFLAGS) -o $(O2)/o2test.elf $(KOBJ) $(O2)/o2main.o $(O2)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O2)/o2test.elf $@ --cross $(CROSS) >/dev/null
o2test: $(O2)/o2test.mvx $(EMU)
	@timeout 120 $(EMU) --load $< --frames 600 --quiet --debug-fifo 8 > $(O2)/o2test.txt 2>&1; grep -v ' ok$$' $(O2)/o2test.txt | grep -v '^solo\|^libc:\|^Malvina OS' || true
	@! grep -q 'DEBUG FIFO\|\[DEBUG:' $(O2)/o2test.txt && grep -qx 'O2TEST END 0 WRONG' $(O2)/o2test.txt && echo "o2test: $$(grep -c ' ok$$' $(O2)/o2test.txt) checks ok"
o2mutants: o2test
	@tests/o2/mutants.sh
.PHONY: o2test o2mutants
# О2 o2proc: processes and the library registry of exec, with programs (gcc, vbcc, os/crt/crt0.S) and
# libraries from a file pack in the OS image; refusals: no file, not MVX2, a library, a damaged file,
# a missing library, a library whose init crashes, libraries in a cycle
OP := $(ROOT)/build/o2proc
OPS := tests/o2proc
OPIMP := $(O2)/libcstatic.a $(O2)/c_imports.ld $(KB)/exec_imports.ld $(KB)/dos_imports.ld
OPIMPV := $(O2)/libcstaticv.a $(O2)/c_imports.ld $(KB)/exec_imports.ld $(KB)/dos_imports.ld   # vbcc
$(OP)/crt0.o: os/crt/crt0.S
	@mkdir -p $(OP)
	$(CC) $(ARCH) -c -o $@ $<
$(OP)/%.imp: $(OPS)/%.def tools/mklib.py
	@mkdir -p $(OP)
	@python3 tools/mklib.py $< $(OP) >/dev/null
$(OP)/args.mvx: $(OPS)/args.c $(OP)/crt0.o $(O2)/c.imp $(KB)/dos.h tools/mkmvx2.py ld/os_mvx2.ld
	$(CC) $(CFLAGS) -c -o $(OP)/args.o $<
	$(O2LD) -o $(OP)/args.elf $(OP)/crt0.o $(OP)/args.o $(OPIMP)
	python3 tools/mkmvx2.py $(OP)/args.elf $@ --name args --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
$(OP)/argsv.mvx: $(OPS)/args.c $(OP)/crt0.o $(O2)/c.imp $(KB)/dos.h tools/mkmvx2.py ld/os_mvx2.ld $(O2)/libcstaticv.a
	@[ -x $(VBCC) ] || { echo "o2proc: no vbcc ($(VBCC))"; exit 1; }
	$(VBCC) -quiet -c99 -cpu=68000 -gas -elf -O=1 $< -o=$(OP)/argsv.s
	$(CC) $(ARCH) -Wa,--register-prefix-optional -c -o $(OP)/argsv.o $(OP)/argsv.s
	$(O2LD) -o $(OP)/argsv.elf $(OP)/crt0.o $(OP)/argsv.o $(OPIMPV)
	python3 tools/mkmvx2.py $(OP)/argsv.elf $@ --name argsv --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
# sio: the libc state of a process (stdio, atexit, exit, the heap) with the headers of the OS's libc
$(OP)/sio.mvx: $(OPS)/sio.c $(OP)/crt0.o $(O2)/c.imp $(KB)/exec.h $(OSPICO)/lib/libc.a tools/mkmvx2.py ld/os_mvx2.ld
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(OP)/sio.o $<
	$(O2LD) -o $(OP)/sio.elf $(OP)/crt0.o $(OP)/sio.o $(OPIMP)
	python3 tools/mkmvx2.py $(OP)/sio.elf $@ --name sio --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
$(OP)/siov.mvx: $(OPS)/sio.c $(OP)/crt0.o $(O2)/c.imp $(KB)/exec.h $(OSPICO)/lib/libc.a tools/mkmvx2.py ld/os_mvx2.ld $(O2)/libcstaticv.a
	$(VBCC) -quiet -c99 -cpu=68000 -gas -elf -O=1 -D__MALVINA_OS -Itests/abitest/vbcc -I$(OSPICO)/include -Ios/include -I$(KB) $< -o=$(OP)/siov.s
	$(CC) $(ARCH) -Wa,--register-prefix-optional -c -o $(OP)/siov.o $(OP)/siov.s
	$(O2LD) -o $(OP)/siov.elf $(OP)/crt0.o $(OP)/siov.o $(OPIMPV)
	python3 tools/mkmvx2.py $(OP)/siov.elf $@ --name siov --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
# lt: the full table of c from a program (tests/o2proc/lt.c), gcc and vbcc
$(OP)/lt.mvx: $(OPS)/lt.c $(OP)/crt0.o $(O2)/c.imp $(KB)/exec.h $(OSPICO)/lib/libc.a tools/mkmvx2.py ld/os_mvx2.ld
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(OP)/lt.o $<
	$(O2LD) -o $(OP)/lt.elf $(OP)/crt0.o $(OP)/lt.o $(OPIMP)
	python3 tools/mkmvx2.py $(OP)/lt.elf $@ --name lt --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
$(OP)/ltv.mvx: $(OPS)/lt.c $(OP)/crt0.o $(O2)/c.imp $(KB)/exec.h $(OSPICO)/lib/libc.a tools/mkmvx2.py ld/os_mvx2.ld $(O2)/libcstaticv.a
	$(VBCC) -quiet -c99 -cpu=68000 -gas -elf -O=1 -D__MALVINA_OS -Itests/abitest/vbcc -I$(OSPICO)/include -Ios/include -I$(KB) $< -o=$(OP)/ltv.s
	$(CC) $(ARCH) -Wa,--register-prefix-optional -c -o $(OP)/ltv.o $(OP)/ltv.s
	$(O2LD) -o $(OP)/ltv.elf $(OP)/crt0.o $(OP)/ltv.o $(OPIMPV)
	python3 tools/mkmvx2.py $(OP)/ltv.elf $@ --name ltv --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
# programs that need a library that cannot load (need.c calling its function)
OPNEED = $(CC) $(CFLAGS) -DFN=$(2) -c -o $(OP)/$(1).o $(OPS)/need.c && \
	$(O2LD) -o $(OP)/$(1).elf $(OP)/crt0.o $(OP)/$(1).o $(OP)/$(3)_imports.ld $(OPIMP) && \
	python3 tools/mkmvx2.py $(OP)/$(1).elf $(OP)/$(1).mvx --name $(1) --cross $(CROSS) --imp $(OP)/$(3).imp --imp $(O2)/c.imp --imp $(KB)/dos.imp --imp $(KB)/exec.imp >/dev/null
$(OP)/neednolib.mvx: $(OPS)/need.c $(OP)/crt0.o $(OP)/nolib.imp $(O2)/c.imp $(KB)/dos.h tools/mkmvx2.py
	$(call OPNEED,neednolib,nolib_fn,nolib)
$(OP)/needbad.mvx: $(OPS)/need.c $(OP)/crt0.o $(OP)/bad.imp $(O2)/c.imp $(KB)/dos.h tools/mkmvx2.py
	$(call OPNEED,needbad,bad_fn,bad)
$(OP)/needcyc.mvx: $(OPS)/need.c $(OP)/crt0.o $(OP)/cyca.imp $(O2)/c.imp $(KB)/dos.h tools/mkmvx2.py
	$(call OPNEED,needcyc,cyca,cyca)
$(OP)/needslow.mvx: $(OPS)/need.c $(OP)/crt0.o $(OP)/slow.imp $(O2)/c.imp $(KB)/dos.h tools/mkmvx2.py
	$(call OPNEED,needslow,slow_fn,slow)
# libraries: slow (9, its init sleeps 20 ms; 8 is ui, nolib 13), bad (14, its init crashes; 10 is net), cyca (11) and cycb (12) require
# slow, then each other. OPLIB name,id,stems of the libraries it imports from
OPLIB = $(CC) $(ARCH) -c -o $(OP)/$(1)_table.o $(OP)/$(1)_table.S && \
	$(CC) $(CFLAGS) -c -o $(OP)/$(1).o $(OPS)/$(1).c && \
	$(O2LD) -e 0 -o $(OP)/$(1).elf $(OP)/$(1)_table.o $(OP)/$(1).o $(foreach x,$(3),$(x)_imports.ld) && \
	python3 tools/mkmvx2.py $(OP)/$(1).elf $(OP)/$(1).mvx --lib $(2) --name $(1) --cross $(CROSS) $(foreach x,$(3),--imp $(x).imp) >/dev/null
$(OP)/slow.mvx: $(OPS)/slow.c $(OP)/slow.imp $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	$(call OPLIB,slow,9,$(KB)/exec)
$(OP)/bad.mvx: $(OPS)/bad.c $(OP)/bad.imp tools/mkmvx2.py ld/os_mvx2.ld
	$(call OPLIB,bad,14,)
$(OP)/cyca.mvx: $(OPS)/cyca.c $(OP)/cyca.imp $(OP)/cycb.imp $(OP)/slow.imp tools/mkmvx2.py ld/os_mvx2.ld
	$(call OPLIB,cyca,11,$(OP)/cycb $(OP)/slow)
$(OP)/cycb.mvx: $(OPS)/cycb.c $(OP)/cyca.imp $(OP)/cycb.imp $(OP)/slow.imp tools/mkmvx2.py ld/os_mvx2.ld
	$(call OPLIB,cycb,12,$(OP)/cyca $(OP)/slow)
# trunc: args with its first relocation made odd (the parent's peek passes, the child's loader refuses)
$(OP)/trunc.mvx: $(OP)/args.mvx
	python3 -c "import struct,sys; b=bytearray(open(sys.argv[1],'rb').read()); o=64+struct.unpack('>I',b[12:16])[0]; b[o+3]|=1; open(sys.argv[2],'wb').write(b)" $< $@
$(OP)/pack.pak: $(O2)/c.mvx $(OP)/args.mvx $(OP)/argsv.mvx $(OP)/trunc.mvx $(OP)/neednolib.mvx $(OP)/needbad.mvx \
		$(OP)/needcyc.mvx $(OP)/needslow.mvx $(OP)/bad.mvx $(OP)/cyca.mvx $(OP)/cycb.mvx $(OP)/slow.mvx $(OP)/sio.mvx $(OP)/siov.mvx $(OP)/lt.mvx $(OP)/ltv.mvx tools/mkpack.py
	python3 tools/mkpack.py $@ c.lib=$(O2)/c.mvx args=$(OP)/args.mvx argsv=$(OP)/argsv.mvx trunc=$(OP)/trunc.mvx \
		neednolib=$(OP)/neednolib.mvx needbad=$(OP)/needbad.mvx needcyc=$(OP)/needcyc.mvx needslow=$(OP)/needslow.mvx bad.lib=$(OP)/bad.mvx \
		cyca.lib=$(OP)/cyca.mvx cycb.lib=$(OP)/cycb.mvx slow.lib=$(OP)/slow.mvx sio=$(OP)/sio.mvx siov=$(OP)/siov.mvx lt=$(OP)/lt.mvx ltv=$(OP)/ltv.mvx junk=$(OPS)/need.c >/dev/null
$(OP)/o2proc.mvx: $(OPS)/procmain.c $(OPS)/blobs.S $(OP)/pack.pak $(KOBJ) $(KHDR) ld/mvx.ld
	$(CC) $(KCFLAGS) -Ios/exec -I$(O2) -c -o $(OP)/procmain.o $(OPS)/procmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(OP)/pack.pak"' -c -o $(OP)/blobs.o $(OPS)/blobs.S
	$(LD) $(LDFLAGS) -o $(OP)/o2proc.elf $(KOBJ) $(OP)/procmain.o $(OP)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(OP)/o2proc.elf $@ --cross $(CROSS) >/dev/null
o2proc: $(OP)/o2proc.mvx $(EMU)
	@chmod +x tests/o2proc/run.sh
	@tests/o2proc/run.sh $(OP) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -I$(O2)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(OP)/procmain.o $(OP)/blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
	@tests/o2proc/libc_mutants.sh $(EMU)
# ---------------------------------------------------------------- О3: dos's files (the fs task, os/dos)
# o3fs: the first task of an OS image reads the FAT image the emulator mounts as BLK, runs a program from it
O3 := $(ROOT)/build/o3fs
O3S := tests/o3fs
$(O3)/pack.pak: $(O2)/c.mvx $(OP)/args.mvx tools/mkpack.py
	@mkdir -p $(O3)
	python3 tools/mkpack.py $@ c.lib=$(O2)/c.mvx args=$(OP)/args.mvx >/dev/null
$(O3)/child.mvx: $(O3S)/child.c $(OP)/crt0.o $(O2)/c.imp $(KB)/dos.h $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O3)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O3)/child.o $<
	$(O2LD) -o $(O3)/child.elf $(OP)/crt0.o $(O3)/child.o $(OPIMP)
	python3 tools/mkmvx2.py $(O3)/child.elf $@ --name child --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
$(O3)/disk.img: $(O3S)/mkimg.sh $(OP)/args.mvx $(O3)/child.mvx
	@mkdir -p $(O3)
	$(O3S)/mkimg.sh $@ $(OP)/args.mvx $(O3)/child.mvx
$(O3)/o3fs.mvx: $(O3S)/fsmain.c $(O3S)/blobs.S $(O3)/pack.pak $(KOBJ) $(KHDR) $(DOSHDR) ld/mvx.ld
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(O3)/fsmain.o $(O3S)/fsmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O3)/pack.pak"' -c -o $(O3)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O3)/o3fs.elf $(KOBJ) $(O3)/fsmain.o $(O3)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O3)/o3fs.elf $@ --cross $(CROSS) >/dev/null
$(O3)/o3cut.mvx: $(O3S)/cutmain.c $(KOBJ) $(KHDR) $(DOSHDR) ld/mvx.ld
	@mkdir -p $(O3)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(O3)/cutmain.o $(O3S)/cutmain.c
	$(LD) $(LDFLAGS) -o $(O3)/o3cut.elf $(KOBJ) $(O3)/cutmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O3)/o3cut.elf $@ --cross $(CROSS) >/dev/null
$(O3)/o3sd2.mvx: $(O3S)/sd2main.c $(KOBJ) $(KHDR) $(DOSHDR) ld/mvx.ld
	@mkdir -p $(O3)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(O3)/sd2main.o $(O3S)/sd2main.c
	$(LD) $(LDFLAGS) -o $(O3)/o3sd2.elf $(KOBJ) $(O3)/sd2main.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O3)/o3sd2.elf $@ --cross $(CROSS) >/dev/null
$(O3)/o3board.mvx: $(O3S)/boardmain.c $(KOBJ) $(KHDR) $(DOSHDR) ld/mvx.ld
	@mkdir -p $(O3)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(O3)/boardmain.o $(O3S)/boardmain.c
	$(LD) $(LDFLAGS) -o $(O3)/o3board.elf $(KOBJ) $(O3)/boardmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O3)/o3board.elf $@ --cross $(CROSS) >/dev/null
$(O3)/o3board_emu.mvx: $(O3S)/boardmain.c $(KOBJ) $(KHDR) $(DOSHDR) ld/mvx.ld
	@mkdir -p $(O3)
	$(CC) $(KCFLAGS) -DO3BOARD_EMU -Ios/exec -Ios/dos -I$(FATFS) -c -o $(O3)/boardmain_emu.o $(O3S)/boardmain.c
	$(LD) $(LDFLAGS) -o $(O3)/o3board_emu.elf $(KOBJ) $(O3)/boardmain_emu.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O3)/o3board_emu.elf $@ --cross $(CROSS) >/dev/null
# o3board: the board's test of the two-disk mode (tests/o3fs/boardmain.c) rehearsed in the emulator, which
# changes the image itself; copies of the board's images (tests/o3fs/mk_board_img.sh) in $(O3)/board
o3board: $(O3)/o3board_emu.mvx $(O3)/o3board.mvx $(O3)/sd2a.img $(EMU)
	@tests/o3fs/mk_board_img.sh >/dev/null
	@mkdir -p $(O3)/board
	@cp $(O3)/../malvina_o3a.img $(O3)/../malvina_o3b.img $(O3)/sd2a.img $(O3)/board/
	@$(EMU) --load $(O3)/o3board_emu.mvx --disk $(O3)/board/malvina_o3a.img --disk-alt $(O3)/board/malvina_o3b.img \
		--sd2 $(O3)/board/sd2a.img --frames 1500 --quiet --debug-fifo 8 > $(O3)/o3board_out.txt 2>&1 || true
	@grep -qx 'O3BOARD END 0 WRONG' $(O3)/o3board_out.txt && cmp -s $(O3)/sd2a.img $(O3)/board/sd2a.img \
		&& echo "o3board: $$(grep -c ' ok$$' $(O3)/o3board_out.txt) checks ok in the emulator, the card not written" \
		|| { grep -v ' ok$$' $(O3)/o3board_out.txt; echo "o3board: FAILED"; exit 1; }
.PHONY: o3board
$(O3)/sd2a.img $(O3)/sd2c.img: $(O3S)/mksd2.sh
	@mkdir -p $(O3)
	$(O3S)/mksd2.sh $(O3)
# o3sd2: the two-disk mode of BLK (/disk, /sd2), media changed under open files (О3.6)
o3sd2: $(O3)/o3sd2.mvx $(O3)/disk.img $(O3)/sd2a.img $(EMU) tests/o3fs/sd2.sh
	@tests/o3fs/sd2.sh $(O3) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O3)/sd2main.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o3sd2
# o23state: the settings and the documents on SD2 (/sd2/malvina), chosen at the start (О23)
$(O3)/o23state.mvx: tests/o23state/statemain.c $(KOBJ) $(KHDR) $(DOSHDR) ld/mvx.ld
	@mkdir -p $(O3)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(O3)/statemain.o tests/o23state/statemain.c
	$(LD) $(LDFLAGS) -o $(O3)/o23state.elf $(KOBJ) $(O3)/statemain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O3)/o23state.elf $@ --cross $(CROSS) >/dev/null
o23state: $(O3)/o23state.mvx $(O3)/sd2a.img $(O3)/sd2c.img $(EMU) tests/o23state/run.sh
	@tests/o23state/run.sh $(O3) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O3)/statemain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o23state
# o3cut: a power cut after every STEP-th sector write of a fixed sequence of writes (STEP=1: all, ~15 s)
O3CUT_STEP ?= 3
o3cut: $(O3)/o3cut.mvx $(O3)/disk.img $(EMU) tests/o3fs/cut.sh tests/o3fs/cutcheck.py
	@tests/o3fs/cut.sh $(O3) $(EMU) $(O3CUT_STEP)
.PHONY: o3cut
# О4.2 o4wm: the window server's slice (tests/o4wm); the last scene's frame by hash
O4      := $(B)/o4
GPAK    := $(O4)/gamepak.d/gamepak.o $(O4)/gamepak.d/mvp.o     # О51: the games' packed pictures (below)
O4WS    := tests/o4wm
$(O4)/winprog.mvx: $(O4WS)/winprog.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O4)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O4)/winprog.o $<
	$(O2LD) -o $(O4)/winprog.elf $(OP)/crt0.o $(O4)/winprog.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld
	python3 tools/mkmvx2.py $(O4)/winprog.elf $@ --name winprog --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp >/dev/null
$(O4)/pack.pak: $(O2)/c.mvx $(O4)/winprog.mvx tools/mkpack.py
	python3 tools/mkpack.py $@ c.lib=$(O2)/c.mvx winprog=$(O4)/winprog.mvx >/dev/null
$(O4)/o4wm.mvx: $(O4WS)/wmmain.c tests/o3fs/blobs.S $(O4)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/wmmain.o $(O4WS)/wmmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/pack.pak"' -c -o $(O4)/blobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o4wm.elf $(KOBJ) $(O4)/wmmain.o $(O4)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4wm.elf $@ --cross $(CROSS) >/dev/null
$(O4)/ev.img: $(O4)/winprog.mvx
	@rm -f -- $@
	@mkfs.fat -C -F 16 -n O4EV $@ 16384 >/dev/null
	@MTOOLS_SKIP_CHECK=1 mcopy -i $@ $< ::winprog.mvx
$(O4)/o4ev.mvx: $(O4WS)/evmain.c tests/o3fs/blobs.S $(O4)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/evmain.o $(O4WS)/evmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/pack.pak"' -c -o $(O4)/blobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o4ev.elf $(KOBJ) $(O4)/evmain.o $(O4)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4ev.elf $@ --cross $(CROSS) >/dev/null
o4ev: $(O4)/o4ev.mvx $(O4)/o4wm.mvx $(O4)/ev.img $(EMU)
	@tests/o4wm/ev.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/evmain.o $(O4)/blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o4ev
$(O4)/o4drag.mvx: $(O4WS)/dragmain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/dragmain.o $(O4WS)/dragmain.c
	$(LD) $(LDFLAGS) -o $(O4)/o4drag.elf $(KOBJ) $(O4)/dragmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4drag.elf $@ --cross $(CROSS) >/dev/null
o4drag: $(O4)/o4drag.mvx $(O4)/ev.img $(EMU) tests/o4wm/dragcheck.py
	@tests/o4wm/drag.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/dragmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o4drag
$(O4)/o4bake.mvx: $(O4WS)/bakemain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/bakemain.o $(O4WS)/bakemain.c
	$(LD) $(LDFLAGS) -o $(O4)/o4bake.elf $(KOBJ) $(O4)/bakemain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4bake.elf $@ --cross $(CROSS) >/dev/null
# О4.6 o4font: fonts from disk, the glyph cache (tests/o4font); os-fonts: the system set (fonts/, committed)
O4FS    := tests/o4font
os-fonts:
	python3 tools/mkmvf.py --set fonts
.PHONY: os-fonts
RUCATS := apps/power/ru.cat apps/devices/ru.cat os/wm/ru.cat os/ui/ru.cat apps/settings/ru.cat apps/term/ru.cat apps/files/ru.cat apps/view/ru.cat apps/play/ru.cat apps/mc/ru.cat apps/edit/ru.cat apps/cmd/ru.cat apps/calc/ru.cat apps/notepad/ru.cat apps/clock/ru.cat apps/paint/ru.cat apps/monitor/ru.cat apps/charmap/ru.cat apps/screenshot/ru.cat apps/mines/ru.cat apps/ships/ru.cat apps/durak/ru.cat apps/chess/ru.cat apps/checkers/ru.cat apps/corners/ru.cat apps/gomoku/ru.cat apps/nardy/ru.cat apps/tictac/ru.cat apps/cards/ru.cat apps/fifteen/ru.cat apps/irc/ru.cat apps/audius/ru.cat apps/catalog/ru.cat apps/basic/ru.cat apps/mcode/ru.cat apps/burrow/ru.cat apps/plasma/ru.cat apps/videotex/ru.cat apps/bbs/ru.cat apps/weather/ru.cat apps/news/ru.cat apps/tnfs/ru.cat apps/share/ru.cat apps/mail/ru.cat apps/mesh/ru.cat apps/telega/ru.cat   # О6.3: the ru catalogs (tests/l10n/add_ru.sh puts them in the test images)
$(O4)/font.img: $(wildcard fonts/*.mvf) $(O4FS)/badfonts.py $(RUCATS) tests/l10n/add_ru.sh
	@mkdir -p $(O4)/badfonts
	@python3 $(O4FS)/badfonts.py fonts/MalvinaSans-13.mvf $(O4)/badfonts
	@rm -f -- $@
	@mkfs.fat -C -F 16 -n O4FONT $@ 16384 >/dev/null
	@MTOOLS_SKIP_CHECK=1 mmd -i $@ ::System ::System/Fonts
	@MTOOLS_SKIP_CHECK=1 mcopy -i $@ fonts/*.mvf $(O4)/badfonts/*.mvf ::System/Fonts
	@tests/l10n/add_ru.sh $@   # О6.3: the Russian texts (ru catalogs, lang = ru)
$(O4)/o4font.mvx: $(O4FS)/fontmain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/fontmain.o $(O4FS)/fontmain.c
	$(LD) $(LDFLAGS) -o $(O4)/o4font.elf $(KOBJ) $(O4)/fontmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4font.elf $@ --cross $(CROSS) >/dev/null
o4font: $(O4)/o4font.mvx $(O4)/font.img $(EMU) $(O4FS)/fontcheck.py
	@$(O4FS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/fontmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o4font
# О4.7 o4deco: frames and title bars (tests/o4deco)
O4DS    := tests/o4deco
$(O4)/o4deco.mvx: $(O4DS)/decomain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h os/wm/frame.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/decomain.o $(O4DS)/decomain.c
	$(LD) $(LDFLAGS) -o $(O4)/o4deco.elf $(KOBJ) $(O4)/decomain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4deco.elf $@ --cross $(CROSS) >/dev/null
o4deco: $(O4)/o4deco.mvx $(O4)/font.img $(EMU) $(O4DS)/decocheck.py $(O4FS)/mvfdraw.py
	@$(O4DS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/decomain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o4deco
# О4.7 o4desk: the desktop (tests/o4desk)
O4KS    := tests/o4desk
$(O4)/o4desk.mvx: $(O4KS)/deskmain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h os/wm/frame.h os/wm/desk.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/deskmain.o $(O4KS)/deskmain.c
	$(LD) $(LDFLAGS) -o $(O4)/o4desk.elf $(KOBJ) $(O4)/deskmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4desk.elf $@ --cross $(CROSS) >/dev/null
o4desk: $(O4)/o4desk.mvx $(O4)/font.img $(EMU) $(O4KS)/deskcheck.py $(O4DS)/decocheck.py $(O4FS)/mvfdraw.py
	@$(O4KS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/deskmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o4desk
# О4.7 o4menu: menus (tests/o4menu)
O4MS    := tests/o4menu
$(O4)/o4menu.mvx: $(O4MS)/menumain.c $(O4MS)/menudef.h $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h os/wm/frame.h os/wm/desk.h os/wm/menu.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/menumain.o $(O4MS)/menumain.c
	$(LD) $(LDFLAGS) -o $(O4)/o4menu.elf $(KOBJ) $(O4)/menumain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4menu.elf $@ --cross $(CROSS) >/dev/null
o4menu: $(O4)/o4menu.mvx $(O4)/font.img $(EMU) $(O4MS)/menucheck.py $(O4KS)/deskcheck.py $(O4DS)/decocheck.py $(O4FS)/mvfdraw.py
	@$(O4MS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/menumain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o4menu
# О6.1 o6menu: menus with icons, longer than the screen (tests/o6menu)
O6MS    := tests/o6menu
$(O4)/o6menu.mvx: $(O6MS)/menumain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h os/wm/frame.h os/wm/desk.h os/wm/menu.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/menu6main.o $(O6MS)/menumain.c
	$(LD) $(LDFLAGS) -o $(O4)/o6menu.elf $(KOBJ) $(O4)/menu6main.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o6menu.elf $@ --cross $(CROSS) >/dev/null
o6menu: $(O4)/o6menu.mvx $(O4)/font.img $(EMU) $(O6MS)/menucheck6.py $(O4MS)/menucheck.py $(O4KS)/deskcheck.py $(O4DS)/decocheck.py $(O4FS)/mvfdraw.py
	@$(O6MS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/menu6main.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o6menu
# О4.7 o4tab: Alt+Tab (tests/o4tab)
O4TS    := tests/o4tab
$(O4)/o4tab.mvx: $(O4TS)/tabmain.c $(O4MS)/menudef.h tests/o3fs/blobs.S $(O4)/tabpack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(wildcard os/wm/*.h) ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/tabmain.o $(O4TS)/tabmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/tabpack.pak"' -c -o $(O4)/tabblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o4tab.elf $(KOBJ) $(O4)/tabmain.o $(O4)/tabblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4tab.elf $@ --cross $(CROSS) >/dev/null
# two programs with their own icons (correction 52): TITLE, X, Y, W, H, COLOUR; the same in tabmain.c
ICONPROG_paint := '"Рисовалка"' 120 330 220 120 0xFFF4EEDCu
ICONPROG_clock := '"Часы"' 400 90 160 140 0xFFE4ECF6u
$(O4)/icon_%.mvx: $(O4TS)/iconprog.c $(O4TS)/%.png $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O4)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -DTITLE=$(word 1,$(ICONPROG_$*)) -DX=$(word 2,$(ICONPROG_$*)) -DY=$(word 3,$(ICONPROG_$*)) \
		-DW=$(word 4,$(ICONPROG_$*)) -DH=$(word 5,$(ICONPROG_$*)) -DCOLOUR=$(word 6,$(ICONPROG_$*)) -c -o $(O4)/icon_$*.o $<
	$(O2LD) -o $(O4)/icon_$*.elf $(OP)/crt0.o $(O4)/icon_$*.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld
	python3 tools/mkmvx2.py $(O4)/icon_$*.elf $@ --name $(patsubst "%",%,$(subst ',,$(word 1,$(ICONPROG_$*)))) --gui --icon $(O4TS)/$*.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp >/dev/null
$(O4)/tabpack.pak: $(O2)/c.mvx $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx tools/mkpack.py
	python3 tools/mkpack.py $@ c.lib=$(O2)/c.mvx Рисовалка=$(O4)/icon_paint.mvx Часы=$(O4)/icon_clock.mvx >/dev/null
o4tab: $(O4)/o4tab.mvx $(O4)/font.img $(EMU) $(O4TS)/tabcheck.py $(O4MS)/menucheck.py $(O4KS)/deskcheck.py $(O4DS)/decocheck.py $(O4FS)/mvfdraw.py
	@$(O4TS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/tabmain.o $(O4)/tabblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o4tab
# О4.8 o4demo: the desktop to use on the board (no checks); tests/o4demo/mk_o4_img.sh makes the SD images
$(O4)/o4demo.mvx: tests/o4demo/demomain.c tests/o3fs/blobs.S $(O4)/tabpack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/demomain.o tests/o4demo/demomain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/tabpack.pak"' -c -o $(O4)/demoblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o4demo.elf $(KOBJ) $(O4)/demomain.o $(O4)/demoblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4demo.elf $@ --cross $(CROSS) >/dev/null
o4demo: $(O4)/o4demo.mvx
.PHONY: o4demo
# О4.7 o4ui: the ui library (tests/o4ui)
O4US    := tests/o4ui
$(O4)/uiprog.mvx: $(O4US)/uiprog.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O4)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O4)/uiprog.o $<
	$(O2LD) -o $(O4)/uiprog.elf $(OP)/crt0.o $(O4)/uiprog.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld
	python3 tools/mkmvx2.py $(O4)/uiprog.elf $@ --name uiprog --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp >/dev/null
$(O4)/uipack.pak: $(O2)/c.mvx $(O4)/uiprog.mvx tools/mkpack.py
	python3 tools/mkpack.py $@ c.lib=$(O2)/c.mvx uiprog=$(O4)/uiprog.mvx >/dev/null
$(O4)/o4ui.mvx: $(O4US)/uimain.c tests/o3fs/blobs.S $(O4)/uipack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/uimain.o $(O4US)/uimain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/uipack.pak"' -c -o $(O4)/uiblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o4ui.elf $(KOBJ) $(O4)/uimain.o $(O4)/uiblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4ui.elf $@ --cross $(CROSS) >/dev/null
o4ui: $(O4)/o4ui.mvx $(O4)/font.img $(EMU) $(O4US)/uicheck.py $(O4MS)/menucheck.py $(O4KS)/deskcheck.py $(O4FS)/mvfdraw.py
	@$(O4US)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/uimain.o $(O4)/uiblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o4ui
o4bake: $(O4)/o4bake.mvx $(EMU) tests/o4wm/bakecheck.py
	@tests/o4wm/bake.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/bakemain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o4bake
o4wm: $(O4)/o4wm.mvx $(EMU)
	@tests/o4wm/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/wmmain.o $(O4)/blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group" $(UPDATE)
.PHONY: o4wm
# О4.1 o4gfx: gfx under preemption and death (tests/o4gfx)
O4S     := tests/o4gfx
$(O4)/o4gfx.mvx: $(O4S)/gfxmain.c $(KOBJ) $(KHDR) $(KB)/gfx.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O4)/gfxmain.o $(O4S)/gfxmain.c
	$(LD) $(LDFLAGS) -o $(O4)/o4gfx.elf $(KOBJ) $(O4)/gfxmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o4gfx.elf $@ --cross $(CROSS) >/dev/null
o4gfx: $(O4)/o4gfx.mvx $(EMU)
	@tests/o4gfx/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/gfxmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o4gfx
# o5term (О5.3): the terminal; o5vt: its VT model (apps/term/vt.c) on the host
o5vt:
	@tests/o5term/vt.sh $(ROOT)/build/o5term
.PHONY: o5vt
# Б3 b3less: less on the host on a pty, its screen through the terminal's VT model (tests/b3less), mutants of less.c
b3less:
	@tests/b3less/run.sh $(ROOT)/build/b3less
.PHONY: b3less
# Н1.1 n1net: the NET registers against the ESP8266 model of the emulator (no OS: AT, 921600, Wi-Fi, a TCP echo link)
n1net: $(EMU)
	@tests/n1net/run.sh $(ROOT)/build/n1net
.PHONY: n1net
O5M := $(ROOT)/build/o5term
O5L := $(ROOT)/build/o5lua
O5S := $(ROOT)/build/o5sh
# О5.6 the commands (defined here: the rules below list them as prerequisites)
O5C := $(ROOT)/build/o5cmd
O5CS := tests/o5cmd
CMDAPP := apps/cmd
FTPCORE := apps/common/ftpcore.c                       # О70.3 the FTP client's core: the command ftp, mc
CMDS := echo cat head wc ls mkdir rm cp mv grep find ps kill df date tail more less touch rmdir pwd basename dirname sleep true false sort uniq cut tr tee seq env which xargs du cmp diff hexdump \
        ping host nslookup ifconfig wget curl nc telnet ftp ssh traceroute
CMDNET := ping host nslookup ifconfig wget curl nc telnet ftp ssh traceroute date   # Н1.6: with the net library (libc's sockets call it too)
# Н1.3 lib tls (also defined below): here for the commands' rule (wget, curl)
N1T := $(ROOT)/build/n1tlsc
CMDTLS := wget curl                                    # Н1.6: with lib tls (https:// without the ZiFi32)
CMDLOC := more less date   # О9.6а: with the catalog "commands" (apps/cmd/ru.cat); date: locale.cfg's zone (Н1.6)
CMDTREE := cp mv rm ls find du
CMDMVX := $(addprefix $(O5C)/,$(addsuffix .mvx,$(CMDS)))
O5MS := tests/o5term
TERMAPP := apps/term
$(O5M)/term.mvx: $(TERMAPP)/term.c $(TERMAPP)/icon.png $(TERMAPP)/vt.c $(TERMAPP)/vt.h $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/exec.h $(KB)/locale.h os/include/l10n.h os/include/theme.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O5M)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(TERMAPP) -c -o $(O5M)/term.o $(TERMAPP)/term.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(TERMAPP) -c -o $(O5M)/vt.o $(TERMAPP)/vt.c
	$(O2LD) -o $(O5M)/term.elf $(OP)/crt0.o $(O5M)/term.o $(O5M)/vt.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(O5M)/term.elf $@ --name Terminal --opens "txt md cfg log ini c h:show lua bas sh:run" --gui --icon $(TERMAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/locale.imp >/dev/null
# О9.7 «Commander» (/disk/Programs): the same terminal running mc (-DTERM_MC), its own name and icon (o97-commander.png A)
$(O5M)/commander.mvx: $(TERMAPP)/term.c apps/mc/icon.png $(O5M)/term.mvx
	$(CC) $(OSCFLAGS) -DTERM_MC -Ios/include -I$(KB) -I$(TERMAPP) -c -o $(O5M)/commander.o $(TERMAPP)/term.c
	$(O2LD) -o $(O5M)/commander.elf $(OP)/crt0.o $(O5M)/commander.o $(O5M)/vt.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(O5M)/commander.elf $@ --name Commander --group utilities --gui --icon apps/mc/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/locale.imp >/dev/null
$(O5M)/sessprog.mvx: $(O5MS)/sessprog.c $(OP)/crt0.o $(O2)/c.imp $(KB)/dos.h $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O5M)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O5M)/sessprog.o $<
	$(O2LD) -o $(O5M)/sessprog.elf $(OP)/crt0.o $(O5M)/sessprog.o $(OPIMP)
	python3 tools/mkmvx2.py $(O5M)/sessprog.elf $@ --name sessprog --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
$(O5M)/disk.img: $(O5MS)/mkimg.sh os/locale/keymaps/RU.kmap $(O5M)/term.mvx $(O5M)/sessprog.mvx $(O5L)/lua.mvx $(O5S)/sh.mvx $(CMDMVX) $(wildcard fonts/*.mvf) $(RUCATS) tests/l10n/add_ru.sh
	$(O5MS)/mkimg.sh $@ fonts $(O5M)/term.mvx $(O5M)/sessprog.mvx $(O5L)/lua.mvx $(O5S)/sh.mvx $(CMDMVX)
	@tests/l10n/add_ru.sh $@   # О6.3: the Russian texts (ru catalogs, lang = ru)
$(O5M)/o5term.mvx: $(O5MS)/termmain.c $(O3S)/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h ld/mvx.ld $(KB)/locale.h
	@mkdir -p $(O5M)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O5M)/termmain.o $(O5MS)/termmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O5M)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O5M)/o5term.elf $(KOBJ) $(O5M)/termmain.o $(O5M)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O5M)/o5term.elf $@ --cross $(CROSS) >/dev/null
o5term: $(O5M)/o5term.mvx $(O5M)/disk.img $(EMU) $(O5MS)/termcheck.py $(O4FS)/mvfdraw.py
	@$(O5MS)/run.sh $(O5M) $(EMU)
.PHONY: o5term

# О5.4 (correction 56): the library lua (id 9) of Lua 5.4.9 (sdk/lua, unchanged), its SDK headers, lua.mvx.
# The sources are checked against SHA256SUMS and copied to build/o5lua/src with our luaconf.h
# (tools/mkluaconf.sh: the ABI first, then Lua's file with LUAI_MAXSTACK changed). The library and the SDK
# get the same file.
O5L := $(ROOT)/build/o5lua
O5LS := tests/o5lua
LUAORIG := lua/src
LUASRC := $(O5L)/src
LUASTACK ?= 147456
LUAOBJ := $(patsubst $(LUAORIG)/%.c,$(O5L)/obj/%.o,$(filter-out $(LUAORIG)/lua.c $(LUAORIG)/luac.c,$(wildcard $(LUAORIG)/*.c))) $(O5L)/obj/mvlua.o
LUAFLAGS = $(OSCFLAGS) -Wno-sign-compare -Ios/include -iquote $(KB) -I$(LUASRC) -include os/lua/mvlua.h   # $(KB) by "": its locale.h (the library) is not <locale.h>
$(LUASRC)/.ok: $(wildcard $(LUAORIG)/*) lua/SHA256SUMS tools/mkluaconf.sh
	tools/mkluaconf.sh lua $(LUASRC)
$(O5L)/obj/%.o: $(LUASRC)/.ok os/lua/mvlua.h
	@mkdir -p $(O5L)/obj
	$(CC) $(LUAFLAGS) -c -o $@ $(LUASRC)/$*.c
# О11.2: the OS's Lua modules (OS-API 86): the .def files marked luamod
LUAMODS := os/script/script.def
$(O5L)/luamods.h: $(LUAMODS) tools/luamods.py
	@mkdir -p $(O5L)
	@python3 tools/luamods.py $@ $(LUAMODS) >/dev/null
$(O5L)/obj/mvlua.o: os/lua/mvlua.c os/lua/mvlua.h $(LUASRC)/.ok $(KB)/exec.h $(KB)/dos.h $(O5L)/luamods.h
	@mkdir -p $(O5L)/obj
	$(CC) $(LUAFLAGS) -iquote $(O5L) -c -o $@ $<
$(O5L)/lua.def: tools/luatable.py $(LUASRC)/.ok os/lib/lua.lock
	@mkdir -p $(O5L)/tab
	python3 tools/luatable.py $(LUASRC) $@ --lock os/lib/lua.lock >/dev/null
$(O5L)/tab/lua.imp: $(O5L)/lua.def tools/mklib.py
	@python3 tools/mklib.py $< $(O5L)/tab --lock os/lib/lua.lock >/dev/null
# no writable data (one copy for every process), then the library
$(O5L)/lualib.mvx: $(O5L)/tab/lua.imp $(LUAOBJ) $(O2)/c.imp tools/mkmvx2.py ld/os_mvx2.ld
	$(CC) $(ARCH) -Ios/include -c -o $(O5L)/lua_table.o $(O5L)/tab/lua_table.S
	$(O2LD) -e 0 -o $(O5L)/lualib.elf $(O5L)/lua_table.o $(LUAOBJ) $(O2)/c_imports.ld $(KB)/exec_imports.ld $(KB)/dos_imports.ld
	@$(CROSS)size -A $(O5L)/lualib.elf | awk '$$1 ~ /^\.(data|bss|sdata|sbss)/ && $$2 > 0 { print "lua: writable data in " $$1 ": " $$2 " bytes"; bad = 1 } END { exit bad }'
	python3 tools/mkmvx2.py $(O5L)/lualib.elf $@ --lib 9 --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --name lua --cross $(CROSS) >/dev/null
# the SDK: Lua's headers and the same luaconf.h
$(KB)/lua/luaconf.h: $(LUASRC)/.ok
	@mkdir -p $(KB)/lua
	cp $(LUASRC)/lua.h $(LUASRC)/lauxlib.h $(LUASRC)/lualib.h $(LUASRC)/luaconf.h $(KB)/lua/
$(O5L)/lua.mvx: $(LUASRC)/.ok os/lua/luaprog.c os/lua/luabreak.c os/lua/luabreak.h os/lua/mvlua.h $(O5L)/tab/lua.imp $(KB)/lua/luaconf.h $(OP)/crt0.o $(O2)/c.imp tools/mkmvx2.py ld/os_mvx2.ld
	$(CC) $(LUAFLAGS) -DMVLUA_PROG -c -o $(O5L)/lua_c.o $(LUASRC)/lua.c   # not luamain.o: the test kernel o5lua.mvx has that one
	$(CC) $(LUAFLAGS) -c -o $(O5L)/luaprog.o os/lua/luaprog.c
	$(CC) $(LUAFLAGS) -c -o $(O5L)/luabreak.o os/lua/luabreak.c
	$(O2LD) -o $(O5L)/lua.elf $(OP)/crt0.o $(O5L)/lua_c.o $(O5L)/luaprog.o $(O5L)/luabreak.o $(OPIMP) $(O5L)/tab/lua_imports.ld
	python3 tools/mkmvx2.py $(O5L)/lua.elf $@ --name lua --stack $(LUASTACK) --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(O5L)/tab/lua.imp >/dev/null
lualib: $(O5L)/lualib.mvx $(O5L)/lua.mvx
.PHONY: lualib
$(O5L)/pack.pak: $(O2)/c.mvx $(O5L)/lualib.mvx tools/mkpack.py
	python3 tools/mkpack.py $@ c.lib=$(O2)/c.mvx lua.lib=$(O5L)/lualib.mvx >/dev/null
$(O5L)/disk.img: $(O5LS)/mkimg.sh $(O5L)/lua.mvx $(O5LS)/smoke.lua $(O5LS)/deep.lua $(O5LS)/cost.lua $(O5LS)/mini.lua $(O5LS)/lib/mvtest.lua $(O5S)/sh.mvx $(O5S)/tool.mvx
	$(O5LS)/mkimg.sh $@ $(O5L)/lua.mvx $(O5LS) $(O5S)/sh.mvx $(O5S)/tool.mvx
$(O5L)/o5lua.mvx: $(O5LS)/luamain.c $(O3S)/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) ld/mvx.ld
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O5L)/luamain.o $(O5LS)/luamain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O5L)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O5L)/o5lua.elf $(KOBJ) $(O5L)/luamain.o $(O5L)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O5L)/o5lua.elf $@ --cross $(CROSS) >/dev/null
$(O5L)/suite.mvx: $(O5LS)/suitemain.c $(O3S)/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) ld/mvx.ld
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O5L)/suitemain.o $(O5LS)/suitemain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O5L)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O5L)/suite.elf $(KOBJ) $(O5L)/suitemain.o $(O5L)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O5L)/suite.elf $@ --cross $(CROSS) >/dev/null
o5lua: $(O5L)/o5lua.mvx $(O5L)/disk.img $(O5L)/suite.mvx $(EMU) $(O5LS)/suite.sh $(O5LS)/suite.txt
	@$(O5LS)/luatable.sh $(LUASRC)
	@$(O5LS)/run.sh $(O5L) $(EMU) "$(MAKE) -s lua-mut"
	@$(O5LS)/suite.sh $(O5L) $(EMU) $(O5LS)/suite.txt o5lua-suite
# lua-mut: lua.mvx with LUA_MUT_SRC (a broken os/lua/LUA_MUT.c: luaprog or luabreak) into LUA_MUT_OUT.mvx (tests/o5lua/run.sh)
lua-mut:
	$(CC) $(LUAFLAGS) -w -Ios/lua -c -o $(LUA_MUT_OUT).o $(LUA_MUT_SRC)
	$(O2LD) -o $(LUA_MUT_OUT).elf $(OP)/crt0.o $(O5L)/lua_c.o $(filter-out $(O5L)/$(LUA_MUT).o,$(O5L)/luaprog.o $(O5L)/luabreak.o) $(LUA_MUT_OUT).o $(OPIMP) $(O5L)/tab/lua_imports.ld
	python3 tools/mkmvx2.py $(LUA_MUT_OUT).elf $(LUA_MUT_OUT).mvx --name lua --stack $(LUASTACK) --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(O5L)/tab/lua.imp >/dev/null
.PHONY: lua-mut
# О5.5: sh.mvx, the shell (apps/sh)
SHAPP := apps/sh
SHOBJ := $(addprefix $(O5S)/,sh.o parse.o expand.o glob.o edit.o)
$(O5S)/%.o: $(SHAPP)/%.c $(SHAPP)/sh.h $(SHAPP)/edit.h $(KB)/dos.h $(KB)/exec.h
	@mkdir -p $(O5S)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(SHAPP) -c -o $@ $<
$(O5S)/sh.mvx: $(SHOBJ) $(OP)/crt0.o $(O2)/c.imp tools/mkmvx2.py ld/os_mvx2.ld
	$(O2LD) -o $(O5S)/sh.elf $(OP)/crt0.o $(SHOBJ) $(OPIMP)
	python3 tools/mkmvx2.py $(O5S)/sh.elf $@ --name sh --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
shmvx: $(O5S)/sh.mvx
.PHONY: shmvx
O5SS := tests/o5sh
$(O5S)/tool.mvx: $(O5SS)/tool.c $(OP)/crt0.o $(O2)/c.imp $(KB)/dos.h $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O5S)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O5S)/tool.o $<
	$(O2LD) -o $(O5S)/tool.elf $(OP)/crt0.o $(O5S)/tool.o $(OPIMP)
	python3 tools/mkmvx2.py $(O5S)/tool.elf $@ --name tool --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
$(O5S)/disk.img: $(O5SS)/mkimg.sh $(O5S)/sh.mvx $(O5S)/tool.mvx
	$(O5SS)/mkimg.sh $@ $(O5S)/sh.mvx $(O5S)/tool.mvx
$(O5S)/o5sh.mvx: $(O5SS)/shmain.c $(O3S)/blobs.S $(O3)/pack.pak $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O5S)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O5S)/shmain.o $(O5SS)/shmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O3)/pack.pak"' -c -o $(O5S)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O5S)/o5sh.elf $(KOBJ) $(O5S)/shmain.o $(O5S)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O5S)/o5sh.elf $@ --cross $(CROSS) >/dev/null
o5sh: $(O5S)/o5sh.mvx $(O5S)/disk.img $(EMU)
	@$(O5SS)/run.sh $(O5S) $(EMU)
.PHONY: o5sh
# О5.5 o5shlang: the shell's language on the PC (apps/sh parse / expand / glob), its mutants
o5shlang:
	@tests/o5sh/sh.sh $(ROOT)/build/o5sh
.PHONY: o5shlang
# О10.2 basic.mvx: the translator, the runtime, the dialogue (apps/basic) over the library lua (О11.2: and script)
O10 := $(ROOT)/build/o10basic
O10S := tests/o10basic
BASAPP := apps/basic
BASOBJ := $(addprefix $(O10)/,lex.o tr.o rt.o repl.o sys_mv.o main.o luabreak.o basui.o)
MVSCRIPT_H := os/script/mvscript.h os/script/msb.h os/script/lmv.h os/script/lmv_int.h os/script/msb_mv.h os/script/mmod.h
$(O10)/%.o: $(BASAPP)/%.c $(BASAPP)/basic.h $(MVSCRIPT_H) $(KB)/lua/luaconf.h $(KB)/dos.h $(KB)/exec.h $(KB)/locale.h os/include/l10n.h os/include/theme.h
	@mkdir -p $(O10)
	$(CC) $(OSCFLAGS) -Wno-sign-compare -Ios/include -I$(KB) -I$(KB)/lua -I$(BASAPP) -Ios/lua -Ios/script -c -o $@ $<
$(O10)/sys_mv.o: os/lua/luabreak.h
# О10.3 os/script: mvscript (windows for scripts), its machine, the Lua module mv; О11.2: the library script (id 16,
# pack script.lib, OS-API 86): its one slot luaopen_mv; no writable data (the state is the process's)
O11 := $(ROOT)/build/o11lua
SCRIPTOBJ := $(addprefix $(O11)/,mvscript.o lmv.o lmvl.o msb_mv.o msb_sys.o msb_snd.o mmod.o)
SCRIPTIMP := $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/net_imports.ld $(O5L)/tab/lua_imports.ld
SCRIPTIMPS := --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/net.imp --imp $(O5L)/tab/lua.imp
$(O11)/%.o: os/script/%.c $(MVSCRIPT_H) $(KB)/lua/luaconf.h $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h
	@mkdir -p $(O11)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(KB)/lua -Ios/script -c -o $@ $<
$(O11)/msb_snd.o: $(KB)/snd.h $(KB)/dos.h
$(O11)/msb_sys.o: $(KB)/snd.h $(KB)/dos.h $(KB)/net.h
# О10.4 PLAY; О11.2: micromod with its state in struct mm (os/script/mmod.c, tools/mkmmod.py)
$(O11)/mmod.o: os/script/mmod.c os/script/mmod.h
	@mkdir -p $(O11)
	$(CC) $(OSCFLAGS) -w -c -o $@ $<
$(O11)/tab/script.imp: os/script/script.def os/lib/script.lock tools/mklib.py
	@mkdir -p $(O11)/tab
	@python3 tools/mklib.py $< $(O11)/tab --lock os/lib/script.lock >/dev/null
# SCRIPT_SRC / SCRIPT_OBJ: a mutant's source for that object (tests/o10ui/run.sh: script-mut)
$(O11)/scriptlib.mvx: $(O11)/tab/script.imp $(SCRIPTOBJ) $(O5L)/tab/lua.imp $(O2)/c.imp tools/mkmvx2.py ld/os_mvx2.ld
	$(CC) $(ARCH) -Ios/include -c -o $(O11)/script_table.o $(O11)/tab/script_table.S
	$(O2LD) -e 0 -o $(O11)/scriptlib.elf $(O11)/script_table.o $(SCRIPTOBJ) $(O2)/c_imports.ld $(KB)/exec_imports.ld $(KB)/dos_imports.ld $(SCRIPTIMP)
	@$(CROSS)size -A $(O11)/scriptlib.elf | awk '$$1 ~ /^\.(data|bss|sdata|sbss)/ && $$2 > 0 { print "script: writable data in " $$1 ": " $$2 " bytes"; bad = 1 } END { exit bad }'
	python3 tools/mkmvx2.py $(O11)/scriptlib.elf $@ --lib 16 --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp $(SCRIPTIMPS) --name script --cross $(CROSS) >/dev/null
scriptlib: $(O11)/scriptlib.mvx
.PHONY: scriptlib
# the pack of the О10 / О11 tests: c, lua, script
$(O10)/pack.pak: $(O2)/c.mvx $(O5L)/lualib.mvx $(O11)/scriptlib.mvx tools/mkpack.py
	@mkdir -p $(O10)
	python3 tools/mkpack.py $@ c.lib=$(O2)/c.mvx lua.lib=$(O5L)/lualib.mvx script.lib=$(O11)/scriptlib.mvx >/dev/null
# script-mut: o10ui's test kernel with a library script built from SCRIPT_SRC (a broken copy of os/script/SCRIPT_OBJ's
# source) in its pack, into SCRIPT_OUT.mvx (tests/o10ui/run.sh)
script-mut: $(O10)/o10ui.mvx
	$(CC) $(OSCFLAGS) -w -Ios/include -I$(KB) -I$(KB)/lua -iquote os/script -c -o $(SCRIPT_OUT).o $(SCRIPT_SRC)
	$(O2LD) -e 0 -o $(SCRIPT_OUT)_lib.elf $(O11)/script_table.o $(filter-out $(O11)/$(SCRIPT_OBJ),$(SCRIPTOBJ)) $(SCRIPT_OUT).o $(O2)/c_imports.ld $(KB)/exec_imports.ld $(KB)/dos_imports.ld $(SCRIPTIMP)
	@$(CROSS)size -A $(SCRIPT_OUT)_lib.elf | awk '$$1 ~ /^\.(data|bss|sdata|sbss)/ && $$2 > 0 { print "script: writable data in " $$1 ": " $$2 " bytes"; bad = 1 } END { exit bad }'
	python3 tools/mkmvx2.py $(SCRIPT_OUT)_lib.elf $(SCRIPT_OUT)_lib.mvx --lib 16 --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp $(SCRIPTIMPS) --name script --cross $(CROSS) >/dev/null
	python3 tools/mkpack.py $(SCRIPT_OUT).pak c.lib=$(O2)/c.mvx lua.lib=$(O5L)/lualib.mvx script.lib=$(SCRIPT_OUT)_lib.mvx >/dev/null
	$(CC) $(ARCH) -DO2_PACK='"$(SCRIPT_OUT).pak"' -c -o $(SCRIPT_OUT)_blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(SCRIPT_OUT).elf $(KOBJ) $(O10)/uimain.o $(SCRIPT_OUT)_blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(SCRIPT_OUT).elf $(SCRIPT_OUT).mvx --cross $(CROSS) >/dev/null
.PHONY: script-mut
# О11.2 o11lua: require "mv" loads the library script through lib lua's searcher (tests/o11lua), its mutants
O11S := tests/o11lua
$(O11)/disk.img: $(O11S)/mkimg.sh $(O5L)/lua.mvx
	@mkdir -p $(O11)
	$(O11S)/mkimg.sh $@ $(O5L)/lua.mvx
$(O11)/o11lua.mvx: $(O11S)/luamain.c $(O3S)/blobs.S $(O10)/pack.pak $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O11)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O11)/luamain.o $(O11S)/luamain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O10)/pack.pak"' -c -o $(O11)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O11)/o11lua.elf $(KOBJ) $(O11)/luamain.o $(O11)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O11)/o11lua.elf $@ --cross $(CROSS) >/dev/null
o11lua: $(O11)/o11lua.mvx $(O11)/disk.img $(EMU) $(O11S)/run.sh
	@$(O11S)/run.sh $(O11) $(EMU) $(O11)/o11lua.mvx $(O11)/disk.img "$(MAKE) -s -C $(CURDIR) lualib-mut"
.PHONY: o11lua
# lualib-mut: o11lua's test kernel with a lib lua whose mvlua.c is LUALIB_SRC, into LUALIB_OUT.mvx
lualib-mut: $(O11)/o11lua.mvx
	$(CC) $(LUAFLAGS) -w -Wno-error -iquote $(O5L) -iquote os/lua -c -o $(LUALIB_OUT)_mvlua.o $(LUALIB_SRC)
	$(O2LD) -e 0 -o $(LUALIB_OUT)_lib.elf $(O5L)/lua_table.o $(filter-out $(O5L)/obj/mvlua.o,$(LUAOBJ)) $(LUALIB_OUT)_mvlua.o $(O2)/c_imports.ld $(KB)/exec_imports.ld $(KB)/dos_imports.ld
	python3 tools/mkmvx2.py $(LUALIB_OUT)_lib.elf $(LUALIB_OUT)_lib.mvx --lib 9 --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --name lua --cross $(CROSS) >/dev/null
	python3 tools/mkpack.py $(LUALIB_OUT).pak c.lib=$(O2)/c.mvx lua.lib=$(LUALIB_OUT)_lib.mvx script.lib=$(O11)/scriptlib.mvx >/dev/null
	$(CC) $(ARCH) -DO2_PACK='"$(LUALIB_OUT).pak"' -c -o $(LUALIB_OUT)_blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(LUALIB_OUT).elf $(KOBJ) $(O11)/luamain.o $(LUALIB_OUT)_blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(LUALIB_OUT).elf $(LUALIB_OUT).mvx --cross $(CROSS) >/dev/null
.PHONY: lualib-mut
$(O10)/luabreak.o: os/lua/luabreak.c os/lua/luabreak.h $(KB)/lua/luaconf.h $(KB)/exec.h
	@mkdir -p $(O10)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(KB)/lua -Ios/lua -c -o $@ $<
$(O10)/basic.mvx: $(BASOBJ) $(O5L)/tab/lua.imp $(O11)/tab/script.imp $(OP)/crt0.o $(O2)/c.imp tools/mkmvx2.py ld/os_mvx2.ld
	$(O2LD) -o $(O10)/basic.elf $(OP)/crt0.o $(BASOBJ) $(OPIMP) $(O5L)/tab/lua_imports.ld $(KB)/locale_imports.ld $(O11)/tab/script_imports.ld
	python3 tools/mkmvx2.py $(O10)/basic.elf $@ --name basic --stack $(LUASTACK) --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(O5L)/tab/lua.imp --imp $(KB)/locale.imp --imp $(O11)/tab/script.imp >/dev/null
basicmvx: $(O10)/basic.mvx
.PHONY: basicmvx
$(O10)/disk.img: $(O10S)/mkimg.sh $(O10S)/noecho.py $(O10)/basic.mvx $(O5S)/sh.mvx $(wildcard tests/o10lang/cases/*) $(RUCATS) tests/l10n/add_ru.sh
	$(O10S)/mkimg.sh $@ $(O10)/basic.mvx $(O5S)/sh.mvx tests/o10lang/cases
	@tests/l10n/add_ru.sh $@
$(O10)/o10basic.mvx: $(O10S)/basmain.c $(O3S)/blobs.S $(O10)/pack.pak $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O10)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O10)/basmain.o $(O10S)/basmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O10)/pack.pak"' -c -o $(O10)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O10)/o10basic.elf $(KOBJ) $(O10)/basmain.o $(O10)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O10)/o10basic.elf $@ --cross $(CROSS) >/dev/null
o10basic: $(O10)/o10basic.mvx $(O10)/disk.img $(EMU) $(O10)/basic.mvx
	@$(O10S)/run.sh $(O10) $(EMU) "$(MAKE) -s basic-mut"
# basic-mut: basic.mvx from BAS_SRC (a broken sys_mv.c) into BAS_OUT.mvx, the other objects as built (tests/o10basic/run.sh)
basic-mut:
	$(CC) $(OSCFLAGS) -Wno-sign-compare -w -Ios/include -I$(KB) -I$(KB)/lua -iquote $(BASAPP) -Ios/lua -Ios/script -c -o $(BAS_OUT).o $(BAS_SRC)
	$(O2LD) -o $(BAS_OUT).elf $(OP)/crt0.o $(filter-out $(O10)/$(or $(BAS_OBJ),sys_mv.o),$(BASOBJ)) $(BAS_OUT).o $(OPIMP) $(O5L)/tab/lua_imports.ld $(KB)/locale_imports.ld $(O11)/tab/script_imports.ld
	python3 tools/mkmvx2.py $(BAS_OUT).elf $(BAS_OUT).mvx --name basic --stack $(LUASTACK) --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(O5L)/tab/lua.imp --imp $(KB)/locale.imp --imp $(O11)/tab/script.imp >/dev/null
.PHONY: basic-mut
.PHONY: o10basic
# О10.3 o10ui: windows from BASIC (os/script) in the emulator: the sketches' programs, frames, events, mutants of msb_mv.c
O10US := tests/o10ui
$(O10)/o10ui.mvx: $(O10US)/uimain.c $(O3S)/blobs.S $(O10)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O10)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O10)/uimain.o $(O10US)/uimain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O10)/pack.pak"' -c -o $(O10)/uiblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O10)/o10ui.elf $(KOBJ) $(O10)/uimain.o $(O10)/uiblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O10)/o10ui.elf $@ --cross $(CROSS) >/dev/null
o10ui: $(O10)/o10ui.mvx $(O10)/basic.mvx $(O4)/font.img $(EMU) os/wm/wm.c $(O10US)/mkimg.sh $(O10US)/mksnd.py $(O10US)/sndcheck.py tests/o7mod/mkmod.py $(O10US)/check.py $(O10US)/run.sh $(wildcard $(O10US)/*.bas) $(wildcard $(O10US)/*.csv) $(wildcard docs/sketches/o10-basic/*.bas) $(wildcard $(O10US)/ref/*)
	@$(O10US)/run.sh $(O10) $(EMU) $(O10)/o10ui.mvx $(O10)/basic.mvx $(O4)/font.img "$(MAKE) -s -C $(CURDIR) script-mut" \
		$(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" "$(KOBJ) $(O10)/uimain.o $(O10)/uiblobs.o" \
		"-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o10ui
# О10.1 o10lang: BASIC on the PC (apps/basic translator + runtime over a 32-bit-integer Lua), its mutants
o10lang:
	@tests/o10lang/run.sh $(ROOT)/build/o10lang
.PHONY: o10lang
# О11.4 o11ui: windows from Lua (lua.mvx, the library script) in the emulator: the sketches, frames, events
O11US := tests/o11ui
$(O11)/o11ui.mvx: $(O11US)/uimain.c $(O3S)/blobs.S $(O10)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O11)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O11)/uimain.o $(O11US)/uimain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O10)/pack.pak"' -c -o $(O11)/uiblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O11)/o11ui.elf $(KOBJ) $(O11)/uimain.o $(O11)/uiblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O11)/o11ui.elf $@ --cross $(CROSS) >/dev/null
o11ui: $(O11)/o11ui.mvx $(O5L)/lua.mvx $(O4)/font.img $(EMU) $(O11US)/mkimg.sh $(O11US)/check.py $(O11US)/run.sh $(wildcard $(O11US)/*.lua $(O11US)/*.bas) $(O5M)/term.mvx $(O10)/basic.mvx $(wildcard $(ROOT)/docs/sketches/o11-lua/*.lua) $(wildcard $(O11US)/ref/*)
	@$(O11US)/run.sh $(O11) $(EMU) $(O11)/o11ui.mvx $(O5L)/lua.mvx $(O4)/font.img $(O5M)/term.mvx $(O10)/basic.mvx "$(MAKE) -s -C $(CURDIR) term-mut"
# О11.5: a broken term.mvx (o11ui's mutants): TERM_SRC (a copy of term.c) -> TERM_OUT.mvx
term-mut: $(O5M)/term.mvx
	$(CC) $(OSCFLAGS) -w -Ios/include -I$(KB) -I$(TERMAPP) -c -o $(TERM_OUT).o $(TERM_SRC)
	$(O2LD) -o $(TERM_OUT).elf $(OP)/crt0.o $(TERM_OUT).o $(O5M)/vt.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(TERM_OUT).elf $(TERM_OUT).mvx --name Terminal --gui --icon $(TERMAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: term-mut o11ui
# О11.3 o11lang: Lua's module mv on the PC (os/script over o10lang's fake machine), its mutants
o11lang:
	@tests/o11lang/run.sh $(ROOT)/build/o11lang
.PHONY: o11lang
# О5.6: the commands (apps/cmd), a file each (the name in its header: ps shows it); o5cmdhost: those of them
# that are plain POSIX on the PC, their mutants; o5cmd: all in the emulator
$(O5C)/cmd.o $(O5C)/tree.o: $(O5C)/%.o: $(CMDAPP)/%.c $(CMDAPP)/cmd.h $(CMDAPP)/tree.h $(KB)/dos.h $(KB)/exec.h
	@mkdir -p $(O5C)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(CMDAPP) -c -o $@ $<
$(O5C)/ftpcore.o: $(FTPCORE) apps/common/ftpcore.h
	@mkdir -p $(O5C)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote apps/common -c -o $@ $<
$(O5C)/ftp.mvx: $(O5C)/ftpcore.o apps/common/ftpcore.h
# also defined below, for lib tls
BSSL := third_party/bearssl-7bea48e
BSSLB := $(ROOT)/build/bearssl
# О70.4 the SSH client's core
SSHCORE := apps/common/sshcore.c
$(O5C)/sshcore.o: $(SSHCORE) apps/common/sshcore.h
	@mkdir -p $(O5C)
	$(CC) $(OSCFLAGS) -iquote apps/common -I$(BSSL)/inc -c -o $@ $<
# О70.2 traceroute's module for the ZiFi32: trace.elf is kept (build.sh)
TRACEMOD := apps/tracemod
$(O5C)/traceelf.o: $(TRACEMOD)/traceelf.S $(TRACEMOD)/trace.elf
	@mkdir -p $(O5C)
	$(CC) $(ARCH) -DTRACE_ELF='"$(TRACEMOD)/trace.elf"' -c -o $@ $<
$(O5C)/traceroute.mvx: $(O5C)/traceelf.o
$(O5C)/ssh.mvx: $(O5C)/sshcore.o apps/common/sshcore.h $(BSSLB)/libbearssl.a $(KB)/exec.h
ifneq ($(SSH_OUT),)                                     # tests/o70ssh/mutants.sh: a mutant's ssh.c, its own directory
$(SSH_OUT).mvx: $(SSH_SRC)
	$(CC) $(OSCFLAGS) -w -Ios/include -I$(KB) -I$(CMDAPP) -iquote apps/common -I$(BSSL)/inc -c -o $(SSH_OUT).o $<
	$(O2LD) -o $(SSH_OUT).elf $(OP)/crt0.o $(SSH_OUT).o $(O5C)/cmd.o $(O5C)/sshcore.o $(BSSLB)/libbearssl.a $(OPIMP) $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(SSH_OUT).elf $@ --name ssh --stack 16384 --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/net.imp >/dev/null
endif
$(CMDMVX): $(O5C)/%.mvx: $(CMDAPP)/%.c $(O5C)/cmd.o $(O5C)/tree.o $(OP)/crt0.o $(O2)/c.imp tools/mkmvx2.py ld/os_mvx2.ld $(KB)/locale.h os/include/l10n.h os/include/theme.h $(KB)/net.h $(N1T)/tab/tls.imp
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(N1T)/tab -I$(CMDAPP) -iquote apps/common $(if $(filter $*,ssh),-I$(BSSL)/inc) -c -o $(O5C)/$*.o $<
	$(O2LD) -o $(O5C)/$*.elf $(OP)/crt0.o $(O5C)/$*.o $(O5C)/cmd.o $(if $(filter $*,$(CMDTREE)),$(O5C)/tree.o) $(if $(filter $*,ftp),$(O5C)/ftpcore.o) $(if $(filter $*,ssh),$(O5C)/sshcore.o $(BSSLB)/libbearssl.a) $(if $(filter $*,traceroute),$(O5C)/traceelf.o) $(OPIMP) $(if $(filter $*,$(CMDLOC)),$(KB)/locale_imports.ld) \
		$(if $(filter $*,$(CMDNET)),$(KB)/net_imports.ld) $(if $(filter $*,$(CMDTLS)),$(N1T)/tab/tls_imports.ld)
	python3 tools/mkmvx2.py $(O5C)/$*.elf $@ --name $* $(if $(filter $*,ssh),--stack 16384) --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp $(if $(filter $*,$(CMDLOC)),--imp $(KB)/locale.imp) \
		$(if $(filter $*,$(CMDNET)),--imp $(KB)/net.imp) $(if $(filter $*,$(CMDTLS)),--imp $(N1T)/tab/tls.imp) >/dev/null
# О18 Malvina Code (apps/mcode): code.mvx (in the image also as mcode.mvx), the shell's line editor and cmd.c with it;
# o18mcode: the test on the host (tests/o18mcode: a pty, the terminal's VT model, mutants of code.c / mtext.c)
MCODEAPP := apps/mcode
O18 := $(ROOT)/build/o18mcode
MCODESRC := $(MCODEAPP)/code.c $(MCODEAPP)/mtext.c $(MCODEAPP)/net.c $(MCODEAPP)/local.c $(MCODEAPP)/llm.c apps/sh/edit.c $(CMDAPP)/cmd.c   # О18.2: net.c (karabas.uk); О19: local.c + llm.c (its own model)
$(O18)/code.mvx: $(MCODESRC) $(MCODEAPP)/mcode.h $(MCODEAPP)/llm.h apps/sh/edit.h $(CMDAPP)/cmd.h $(OP)/crt0.o $(O2)/c.imp $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O18)/obj
	for f in $(MCODESRC); do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(MCODEAPP) -iquote apps/sh -iquote $(CMDAPP) -c -o $(O18)/obj/$$(basename $$f .c).o $$f || exit 1; done
	$(O2LD) -o $(O18)/code.elf $(OP)/crt0.o $(addprefix $(O18)/obj/,$(notdir $(MCODESRC:.c=.o))) $(OPIMP) $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(O18)/code.elf $@ --name code --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
mcodemvx: $(O18)/code.mvx
.PHONY: mcodemvx
o18mcode: $(O18)/code.mvx $(MCODESRC) $(MCODEAPP)/mcode.h $(MCODEAPP)/llm.h $(MCODEAPP)/ru.cat tests/o18mcode/run.sh tests/o18mcode/mcodetest.py tests/o18mcode/fakesrv.py tests/o18mcode/vtdump.c apps/term/vt.c tools/mkmvf.py
	@tests/o18mcode/run.sh $(O18)
.PHONY: o18mcode

# О21 o21games: the MG1 client of the games (apps/games/mg1.c, mgsess.c, mghttp.c) on the PC against
# tests/o21games/fakesrv.py, which first replays the protocol's transcripts (mg1/*.txt, the same as karabas-go-api's)
O21G := apps/games
o21games: tests/o21games/run.sh tests/o21games/mgtest.c tests/o21games/nettest.c $(O21G)/mgnet.c $(O21G)/mgnet.h tests/o21games/fakesrv.py tests/o21games/sync.sh $(wildcard tests/o21games/mg1/*.txt) $(O21G)/mg1.c $(O21G)/mg1.h $(O21G)/mgsess.c $(O21G)/mgsess.h $(O21G)/mghttp.c $(O21G)/mghttp.h
	@tests/o21games/run.sh $(ROOT)/build/o21games
.PHONY: o21games

SHIPSAPP := apps/ships
$(O5C)/curl.mvx: $(CMDAPP)/wget.c         # Н1.6: curl.c, nslookup.c include them
$(O5C)/nslookup.mvx: $(CMDAPP)/host.c
cmdmvx: $(CMDMVX)
.PHONY: cmdmvx
o5cmdhost:
	@$(O5CS)/cmd.sh $(O5C)
.PHONY: o5cmdhost
$(O5C)/disk.img: $(O5CS)/mkimg.sh $(O5S)/sh.mvx $(O5S)/tool.mvx $(CMDMVX)
	$(O5CS)/mkimg.sh $@ $(O5S)/sh.mvx $(O5S)/tool.mvx $(CMDMVX)
$(O5C)/o5cmd.mvx: $(O5CS)/cmdmain.c $(O3S)/blobs.S $(O3)/pack.pak $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O5C)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O5C)/cmdmain.o $(O5CS)/cmdmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O3)/pack.pak"' -c -o $(O5C)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O5C)/o5cmd.elf $(KOBJ) $(O5C)/cmdmain.o $(O5C)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O5C)/o5cmd.elf $@ --cross $(CROSS) >/dev/null
# the board's build (tests/o5demo/mk_o5_img.sh): nothing under "/" (the board has /sd2, the user's card)
$(O5C)/o5cmd_board.mvx: $(O5CS)/cmdmain.c $(O3S)/blobs.S $(O3)/pack.pak $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O5C)
	$(CC) $(KCFLAGS) -DO5_BOARD -Ios/exec -c -o $(O5C)/cmdmain_board.o $(O5CS)/cmdmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O3)/pack.pak"' -c -o $(O5C)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O5C)/o5cmd_board.elf $(KOBJ) $(O5C)/cmdmain_board.o $(O5C)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O5C)/o5cmd_board.elf $@ --cross $(CROSS) >/dev/null
# О5.8 o5demo: the terminal to use on the board (no checks); tests/o5demo/mk_o5_img.sh makes the SD images
$(O5C)/o5demo.mvx: tests/o5demo/demomain.c $(O3S)/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O5C)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O5C)/demomain.o tests/o5demo/demomain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O5C)/demoblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O5C)/o5demo.elf $(KOBJ) $(O5C)/demomain.o $(O5C)/demoblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O5C)/o5demo.elf $@ --cross $(CROSS) >/dev/null
o5cmd: $(O5C)/o5cmd.mvx $(O5C)/disk.img $(EMU)
	@$(O5CS)/run.sh $(O5C) $(EMU)
.PHONY: o5cmd
# the long files too (a minute on the PC): on request, not in make check
o5luafull: $(O5L)/suite.mvx $(O5L)/lua.mvx $(EMU) $(O5LS)/suite.sh $(O5LS)/suite_full.txt
	@$(O5LS)/suite.sh $(O5L) $(EMU) $(O5LS)/suite_full.txt o5lua-full
.PHONY: o5luafull
.PHONY: o5lua
# o5pty (О5.2): terminals: the line discipline in one process, programs on the slave end
O5T := $(ROOT)/build/o5pty
O5TS := tests/o5pty
$(O5T)/ttyprog.mvx: $(O5TS)/ttyprog.c $(OP)/crt0.o $(O2)/c.imp $(KB)/dos.h $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O5T)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O5T)/ttyprog.o $<
	$(O2LD) -o $(O5T)/ttyprog.elf $(OP)/crt0.o $(O5T)/ttyprog.o $(OPIMP)
	python3 tools/mkmvx2.py $(O5T)/ttyprog.elf $@ --name ttyprog --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
$(O5T)/disk.img: $(O5TS)/mkimg.sh $(O5T)/ttyprog.mvx
	$(O5TS)/mkimg.sh $@ $(O5T)/ttyprog.mvx
$(O5T)/o5pty.mvx: $(O5TS)/ptymain.c $(O3S)/blobs.S $(O3)/pack.pak $(KOBJ) $(KHDR) $(DOSHDR) ld/mvx.ld
	@mkdir -p $(O5T)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(O5T)/ptymain.o $(O5TS)/ptymain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O3)/pack.pak"' -c -o $(O5T)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O5T)/o5pty.elf $(KOBJ) $(O5T)/ptymain.o $(O5T)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O5T)/o5pty.elf $@ --cross $(CROSS) >/dev/null
o5pty: $(O5T)/o5pty.mvx $(O5T)/disk.img $(EMU)
	@tests/o5pty/run.sh $(O5T) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -I$(O2)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O5T)/ptymain.o $(O5T)/blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o5pty
# o5pipe (О5.1): pipes in one process, between threads and the shell's way between programs
O5P := $(ROOT)/build/o5pipe
O5PS := tests/o5pipe
$(O5P)/pipeprog.mvx: $(O5PS)/pipeprog.c $(OP)/crt0.o $(O2)/c.imp $(KB)/dos.h $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O5P)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O5P)/pipeprog.o $<
	$(O2LD) -o $(O5P)/pipeprog.elf $(OP)/crt0.o $(O5P)/pipeprog.o $(OPIMP)
	python3 tools/mkmvx2.py $(O5P)/pipeprog.elf $@ --name pipeprog --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp >/dev/null
$(O5P)/disk.img: $(O5PS)/mkimg.sh $(O5P)/pipeprog.mvx
	$(O5PS)/mkimg.sh $@ $(O5P)/pipeprog.mvx
$(O5P)/o5pipe.mvx: $(O5PS)/pipemain.c $(O3S)/blobs.S $(O3)/pack.pak $(KOBJ) $(KHDR) $(DOSHDR) ld/mvx.ld
	@mkdir -p $(O5P)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(O5P)/pipemain.o $(O5PS)/pipemain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O3)/pack.pak"' -c -o $(O5P)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O5P)/o5pipe.elf $(KOBJ) $(O5P)/pipemain.o $(O5P)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O5P)/o5pipe.elf $@ --cross $(CROSS) >/dev/null
o5pipe: $(O5P)/o5pipe.mvx $(O5P)/disk.img $(EMU)
	@tests/o5pipe/run.sh $(O5P) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -I$(O2)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O5P)/pipemain.o $(O5P)/blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o5pipe
# Н1.2 n1sock: the net task (os/net/net.c) and sockets (os/exec/stream.c) against the emulator's ESP8266 and servers
# on the PC; a program on the BSD calls (os/libc/sock.c); again with "busy p..." from the module
N1S := $(ROOT)/build/n1sock
N1SS := tests/n1sock
$(N1S)/sockprog.mvx: $(N1SS)/sockprog.c $(OP)/crt0.o $(O2)/c.imp $(KB)/net.h $(KB)/exec.h $(KB)/dos.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(N1S)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(N1S)/sockprog.o $<
	$(O2LD) -o $(N1S)/sockprog.elf $(OP)/crt0.o $(N1S)/sockprog.o $(OPIMP) $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(N1S)/sockprog.elf $@ --name sockprog --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/net.imp >/dev/null
$(N1S)/disk.img: $(N1SS)/mkimg.sh $(N1S)/sockprog.mvx
	$(N1SS)/mkimg.sh $@ $(N1S)/sockprog.mvx
$(N1S)/n1sock.mvx: $(N1SS)/sockmain.c $(O3S)/blobs.S $(O3)/pack.pak $(KOBJ) $(KHDR) $(DOSHDR) $(KB)/net.h os/exec/sock.h ld/mvx.ld
	@mkdir -p $(N1S)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(N1S)/sockmain.o $(N1SS)/sockmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O3)/pack.pak"' -c -o $(N1S)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(N1S)/n1sock.elf $(KOBJ) $(N1S)/sockmain.o $(N1S)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(N1S)/n1sock.elf $@ --cross $(CROSS) >/dev/null
# Н1.2 board: netcheck.mvx (tests/n1board) for /System/Bin of the o6demo image (tests/n1board/mk_n1_img.sh)
$(N1S)/netcheck.mvx: tests/n1board/netcheck.c $(OP)/crt0.o $(O2)/c.imp $(KB)/net.h $(KB)/exec.h $(KB)/dos.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(N1S)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(N1S)/netcheck.o $<
	$(O2LD) -o $(N1S)/netcheck.elf $(OP)/crt0.o $(N1S)/netcheck.o $(OPIMP) $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(N1S)/netcheck.elf $@ --name netcheck --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/net.imp >/dev/null
n1sock: $(N1S)/n1sock.mvx $(N1S)/disk.img $(EMU) $(N1SS)/run.sh $(N1SS)/servers.py
	@$(N1SS)/run.sh $(N1S) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -I$(O2)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(N1S)/sockmain.o $(N1S)/blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: n1sock
# Н1.4 n1zifi: the ZiFi32 driver of the net task and mv_net_fetch against the emulator's ZiFi32 and servers on the PC
N1Z := $(ROOT)/build/n1zifi
N1ZS := tests/n1zifi
$(N1Z)/disk.img: $(N1ZS)/mkimg.sh
	@mkdir -p $(N1Z)
	$(N1ZS)/mkimg.sh $@
$(N1Z)/n1zifi.mvx: $(N1ZS)/zifimain.c $(O3S)/blobs.S $(O3)/pack.pak $(KOBJ) $(KHDR) $(DOSHDR) $(KB)/net.h os/exec/sock.h ld/mvx.ld
	@mkdir -p $(N1Z)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(N1Z)/zifimain.o $(N1ZS)/zifimain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O3)/pack.pak"' -c -o $(N1Z)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(N1Z)/n1zifi.elf $(KOBJ) $(N1Z)/zifimain.o $(N1Z)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(N1Z)/n1zifi.elf $@ --cross $(CROSS) >/dev/null
n1zifi: $(N1Z)/n1zifi.mvx $(N1Z)/disk.img $(EMU) $(N1ZS)/run.sh $(N1ZS)/servers.py
	@$(N1ZS)/run.sh $(N1Z) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -I$(O2)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(N1Z)/zifimain.o $(N1Z)/blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: n1zifi
# О70 o70mod: a program's module in the ZiFi32 (mv_net_module, OS-API 104) against the emulator's and modsrv.py on the PC
O70M := tests/o70mod
$(N1Z)/o70mod.mvx: $(O70M)/modmain.c $(N1Z)/n1zifi.mvx $(KOBJ) $(KHDR) $(DOSHDR) $(KB)/net.h os/exec/sock.h ld/mvx.ld
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(N1Z)/modmain.o $(O70M)/modmain.c
	$(LD) $(LDFLAGS) -o $(N1Z)/o70mod.elf $(KOBJ) $(N1Z)/modmain.o $(N1Z)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(N1Z)/o70mod.elf $@ --cross $(CROSS) >/dev/null
o70mod: $(N1Z)/o70mod.mvx $(N1Z)/disk.img $(EMU) $(wildcard $(O70M)/*)
	@$(O70M)/run.sh $(N1Z) $(N1Z)/disk.img $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -I$(O2)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(N1Z)/modmain.o $(N1Z)/blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o70mod
# О70.2 o70trace: traceroute, its module built for the PC (a made up net); trace.elf looked at
O70T := tests/o70trace
$(N1Z)/o70trace.mvx: $(O70T)/tracemain.c $(N1Z)/n1zifi.mvx $(KOBJ) $(KHDR) $(DOSHDR) $(KB)/net.h ld/mvx.ld
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(N1Z)/tracemain.o $(O70T)/tracemain.c
	$(LD) $(LDFLAGS) -o $(N1Z)/o70trace.elf $(KOBJ) $(N1Z)/tracemain.o $(N1Z)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(N1Z)/o70trace.elf $@ --cross $(CROSS) >/dev/null
o70trace: $(N1Z)/o70trace.mvx $(N1Z)/disk.img $(EMU) $(O5C)/traceroute.mvx $(wildcard $(O70T)/* $(TRACEMOD)/*)
	@$(O70T)/run.sh $(N1Z) $(N1Z)/disk.img $(EMU) $(O5C)/traceroute.mvx
.PHONY: o70trace
# О72 o72telega: the gateway's part of «Телега» on the PC (tools/gate/tg.py, a made-up Telegram)
o72telega: $(O4)/o72telega.mvx $(O4)/telega.mvx $(O4)/view.mvx $(O4)/font.img $(O3)/sd2a.img $(EMU) apps/telega/ru.cat tests/o65news/newscheck.py $(wildcard tests/o72telega/* tests/o72telega/ref/* ../tools/gate/*.py)
	@tests/o72telega/run.sh $(O4) $(EMU) "$(MAKE) -s -C $(CURDIR) telega-mut" $(O4)/font.img $(O3)/sd2a.img
.PHONY: o72telega

# Н2.2 n2play: the ZiFi32's sound of the net task (mv_net_play ...) against the emulator's ZiFi32 (its player, tracker,
# radio) and the HTTP server of n1zifi
N2P := $(ROOT)/build/n2play
N2PS := tests/n2play
$(N2P)/disk.img: $(N2PS)/mkimg.sh $(N2PS)/mkfiles.py
	@mkdir -p $(N2P)
	@$(N2PS)/mkimg.sh $@
$(N2P)/n2play.mvx: $(N2PS)/playmain.c $(O3S)/blobs.S $(O3)/pack.pak $(KOBJ) $(KHDR) $(DOSHDR) $(KB)/net.h os/exec/sock.h ld/mvx.ld
	@mkdir -p $(N2P)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(N2P)/playmain.o $(N2PS)/playmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O3)/pack.pak"' -c -o $(N2P)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(N2P)/n2play.elf $(KOBJ) $(N2P)/playmain.o $(N2P)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(N2P)/n2play.elf $@ --cross $(CROSS) >/dev/null
n2play: $(N2P)/n2play.mvx $(N2P)/disk.img $(EMU) $(N2PS)/run.sh $(N1ZS)/servers.py
	@$(N2PS)/run.sh $(N2P) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -I$(O2)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(N2P)/playmain.o $(N2P)/blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: n2play
# Н1.6 n16cmd: the network commands (apps/cmd) against servers on the PC: the pack c + tls, the image with them
N16 := $(ROOT)/build/n16cmd
N16S := tests/n16cmd
N16CMDS := ping host nslookup ifconfig wget curl nc telnet ftp date
$(N16)/disk.img: $(N16S)/mkimg.sh $(addprefix $(O5C)/,$(addsuffix .mvx,$(N16CMDS))) tools/mkta.py tests/n1tlsc/certs/ca-rsa.pem
	@mkdir -p $(N16)
	$(N16S)/mkimg.sh $@ $(addprefix $(O5C)/,$(addsuffix .mvx,$(N16CMDS)))
$(N16)/n16cmd.mvx: $(N16S)/cmdmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/net.h $(KB)/locale.h ld/mvx.ld
	@mkdir -p $(N16)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(N16)/cmdmain.o $(N16S)/cmdmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(N16)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(N16)/n16cmd.elf $(KOBJ) $(N16)/cmdmain.o $(N16)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(N16)/n16cmd.elf $@ --cross $(CROSS) >/dev/null
n16cmd: $(N16)/n16cmd.mvx $(N16)/disk.img $(EMU) $(N16S)/run.sh $(N16S)/servers.py
	@$(N16S)/run.sh $(N16) $(EMU) "$(MAKE)"
.PHONY: n16cmd

# Н1.6 n16irc: «Чат IRC» (IRC.mvx) on the fonts' disk against ircsrv.py on the PC; irccore.c on the PC (irchost.c)
N16IS := tests/n16irc
$(O4)/n16irc.mvx: $(N16IS)/ircmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/ircmain.o $(N16IS)/ircmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/ircblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/n16irc.elf $(KOBJ) $(O4)/ircmain.o $(O4)/ircblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/n16irc.elf $@ --cross $(CROSS) >/dev/null
n16irc: $(O4)/n16irc.mvx $(O4)/irc.mvx $(O4)/font.img $(EMU) apps/irc/ru.cat $(N16IS)/run.sh $(N16IS)/ircsrv.py $(N16IS)/irchost.c $(N16IS)/n16check.py $(wildcard $(N16IS)/ref/*)
	@$(N16IS)/run.sh $(O4) $(EMU) $(O4)/n16irc.mvx $(O4)/irc.mvx "$(MAKE) -s -C $(CURDIR) irc-mut" $(O4)/font.img
.PHONY: n16irc

# О37 o37burrow: «Норка» (Burrow.mvx) on the fonts' disk against bursrv.py on the PC; burrowcore.c on the PC (corehost.c)
O37BS := tests/o37burrow
$(O4)/o37burrow.mvx: $(O37BS)/burmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/burmain.o $(O37BS)/burmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/burblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o37burrow.elf $(KOBJ) $(O4)/burmain.o $(O4)/burblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o37burrow.elf $@ --cross $(CROSS) >/dev/null
o37burrow: $(O4)/o37burrow.mvx $(O4)/burrow.mvx $(O4)/font.img $(EMU) apps/burrow/ru.cat $(O37BS)/run.sh $(O37BS)/bursrv.py $(O37BS)/dom.py $(O37BS)/pages.py ../tools/gate/gate.py ../tools/gate/tiles.py ../tools/gate/chrome.py ../tools/gate/test_gate.py $(O37BS)/corehost.c $(O37BS)/o37check.py $(wildcard $(O37BS)/ref/*)
	@$(O37BS)/run.sh $(O4) $(EMU) $(O4)/o37burrow.mvx $(O4)/burrow.mvx "$(MAKE) -s -C $(CURDIR) burrow-mut" $(O4)/font.img
.PHONY: o37burrow
# О59 o59web: «Норка»'s web core (HTTP, charsets, HTML, rows) on the PC
o59web: apps/burrow/webcore.c apps/burrow/webcore.h apps/burrow/webtab.h tests/o59web/webhost.c tests/o59web/run.sh
	@mkdir -p $(O4) && tests/o59web/run.sh $(O4)
.PHONY: o59web
o59tiles: apps/burrow/tilecore.c apps/burrow/tilecore.h os/gfx/inflate.c os/gfx/inflate.h tests/o59tiles/tilehost.c tests/o59tiles/mkans.py tests/o37burrow/pages.py ../tools/gate/tiles.py tests/o59tiles/run.sh
	@mkdir -p $(O4) && tests/o59tiles/run.sh $(O4)
.PHONY: o59tiles
# О46 o46plasma: «Плазма» (Plasma.mvx) on the fonts' disk against platosrv.py on the PC; platocore.c on the PC (platohost.c)
O46PS := tests/o46plasma
$(O4)/o46plasma.mvx: $(O46PS)/plamain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/plamain.o $(O46PS)/plamain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/plablobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o46plasma.elf $(KOBJ) $(O4)/plamain.o $(O4)/plablobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o46plasma.elf $@ --cross $(CROSS) >/dev/null
o46plasma: $(O4)/o46plasma.mvx $(O4)/plasma.mvx $(O4)/font.img $(EMU) apps/plasma/ru.cat $(O46PS)/run.sh $(O46PS)/platosrv.py $(O46PS)/platohost.c $(O46PS)/o46check.py $(wildcard $(O46PS)/ref/*)
	@$(O46PS)/run.sh $(O4) $(EMU) $(O4)/o46plasma.mvx $(O4)/plasma.mvx "$(MAKE) -s -C $(CURDIR) plasma-mut" $(O4)/font.img
.PHONY: o46plasma
# О46 o46videotex: «Видеотекс» (Videotex.mvx) against vdsrv.py on the PC; vdcore.c on the PC (vdhost.c)
O46VS := tests/o46videotex
$(O4)/o46videotex.mvx: $(O46VS)/vtmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/vtmain.o $(O46VS)/vtmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/vtblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o46videotex.elf $(KOBJ) $(O4)/vtmain.o $(O4)/vtblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o46videotex.elf $@ --cross $(CROSS) >/dev/null
o46videotex: $(O4)/o46videotex.mvx $(O4)/videotex.mvx $(O4)/font.img $(EMU) apps/videotex/ru.cat $(O46VS)/run.sh $(O46VS)/vdsrv.py tests/o46plasma/platosrv.py $(O46VS)/vdhost.c $(O46VS)/vtxcheck.py $(wildcard $(O46VS)/ref/*)
	@$(O46VS)/run.sh $(O4) $(EMU) $(O4)/o46videotex.mvx $(O4)/videotex.mvx "$(MAKE) -s -C $(CURDIR) videotex-mut" $(O4)/font.img
.PHONY: o46videotex
# О65 o65news: «Новости» (News.mvx) against newssrv.py on the PC, over HTTP and TLS; newscore.c (corehost.c) and the FujiNet layer (fujihost.c) on the PC
O65NS := tests/o65news
$(O4)/o65news.mvx: $(O65NS)/newsmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/newsmain.o $(O65NS)/newsmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/newsblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o65news.elf $(KOBJ) $(O4)/newsmain.o $(O4)/newsblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o65news.elf $@ --cross $(CROSS) >/dev/null
o65news: $(O4)/o65news.mvx $(O4)/news.mvx $(O4)/font.img $(EMU) apps/news/ru.cat $(O65NS)/run.sh $(O65NS)/newssrv.py $(O65NS)/newscheck.py $(O65NS)/corehost.c $(O65NS)/fujihost.c ext/fujinet/appkey.c tests/o46plasma/platosrv.py $(wildcard $(O65NS)/ref/*)
	@$(O65NS)/run.sh $(O4) $(EMU) $(O4)/o65news.mvx $(O4)/news.mvx "$(MAKE) -s -C $(CURDIR) news-mut" $(O4)/font.img
.PHONY: o65news
# О67 o67tnfs: «TNFS» (TNFS.mvx) against tnfssrv.py on the PC; tnfscore.c on the PC (corehost.c, core.sh)
O67T := tests/o67tnfs
$(O4)/o67tnfs.mvx: $(O67T)/tnfsmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o67main.o $(O67T)/tnfsmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/o67blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o67tnfs.elf $(KOBJ) $(O4)/o67main.o $(O4)/o67blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o67tnfs.elf $@ --cross $(CROSS) >/dev/null
o67tnfs: $(O4)/o67tnfs.mvx $(O4)/tnfs.mvx $(O4)/notepad.mvx $(O4)/font.img $(O3)/sd2a.img $(EMU) apps/tnfs/ru.cat tests/o65news/newscheck.py $(wildcard $(O67T)/* $(O67T)/ref/*)
	@$(O67T)/run.sh $(O4) $(EMU) "$(MAKE) -s -C $(CURDIR) tnfs-mut" $(O4)/font.img $(O3)/sd2a.img
.PHONY: o67tnfs
# О70 o70share: «Общий доступ» (Share.mvx) with the real server (its source built for the PC: host.cpp) and smbclient; sharecore.c on the PC
O70S := tests/o70share
$(O4)/o70smbhost: $(O70S)/mkhost.sh $(O70S)/host.cpp $(wildcard $(O70S)/host/*.h) $(SMB_ELF)
	@mkdir -p $(O4)
	nice -n 19 $(O70S)/mkhost.sh $@
$(O4)/o70share.mvx: $(O70S)/sharemain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o70main.o $(O70S)/sharemain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/o70blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o70share.elf $(KOBJ) $(O4)/o70main.o $(O4)/o70blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o70share.elf $@ --cross $(CROSS) >/dev/null
o70share: $(O4)/o70share.mvx $(O4)/share.mvx $(O4)/o70smbhost $(O4)/font.img $(O3)/sd2a.img $(EMU) apps/share/ru.cat tests/o65news/newscheck.py $(wildcard $(O70S)/*.* $(O70S)/ref/*)
	@$(O70S)/run.sh $(O4) $(EMU) "$(MAKE) -s -C $(CURDIR) share-mut" $(O4)/font.img $(O3)/sd2a.img
.PHONY: o70share
# О68 o68mail: «Почта» (Mail.mvx) against mailsrv.py on the PC, over TLS; mailcore.c on the PC (corehost.c, core.sh); by hand: dove.sh
O68T := tests/o68mail
$(O4)/o68mail.mvx: $(O68T)/mailmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o68main.o $(O68T)/mailmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/o68blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o68mail.elf $(KOBJ) $(O4)/o68main.o $(O4)/o68blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o68mail.elf $@ --cross $(CROSS) >/dev/null
o68mail: $(O4)/o68mail.mvx $(O4)/mail.mvx $(O4)/view.mvx $(O4)/burrow.mvx $(O4)/font.img $(O3)/sd2a.img $(EMU) apps/mail/ru.cat tests/o65news/newscheck.py $(wildcard $(O68T)/* $(O68T)/ref/*)
	@$(O68T)/run.sh $(O4) $(EMU) "$(MAKE) -s -C $(CURDIR) mail-mut" $(O4)/font.img $(O3)/sd2a.img
.PHONY: o68mail
# О72 o72telega: «Телега» (Telega.mvx) against the gateway itself with a made-up Telegram (telsrv.py); telegacore.c on the PC (corehost.c); the
# gateway's part (test_tg.py, test_tgnet.py): the rule above
O72T := tests/o72telega
$(O4)/o72telega.mvx: $(O72T)/telegamain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o72main.o $(O72T)/telegamain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/o72blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o72telega.elf $(KOBJ) $(O4)/o72main.o $(O4)/o72blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o72telega.elf $@ --cross $(CROSS) >/dev/null
# О67 o67zx: the ZX Spectrum's pictures in View.mvx; zxpic.c on the PC (zxhost.c, zxcheck.py)
O67Z := tests/o67zx
$(O4)/o67zx.mvx: $(O67Z)/zxmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o67zmain.o $(O67Z)/zxmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/o67zblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o67zx.elf $(KOBJ) $(O4)/o67zmain.o $(O4)/o67zblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o67zx.elf $@ --cross $(CROSS) >/dev/null
o67zx: $(O4)/o67zx.mvx $(O4)/view.mvx $(O4)/font.img $(EMU) apps/view/ru.cat apps/view/zxpic.c apps/view/zxpic.h tests/o65news/newscheck.py $(wildcard $(O67Z)/* $(O67Z)/ref/*)
	@$(O67Z)/run.sh $(O4) $(EMU) "$(MAKE) -s -C $(CURDIR) view-mut" $(O4)/font.img
.PHONY: o67zx
# О64 o64mesh: «Меш-чат»: meshcore.c on the PC against a real node's bytes (real.bin; real.sh, by hand, makes such nodes)
O64M := tests/o64mesh
$(O4)/o64usb.mvx: $(O64M)/usbmain.c apps/mesh/meshcore.c apps/mesh/meshcore.h $(KOBJ) $(KHDR) $(KB)/dos.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Iapps/mesh -c -o $(O4)/o64usbmain.o $(O64M)/usbmain.c
	$(CC) $(KCFLAGS) -Iapps/mesh -c -o $(O4)/o64core.o apps/mesh/meshcore.c
	$(LD) $(LDFLAGS) -o $(O4)/o64usb.elf $(KOBJ) $(O4)/o64usbmain.o $(O4)/o64core.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o64usb.elf $@ --cross $(CROSS) >/dev/null
$(O4)/o64win.mvx: $(O64M)/winmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o64winmain.o $(O64M)/winmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/o64blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o64win.elf $(KOBJ) $(O4)/o64winmain.o $(O4)/o64blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o64win.elf $@ --cross $(CROSS) >/dev/null
o64mesh: $(O4)/o64usb.mvx $(O4)/o64win.mvx $(O4)/mesh.mvx $(O4)/font.img $(O3)/sd2a.img $(EMU) apps/mesh/meshcore.c apps/mesh/meshcore.h apps/mesh/ru.cat $(wildcard $(O64M)/* $(O64M)/ref/*)
	@$(O64M)/run.sh $(CROSS) $(EMU) $(O4) "$(MAKE) -s -C $(CURDIR) mesh-mut" $(O4)/font.img $(O3)/sd2a.img
.PHONY: o64mesh
# О49 o49bbs: «BBS» (BBS.mvx) against bbssrv.py on the PC; bbscore.c on the PC (bbhost.c)
O49BS := tests/o49bbs
$(O4)/o49bbs.mvx: $(O49BS)/bbmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/bbmain.o $(O49BS)/bbmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/bbblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o49bbs.elf $(KOBJ) $(O4)/bbmain.o $(O4)/bbblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o49bbs.elf $@ --cross $(CROSS) >/dev/null
o49bbs: $(O4)/o49bbs.mvx $(O4)/bbs.mvx $(O4)/font.img $(O3)/sd2a.img $(EMU) apps/bbs/ru.cat $(O49BS)/run.sh $(O49BS)/bbssrv.py $(O49BS)/nappage.py tests/o46plasma/platosrv.py $(O49BS)/bbhost.c $(O49BS)/zmhost.c $(O49BS)/zmreal.c $(O49BS)/zmreal.py $(O49BS)/zmpy.py $(O49BS)/xfpy.py $(O49BS)/xfhost.c $(O49BS)/xfreal.c $(O49BS)/xfreal.py $(O49BS)/bbscheck.py $(wildcard $(O49BS)/ref/*)
	@$(O49BS)/run.sh $(O4) $(EMU) $(O4)/o49bbs.mvx $(O4)/bbs.mvx "$(MAKE) -s -C $(CURDIR) bbs-mut" $(O4)/font.img $(O3)/sd2a.img
.PHONY: o49bbs
# Н1.4 board: fetchcheck.mvx (tests/n1board) for /System/Bin of the board image (tests/n1board/mk_n1_img.sh)
$(N1Z)/fetchcheck.mvx: tests/n1board/fetchcheck.c $(OP)/crt0.o $(O2)/c.imp $(KB)/net.h $(KB)/exec.h $(KB)/dos.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(N1Z)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(N1Z)/fetchcheck.o $<
	$(O2LD) -o $(N1Z)/fetchcheck.elf $(OP)/crt0.o $(N1Z)/fetchcheck.o $(OPIMP) $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(N1Z)/fetchcheck.elf $@ --name fetchcheck --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/net.imp >/dev/null
# Н1.3: the library tls (id 15, pack tls.lib): os/tls/tls.c + BearSSL (third_party, unchanged; MUL15 = mulu.w in a
# copy of inner.h, os/tls/mkinner.sh). No system RNG, no system time: tls seeds and sets them.
BSSL := third_party/bearssl-7bea48e
BSSLB := $(ROOT)/build/bearssl
BSSLSRC := $(wildcard $(BSSL)/src/*/*.c)
BSSLOBJ := $(patsubst $(BSSL)/src/%.c,$(BSSLB)/o/%.o,$(BSSLSRC))
BSSLFLAGS := $(OSCFLAGS) -O2 -w -I$(BSSLB)/inc -I$(BSSL)/inc -I$(BSSL)/src -DBR_LOMUL=1 -DBR_USE_URANDOM=0 \
	-DBR_USE_GETENTROPY=0 -DBR_USE_UNIX_TIME=0 -DBR_USE_WIN32_RAND=0 -DBR_USE_WIN32_TIME=0 -DBR_RDRAND=0
$(BSSLB)/inc/inner.h: $(BSSL)/src/inner.h os/tls/mkinner.sh
	@mkdir -p $(BSSLB)/inc
	os/tls/mkinner.sh $< $@
$(BSSLB)/o/%.o: $(BSSL)/src/%.c $(BSSLB)/inc/inner.h
	@mkdir -p $(dir $@)
	@$(CC) $(BSSLFLAGS) -c -o $@ $<
$(BSSLB)/libbearssl.a: $(BSSLOBJ)
	@rm -f $@
	$(CROSS)ar rcs $@ $^
N1T := $(ROOT)/build/n1tlsc
$(N1T)/tab/tls.imp: os/lib/tls.def tools/mklib.py
	@mkdir -p $(N1T)/tab
	@python3 tools/mklib.py $< $(N1T)/tab >/dev/null
TLS_C ?= os/tls/tls.c   # tests/n1tlsc/run.sh: a mutant's copy (with N1T in a temporary directory)
$(N1T)/tls.o: $(TLS_C) os/include/os/tls_types.h $(N1T)/tab/tls.imp $(KB)/exec.h $(KB)/dos.h $(KB)/net.h
	$(CC) $(OSCFLAGS) -O2 $(if $(filter os/tls/tls.c,$(TLS_C)),-Werror,-w) -Wno-missing-field-initializers -Ios/include -I$(KB) -I$(N1T)/tab -I$(BSSL)/inc -c -o $@ $<
# no writable data (one copy for every process), then the library
$(N1T)/tlslib.mvx: $(N1T)/tls.o $(BSSLB)/libbearssl.a $(N1T)/tab/tls.imp $(O2)/c.imp tools/mkmvx2.py ld/os_mvx2.ld
	$(CC) $(ARCH) -Ios/include -c -o $(N1T)/tls_table.o $(N1T)/tab/tls_table.S
	$(O2LD) -e 0 -o $(N1T)/tlslib.elf $(N1T)/tls_table.o $(N1T)/tls.o $(BSSLB)/libbearssl.a $(O2)/c_imports.ld $(KB)/exec_imports.ld $(KB)/dos_imports.ld $(KB)/net_imports.ld
	@$(CROSS)size -A $(N1T)/tlslib.elf | awk '$$1 ~ /^\.(data|bss|sdata|sbss)/ && $$2 > 0 { print "tls: writable data in " $$1 ": " $$2 " bytes"; bad = 1 } END { exit bad }'
	python3 tools/mkmvx2.py $(N1T)/tlslib.elf $@ --lib 15 --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/net.imp --name tls --cross $(CROSS) >/dev/null
tlslib: $(N1T)/tlslib.mvx
.PHONY: tlslib
# Н1.3 n1tlsc: tls against TLS servers on the PC (tests/n1tlsc): the pack c + tls, the program tlsprog, the image
N1TS := tests/n1tlsc
$(N1T)/pack.pak: $(O2)/c.mvx $(N1T)/tlslib.mvx tools/mkpack.py
	python3 tools/mkpack.py $@ c.lib=$(O2)/c.mvx tls.lib=$(N1T)/tlslib.mvx >/dev/null
$(N1T)/tlsprog.mvx: $(N1TS)/tlsprog.c $(OP)/crt0.o $(O2)/c.imp $(N1T)/tab/tls.imp $(KB)/net.h $(KB)/exec.h $(KB)/dos.h tools/mkmvx2.py ld/os_mvx2.ld
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(N1T)/tab -c -o $(N1T)/tlsprog.o $<
	$(O2LD) -o $(N1T)/tlsprog.elf $(OP)/crt0.o $(N1T)/tlsprog.o $(OPIMP) $(KB)/net_imports.ld $(N1T)/tab/tls_imports.ld
	python3 tools/mkmvx2.py $(N1T)/tlsprog.elf $@ --name tlsprog --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/net.imp --imp $(N1T)/tab/tls.imp >/dev/null
$(N1T)/disk.img: $(N1TS)/mkimg.sh $(N1T)/tlsprog.mvx tools/mkta.py $(wildcard $(N1TS)/certs/*.pem)
	$(N1TS)/mkimg.sh $@ $(N1T)/tlsprog.mvx
$(N1T)/n1tlsc.mvx: $(N1TS)/tlsmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(DOSHDR) $(KB)/net.h ld/mvx.ld
	$(CC) $(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -c -o $(N1T)/tlsmain.o $(N1TS)/tlsmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(N1T)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(N1T)/n1tlsc.elf $(KOBJ) $(N1T)/tlsmain.o $(N1T)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(N1T)/n1tlsc.elf $@ --cross $(CROSS) >/dev/null
n1tlsc: $(N1T)/n1tlsc.mvx $(N1T)/disk.img $(EMU) $(N1TS)/run.sh $(N1TS)/tlsserv.py $(N1TS)/tacheck.py tools/mkta.py $(wildcard os/tls/certs/*.pem os/tls/certs/le/*.pem) $(BSSL)/SHA256SUMS
	@$(N1TS)/run.sh $(N1T) $(EMU) "$(MAKE)"
.PHONY: n1tlsc
# Н1.3 board: tlscheck.mvx (tests/n1board) for /System/Bin of the o6demo image (tests/n1board/mk_n1_img.sh)
$(N1T)/tlscheck.mvx: tests/n1board/tlscheck.c $(OP)/crt0.o $(O2)/c.imp $(N1T)/tab/tls.imp $(KB)/net.h $(KB)/exec.h $(KB)/dos.h tools/mkmvx2.py ld/os_mvx2.ld
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(N1T)/tab -c -o $(N1T)/tlscheck.o $<
	$(O2LD) -o $(N1T)/tlscheck.elf $(OP)/crt0.o $(N1T)/tlscheck.o $(OPIMP) $(KB)/net_imports.ld $(N1T)/tab/tls_imports.ld
	python3 tools/mkmvx2.py $(N1T)/tlscheck.elf $@ --name tlscheck --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/net.imp --imp $(N1T)/tab/tls.imp >/dev/null
o3fs: $(O3)/o3fs.mvx $(O3)/disk.img $(EMU)
	@chmod +x tests/o3fs/run.sh
	@tests/o3fs/run.sh $(O3) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/dos -I$(FATFS) -I$(O2)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O3)/fsmain.o $(O3)/blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o3fs
# programs link no helper of their own (libgcc, vbcc_rt: slots of c); PC-relative imports refused
importcheck: $(OP)/lt.mvx $(OP)/ltv.mvx tests/o2/importcheck.sh
	@tests/o2/importcheck.sh "$(O2LD)" $(OP) $(O2) $(KB) $(CROSS)
.PHONY: importcheck
.PHONY: o2proc
# О28: /disk/System/Power.mvx, switching off and the safe mode's window (apps/power; os/dos/pkg.c, the kernel's too); power-mut:
# from PW_SRC into PW_OUT.mvx (its mutants)
PWAPP := apps/power
PW_SRC ?= $(PWAPP)/power.c
PW_SYSUP ?= os/dos/sysup.c
PW_OUT ?= $(O4)/power
$(O4)/power.mvx: $(PWAPP)/power.c $(PWAPP)/icon.png os/dos/pkg.c os/dos/pkg.h os/dos/sysup.c os/dos/sysup.h os/include/os/sysslot.h $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/locale.h os/include/l10n.h os/include/theme.h $(KB)/exec.h $(KB)/dos.h tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s power-mut PW_SRC=$(PWAPP)/power.c PW_OUT=$(O4)/power
power-mut:
	@mkdir -p $(dir $(PW_OUT))
	$(CC) $(OSCFLAGS) -Wno-missing-field-initializers -Ios/include -I$(KB) -iquote $(PWAPP) -c -o $(PW_OUT).o $(PW_SRC)
	$(CC) $(OSCFLAGS) -Wno-missing-field-initializers -Ios/include -I$(KB) -c -o $(PW_OUT)_pkg.o os/dos/pkg.c
	$(CC) $(OSCFLAGS) -Wno-missing-field-initializers -Ios/include -I$(KB) -c -o $(PW_OUT)_sysup.o $(PW_SYSUP)
	$(O2LD) -o $(PW_OUT).elf $(OP)/crt0.o $(PW_OUT).o $(PW_OUT)_pkg.o $(PW_OUT)_sysup.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(PW_OUT).elf $(PW_OUT).mvx --name Power --gui --icon $(PWAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: power-mut
# О6.2 Files.mvx: the file manager (apps/files; ficons.h, icon.png: docs/sketches/o6_desk.py --icons, committed)
FILESAPP := apps/files
# О9.2: shared by Files and Malvina Commander
COMMONAPP := apps/common
FILESSRC := $(FILESAPP)/files.c $(FILESAPP)/icons.c $(COMMONAPP)/ops.c $(COMMONAPP)/copy.c $(COMMONAPP)/opens.c
$(O4)/files.mvx: $(FILESSRC) $(FILESAPP)/icons.h $(COMMONAPP)/icon32.h os/exec/mvx2info.c os/include/os/mvx2info.h $(FILESAPP)/files.h $(COMMONAPP)/fileops.h $(FILESAPP)/ficons.h $(FILESAPP)/icon.png $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/files/package.txt $(KB)/exec.h $(KB)/dos.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O4)/files
	for f in $(FILESSRC); do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(FILESAPP) -iquote $(COMMONAPP) -c -o $(O4)/files/$$(basename $$f .c).o $$f || exit 1; done
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O4)/files/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(O4)/files.elf $(OP)/crt0.o $(addprefix $(O4)/files/,$(notdir $(FILESSRC:.c=.o))) $(O4)/files/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(O4)/files.elf $@ --name Files --version "$(call PKGVER,files)" --gui --icon $(FILESAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
# О6.3 Settings.mvx: «Настройки» (apps/settings; sicons.h, icon.png: docs/sketches/o6_settings_pages.py --icons, committed)
SETAPP := apps/settings
$(O4)/settings.mvx: $(SETAPP)/settings.c apps/weather/wxcore.h apps/games/mghttp.c apps/games/mghttp.h $(SETAPP)/sicons.h $(SETAPP)/nicons.h $(SETAPP)/aicon.h $(SETAPP)/vicon.h $(SETAPP)/wicon.h os/wm/autostart.h $(KB)/net.h $(SETAPP)/icon.png os/exec/mvx2info.c os/include/os/mvx2info.h $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/settings/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O4)/settings
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(SETAPP) -iquote os/wm -iquote apps/weather -iquote apps/games -c -o $(O4)/settings/settings.o $(SETAPP)/settings.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O4)/settings/mvx2info.o os/exec/mvx2info.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote apps/games -c -o $(O4)/settings/mghttp.o apps/games/mghttp.c
	$(O2LD) -o $(O4)/settings.elf $(OP)/crt0.o $(O4)/settings/settings.o $(O4)/settings/mvx2info.o $(O4)/settings/mghttp.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(O4)/settings.elf $@ --name Settings --version "$(call PKGVER,settings)" --gui --icon $(SETAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
# Б1.1 Calculator.mvx: «Калькулятор» (apps/calc; calccore.c the numbers, built on the PC too: b1calc; icon.png:
# docs/sketches/b11_calc.py --icon A, committed); calc-mut: from CALC_SRC / CALCCORE_SRC into CALC_OUT.mvx
CALCAPP := apps/calc
CALC_SRC ?= $(CALCAPP)/calc.c
CALCCORE_SRC ?= $(CALCAPP)/calccore.c
CALC_OUT ?= $(O4)/calc
$(O4)/calc.mvx: $(CALCAPP)/calc.c $(CALCAPP)/calccore.c $(CALCAPP)/calccore.h $(CALCAPP)/icon.png $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/calculator/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s calc-mut CALC_SRC=$(CALCAPP)/calc.c CALCCORE_SRC=$(CALCAPP)/calccore.c CALC_OUT=$(O4)/calc
calc-mut:
	@mkdir -p $(CALC_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(CALCAPP) -c -o $(CALC_OUT).d/calc.o $(CALC_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(CALCAPP) -c -o $(CALC_OUT).d/calccore.o $(CALCCORE_SRC)
	$(O2LD) -o $(CALC_OUT).elf $(OP)/crt0.o $(CALC_OUT).d/calc.o $(CALC_OUT).d/calccore.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(CALC_OUT).elf $(CALC_OUT).mvx --name Calculator --version "$(call PKGVER,calculator)" --group utilities --gui --icon $(CALCAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: calc-mut
# Б1.3 Clock.mvx: «Часы» (apps/clock; clockcore.c: the stopwatch, the timer, the hands, built on the PC too: b1clock;
# clockart.h, clocksin.h: tools/mkclockart.py, committed; icon.png: icon A = tests/o4tab/clock.png); clock-mut: from
# CLOCK_SRC / CLOCKCORE_SRC into CLOCK_OUT.mvx. The О4 stub icon_clock.mvx stays (the desktop's tests show it).
CLOCKAPP := apps/clock
CLOCK_SRC ?= $(CLOCKAPP)/clock.c
CLOCKCORE_SRC ?= $(CLOCKAPP)/clockcore.c
CLOCK_OUT ?= $(O4)/clock
$(O4)/clock.mvx: $(CLOCKAPP)/clock.c $(CLOCKAPP)/clockcore.c $(CLOCKAPP)/clockcore.h $(CLOCKAPP)/clockart.h $(CLOCKAPP)/clocksin.h $(CLOCKAPP)/icon.png $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/clock/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s clock-mut CLOCK_SRC=$(CLOCKAPP)/clock.c CLOCKCORE_SRC=$(CLOCKAPP)/clockcore.c CLOCK_OUT=$(O4)/clock
clock-mut:
	@mkdir -p $(CLOCK_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(CLOCKAPP) -c -o $(CLOCK_OUT).d/clock.o $(CLOCK_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(CLOCKAPP) -c -o $(CLOCK_OUT).d/clockcore.o $(CLOCKCORE_SRC)
	$(O2LD) -o $(CLOCK_OUT).elf $(OP)/crt0.o $(CLOCK_OUT).d/clock.o $(CLOCK_OUT).d/clockcore.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(CLOCK_OUT).elf $(CLOCK_OUT).mvx --name Clock --version "$(call PKGVER,clock)" --group utilities --gui --icon $(CLOCKAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: clock-mut
# Б1.4 Paint.mvx: «Рисовалка» (apps/paint; paintcore.c: the tools as spans, the fill, BMP, the view's rows, built on the
# PC too: b1paint; paintart.h: tools/mkpaintart.py from the sketch's drawing, committed; icon.png: icon A =
# tests/o4tab/paint.png); paint-mut: from PAINT_SRC / PAINTCORE_SRC into PAINT_OUT.mvx. The О4 stub icon_paint.mvx stays
# (the desktop's tests show it).
PAINTAPP := apps/paint
PAINT_SRC ?= $(PAINTAPP)/paint.c
PAINTCORE_SRC ?= $(PAINTAPP)/paintcore.c
PAINT_OUT ?= $(O4)/paint
$(O4)/paint.mvx: $(PAINTAPP)/paint.c $(PAINTAPP)/paintcore.c $(PAINTAPP)/paintcore.h $(PAINTAPP)/paintart.h $(PAINTAPP)/icon.png $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/paint/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s paint-mut PAINT_SRC=$(PAINTAPP)/paint.c PAINTCORE_SRC=$(PAINTAPP)/paintcore.c PAINT_OUT=$(O4)/paint
paint-mut:
	@mkdir -p $(PAINT_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(PAINTAPP) -c -o $(PAINT_OUT).d/paint.o $(PAINT_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(PAINTAPP) -c -o $(PAINT_OUT).d/paintcore.o $(PAINTCORE_SRC)
	$(O2LD) -o $(PAINT_OUT).elf $(OP)/crt0.o $(PAINT_OUT).d/paint.o $(PAINT_OUT).d/paintcore.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(PAINT_OUT).elf $(PAINT_OUT).mvx --name Paint --version "$(call PKGVER,paint)" --opens "png bmp jpg jpeg:open" --group media --gui --icon $(PAINTAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: paint-mut
# Н1.6 IRC.mvx: «Чат IRC» (apps/irc; irccore.c: the protocol, the talks, built on the PC too: n16irc; the approved sketch
# docs/sketches/n16-irc.png); irc-mut: from IRC_SRC / IRCCORE_SRC into IRC_OUT.mvx (its mutants)
IRCAPP := apps/irc
IRC_SRC ?= $(IRCAPP)/irc.c
IRCCORE_SRC ?= $(IRCAPP)/irccore.c
IRC_OUT ?= $(O4)/irc
$(O4)/irc.mvx: $(IRCAPP)/irc.c $(IRCAPP)/irccore.c $(IRCAPP)/irccore.h $(IRCAPP)/icon.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h $(N1T)/tab/tls.imp os/include/l10n.h os/include/theme.h os/include/about.h packages/irc/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s irc-mut IRC_SRC=$(IRCAPP)/irc.c IRCCORE_SRC=$(IRCAPP)/irccore.c IRC_OUT=$(O4)/irc
irc-mut:
	@mkdir -p $(IRC_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(N1T)/tab -iquote $(IRCAPP) -c -o $(IRC_OUT).d/irc.o $(IRC_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(IRCAPP) -c -o $(IRC_OUT).d/irccore.o $(IRCCORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(IRC_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(IRC_OUT).elf $(OP)/crt0.o $(IRC_OUT).d/irc.o $(IRC_OUT).d/irccore.o $(IRC_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld $(N1T)/tab/tls_imports.ld
	python3 tools/mkmvx2.py $(IRC_OUT).elf $(IRC_OUT).mvx --name IRC --version "$(call PKGVER,irc)" --group internet --gui --icon $(IRCAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp --imp $(N1T)/tab/tls.imp >/dev/null
.PHONY: irc-mut

# О37 Burrow.mvx: «Норка», Gopher and Gemini (apps/burrow; burrowcore.c: addresses, menus, gemtext, the rows, built on the
# PC too: o37burrow; the approved sketch docs/sketches/o37-burrow.png); burrow-mut: from BUR_SRC / BURCORE_SRC into BUR_OUT.mvx
BURAPP := apps/burrow
BURICONS := back fwd reload stop home star star_on
# О40: the toolbar's icons (icons/*.svg -> icons.h, committed: needs rsvg-convert, run by hand after an SVG changes)
burrow-icons:
	python3 tools/mkicons.py $(BURAPP)/icons.h bicon 18 --color star_on $(foreach i,$(BURICONS),$(BURAPP)/icons/$(i).svg)
.PHONY: burrow-icons
# О41: the weather pictures of the top bar (os/wm/wxicons/<name>.svg, drawn from docs/sketches/o41_weather.py): one PNG,
# committed, put on the disk as /System/Weather/icons.png (wm loads it when the weather is shown; not in the kernel)
WXICONS := clear clear_n partly partly_n cloudy fog drizzle rain snow thunder
wx-icons:
	python3 tools/mkicons.py os/wm/wxicons.png --strip 48,24,16 $(foreach i,$(WXICONS),os/wm/wxicons/$(i).svg)
	python3 tools/mkicons.py os/wm/wxicons.png --tile 72 32 16 wicon16 apps/settings/wicon.h "«малооблачно» 16, the page «Погода» of Settings"
.PHONY: wx-icons
weather-mvx: $(ROOT)/build/o41weather/weather.mvx
.PHONY: weather-mvx
# О41: the command weather (apps/weather; its HTTP: apps/games/mghttp.c), /disk/System/Bin/weather.mvx
WXAPP := apps/weather
O41 := $(ROOT)/build/o41weather
$(O41)/weather.mvx: $(WXAPP)/weather.c $(WXAPP)/wxcore.h apps/games/mghttp.c apps/games/mghttp.h $(O5C)/cmd.o $(OP)/crt0.o $(O2)/c.imp $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O41)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(CMDAPP) -I$(WXAPP) -iquote apps/games -c -o $(O41)/weather.o $(WXAPP)/weather.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote apps/games -c -o $(O41)/mghttp.o apps/games/mghttp.c
	$(O2LD) -o $(O41)/weather.elf $(OP)/crt0.o $(O41)/weather.o $(O41)/mghttp.o $(O5C)/cmd.o $(OPIMP) $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(O41)/weather.elf $@ --name weather --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
BUR_SRC ?= $(BURAPP)/burrow.c
BURCORE_SRC ?= $(BURAPP)/burrowcore.c
BUR_OUT ?= $(O4)/burrow
$(O4)/burrow.mvx: $(BURAPP)/burrow.c $(BURAPP)/icons.h $(BURAPP)/burrowcore.c $(BURAPP)/burrowcore.h $(BURAPP)/webcore.c $(BURAPP)/webcore.h $(BURAPP)/webtab.h $(BURAPP)/tilecore.c $(BURAPP)/tilecore.h os/gfx/inflate.c os/gfx/inflate.h $(BURAPP)/icon.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h $(N1T)/tab/tls.imp os/include/l10n.h os/include/theme.h os/include/about.h os/include/os/tls_types.h packages/burrow/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s burrow-mut BUR_SRC=$(BURAPP)/burrow.c BURCORE_SRC=$(BURAPP)/burrowcore.c BUR_OUT=$(O4)/burrow
burrow-mut:
	@mkdir -p $(BUR_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(N1T)/tab -iquote $(BURAPP) -c -o $(BUR_OUT).d/burrow.o $(BUR_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(BURAPP) -c -o $(BUR_OUT).d/burrowcore.o $(BURCORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(BURAPP) -c -o $(BUR_OUT).d/webcore.o $(BURAPP)/webcore.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(BURAPP) -c -o $(BUR_OUT).d/tilecore.o $(BURAPP)/tilecore.c
	$(CC) $(OSCFLAGS) -Ios/include -c -o $(BUR_OUT).d/inflate.o os/gfx/inflate.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(BUR_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(BUR_OUT).elf $(OP)/crt0.o $(BUR_OUT).d/burrow.o $(BUR_OUT).d/burrowcore.o $(BUR_OUT).d/webcore.o $(BUR_OUT).d/tilecore.o $(BUR_OUT).d/inflate.o $(BUR_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld $(N1T)/tab/tls_imports.ld
	python3 tools/mkmvx2.py $(BUR_OUT).elf $(BUR_OUT).mvx --name Burrow --stack 32768 --version "$(call PKGVER,burrow)" --group internet --gui --icon $(BURAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp --imp $(N1T)/tab/tls.imp >/dev/null
.PHONY: burrow-mut

# О57.10 the demos' starters, Shick.mvx and TechDemo.mvx for /Programs/Demos (apps/demos/demos.c; icons: docs/sketches/o57_icons.py, committed)
DEMOAPP := apps/demos
$(O4)/demo_shick.mvx: DEMODEF := -DDEMO_SHICK
$(O4)/demo_shick.mvx: DEMONAME := Shick Megademo
$(O4)/demo_shick.mvx: DEMOVER = $(call PKGVER,shick)
$(O4)/demo_lora.mvx: DEMODEF := -DDEMO_LORA
$(O4)/demo_lora.mvx: DEMONAME := The Lora
$(O4)/demo_lora.mvx: DEMOVER = $(call PKGVER,lora)
$(O4)/demo_lora.mvx: $(DEMOAPP)/lora.h packages/lora/package.txt
$(O4)/demo_tech.mvx: DEMODEF := -DDEMO_TECH
$(O4)/demo_tech.mvx: DEMONAME := Malvina Tech Demo
$(O4)/demo_tech.mvx: DEMOVER := 1.0
$(O4)/demo_%.mvx: $(DEMOAPP)/demos.c $(DEMOAPP)/%.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h packages/shick/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O4)
	$(CC) $(OSCFLAGS) -Wno-missing-field-initializers $(DEMODEF) -Ios/include -I$(KB) -c -o $(O4)/demo_$*.o $(DEMOAPP)/demos.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O4)/demo_$*_info.o os/exec/mvx2info.c
	$(O2LD) -o $(O4)/demo_$*.elf $(OP)/crt0.o $(O4)/demo_$*.o $(O4)/demo_$*_info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(O4)/demo_$*.elf $@ --name "$(DEMONAME)" --version "$(DEMOVER)" --gui --icon $(DEMOAPP)/$*.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null

# О46 Plasma.mvx: «Плазма», a PLATO terminal (apps/plasma; platocore.c: the protocol, on the PC too: o46plasma; the
# approved sketch docs/sketches/o46-online.png; apps/online/online.h: the connection, the services); plasma-mut: from
# PLA_SRC / PLACORE_SRC into PLA_OUT.mvx (its mutants)
PLAAPP := apps/plasma
PLA_SRC ?= $(PLAAPP)/plasma.c
PLACORE_SRC ?= $(PLAAPP)/platocore.c
PLA_OUT ?= $(O4)/plasma
$(O4)/plasma.mvx: $(PLAAPP)/plasma.c $(PLAAPP)/platocore.c $(PLAAPP)/platocore.h $(PLAAPP)/platofont.h apps/online/online.h $(PLAAPP)/icon.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/plasma/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s plasma-mut PLA_SRC=$(PLAAPP)/plasma.c PLACORE_SRC=$(PLAAPP)/platocore.c PLA_OUT=$(O4)/plasma
plasma-mut:
	@mkdir -p $(PLA_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(PLAAPP) -c -o $(PLA_OUT).d/plasma.o $(PLA_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(PLAAPP) -c -o $(PLA_OUT).d/platocore.o $(PLACORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(PLA_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(PLA_OUT).elf $(OP)/crt0.o $(PLA_OUT).d/plasma.o $(PLA_OUT).d/platocore.o $(PLA_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(PLA_OUT).elf $(PLA_OUT).mvx --name Plasma --version "$(call PKGVER,plasma)" --group internet --gui --icon $(PLAAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: plasma-mut

# О46 Videotex.mvx: «Видеотекс», viewdata (apps/videotex; vdcore.c: the protocol and the characters, on the PC too: o46videotex;
# the same sketch, D - F; vdfont.h: apps/videotex/mkvdfont.py from Bedstead); videotex-mut: from VTX_SRC / VDCORE_SRC into VTX_OUT.mvx
VTXAPP := apps/videotex
VTX_SRC ?= $(VTXAPP)/videotex.c
VDCORE_SRC ?= $(VTXAPP)/vdcore.c
VTX_OUT ?= $(O4)/videotex
$(O4)/videotex.mvx: $(VTXAPP)/videotex.c $(VTXAPP)/vdcore.c $(VTXAPP)/vdcore.h $(VTXAPP)/vdfont.h apps/online/online.h $(VTXAPP)/icon.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/videotex/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s videotex-mut VTX_SRC=$(VTXAPP)/videotex.c VDCORE_SRC=$(VTXAPP)/vdcore.c VTX_OUT=$(O4)/videotex
videotex-mut:
	@mkdir -p $(VTX_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(VTXAPP) -c -o $(VTX_OUT).d/videotex.o $(VTX_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(VTXAPP) -c -o $(VTX_OUT).d/vdcore.o $(VDCORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(VTX_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(VTX_OUT).elf $(OP)/crt0.o $(VTX_OUT).d/videotex.o $(VTX_OUT).d/vdcore.o $(VTX_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(VTX_OUT).elf $(VTX_OUT).mvx --name Videotex --version "$(call PKGVER,videotex)" --group internet --gui --icon $(VTXAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: videotex-mut

# О65 libfujinet.a: fujinet-lib's calls on Malvina's network (ext/fujinet); a program with it links lib net and lib tls
FUJI := ext/fujinet
$(O4)/libfujinet.a: $(FUJI)/network.c $(FUJI)/appkey.c $(wildcard $(FUJI)/*.h) $(KB)/exec.h $(KB)/dos.h $(KB)/net.h $(N1T)/pack.pak
	@mkdir -p $(O4)/fuji.d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(N1T)/tab -c -o $(O4)/fuji.d/network.o $(FUJI)/network.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O4)/fuji.d/appkey.o $(FUJI)/appkey.c
	@rm -f -- $@
	$(CROSS)ar rcs $@ $(O4)/fuji.d/network.o $(O4)/fuji.d/appkey.o
# О64 Mesh.mvx: «Меш-чат» (apps/mesh; meshcore.c: the protocol, on the PC too: o64mesh; icon.png: docs/sketches/o64_mesh.py --icon); mesh-mut: from MESH_SRC / MESHCORE_SRC into MESH_OUT.mvx
MESHAPP := apps/mesh
MESH_SRC ?= $(MESHAPP)/mesh.c
MESHCORE_SRC ?= $(MESHAPP)/meshcore.c
MESH_OUT ?= $(O4)/mesh
$(O4)/mesh.mvx: $(MESHAPP)/mesh.c $(MESHAPP)/meshcore.c $(MESHAPP)/meshcore.h $(MESHAPP)/icon.png packages/mesh/package.txt os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s mesh-mut MESH_SRC=$(MESHAPP)/mesh.c MESHCORE_SRC=$(MESHAPP)/meshcore.c MESH_OUT=$(O4)/mesh
mesh-mut:
	@mkdir -p $(MESH_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(MESHAPP) -c -o $(MESH_OUT).d/mesh.o $(MESH_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(MESHAPP) -c -o $(MESH_OUT).d/meshcore.o $(MESHCORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(MESH_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(MESH_OUT).elf $(OP)/crt0.o $(MESH_OUT).d/mesh.o $(MESH_OUT).d/meshcore.o $(MESH_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(MESH_OUT).elf $(MESH_OUT).mvx --name Mesh --version "$(call PKGVER,mesh)" --group internet --gui --icon $(MESHAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: mesh-mut
# О67 TNFS.mvx: «TNFS» (apps/tnfs; tnfscore.c: the protocol, on the PC too: o67tnfs; icon.png: docs/sketches/o67_tnfs.py --icon);
# tnfs-mut: from TNFS_SRC / TNFSCORE_SRC into TNFS_OUT.mvx
TNFSAPP := apps/tnfs
TNFS_SRC ?= $(TNFSAPP)/tnfs.c
TNFSCORE_SRC ?= $(TNFSAPP)/tnfscore.c
TNFS_OUT ?= $(O4)/tnfs
$(O4)/tnfs.mvx: $(TNFSAPP)/tnfs.c $(TNFSAPP)/tnfscore.c $(TNFSAPP)/tnfscore.h apps/files/ficons.h $(TNFSAPP)/icon.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/tnfs/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s tnfs-mut TNFS_SRC=$(TNFSAPP)/tnfs.c TNFSCORE_SRC=$(TNFSAPP)/tnfscore.c TNFS_OUT=$(O4)/tnfs
tnfs-mut:
	@mkdir -p $(TNFS_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(TNFSAPP) -c -o $(TNFS_OUT).d/tnfs.o $(TNFS_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(TNFSAPP) -c -o $(TNFS_OUT).d/tnfscore.o $(TNFSCORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(TNFS_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(TNFS_OUT).elf $(OP)/crt0.o $(TNFS_OUT).d/tnfs.o $(TNFS_OUT).d/tnfscore.o $(TNFS_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(TNFS_OUT).elf $(TNFS_OUT).mvx --name TNFS --version "$(call PKGVER,tnfs)" --group internet --gui --icon $(TNFSAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: tnfs-mut
# О70 Share.mvx: «Общий доступ» (apps/share; sharecore.c: the answers to the SMB server, on the PC too: o70share; smbelf.S: the server for the
# ZiFi32; icon.png: docs/sketches/o70_share.py --icon); share-mut: from SHARE_SRC / SHARECORE_SRC into SHARE_OUT.mvx
SHAREAPP := apps/share
SMB_ELF := third_party/samba-server-0f9e9f3/SMB.ELF
SHARE_SRC ?= $(SHAREAPP)/share.c
SHARECORE_SRC ?= $(SHAREAPP)/sharecore.c
SHARE_OUT ?= $(O4)/share
$(O4)/share.mvx: $(SHAREAPP)/share.c $(SHAREAPP)/sharecore.c $(SHAREAPP)/sharecore.h $(SHAREAPP)/smbelf.S $(SMB_ELF) $(SHAREAPP)/icon.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/share/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s share-mut SHARE_SRC=$(SHAREAPP)/share.c SHARECORE_SRC=$(SHAREAPP)/sharecore.c SHARE_OUT=$(O4)/share
share-mut:
	@mkdir -p $(SHARE_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(SHAREAPP) -c -o $(SHARE_OUT).d/share.o $(SHARE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(SHAREAPP) -c -o $(SHARE_OUT).d/sharecore.o $(SHARECORE_SRC)
	$(CC) $(ARCH) -DSMB_ELF='"$(SMB_ELF)"' -c -o $(SHARE_OUT).d/smbelf.o $(SHAREAPP)/smbelf.S
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(SHARE_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(SHARE_OUT).elf $(OP)/crt0.o $(SHARE_OUT).d/share.o $(SHARE_OUT).d/sharecore.o $(SHARE_OUT).d/smbelf.o $(SHARE_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(SHARE_OUT).elf $(SHARE_OUT).mvx --name Share --version "$(call PKGVER,share)" --group internet --gui --icon $(SHAREAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: share-mut
# О68 Mail.mvx: «Почта» (apps/mail; mailcore.c: IMAP, SMTP, the letters' parts, on the PC too: o68mail; the text laid out by burrow/webcore.c,
# written in Notepad's editor; icon.png: docs/sketches/o68_mail.py --icon); mail-mut: from MAIL_SRC / MAILCORE_SRC into MAIL_OUT.mvx
MAILAPP := apps/mail
MAIL_SRC ?= $(MAILAPP)/mail.c
MAILCORE_SRC ?= $(MAILAPP)/mailcore.c
MAIL_OUT ?= $(O4)/mail
MAIL_INC := -iquote $(MAILAPP) -iquote apps/burrow -iquote apps/notepad -iquote apps/common -iquote apps/mc
$(O4)/mail.mvx: $(MAILAPP)/mail.c $(MAILAPP)/mailcore.c $(MAILAPP)/mailcore.h apps/burrow/webcore.c apps/burrow/webcore.h apps/notepad/notecore.c apps/notepad/notecore.h apps/common/edcore.c apps/common/edcore.h apps/mc/keys.h apps/files/ficons.h $(MAILAPP)/icon.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h $(N1T)/tab/tls.imp os/include/l10n.h os/include/theme.h os/include/about.h packages/mail/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s mail-mut MAIL_SRC=$(MAILAPP)/mail.c MAILCORE_SRC=$(MAILAPP)/mailcore.c MAIL_OUT=$(O4)/mail
mail-mut:
	@mkdir -p $(MAIL_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(N1T)/tab $(MAIL_INC) -iquote apps/files -c -o $(MAIL_OUT).d/mail.o $(MAIL_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) $(MAIL_INC) -c -o $(MAIL_OUT).d/mailcore.o $(MAILCORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) $(MAIL_INC) -c -o $(MAIL_OUT).d/webcore.o apps/burrow/webcore.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) $(MAIL_INC) -c -o $(MAIL_OUT).d/notecore.o apps/notepad/notecore.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) $(MAIL_INC) -c -o $(MAIL_OUT).d/edcore.o apps/common/edcore.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(MAIL_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(MAIL_OUT).elf $(OP)/crt0.o $(MAIL_OUT).d/mail.o $(MAIL_OUT).d/mailcore.o $(MAIL_OUT).d/webcore.o $(MAIL_OUT).d/notecore.o $(MAIL_OUT).d/edcore.o $(MAIL_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld $(N1T)/tab/tls_imports.ld
	python3 tools/mkmvx2.py $(MAIL_OUT).elf $(MAIL_OUT).mvx --name Mail --version "$(call PKGVER,mail)" --group internet --gui --icon $(MAILAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp --imp $(N1T)/tab/tls.imp >/dev/null
.PHONY: mail-mut
# О65 News.mvx: «Новости» (apps/news; newscore.c: the server's answers, the rows, on the PC too: o65news; icon.png:
# docs/sketches/o65_news.py --icon); news-mut: from NEWS_SRC / NEWSCORE_SRC into NEWS_OUT.mvx
NEWSAPP := apps/news
NEWS_SRC ?= $(NEWSAPP)/news.c
NEWSCORE_SRC ?= $(NEWSAPP)/newscore.c
NEWS_OUT ?= $(O4)/news
$(O4)/news.mvx: $(NEWSAPP)/news.c $(NEWSAPP)/newscore.c $(NEWSAPP)/newscore.h $(O4)/libfujinet.a $(NEWSAPP)/icon.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/news/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s news-mut NEWS_SRC=$(NEWSAPP)/news.c NEWSCORE_SRC=$(NEWSAPP)/newscore.c NEWS_OUT=$(O4)/news
news-mut:
	@mkdir -p $(NEWS_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(FUJI) -iquote $(NEWSAPP) -c -o $(NEWS_OUT).d/news.o $(NEWS_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(NEWSAPP) -c -o $(NEWS_OUT).d/newscore.o $(NEWSCORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(NEWS_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(NEWS_OUT).elf $(OP)/crt0.o $(NEWS_OUT).d/news.o $(NEWS_OUT).d/newscore.o $(NEWS_OUT).d/mvx2info.o $(O4)/libfujinet.a $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld $(N1T)/tab/tls_imports.ld
	python3 tools/mkmvx2.py $(NEWS_OUT).elf $(NEWS_OUT).mvx --name News --version "$(call PKGVER,news)" --group internet --gui --icon $(NEWSAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp --imp $(N1T)/tab/tls.imp >/dev/null
.PHONY: news-mut
# О72 Telega.mvx: «Телега» (apps/telega; telegacore.c: what the gateway says, on the PC too: o72telega; icon.png:
# docs/sketches/o72_telegram.py --icon); telega-mut: from TELEGA_SRC / TELEGACORE_SRC into TELEGA_OUT.mvx
TELEGAAPP := apps/telega
TELEGA_SRC ?= $(TELEGAAPP)/telega.c
TELEGACORE_SRC ?= $(TELEGAAPP)/telegacore.c
TELEGA_OUT ?= $(O4)/telega
$(O4)/telega.mvx: $(TELEGAAPP)/telega.c $(TELEGAAPP)/telegacore.c $(TELEGAAPP)/telegacore.h $(TELEGAAPP)/emoji.S $(TELEGAAPP)/emoji.bin $(O4)/libfujinet.a $(TELEGAAPP)/icon.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/telega/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s telega-mut TELEGA_SRC=$(TELEGAAPP)/telega.c TELEGACORE_SRC=$(TELEGAAPP)/telegacore.c TELEGA_OUT=$(O4)/telega
telega-mut:
	@mkdir -p $(TELEGA_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(FUJI) -iquote $(TELEGAAPP) -c -o $(TELEGA_OUT).d/telega.o $(TELEGA_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(TELEGAAPP) -c -o $(TELEGA_OUT).d/telegacore.o $(TELEGACORE_SRC)
	$(CC) $(ARCH) -DEMOJI_BIN='"$(TELEGAAPP)/emoji.bin"' -c -o $(TELEGA_OUT).d/emoji.o $(TELEGAAPP)/emoji.S
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(TELEGA_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(TELEGA_OUT).elf $(OP)/crt0.o $(TELEGA_OUT).d/telega.o $(TELEGA_OUT).d/telegacore.o $(TELEGA_OUT).d/emoji.o $(TELEGA_OUT).d/mvx2info.o $(O4)/libfujinet.a $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld $(N1T)/tab/tls_imports.ld
	python3 tools/mkmvx2.py $(TELEGA_OUT).elf $(TELEGA_OUT).mvx --name Telega --version "$(call PKGVER,telega)" --group internet --gui --icon $(TELEGAAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp --imp $(N1T)/tab/tls.imp >/dev/null
.PHONY: telega-mut

# О49 BBS.mvx: «BBS», a telnet terminal (apps/bbs; bbscore.c: telnet, the code pages, the screen, on the PC too: o49bbs; bbfont.h:
# apps/bbs/mkbbfont.py from u_vga16.bdf; icon.png: docs/sketches/o49_icon.py); bbs-mut: from BBS_SRC / BBSCORE_SRC into BBS_OUT.mvx
BBSAPP := apps/bbs
BBS_SRC ?= $(BBSAPP)/bbs.c
BBSCORE_SRC ?= $(BBSAPP)/bbscore.c
BBSZM_SRC ?= $(BBSAPP)/zmodem.c
BBS_OUT ?= $(O4)/bbs
BBSRIP := rip ripcmd riptext ripfile nap xfer
$(O4)/bbs.mvx: $(BBSAPP)/bbs.c $(BBSAPP)/ripscr.h $(BBSAPP)/napscr.h $(BBSRIP:%=$(BBSAPP)/%.c) $(BBSRIP:%=$(BBSAPP)/%.h) $(BBSAPP)/ripfont.h $(BBSAPP)/ripcell.h $(BBSAPP)/napfont.h $(KB)/snd.h $(BBSAPP)/zfiles.h $(BBSAPP)/zmodem.c $(BBSAPP)/zmodem.h $(BBSAPP)/bbscore.c $(BBSAPP)/bbscore.h $(BBSAPP)/bbfont.h $(BBSAPP)/retro.h $(BBSAPP)/retrofont.h apps/online/online.h $(BBSAPP)/icon.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/bbs/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s bbs-mut BBS_SRC=$(BBSAPP)/bbs.c BBSCORE_SRC=$(BBSAPP)/bbscore.c BBS_OUT=$(O4)/bbs
bbs-mut:
	@mkdir -p $(BBS_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(BBSAPP) -c -o $(BBS_OUT).d/bbs.o $(BBS_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(BBSAPP) -c -o $(BBS_OUT).d/bbscore.o $(BBSCORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(BBSAPP) -c -o $(BBS_OUT).d/zmodem.o $(BBSZM_SRC)
	for f in $(BBSRIP); do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(BBSAPP) -c -o $(BBS_OUT).d/$$f.o $(BBSAPP)/$$f.c || exit 1; done
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(BBS_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(BBS_OUT).elf $(OP)/crt0.o $(BBS_OUT).d/bbs.o $(BBS_OUT).d/bbscore.o $(BBS_OUT).d/zmodem.o $(BBSRIP:%=$(BBS_OUT).d/%.o) $(BBS_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(BBS_OUT).elf $(BBS_OUT).mvx --name BBS --version "$(call PKGVER,bbs)" --group internet --gui --icon $(BBSAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: bbs-mut
# О53 o53rip: RIPscrip (apps/bbs/rip.c, ripcmd.c, riptext.c; ripcell.h: mkripcell.py from unscii-8.hex; ripfont.h: apps/bbs/mkripfont.py from Hershey's .jhf, font8x8 and u_vga16.bdf) on the PC;
# by hand beside RIPterm 1.54 itself: tests/o53rip/ripterm.py, ripview.c, ripcmp.py
O53 := $(ROOT)/build/o53rip
O53S := tests/o53rip
$(O53)/riphost: $(O53S)/riphost.c $(O53S)/pcfiles.h $(BBSAPP)/ripfile.c $(BBSAPP)/ripfile.h $(BBSAPP)/rip.c $(BBSAPP)/rip.h $(BBSAPP)/ripfont.h $(BBSAPP)/ripcmd.c $(BBSAPP)/ripcmd.h $(BBSAPP)/riptext.c $(BBSAPP)/riptext.h $(BBSAPP)/ripcell.h $(BBSAPP)/bbscore.c $(BBSAPP)/bbscore.h $(BBSAPP)/bbfont.h
	@mkdir -p $(O53)
	gcc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra -I$(BBSAPP) -o $@ $(O53S)/riphost.c $(BBSAPP)/rip.c $(BBSAPP)/ripcmd.c $(BBSAPP)/riptext.c $(BBSAPP)/ripfile.c $(BBSAPP)/bbscore.c
o53rip: $(O53)/riphost $(wildcard $(O53S)/*.rip)
	@$(O53)/riphost $(O53S)
	@bash $(O53S)/mut.sh $(O53)
.PHONY: o53rip
# О54 o54nap: NAPLPS (apps/bbs/nap.c; napfont.h: apps/bbs/mknapfont.py from the console fonts of Terminus Bold) on the PC and the same on the 68000
O54 := $(ROOT)/build/o54nap
o54nap: $(EMU)
	@mkdir -p $(O54)/m68k
	@$(MAKE) -s -C $(O54)/m68k -f $(CURDIR)/tests/o54nap/68.mk SDK=$(CURDIR) > $(O54)/m68k/make.txt 2>&1 || { cat $(O54)/m68k/make.txt; exit 1; }
	@bash tests/o54nap/run.sh $(O54) $(EMU)
.PHONY: o54nap

# Б1.5 Monitor.mvx: «Системный монитор» (apps/monitor; moncore.c: the samples, the processes, the rows, built on the PC
# too: b1mon; monart.h, icon.png: tools/mkmonart.py from the sketch's drawing, committed); monitor-mut: from MON_SRC /
# MONCORE_SRC into MON_OUT.mvx
MONAPP := apps/monitor
MON_SRC ?= $(MONAPP)/monitor.c
MONCORE_SRC ?= $(MONAPP)/moncore.c
MON_OUT ?= $(O4)/monitor
$(O4)/monitor.mvx: $(MONAPP)/monitor.c $(MONAPP)/moncore.c $(MONAPP)/moncore.h $(MONAPP)/monart.h $(MONAPP)/icon.png os/exec/mvx2info.c os/include/os/mvx2info.h $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/monitor/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s monitor-mut MON_SRC=$(MONAPP)/monitor.c MONCORE_SRC=$(MONAPP)/moncore.c MON_OUT=$(O4)/monitor
monitor-mut:
	@mkdir -p $(MON_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(MONAPP) -c -o $(MON_OUT).d/monitor.o $(MON_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(MONAPP) -c -o $(MON_OUT).d/moncore.o $(MONCORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(MON_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(MON_OUT).elf $(OP)/crt0.o $(MON_OUT).d/monitor.o $(MON_OUT).d/moncore.o $(MON_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(MON_OUT).elf $(MON_OUT).mvx --name Monitor --version "$(call PKGVER,monitor)" --group utilities --gui --icon $(MONAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: monitor-mut

# О25.4 Devices.mvx: «Проверка устройств» (apps/devices; icon.png: docs/sketches/o25_devices.py --icon C, committed);
# devices-mut: from DEV_SRC into DEV_OUT.mvx
DEVAPP := apps/devices
DEV_SRC ?= $(DEVAPP)/devices.c
DEV_OUT ?= $(O4)/devices
$(O4)/devices.mvx: $(DEVAPP)/devices.c $(DEVAPP)/icon.png $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/devices/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s devices-mut DEV_SRC=$(DEVAPP)/devices.c DEV_OUT=$(O4)/devices
devices-mut:
	@mkdir -p $(DEV_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(DEV_OUT).d/devices.o $(DEV_SRC)
	$(O2LD) -o $(DEV_OUT).elf $(OP)/crt0.o $(DEV_OUT).d/devices.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(DEV_OUT).elf $(DEV_OUT).mvx --name Devices --version "$(call PKGVER,devices)" --group utilities --gui --icon $(DEVAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: devices-mut

# О24 Catalog.mvx: «Каталог программ» (apps/catalog; ccore.c: the signed catalogue, built on the PC too: o24core; cstore.c:
# the network, the card; os/dos/pkg.c, the kernel's too: o24pkg); the signature by BearSSL. The public key: apps/catalog/
# key.h (the releases'; its private half is not in the repository), else one made here for the tests. catalog-mut: from
# CT_SRC / CTS_SRC into CT_OUT.mvx
CTAPP := apps/catalog
CT_SRC ?= $(CTAPP)/catalog.c
CTS_SRC ?= $(CTAPP)/cstore.c
CSY_SRC ?= $(CTAPP)/csys.c
CT_OUT ?= $(O4)/catalog
O24 := $(ROOT)/build/o24
CAT_KEY_H ?= $(if $(wildcard $(CTAPP)/key.h),$(CURDIR)/$(CTAPP)/key.h,$(O24)/key.h)
$(O24)/key.h: tools/mkcatalog.py
	@mkdir -p $(O24)
	@[ -s $(O24)/key.pem ] || openssl genrsa -3 -out $(O24)/key.pem 2048 2>/dev/null
	@python3 tools/mkcatalog.py --pub $(O24)/key.pem > $@
$(O24)/sysicon.h: $(CTAPP)/system.png tools/mkcatalog.py
	@mkdir -p $(O24)
	@python3 tools/mkcatalog.py --icon $(CTAPP)/system.png > $@
CTDEP := $(CTAPP)/ccore.c $(CTAPP)/ccore.h $(CTAPP)/csys.c $(CTAPP)/csys.h $(CTAPP)/cstore.h $(CTAPP)/icon.png $(O24)/sysicon.h os/dos/pkg.c os/dos/pkg.h os/dos/sysup.c os/dos/sysup.h os/include/os/sysslot.h $(BSSLB)/libbearssl.a $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/catalog/package.txt tools/mkmvx2.py ld/os_mvx2.ld
$(O4)/catalog.mvx: $(CTAPP)/catalog.c $(CTAPP)/cstore.c $(CTDEP) $(CAT_KEY_H)
	@$(MAKE) -s catalog-mut CT_SRC=$(CTAPP)/catalog.c CTS_SRC=$(CTAPP)/cstore.c CT_OUT=$(O4)/catalog
catalog-mut:
	@mkdir -p $(CT_OUT).d
	$(CC) $(OSCFLAGS) -Wno-missing-field-initializers -Ios/include -I$(KB) -iquote $(CTAPP) -iquote $(O24) -c -o $(CT_OUT).d/catalog.o $(CT_SRC)
	$(CC) $(OSCFLAGS) -Wno-missing-field-initializers -Ios/include -I$(KB) -I$(BSSL)/inc -iquote $(CTAPP) -DCAT_KEY_H='"$(CAT_KEY_H)"' -c -o $(CT_OUT).d/cstore.o $(CTS_SRC)
	$(CC) $(OSCFLAGS) -I$(BSSL)/inc -c -o $(CT_OUT).d/ccore.o $(CTAPP)/ccore.c
	$(CC) $(OSCFLAGS) -Wno-missing-field-initializers -Ios/include -I$(KB) -c -o $(CT_OUT).d/pkg.o os/dos/pkg.c
	$(CC) $(OSCFLAGS) -Wno-missing-field-initializers -Ios/include -I$(KB) -c -o $(CT_OUT).d/sysup.o os/dos/sysup.c
	$(CC) $(OSCFLAGS) -Wno-missing-field-initializers -Ios/include -I$(KB) -iquote $(CTAPP) -c -o $(CT_OUT).d/csys.o $(CSY_SRC)
	$(O2LD) -o $(CT_OUT).elf $(OP)/crt0.o $(CT_OUT).d/catalog.o $(CT_OUT).d/cstore.o $(CT_OUT).d/ccore.o $(CT_OUT).d/csys.o $(CT_OUT).d/pkg.o $(CT_OUT).d/sysup.o $(BSSLB)/libbearssl.a $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(CT_OUT).elf $(CT_OUT).mvx --name Catalog --version "$(call PKGVER,catalog)" --gui --icon $(CTAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: catalog-mut
# О24 o24pkg, o24core: the packages on SD2 and the catalogue's core on the PC (tests/o24pkg, tests/o24core)
o24pkg: os/dos/pkg.c os/dos/pkg.h $(wildcard tests/o24pkg/* tests/o24pkg/fake/*) $(KB)/exec.h $(KB)/dos.h
	@tests/o24pkg/run.sh $(CC) "-Ios/dos $(KCFLAGS) -Ios/exec"
o24core: $(CTAPP)/ccore.c $(CTAPP)/ccore.h tools/mkcatalog.py $(wildcard tests/o24core/*)
	@tests/o24core/run.sh $(CC) "$(OSCFLAGS)" $(CURDIR)/$(BSSL)
# О31 o31inst: a system fetched to the SD2 card, on the PC, cut at each write (tests/o31inst)
o31inst: $(CTAPP)/csys.c $(CTAPP)/csys.h $(CTAPP)/ccore.h os/dos/sysup.c os/dos/sysup.h os/include/os/sysslot.h $(wildcard tests/o31inst/* tests/o31inst/fake/*) $(KB)/exec.h $(KB)/dos.h
	@tests/o31inst/run.sh $(CC) "-Ios/dos $(KCFLAGS) -Ios/exec"
.PHONY: o24pkg o24core o31inst
# О24 o24cat: Catalog.mvx in the emulator against a made-up server, with a card and without (tests/o24cat)
O24S := tests/o24cat
$(O4)/o24cat.mvx: $(O24S)/catmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h os/dos/pkg.h ld/mvx.ld
	$(CC) $(KCFLAGS) -c -o $(O4)/o24main.o $(O24S)/catmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/o24blobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o24cat.elf $(KOBJ) $(O4)/o24main.o $(O4)/o24blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o24cat.elf $@ --cross $(CROSS) >/dev/null
$(O24)/cat/catalog.mvx: $(CTAPP)/catalog.c $(CTAPP)/cstore.c $(CTDEP) $(O24)/key.h
	@mkdir -p $(O24)/cat
	@$(MAKE) -s catalog-mut CAT_KEY_H=$(O24)/key.h CT_OUT=$(O24)/cat/catalog
o24cat: $(O4)/o24cat.mvx $(O24)/cat/catalog.mvx $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx $(O4)/font.img $(O3)/sd2a.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh tools/mkcatalog.py tools/mksystem.py $(wildcard $(O24S)/* $(O24S)/ref/*)
	@$(O24S)/run.sh $(O4) $(EMU) $(O4)/o24cat.mvx $(O24)/cat/catalog.mvx "$(MAKE) -s -C $(CURDIR) catalog-mut CAT_KEY_H=$(O24)/key.h" $(O4)/font.img $(O3)/sd2a.img $(O24)/key.pem $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx
.PHONY: o24cat

# Б1.6 CharMap.mvx: «Таблица символов» (apps/charmap; charcore.c: the fonts' files and characters, the groups, the
# names, «Перейти», the grid, built on the PC too: b1chars; cnames.h: tools/mkcharnames.py from fonts/*.mvf;
# icon.png: docs/sketches/b16_chars.py --icon B; all committed); charmap-mut: from CM_SRC / CMCORE_SRC into CM_OUT.mvx
CMAPP := apps/charmap
CM_SRC ?= $(CMAPP)/charmap.c
CMCORE_SRC ?= $(CMAPP)/charcore.c
CM_OUT ?= $(O4)/charmap
$(O4)/charmap.mvx: $(CMAPP)/charmap.c $(CMAPP)/charcore.c $(CMAPP)/charcore.h $(CMAPP)/cnames.h $(CMAPP)/icon.png $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/charmap/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s charmap-mut CM_SRC=$(CMAPP)/charmap.c CMCORE_SRC=$(CMAPP)/charcore.c CM_OUT=$(O4)/charmap
charmap-mut:
	@mkdir -p $(CM_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(CMAPP) -c -o $(CM_OUT).d/charmap.o $(CM_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(CMAPP) -c -o $(CM_OUT).d/charcore.o $(CMCORE_SRC)
	$(O2LD) -o $(CM_OUT).elf $(OP)/crt0.o $(CM_OUT).d/charmap.o $(CM_OUT).d/charcore.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(CM_OUT).elf $(CM_OUT).mvx --name CharMap --version "$(call PKGVER,charmap)" --group utilities --gui --icon $(CMAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: charmap-mut

# Б1.7 Screenshot.mvx: «Снимок экрана» (apps/screenshot; shotcore.c: wm's keys' requests, the file's name, BMP, the
# area and its handles, the reduced picture, the settings, built on the PC too: b1shot; icon.png:
# docs/sketches/b17_shot.py --icon B, committed); screenshot-mut: from SS_SRC / SSCORE_SRC into SS_OUT.mvx
SSAPP := apps/screenshot
SS_SRC ?= $(SSAPP)/shot.c
SSCORE_SRC ?= $(SSAPP)/shotcore.c
SS_OUT ?= $(O4)/screenshot
$(O4)/screenshot.mvx: $(SSAPP)/shot.c $(SSAPP)/shotcore.c $(SSAPP)/shotcore.h $(SSAPP)/icon.png $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/screenshot/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s screenshot-mut SS_SRC=$(SSAPP)/shot.c SSCORE_SRC=$(SSAPP)/shotcore.c SS_OUT=$(O4)/screenshot
screenshot-mut:
	@mkdir -p $(SS_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(SSAPP) -c -o $(SS_OUT).d/shot.o $(SS_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(SSAPP) -c -o $(SS_OUT).d/shotcore.o $(SSCORE_SRC)
	$(O2LD) -o $(SS_OUT).elf $(OP)/crt0.o $(SS_OUT).d/shot.o $(SS_OUT).d/shotcore.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(SS_OUT).elf $(SS_OUT).mvx --name Screenshot --version "$(call PKGVER,screenshot)" --group utilities --gui --icon $(SSAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: screenshot-mut
# Б1.8 Mines.mvx: «Сапёр» (apps/mines; minecore.c the game, built on the PC too: b1mines; minepics.h, icon.png:
# docs/sketches/b18_games.py --emit mines, committed); mines-mut: from MINES_SRC / MINESCORE_SRC into MINES_OUT.mvx
MINESAPP := apps/mines
MINES_SRC ?= $(MINESAPP)/mines.c
MINESCORE_SRC ?= $(MINESAPP)/minecore.c
MINES_OUT ?= $(O4)/mines
GAMESD := apps/games
$(O4)/mines.mvx: $(MINESAPP)/mines.c $(GAMESD)/gamecfg.c $(GAMESD)/gamecfg.h $(MINESAPP)/minecore.c $(MINESAPP)/minecore.h $(MINESAPP)/minepics.h $(MINESAPP)/icon.png $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/mines/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s mines-mut MINES_SRC=$(MINESAPP)/mines.c MINESCORE_SRC=$(MINESAPP)/minecore.c MINES_OUT=$(O4)/mines
mines-mut:
	@mkdir -p $(MINES_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(MINESAPP) -iquote $(GAMESD) -c -o $(MINES_OUT).d/mines.o $(MINES_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(MINES_OUT).d/gamecfg.o $(GAMESD)/gamecfg.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(MINESAPP) -c -o $(MINES_OUT).d/minecore.o $(MINESCORE_SRC)
	$(O2LD) -o $(MINES_OUT).elf $(OP)/crt0.o $(MINES_OUT).d/mines.o $(MINES_OUT).d/minecore.o $(MINES_OUT).d/gamecfg.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(MINES_OUT).elf $(MINES_OUT).mvx --name Mines --version "$(call PKGVER,mines)" --gui --icon $(MINESAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: mines-mut

# О21.2 Ships.mvx: «Морской бой» (apps/ships; shipcore.c the game, built on the PC too: o21ships; the net task and the
# MG1 client from apps/games; shippics.h, icon.png: docs/sketches/o21_games.py --emit ships, committed); ships-mut:
# from SHIPS_SRC (and GAMEUI_SRC, the net dialogs: gameui.c) into SHIPS_OUT.mvx
SHIPS_SRC ?= $(SHIPSAPP)/ships.c
GAMEUI_SRC ?= $(GAMESD)/gameui.c
SHIPS_OUT ?= $(O4)/ships
SHIPS_OBJ = ships shipcore gameui gamecfg mgnet mgsess mg1 mghttp
$(O4)/ships.mvx: $(SHIPSAPP)/ships.c $(SHIPSAPP)/shipcore.c $(SHIPSAPP)/shipcore.h $(SHIPSAPP)/shippics.h $(SHIPSAPP)/icon.png $(GAMESD)/gamecfg.c $(GAMESD)/gamecfg.h $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h) $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/ships/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s ships-mut SHIPS_SRC=$(SHIPSAPP)/ships.c GAMEUI_SRC=$(GAMESD)/gameui.c SHIPS_OUT=$(O4)/ships
ships-mut:
	@mkdir -p $(SHIPS_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(SHIPSAPP) -iquote $(GAMESD) -c -o $(SHIPS_OUT).d/ships.o $(SHIPS_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(SHIPSAPP) -c -o $(SHIPS_OUT).d/shipcore.o $(SHIPSAPP)/shipcore.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(SHIPS_OUT).d/gameui.o $(GAMEUI_SRC)
	for f in gamecfg mgnet mgsess mg1 mghttp; do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(SHIPS_OUT).d/$$f.o $(GAMESD)/$$f.c || exit 1; done
	$(O2LD) -o $(SHIPS_OUT).elf $(OP)/crt0.o $(foreach o,$(SHIPS_OBJ),$(SHIPS_OUT).d/$(o).o) $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(SHIPS_OUT).elf $(SHIPS_OUT).mvx --name Ships --version "$(call PKGVER,ships)" --gui --icon $(SHIPSAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: ships-mut
# О21.3 Durak.mvx: «Дурак» (apps/durak; durcore.c the game, built on the PC too: o21durak; the net dialogs gameui.c and
# the net task from apps/games; durapics.h, icon.png: docs/sketches/o21_games.py --emit durak, committed); durak-mut:
# from DURAK_SRC into DURAK_OUT.mvx
DURAKAPP := apps/durak
DURAK_SRC ?= $(DURAKAPP)/durak.c
DURAK_OUT ?= $(O4)/durak
DURAK_OBJ = durak durcore gameui gamecfg mgnet mgsess mg1 mghttp
$(O4)/durak.mvx: $(DURAKAPP)/durak.c $(DURAKAPP)/durcore.c $(DURAKAPP)/durcore.h $(DURAKAPP)/durapics.h $(DURAKAPP)/icon.png $(GAMESD)/gamecfg.c $(GAMESD)/gamecfg.h $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h) $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/durak/package.txt tools/mkmvx2.py ld/os_mvx2.ld $(GPAK) $(GAMESD)/gamepak.h
	@$(MAKE) -s durak-mut DURAK_SRC=$(DURAKAPP)/durak.c DURAK_OUT=$(O4)/durak
durak-mut: $(GPAK)
	@mkdir -p $(DURAK_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(DURAKAPP) -iquote $(GAMESD) -c -o $(DURAK_OUT).d/durak.o $(DURAK_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(DURAKAPP) -c -o $(DURAK_OUT).d/durcore.o $(DURAKAPP)/durcore.c
	for f in gameui gamecfg mgnet mgsess mg1 mghttp; do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(DURAK_OUT).d/$$f.o $(GAMESD)/$$f.c || exit 1; done
	$(O2LD) -o $(DURAK_OUT).elf $(OP)/crt0.o $(foreach o,$(DURAK_OBJ),$(DURAK_OUT).d/$(o).o) $(GPAK) $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(DURAK_OUT).elf $(DURAK_OUT).mvx --name Durak --version "$(call PKGVER,durak)" --gui --icon $(DURAKAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: durak-mut
# О21.4 Chess.mvx: «Шахматы» (apps/chess; chesscore.c the rules, chessai.c the computer, built on the PC too: o21chess;
# the net from apps/games; chespics.h, icon.png, pieces/*.png: docs/sketches/o21_chess.py --emit, committed); chess.set
# (/disk/System/Games): the three sets of pieces, tools/mkchessset.py; chess-mut: from CHESS_SRC into CHESS_OUT.mvx.
# The engine with -O2 (as o21chess measures it)
CHESSAPP := apps/chess
CHESS_SRC ?= $(CHESSAPP)/chess.c
CHESS_OUT ?= $(O4)/chess
CHESS_OBJ = chess chesscore chessai gameui gamecfg mgnet mgsess mg1 mghttp
CHESS_SETS = $(foreach s,merida mpchess papercut,$(CHESSAPP)/pieces/$(s).png)
$(O4)/chess.set: tools/mkchessset.py $(CHESS_SETS)
	@mkdir -p $(O4)
	python3 tools/mkchessset.py $(CHESS_SETS) $@
$(O4)/chess.mvx: $(foreach f,chess.c chesscore.c chessai.c chesscore.h chessint.h chespics.h icon.png,$(CHESSAPP)/$(f)) $(GAMESD)/gamecfg.c $(GAMESD)/gamecfg.h $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h) $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/chess/package.txt tools/mkmvx2.py ld/os_mvx2.ld $(GPAK) $(GAMESD)/gamepak.h
	@$(MAKE) -s chess-mut CHESS_SRC=$(CHESSAPP)/chess.c CHESS_OUT=$(O4)/chess
chess-mut: $(GPAK)
	@mkdir -p $(CHESS_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(CHESSAPP) -iquote $(GAMESD) -c -o $(CHESS_OUT).d/chess.o $(CHESS_SRC)
	for f in chesscore chessai; do $(CC) $(OSCFLAGS) -O2 -iquote $(CHESSAPP) -c -o $(CHESS_OUT).d/$$f.o $(CHESSAPP)/$$f.c || exit 1; done
	for f in gameui gamecfg mgnet mgsess mg1 mghttp; do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(CHESS_OUT).d/$$f.o $(GAMESD)/$$f.c || exit 1; done
	$(O2LD) -o $(CHESS_OUT).elf $(OP)/crt0.o $(foreach o,$(CHESS_OBJ),$(CHESS_OUT).d/$(o).o) $(GPAK) $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(CHESS_OUT).elf $(CHESS_OUT).mvx --name Chess --version "$(call PKGVER,chess)" --gui --icon $(CHESSAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: chess-mut
# О51: the games' pictures packed (tools/gamepak.py) and their reader (apps/games/gamepak.c, os/gfx/mvp.c), linked into eight games
$(O4)/gamepak.d/gamepak.o: $(GAMESD)/gamepak.c $(GAMESD)/gamepak.h os/gfx/mvp.h $(KB)/dos.h $(KB)/exec.h
	@mkdir -p $(@D)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $@ $<
$(O4)/gamepak.d/mvp.o: os/gfx/mvp.c os/gfx/mvp.h
	@mkdir -p $(@D)
	$(CC) $(OSCFLAGS) -O2 -c -o $@ $<
$(O4)/%.pak: $(O4)/%.set tools/gamepak.py tools/mvp.py
	python3 tools/gamepak.py $< $@
$(O4)/%.pak: $(O4)/%.deck tools/gamepak.py tools/mvp.py
	python3 tools/gamepak.py $< $@
# О21.5 Checkers.mvx: «Шашки» (apps/checkers), built as Chess.mvx; checkers.set: tools/mkckset.py
CKAPP := apps/checkers
CHECKERS_SRC ?= $(CKAPP)/checkers.c
CHECKERS_OUT ?= $(O4)/checkers
CHECKERS_OBJ = checkers ckcore ckai gameui gamecfg mgnet mgsess mg1 mghttp
CHECKERS_SETS = $(foreach s,fabirovsky flat wide_crown,$(CKAPP)/pieces/$(s).png)
$(O4)/checkers.set: tools/mkckset.py $(CHECKERS_SETS)
	@mkdir -p $(O4)
	python3 tools/mkckset.py $(CHECKERS_SETS) $@
$(O4)/checkers.mvx: $(foreach f,checkers.c ckcore.c ckai.c ckcore.h ckpics.h icon.png,$(CKAPP)/$(f)) $(GAMESD)/gamecfg.c $(GAMESD)/gamecfg.h $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h) $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/checkers/package.txt tools/mkmvx2.py ld/os_mvx2.ld $(GPAK) $(GAMESD)/gamepak.h
	@$(MAKE) -s checkers-mut CHECKERS_SRC=$(CKAPP)/checkers.c CHECKERS_OUT=$(O4)/checkers
checkers-mut: $(GPAK)
	@mkdir -p $(CHECKERS_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(CKAPP) -iquote $(GAMESD) -c -o $(CHECKERS_OUT).d/checkers.o $(CHECKERS_SRC)
	for f in ckcore ckai; do $(CC) $(OSCFLAGS) -O2 -iquote $(CKAPP) -c -o $(CHECKERS_OUT).d/$$f.o $(CKAPP)/$$f.c || exit 1; done
	for f in gameui gamecfg mgnet mgsess mg1 mghttp; do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(CHECKERS_OUT).d/$$f.o $(GAMESD)/$$f.c || exit 1; done
	$(O2LD) -o $(CHECKERS_OUT).elf $(OP)/crt0.o $(foreach o,$(CHECKERS_OBJ),$(CHECKERS_OUT).d/$(o).o) $(GPAK) $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(CHECKERS_OUT).elf $(CHECKERS_OUT).mvx --name Checkers --version "$(call PKGVER,checkers)" --gui --icon $(CKAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: checkers-mut
# О21.6 Corners.mvx: «Уголки» (apps/corners), built as Chess.mvx; the pieces: checkers.set
CNAPP := apps/corners
CORNERS_SRC ?= $(CNAPP)/corners.c
CORNERS_OUT ?= $(O4)/corners
CORNERS_OBJ = corners cncore cnai gameui gamecfg mgnet mgsess mg1 mghttp
$(O4)/corners.mvx: $(foreach f,corners.c cncore.c cnai.c cncore.h cnpics.h icon.png,$(CNAPP)/$(f)) $(GAMESD)/gamecfg.c $(GAMESD)/gamecfg.h $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h) $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/corners/package.txt tools/mkmvx2.py ld/os_mvx2.ld $(GPAK) $(GAMESD)/gamepak.h
	@$(MAKE) -s corners-mut CORNERS_SRC=$(CNAPP)/corners.c CORNERS_OUT=$(O4)/corners
corners-mut: $(GPAK)
	@mkdir -p $(CORNERS_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(CNAPP) -iquote $(GAMESD) -c -o $(CORNERS_OUT).d/corners.o $(CORNERS_SRC)
	for f in cncore cnai; do $(CC) $(OSCFLAGS) -O2 -iquote $(CNAPP) -c -o $(CORNERS_OUT).d/$$f.o $(CNAPP)/$$f.c || exit 1; done
	for f in gameui gamecfg mgnet mgsess mg1 mghttp; do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(CORNERS_OUT).d/$$f.o $(GAMESD)/$$f.c || exit 1; done
	$(O2LD) -o $(CORNERS_OUT).elf $(OP)/crt0.o $(foreach o,$(CORNERS_OBJ),$(CORNERS_OUT).d/$(o).o) $(GPAK) $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(CORNERS_OUT).elf $(CORNERS_OUT).mvx --name Corners --version "$(call PKGVER,corners)" --gui --icon $(CNAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: corners-mut
# О21.7 Gomoku.mvx: «Гомоку» (apps/gomoku), built as Chess.mvx; gomoku.set: tools/mkgmset.py
GMAPP := apps/gomoku
GOMOKU_SRC ?= $(GMAPP)/gomoku.c
GOMOKU_OUT ?= $(O4)/gomoku
GOMOKU_OBJ = gomoku gmcore gmai gameui gamecfg mgnet mgsess mg1 mghttp
GOMOKU_SETS = $(foreach s,kigo shudan scribble,$(GMAPP)/pieces/$(s).png)
$(O4)/gomoku.set: tools/mkgmset.py $(GOMOKU_SETS)
	@mkdir -p $(O4)
	python3 tools/mkgmset.py $(GOMOKU_SETS) $@
$(O4)/gomoku.mvx: $(foreach f,gomoku.c gmcore.c gmai.c gmcore.h gmpics.h icon.png,$(GMAPP)/$(f)) $(GAMESD)/gamecfg.c $(GAMESD)/gamecfg.h $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h) $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/gomoku/package.txt tools/mkmvx2.py ld/os_mvx2.ld $(GPAK) $(GAMESD)/gamepak.h
	@$(MAKE) -s gomoku-mut GOMOKU_SRC=$(GMAPP)/gomoku.c GOMOKU_OUT=$(O4)/gomoku
gomoku-mut: $(GPAK)
	@mkdir -p $(GOMOKU_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GMAPP) -iquote $(GAMESD) -c -o $(GOMOKU_OUT).d/gomoku.o $(GOMOKU_SRC)
	for f in gmcore gmai; do $(CC) $(OSCFLAGS) -O2 -iquote $(GMAPP) -c -o $(GOMOKU_OUT).d/$$f.o $(GMAPP)/$$f.c || exit 1; done
	for f in gameui gamecfg mgnet mgsess mg1 mghttp; do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(GOMOKU_OUT).d/$$f.o $(GAMESD)/$$f.c || exit 1; done
	$(O2LD) -o $(GOMOKU_OUT).elf $(OP)/crt0.o $(foreach o,$(GOMOKU_OBJ),$(GOMOKU_OUT).d/$(o).o) $(GPAK) $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(GOMOKU_OUT).elf $(GOMOKU_OUT).mvx --name Gomoku --version "$(call PKGVER,gomoku)" --gui --icon $(GMAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: gomoku-mut
# О21.8 Nardy.mvx: «Длинные нарды» (apps/nardy), built as Chess.mvx; nardy.set: tools/mkndset.py
NDAPP := apps/nardy
NARDY_SRC ?= $(NDAPP)/nardy.c
NARDY_OUT ?= $(O4)/nardy
NARDY_OBJ = nardy ndcore ndai gameui gamecfg mgnet mgsess mg1 mghttp
NARDY_SETS = $(foreach s,classic contemporary wooden,$(NDAPP)/pieces/$(s).png)
$(O4)/nardy.set: tools/mkndset.py $(NARDY_SETS)
	@mkdir -p $(O4)
	python3 tools/mkndset.py $(NARDY_SETS) $@
$(O4)/nardy.mvx: $(foreach f,nardy.c ndcore.c ndai.c ndcore.h ndnet.h ndpics.h icon.png,$(NDAPP)/$(f)) $(GAMESD)/gamecfg.c $(GAMESD)/gamecfg.h $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h) $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/nardy/package.txt tools/mkmvx2.py ld/os_mvx2.ld $(GPAK) $(GAMESD)/gamepak.h
	@$(MAKE) -s nardy-mut NARDY_SRC=$(NDAPP)/nardy.c NARDY_OUT=$(O4)/nardy
nardy-mut: $(GPAK)
	@mkdir -p $(NARDY_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(NDAPP) -iquote $(GAMESD) -c -o $(NARDY_OUT).d/nardy.o $(NARDY_SRC)
	for f in ndcore ndai; do $(CC) $(OSCFLAGS) -O2 -iquote $(NDAPP) -c -o $(NARDY_OUT).d/$$f.o $(NDAPP)/$$f.c || exit 1; done
	for f in gameui gamecfg mgnet mgsess mg1 mghttp; do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(NARDY_OUT).d/$$f.o $(GAMESD)/$$f.c || exit 1; done
	$(O2LD) -o $(NARDY_OUT).elf $(OP)/crt0.o $(foreach o,$(NARDY_OBJ),$(NARDY_OUT).d/$(o).o) $(GPAK) $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(NARDY_OUT).elf $(NARDY_OUT).mvx --name Nardy --version "$(call PKGVER,nardy)" --gui --icon $(NDAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: nardy-mut
# О21.9 TicTac.mvx: «Крестики-нолики» (apps/tictac), built as Chess.mvx; tictac.set: tools/mkttset.py
TTAPP := apps/tictac
TICTAC_SRC ?= $(TTAPP)/tictac.c
TICTAC_OUT ?= $(O4)/tictac
TICTAC_OBJ = tictac ttcore ttai gameui gamecfg mgnet mgsess mg1 mghttp
$(O4)/tictac.set: tools/mkttset.py $(TTAPP)/marks.png
	@mkdir -p $(O4)
	python3 tools/mkttset.py $(TTAPP)/marks.png $@
$(O4)/tictac.mvx: $(foreach f,tictac.c ttcore.c ttai.c ttcore.h ttpics.h icon.png,$(TTAPP)/$(f)) $(GAMESD)/gamecfg.c $(GAMESD)/gamecfg.h $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h) $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/tictac/package.txt tools/mkmvx2.py ld/os_mvx2.ld $(GPAK) $(GAMESD)/gamepak.h
	@$(MAKE) -s tictac-mut TICTAC_SRC=$(TTAPP)/tictac.c GAMEUI_SRC=$(GAMESD)/gameui.c TICTAC_OUT=$(O4)/tictac
tictac-mut: $(GPAK)
	@mkdir -p $(TICTAC_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(TTAPP) -iquote $(GAMESD) -c -o $(TICTAC_OUT).d/tictac.o $(TICTAC_SRC)
	for f in ttcore ttai; do $(CC) $(OSCFLAGS) -O2 -iquote $(TTAPP) -c -o $(TICTAC_OUT).d/$$f.o $(TTAPP)/$$f.c || exit 1; done
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(TICTAC_OUT).d/gameui.o $(GAMEUI_SRC)
	for f in gamecfg mgnet mgsess mg1 mghttp; do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(TICTAC_OUT).d/$$f.o $(GAMESD)/$$f.c || exit 1; done
	$(O2LD) -o $(TICTAC_OUT).elf $(OP)/crt0.o $(foreach o,$(TICTAC_OBJ),$(TICTAC_OUT).d/$(o).o) $(GPAK) $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(TICTAC_OUT).elf $(TICTAC_OUT).mvx --name TicTac --version "$(call PKGVER,tictac)" --gui --icon $(TTAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: tictac-mut
# Б1.8 Solitaire.mvx: «Косынка» (apps/cards; cardcore.c the game, built on the PC too: b1cards; cardpics.h, icon.png,
# deckart.png: docs/sketches/b18_games.py --emit cards, committed); cards-mut: from CARDS_SRC / CARDSCORE_SRC into
# CARDS_OUT.mvx. cards.deck (/disk/System/Games): the «Атласная» faces + the own back, tools/mkdeck.py
CARDSAPP := apps/cards
CARDS_SRC ?= $(CARDSAPP)/cards.c
CARDSCORE_SRC ?= $(CARDSAPP)/cardcore.c
CARDS_OUT ?= $(O4)/cards
$(O4)/cards.deck: tools/mkdeck.py $(CARDSAPP)/deckart.png $(wildcard ../docs/sketches/b18_cards/*.png)
	@mkdir -p $(O4)
	python3 tools/mkdeck.py ../docs/sketches/b18_cards $(CARDSAPP)/deckart.png $@
$(O4)/cards.mvx: $(CARDSAPP)/cards.c $(CARDSAPP)/cardcore.c $(CARDSAPP)/cardcore.h $(CARDSAPP)/cardpics.h $(CARDSAPP)/icon.png $(GAMESD)/gamecfg.c $(GAMESD)/gamecfg.h $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/solitaire/package.txt tools/mkmvx2.py ld/os_mvx2.ld $(GPAK) $(GAMESD)/gamepak.h
	@$(MAKE) -s cards-mut CARDS_SRC=$(CARDSAPP)/cards.c CARDSCORE_SRC=$(CARDSAPP)/cardcore.c CARDS_OUT=$(O4)/cards
cards-mut: $(GPAK)
	@mkdir -p $(CARDS_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(CARDSAPP) -iquote $(GAMESD) -c -o $(CARDS_OUT).d/cards.o $(CARDS_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(CARDSAPP) -c -o $(CARDS_OUT).d/cardcore.o $(CARDSCORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(CARDS_OUT).d/gamecfg.o $(GAMESD)/gamecfg.c
	$(O2LD) -o $(CARDS_OUT).elf $(OP)/crt0.o $(CARDS_OUT).d/cards.o $(CARDS_OUT).d/cardcore.o $(CARDS_OUT).d/gamecfg.o $(GPAK) $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(CARDS_OUT).elf $(CARDS_OUT).mvx --name Solitaire --version "$(call PKGVER,solitaire)" --gui --icon $(CARDSAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: cards-mut
# Б1.8 Fifteen.mvx: «Пятнашки» (apps/fifteen; fifcore.c the game, built on the PC too: b1fifteen; fifpics.h, icon.png:
# docs/sketches/b18_games.py --emit fifteen, committed); fifteen-mut: from FIFTEEN_SRC / FIFCORE_SRC into FIFTEEN_OUT.mvx
FIFAPP := apps/fifteen
FIFTEEN_SRC ?= $(FIFAPP)/fifteen.c
FIFCORE_SRC ?= $(FIFAPP)/fifcore.c
FIFTEEN_OUT ?= $(O4)/fifteen
$(O4)/fifteen.mvx: $(FIFAPP)/fifteen.c $(FIFAPP)/fifcore.c $(FIFAPP)/fifcore.h $(FIFAPP)/fifpics.h $(FIFAPP)/icon.png $(GAMESD)/gamecfg.c $(GAMESD)/gamecfg.h $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/fifteen/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s fifteen-mut FIFTEEN_SRC=$(FIFAPP)/fifteen.c FIFCORE_SRC=$(FIFAPP)/fifcore.c FIFTEEN_OUT=$(O4)/fifteen
fifteen-mut:
	@mkdir -p $(FIFTEEN_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(FIFAPP) -iquote $(GAMESD) -c -o $(FIFTEEN_OUT).d/fifteen.o $(FIFTEEN_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(FIFAPP) -c -o $(FIFTEEN_OUT).d/fifcore.o $(FIFCORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(GAMESD) -c -o $(FIFTEEN_OUT).d/gamecfg.o $(GAMESD)/gamecfg.c
	$(O2LD) -o $(FIFTEEN_OUT).elf $(OP)/crt0.o $(FIFTEEN_OUT).d/fifteen.o $(FIFTEEN_OUT).d/fifcore.o $(FIFTEEN_OUT).d/gamecfg.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(FIFTEEN_OUT).elf $(FIFTEEN_OUT).mvx --name Fifteen --version "$(call PKGVER,fifteen)" --gui --icon $(FIFAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: fifteen-mut

# Б1.2 Notepad.mvx: «Блокнот» (apps/notepad; notecore.c the rows, built on the PC too: b1note; the editors' core
# apps/common/edcore.c; icon.png: docs/sketches/b12_notepad.py --icon B, committed); note-mut: from NOTE_SRC /
# NOTECORE_SRC into NOTE_OUT.mvx
NOTEAPP := apps/notepad
NOTE_SRC ?= $(NOTEAPP)/note.c
NOTECORE_SRC ?= $(NOTEAPP)/notecore.c
NOTE_OUT ?= $(O4)/notepad
$(O4)/notepad.mvx: $(NOTEAPP)/note.c $(NOTEAPP)/notecore.c $(NOTEAPP)/notecore.h $(COMMONAPP)/edcore.c $(COMMONAPP)/edcore.h apps/mc/keys.h $(NOTEAPP)/icon.png $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/notepad/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s note-mut NOTE_SRC=$(NOTEAPP)/note.c NOTECORE_SRC=$(NOTEAPP)/notecore.c NOTE_OUT=$(O4)/notepad
note-mut:
	@mkdir -p $(NOTE_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(NOTEAPP) -iquote $(COMMONAPP) -iquote $(MCAPP) -c -o $(NOTE_OUT).d/note.o $(NOTE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(NOTEAPP) -iquote $(COMMONAPP) -iquote $(MCAPP) -c -o $(NOTE_OUT).d/notecore.o $(NOTECORE_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(COMMONAPP) -iquote $(MCAPP) -c -o $(NOTE_OUT).d/edcore.o $(COMMONAPP)/edcore.c
	$(O2LD) -o $(NOTE_OUT).elf $(OP)/crt0.o $(NOTE_OUT).d/note.o $(NOTE_OUT).d/notecore.o $(NOTE_OUT).d/edcore.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(NOTE_OUT).elf $(NOTE_OUT).mvx --name Notepad --version "$(call PKGVER,notepad)" --opens "txt md log cfg ini csv lua sh bas c h:open" --group utilities --gui --icon $(NOTEAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: note-mut

# О7.3 View.mvx: «Просмотр» (apps/view; icon.png: docs/sketches/o7_view.py --icons, committed); view-mut: from VIEW_SRC into VIEW_OUT.mvx
VIEWAPP := apps/view
VIEW_SRC ?= $(VIEWAPP)/view.c
VIEW_OUT ?= $(O4)/view
$(O4)/view.mvx: $(VIEWAPP)/view.c $(VIEWAPP)/zxpic.c $(VIEWAPP)/zxpic.h $(VIEWAPP)/icon.png os/exec/mvx2info.c os/include/os/mvx2info.h $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/view/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s view-mut VIEW_SRC=$(VIEWAPP)/view.c VIEW_OUT=$(O4)/view
view-mut:
	@mkdir -p $(VIEW_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(VIEWAPP) -c -o $(VIEW_OUT).d/view.o $(VIEW_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(VIEW_OUT).d/zxpic.o $(VIEWAPP)/zxpic.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(VIEW_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(VIEW_OUT).elf $(OP)/crt0.o $(VIEW_OUT).d/view.o $(VIEW_OUT).d/zxpic.o $(VIEW_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(VIEW_OUT).elf $(VIEW_OUT).mvx --name View --version "$(call PKGVER,view)" --opens 'png bmp jpg jpeg scr atr img lce mlt mc ifl mc4 bmc4 bsc stl hlr 3 mg1 mg2 mg4 mg8 sca sxg nxi sl2 ss3 sam3 ss4 ssx grf ch$$ hrg:open' --group media --gui --icon $(VIEWAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: view-mut
# Н3.3 Audius.mvx: «Audius» (apps/audius; aucore.c, aujson.c: the core, built on the PC too: n32audius; the approved
# sketch docs/sketches/n3-audius.png; aicons.h, icon.png: docs/sketches/n3_audius.py --icons, committed); audius-mut:
# from AUDIUS_SRC into AUDIUS_OUT.mvx
AUAPP   := apps/audius
AUDIUS_SRC ?= $(AUAPP)/audius.c
AUDIUS_OUT ?= $(O4)/audius
$(O4)/audius.mvx: $(AUAPP)/audius.c $(AUAPP)/aucore.c $(AUAPP)/aucore.h $(AUAPP)/aujson.c $(AUAPP)/aujson.h $(AUAPP)/aicons.h $(AUAPP)/icon.png os/exec/mvx2info.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h $(KB)/net.h os/include/l10n.h os/include/theme.h os/include/about.h packages/audius/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s audius-mut AUDIUS_SRC=$(AUAPP)/audius.c AUDIUS_OUT=$(O4)/audius
audius-mut:
	@mkdir -p $(AUDIUS_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(AUAPP) -c -o $(AUDIUS_OUT).d/audius.o $(AUDIUS_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(AUAPP) -c -o $(AUDIUS_OUT).d/aucore.o $(AUAPP)/aucore.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(AUAPP) -c -o $(AUDIUS_OUT).d/aujson.o $(AUAPP)/aujson.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(AUDIUS_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(AUDIUS_OUT).elf $(OP)/crt0.o $(AUDIUS_OUT).d/audius.o $(AUDIUS_OUT).d/aucore.o $(AUDIUS_OUT).d/aujson.o $(AUDIUS_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(AUDIUS_OUT).elf $(AUDIUS_OUT).mvx --name Audius --version "$(call PKGVER,audius)" --group media --gui --icon $(AUAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: audius-mut

# О7.4 Play.mvx: «Проигрыватель» (apps/play; picons.h, icon.png: docs/sketches/o7_media.py --icons, committed; MOD by
# third_party/micromod-20260303); play-mut: from PLAY_SRC into PLAY_OUT.mvx
PLAYAPP := apps/play
MMOD    := third_party/micromod-20260303
PLAY_SRC ?= $(PLAYAPP)/play.c
PLAY_OUT ?= $(O4)/play
$(O4)/play.mvx: $(PLAYAPP)/play.c $(PLAYAPP)/plist.c $(PLAYAPP)/plist.h $(KB)/net.h $(PLAYAPP)/picons.h $(PLAYAPP)/icon.png $(MMOD)/micromod.c $(MMOD)/micromod.h os/exec/mvx2info.c os/include/os/mvx2info.h $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/snd.h $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h os/include/about.h packages/play/package.txt tools/mkmvx2.py ld/os_mvx2.ld
	@$(MAKE) -s play-mut PLAY_SRC=$(PLAYAPP)/play.c PLAY_OUT=$(O4)/play
play-mut:
	@mkdir -p $(PLAY_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(PLAYAPP) -iquote $(MMOD) -c -o $(PLAY_OUT).d/play.o $(PLAY_SRC)
	$(CC) $(OSCFLAGS) -w -c -o $(PLAY_OUT).d/micromod.o $(MMOD)/micromod.c
	$(CC) $(OSCFLAGS) -c -o $(PLAY_OUT).d/plist.o $(PLAYAPP)/plist.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(PLAY_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(PLAY_OUT).elf $(OP)/crt0.o $(PLAY_OUT).d/play.o $(PLAY_OUT).d/micromod.o $(PLAY_OUT).d/plist.o $(PLAY_OUT).d/mvx2info.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(PLAY_OUT).elf $(PLAY_OUT).mvx --name Play --version "$(call PKGVER,play)" --opens "wav mod mid midi mp3 ogg flac aac m4a xm s3m it m3u m3u8 pls:open" --group media --gui --icon $(PLAYAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: play-mut
# o6icons: Files' icon store on the PC (tests/o6icons)
o6icons: $(FILESAPP)/icons.c $(FILESAPP)/icons.h $(COMMONAPP)/icon32.h $(wildcard tests/o6icons/* tests/o6icons/fake/* tests/o6icons/fake/os/*)
	@tests/o6icons/run.sh
.PHONY: o6icons
# О6.2 o6files: Files.mvx on an image of known files (tests/o6files); files-mut: Files.mvx from FILES_SRC into FILES_OUT.mvx
O6FS    := tests/o6files
$(O4)/o6files.mvx: $(O6FS)/filesmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/filesmain.o $<
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/filesblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o6files.elf $(KOBJ) $(O4)/filesmain.o $(O4)/filesblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o6files.elf $@ --cross $(CROSS) >/dev/null
$(O4)/o6files.img $(O4)/o6files.lst: $(O6FS)/mkimg.py tools/mkmvx2.py $(RUCATS) tests/l10n/add_ru.sh $(O4)/files.mvx $(O5M)/term.mvx $(O5L)/lua.mvx $(O5S)/sh.mvx $(O5C)/cat.mvx $(wildcard fonts/*.mvf)
	python3 $(O6FS)/mkimg.py $(O4)/o6files.img $(O4)/o6files.lst fonts $(O4)/files.mvx $(O5M)/term.mvx $(O5L)/lua.mvx $(O5S)/sh.mvx $(O5C)/cat.mvx
	python3 tools/mkmvx2.py $(O4)/files.elf $(O4)/notes.mvx --name Блокнот --opens "txt md:open" --gui --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
	MTOOLS_SKIP_CHECK=1 mcopy -i $(O4)/o6files.img $(O4)/notes.mvx ::System/Notes.mvx   # OS-API 61 р: a "Блокнот" (Files' code) the test moves to /disk/Programs
	@tests/l10n/add_ru.sh $(O4)/o6files.img   # О6.3: the Russian texts (ru catalogs, lang = ru)
files-mut:
	@mkdir -p $(FILES_OUT).d
	for f in $(FILESSRC); do s=$$f; [ "$$(basename $$f)" = "$$(basename $(FILES_SRC))" ] && s=$(FILES_SRC); \
		$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(FILESAPP) -iquote $(COMMONAPP) -c -o $(FILES_OUT).d/$$(basename $$f .c).o $$s || exit 1; done
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(FILES_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(FILES_OUT).elf $(OP)/crt0.o $(FILES_OUT).d/*.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(FILES_OUT).elf $(FILES_OUT).mvx --name Files --version "$(call PKGVER,files)" --gui --icon $(FILESAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/locale.imp >/dev/null
o6files: $(O4)/o6files.mvx $(O4)/o6files.img $(O3)/sd2a.img $(EMU) $(O6FS)/filescheck.py tests/o6ui/o6uicheck.py $(O4US)/uicheck.py $(O4FS)/mvfdraw.py
	@$(O6FS)/run.sh $(O4) $(EMU) $(O4)/o6files.mvx $(O4)/o6files.img $(O4)/o6files.lst $(O3)/sd2a.img "$(MAKE) -s -C $(CURDIR) files-mut" \
		$(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" "$(KOBJ) $(O4)/filesmain.o $(O4)/filesblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o6files files-mut
# О22 o22boot: a bare program (MVX1) instead of the system (mv_boot, correction 91), from Files too (tests/o22boot)
comma   := ,
O22HIGH := 0x240000
O22     := $(B)/o22
O22S    := tests/o22boot
o22ld    = $(if $(filter H,$1),s/0x010000. LENGTH = 4M - 0x10000/$(O22HIGH)$(comma) LENGTH = 4M - $(O22HIGH)/,)
$(O22)/probe_%.elf: $(O22S)/probe.S $(O22S)/probe.c ld/mvx.ld include/mv/hw.h
	@# H goes up over its own copy in the heap (copied from its end), B down over it (from its start): bootmain.c checks it
	@mkdir -p $(O22)
	sed '$(call o22ld,$*)' ld/mvx.ld > $(O22)/$*.ld
	$(CC) $(ARCH) -DPATTERN=$(if $(filter H,$*),1228800,$(if $(filter B,$*),1572864,40960)) -c -o $(O22)/ps_$*.o $(O22S)/probe.S
	$(CC) $(CFLAGS) --param=min-pagesize=0 -DNAME='"$*"' -c -o $(O22)/pc_$*.o $(O22S)/probe.c
	$(LD) $(subst ld/mvx.ld,$(O22)/$*.ld,$(LDFLAGS)) -o $@ $(O22)/ps_$*.o $(O22)/pc_$*.o
$(O22)/disk.img: $(O22S)/mkimg.py $(O22)/probe_A.elf $(O22)/probe_B.elf $(O22)/probe_H.elf $(O4)/files.mvx $(O5M)/term.mvx $(O5S)/sh.mvx $(wildcard fonts/*.mvf) $(RUCATS) tests/l10n/add_ru.sh
	python3 $(O22S)/mkimg.py $@ $(O22) $(O4)/files.mvx fonts $(CROSS)
	@tests/l10n/add_ru.sh $@
	MTOOLS_SKIP_CHECK=1 mcopy -o -i $@ ::bare.mvx $(O22)/bare.mvx
	MTOOLS_SKIP_CHECK=1 mmd -i $@ ::System/Bin
	MTOOLS_SKIP_CHECK=1 mcopy -o -i $@ $(O5M)/term.mvx ::Programs/Terminal.mvx
	MTOOLS_SKIP_CHECK=1 mcopy -o -i $@ $(O5S)/sh.mvx ::System/Bin/sh.mvx
$(O22)/direct.mvx $(O22)/high.mvx $(O22)/ask.mvx $(O22)/term.mvx: $(O22)/%.mvx: $(O22S)/bootmain.c $(O22)/blobs.o $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm $(if $(filter direct,$*),-DDIRECT='"bare.mvx"' -DHIGH_AT=0x10000)$(if $(filter high,$*),-DDIRECT='"high.mvx"' -DHIGH_AT=$(O22HIGH))$(if $(filter term,$*),-DTERM) -c -o $(O22)/$*.o $<
	$(LD) $(LDFLAGS) -o $(O22)/$*.elf $(KOBJ) $(O22)/$*.o $(O22)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O22)/$*.elf $@ --cross $(CROSS) >/dev/null
$(O22)/blobs.o: tests/o3fs/blobs.S $(O5L)/pack.pak
	@mkdir -p $(O22)
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $@ $<
o22boot: $(O22)/direct.mvx $(O22)/high.mvx $(O22)/ask.mvx $(O22)/term.mvx $(O22)/disk.img $(B)/loader.rom $(EMU) $(O22S)/run.sh
	@$(O22S)/run.sh $(O22) $(EMU) $(B)/loader.rom $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" "$(KOBJ)" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o22boot
# О6.3 o6en: the system in English, its built-in language (tests/o6en): titles checked, frames en_*.png to look at
$(O4)/o6en.mvx: tests/o6en/enmain.c tests/o3fs/blobs.S $(O4)/tabpack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/locale.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/enmain.o $<
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/tabpack.pak"' -c -o $(O4)/enblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o6en.elf $(KOBJ) $(O4)/enmain.o $(O4)/enblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o6en.elf $@ --cross $(CROSS) >/dev/null
o6en: $(O4)/o6en.mvx $(O4)/o6files.img $(O4)/settings.mvx $(EMU) tests/o6en/run.sh
	@tests/o6en/run.sh $(O4) $(EMU) $(O4)/o6en.mvx $(O4)/o6files.img $(O4)/settings.mvx
.PHONY: o6en
# О6.4 o6long: many programs at once (tests/o6long): the Dock, the sign's submenu, Alt+Tab
$(O4)/o6long.mvx: tests/o6long/longmain.c tests/o3fs/blobs.S $(O4)/tabpack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/longmain.o $<
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/tabpack.pak"' -c -o $(O4)/longblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o6long.elf $(KOBJ) $(O4)/longmain.o $(O4)/longblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o6long.elf $@ --cross $(CROSS) >/dev/null
o6long: $(O4)/o6long.mvx $(O4)/o6long.img $(O4)/icon_clock.mvx $(EMU) tests/o6long/run.sh tests/o6long/longcheck.py $(O4KS)/deskcheck.py
	@tests/o6long/run.sh $(O4) $(EMU) $(O4)/o6long.mvx $(O4)/o6long.img $(O4)/icon_clock.mvx $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/longmain.o $(O4)/longblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o6long
$(O4)/longname.mvx: $(O5M)/term.mvx tools/mkmvx2.py
	python3 tools/mkmvx2.py $(O5M)/term.elf $@ --name "Монитор памяти XL" --gui --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/locale.imp >/dev/null
$(O4)/o6long.img: tests/o6long/mkimg.sh $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx $(O5M)/term.mvx $(O4)/longname.mvx $(wildcard fonts/*.mvf) $(RUCATS) tests/l10n/add_ru.sh
	tests/o6long/mkimg.sh $@ fonts $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx $(O5M)/term.mvx $(O4)/longname.mvx
	@tests/l10n/add_ru.sh $@   # О6.3: the Russian texts (ru catalogs, lang = ru)

# О6.2 o6ui: the ui's side list, table, grid in a field, progress bar (tests/o6ui)
O6US    := tests/o6ui
$(O4)/o6ui.mvx: $(O6US)/uimain.c tests/o3fs/blobs.S $(O4)/uipack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o6uimain.o $(O6US)/uimain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/uipack.pak"' -c -o $(O4)/o6uiblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o6ui.elf $(KOBJ) $(O4)/o6uimain.o $(O4)/o6uiblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o6ui.elf $@ --cross $(CROSS) >/dev/null
o6ui: $(O4)/o6ui.mvx $(O4)/font.img $(EMU) $(O6US)/o6uicheck.py $(O4US)/uicheck.py $(O4KS)/deskcheck.py $(O4FS)/mvfdraw.py
	@$(O6US)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/o6uimain.o $(O4)/o6uiblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o6ui

# О6.2 o6vol: mv_volume_watch (dos 28), SD2's icon on the desktop (tests/o6vol)
O6VS    := tests/o6vol
$(O4)/o6vol.mvx: $(O6VS)/volmain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/volmain.o $(O6VS)/volmain.c
	$(LD) $(LDFLAGS) -o $(O4)/o6vol.elf $(KOBJ) $(O4)/volmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o6vol.elf $@ --cross $(CROSS) >/dev/null
o6vol: $(O4)/o6vol.mvx $(O4)/font.img $(O3)/sd2a.img $(EMU) $(O6VS)/volcheck.py $(O4KS)/deskcheck.py $(O4FS)/mvfdraw.py
	@$(O6VS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/volmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group" $(O4)/font.img $(O3)/sd2a.img
.PHONY: o6vol
# Б1.2 b1watch: mv_dir_watch (dos 40, correction 71) (tests/b1watch)
B1WS    := tests/b1watch
$(O4)/b1watch.mvx: $(B1WS)/watchmain.c $(KOBJ) $(KHDR) $(KB)/dos.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O4)/watchmain.o $(B1WS)/watchmain.c
	$(LD) $(LDFLAGS) -o $(O4)/b1watch.elf $(KOBJ) $(O4)/watchmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b1watch.elf $@ --cross $(CROSS) >/dev/null
b1watch: $(O4)/b1watch.mvx $(O4)/font.img $(EMU) $(B1WS)/run.sh $(B1WS)/mutants.sh
	@$(B1WS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/watchmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group" $(O4)/font.img
.PHONY: b1watch
# О7.1 o7snd: the snd mixer, its SND output sample by sample (tests/o7snd)
O7SS    := tests/o7snd
$(O4)/o7snd.mvx: $(O7SS)/sndmain.c $(KOBJ) $(KHDR) $(KB)/snd.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O4)/sndmain.o $(O7SS)/sndmain.c
	$(LD) $(LDFLAGS) -o $(O4)/o7snd.elf $(KOBJ) $(O4)/sndmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o7snd.elf $@ --cross $(CROSS) >/dev/null
o7snd: $(O4)/o7snd.mvx $(EMU) $(O7SS)/sndcheck.py $(O7SS)/run.sh
	@$(O7SS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/sndmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o7snd
# О7.2 o7midi: MIDI out and mv_beep (tests/o7midi)
O7MS    := tests/o7midi
$(O4)/o7midi.mvx: $(O7MS)/midimain.c $(KOBJ) $(KHDR) $(KB)/snd.h $(KB)/dos.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O4)/midimain.o $(O7MS)/midimain.c
	$(LD) $(LDFLAGS) -o $(O4)/o7midi.elf $(KOBJ) $(O4)/midimain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o7midi.elf $@ --cross $(CROSS) >/dev/null
o7midi: $(O4)/o7midi.mvx $(EMU) $(O7MS)/midicheck.py $(O7MS)/run.sh
	@$(O7MS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/midimain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o7midi
# О25 o25dev: the pads, the LED matrix, MIDI in, /dev/usb, the reload (OS-API 93; tests/o25dev)
O25S    := tests/o25dev
$(O4)/o25dev.mvx: $(O25S)/devmain.c $(KOBJ) $(KHDR) $(KB)/snd.h $(KB)/dos.h $(KB)/gfx.h $(KB)/wm.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(O4)/devmain.o $(O25S)/devmain.c
	$(LD) $(LDFLAGS) -o $(O4)/o25dev.elf $(KOBJ) $(O4)/devmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o25dev.elf $@ --cross $(CROSS) >/dev/null
o25dev: $(O4)/o25dev.mvx $(EMU) $(O25S)/devcheck.py $(O25S)/run.sh
	@$(O25S)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/devmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o25dev
# О26 o26auto: the programs opened at the start (os/wm/autostart.h, wm, the Dock's menu, Settings' page; tests/o26auto)
O26A    := tests/o26auto
$(O4)/o26auto.mvx: $(O26A)/automain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o26main.o $(O26A)/automain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/o26blobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o26auto.elf $(KOBJ) $(O4)/o26main.o $(O4)/o26blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o26auto.elf $@ --cross $(CROSS) >/dev/null
o26auto: $(O4)/o26auto.mvx $(O4)/settings.mvx $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx $(O4)/font.img $(O3)/sd2a.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O26A)/autocheck.py $(O26A)/run.sh $(wildcard $(O26A)/ref/*)
	@$(O26A)/run.sh $(O4) $(EMU) $(O4)/o26auto.mvx $(O4)/settings.mvx "$(MAKE) -s -C $(CURDIR) settings-mut" $(O3)/sd2a.img \
		$(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" "$(KOBJ) $(O4)/o26main.o $(O4)/o26blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o26auto
# О27 o27look: the look of the system - the theme, the small font, the Dock (OS-API 95; wm, ui, Settings' page; tests/o27look)
O27L    := tests/o27look
$(O4)/o27look.mvx: $(O27L)/lookmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o27main.o $(O27L)/lookmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/o27blobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o27look.elf $(KOBJ) $(O4)/o27main.o $(O4)/o27blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o27look.elf $@ --cross $(CROSS) >/dev/null
o27look: $(O4)/o27look.mvx $(O4)/settings.mvx $(O4)/icon_paint.mvx $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O27L)/lookcheck.py $(O27L)/run.sh $(wildcard $(O27L)/ref/*)
	@$(O27L)/run.sh $(O4) $(EMU) $(O4)/o27look.mvx $(O4)/settings.mvx "$(MAKE) -s -C $(CURDIR) settings-mut" \
		$(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" "$(KOBJ) $(O4)/o27main.o $(O4)/o27blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o27look

# О31 o31about: the window "About" (os/include/about.h) of every program of packages/ built here (tests/o31about)
O31A    := tests/o31about
O31APPS := $(foreach p,audius calc catalog charmap clock devices files irc monitor notepad paint play screenshot settings view cards checkers chess corners durak fifteen gomoku mines nardy ships tictac,$(O4)/$(p).mvx) $(O4)/bbs.mvx $(O4)/plasma.mvx $(O4)/videotex.mvx $(O4)/news.mvx $(O4)/mesh.mvx $(O4)/telega.mvx $(O4)/tnfs.mvx $(O4)/share.mvx $(O4)/mail.mvx
$(O4)/o31about.mvx: $(O31A)/aboutmain.c tests/o3fs/blobs.S $(ROOT)/build/o6board/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/locale.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o31main.o $(O31A)/aboutmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(ROOT)/build/o6board/pack.pak"' -c -o $(O4)/o31blobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o31about.elf $(KOBJ) $(O4)/o31main.o $(O4)/o31blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o31about.elf $@ --cross $(CROSS) >/dev/null
o31about: $(O4)/o31about.mvx $(O31APPS) $(O4)/font.img $(EMU) os/include/about.h $(wildcard packages/*/package.txt) $(RUCATS) tests/l10n/add_ru.sh $(O31A)/aboutcheck.py $(O31A)/run.sh $(wildcard $(O31A)/ref/*)
	@$(O31A)/run.sh $(O4) $(EMU) $(O4)/o31about.mvx "$(MAKE) -s -C $(CURDIR) chess-mut" "$(MAKE) -s -C $(CURDIR) play-mut"
.PHONY: o31about

# О35 o35mem: what every program takes of the memory, a measurement (tests/o35mem; not in check)
O35M    := tests/o35mem
$(O4)/o35mem.mvx: $(O35M)/memmain.c tests/o3fs/blobs.S $(ROOT)/build/o6board/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o35main.o $(O35M)/memmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(ROOT)/build/o6board/pack.pak"' -c -o $(O4)/o35blobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o35mem.elf $(KOBJ) $(O4)/o35main.o $(O4)/o35blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o35mem.elf $@ --cross $(CROSS) >/dev/null
o35mem: $(O4)/o35mem.mvx $(O31APPS) $(O4)/font.img $(EMU)
	@$(O35M)/run.sh $(O4) $(EMU) $(O4)/o35mem.mvx
.PHONY: o35mem

# О28 o28power: switching off, restarts, the safe mode (OS-API 96; the kernel, the boot ROM, fs, locale, wm, Power.mvx; tests/o28power)
O28P    := tests/o28power
O28     := $(B)/o28
$(O28)/powermain.mvx: $(O28P)/powermain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/locale.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O28)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O28)/main.o $(O28P)/powermain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O28)/blobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O28)/powermain.elf $(KOBJ) $(O28)/main.o $(O28)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O28)/powermain.elf $@ --bootpic --cross $(CROSS) >/dev/null
$(O28)/stub.mvx: $(O28P)/stub.c $(OP)/crt0.o $(O2)/c.imp $(KB)/gfx.h $(KB)/wm.h $(KB)/exec.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O28)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O28)/stub.o $<
	$(O2LD) -o $(O28)/stub.elf $(OP)/crt0.o $(O28)/stub.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld
	python3 tools/mkmvx2.py $(O28)/stub.elf $@ --name Stub --gui --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp >/dev/null
o28power: $(O28)/powermain.mvx $(O28)/stub.mvx $(O4)/power.mvx $(O4)/font.img $(O3)/sd2a.img $(B)/loader.rom os/pics/Boot.mvp $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O28P)/powercheck.py $(O28P)/run.sh $(wildcard $(O28P)/ref/*)
	@$(O28P)/run.sh $(O28) $(EMU) $(O4) $(O3)/sd2a.img "$(MAKE) -s -C $(CURDIR)" \
		$(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" "$(KOBJ) $(O28)/main.o $(O28)/blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o28power

# О25.4 o25app: «Проверка устройств» (tests/o25app)
O25A    := tests/o25app
$(O4)/o25app.mvx: $(O25A)/appmain.c $(KOBJ) $(KHDR) $(KB)/snd.h $(KB)/dos.h $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h ld/mvx.ld tests/o3fs/blobs.S $(O5L)/pack.pak
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o25appmain.o $(O25A)/appmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/o25appblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o25app.elf $(KOBJ) $(O4)/o25appmain.o $(O4)/o25appblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o25app.elf $@ --cross $(CROSS) >/dev/null
o25app: $(O4)/o25app.mvx $(O4)/devices.mvx $(O4)/font.img $(EMU) $(DEVAPP)/ru.cat tests/l10n/add_ru.sh $(O25A)/appcheck.py $(O25A)/run.sh $(wildcard $(O25A)/ref/*)
	@$(O25A)/run.sh $(O4) $(EMU) $(O4)/o25app.mvx $(O4)/devices.mvx "$(MAKE) -s -C $(CURDIR) devices-mut"
.PHONY: o25app
# О7.4 o7ui: the ui's slider and the buttons' signs (tests/o7ui)
O7US    := tests/o7ui
$(O4)/o7ui.mvx: $(O7US)/uimain.c tests/o3fs/blobs.S $(O4)/uipack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o7uimain.o $(O7US)/uimain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/uipack.pak"' -c -o $(O4)/o7uiblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o7ui.elf $(KOBJ) $(O4)/o7uimain.o $(O4)/o7uiblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o7ui.elf $@ --cross $(CROSS) >/dev/null
o7ui: $(O4)/o7ui.mvx $(O4)/font.img $(EMU) $(O7US)/o7uicheck.py $(O4US)/uicheck.py $(O4FS)/mvfdraw.py
	@$(O7US)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/o7uimain.o $(O4)/o7uiblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o7ui

# Н3.4 n34own: OS-API 82, the program's own place in ui (MV_UI_OWN; tests/n34own)
N34OS   := tests/n34own
$(O4)/n34own.mvx: $(N34OS)/ownmain.c tests/o3fs/blobs.S $(O4)/uipack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/ui.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/n34ownmain.o $(N34OS)/ownmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/uipack.pak"' -c -o $(O4)/n34ownblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/n34own.elf $(KOBJ) $(O4)/n34ownmain.o $(O4)/n34ownblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/n34own.elf $@ --cross $(CROSS) >/dev/null
n34own: $(O4)/n34own.mvx $(O4)/font.img $(EMU) $(N34OS)/run.sh
	@$(N34OS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/n34ownmain.o $(O4)/n34ownblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: n34own

# О7.4 o7mod: micromod on the 68000 (tests/o7mod)
O7DS    := tests/o7mod
$(O4)/o7mod.mvx: $(O7DS)/modmain.c $(MMOD)/micromod.c $(MMOD)/micromod.h $(KOBJ) $(KHDR) $(KB)/dos.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -c -o $(O4)/modmain.o $(O7DS)/modmain.c
	$(CC) $(KCFLAGS) -w -c -o $(O4)/micromod.o $(MMOD)/micromod.c
	$(LD) $(LDFLAGS) -o $(O4)/o7mod.elf $(KOBJ) $(O4)/modmain.o $(O4)/micromod.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o7mod.elf $@ --cross $(CROSS) >/dev/null
# О11.2: the same kernel over os/script/mmod.c (micromod's state in struct mm, tools/mkmmod.py; mmod.c must be what
# the tool makes of micromod.c now)
$(O4)/o7mmod.mvx: $(O7DS)/modmain.c $(O7DS)/mmshim.c os/script/mmod.c os/script/mmod.h $(MMOD)/micromod.c tools/mkmmod.py $(KOBJ) $(KHDR) $(KB)/dos.h ld/mvx.ld
	@mkdir -p $(O4)/mmgen
	python3 tools/mkmmod.py $(MMOD)/micromod.c $(O4)/mmgen/mmod.c $(O4)/mmgen/mmod.h >/dev/null
	@cmp -s $(O4)/mmgen/mmod.c os/script/mmod.c && cmp -s $(O4)/mmgen/mmod.h os/script/mmod.h || { echo "os/script/mmod.c / .h: not what tools/mkmmod.py makes (run it)"; exit 1; }
	$(CC) $(KCFLAGS) -c -o $(O4)/modmain.o $(O7DS)/modmain.c
	$(CC) $(KCFLAGS) -c -o $(O4)/mmshim.o $(O7DS)/mmshim.c
	$(CC) $(KCFLAGS) -w -c -o $(O4)/mmod.o os/script/mmod.c
	$(LD) $(LDFLAGS) -o $(O4)/o7mmod.elf $(KOBJ) $(O4)/modmain.o $(O4)/mmshim.o $(O4)/mmod.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o7mmod.elf $@ --cross $(CROSS) >/dev/null
o7mod: $(O4)/o7mod.mvx $(O4)/o7mmod.mvx $(EMU) $(O7DS)/mkmod.py $(O7DS)/modref.c $(O7DS)/run.sh
	@$(O7DS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/modmain.o $(O4)/micromod.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group" $(MMOD)/micromod.c
.PHONY: o7mod
# О7.3 o7img: mv_image_load / _ex / info on BMP, PNG, JPEG (tests/o7img; imgcheck.py point by point, tjref = TJpgDec on the PC)
O7IS    := tests/o7img
$(O4)/o7img.mvx: $(O7IS)/imgmain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/dos.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -c -o $(O4)/imgmain.o $(O7IS)/imgmain.c
	$(LD) $(LDFLAGS) -o $(O4)/o7img.elf $(KOBJ) $(O4)/imgmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o7img.elf $@ --cross $(CROSS) >/dev/null
o7img: $(O4)/o7img.mvx $(EMU) $(O7IS)/imgcheck.py $(O7IS)/tjref.c $(O7IS)/dflhost.c os/gfx/deflate.c os/gfx/deflate.h $(O7IS)/run.sh
	@$(O7IS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS)" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/imgmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o7img
# О6.3 o6locale: the keymaps' files, locale.cfg, mv_locale_get / set, wm's switch (tests/o6locale)
O6LS    := tests/o6locale
$(O4)/o6locale.mvx: $(O6LS)/locmain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/locale.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/locmain.o $(O6LS)/locmain.c
	$(LD) $(LDFLAGS) -o $(O4)/o6locale.elf $(KOBJ) $(O4)/locmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o6locale.elf $@ --cross $(CROSS) >/dev/null
o6locale: $(O4)/o6locale.mvx $(O4)/font.img $(EMU) os/locale/keymaps/RU.kmap os/locale/keymaps/UA.kmap
	@$(O6LS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/locmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o6locale
# О7.3 o7view: View.mvx (tests/o7view)
O7VS    := tests/o7view
$(O4)/o7view.mvx: $(O7VS)/viewmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/viewmain.o $(O7VS)/viewmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/viewblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o7view.elf $(KOBJ) $(O4)/viewmain.o $(O4)/viewblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o7view.elf $@ --cross $(CROSS) >/dev/null
o7view: $(O4)/o7view.mvx $(O4)/view.mvx $(O4)/font.img $(EMU) $(VIEWAPP)/ru.cat $(O7VS)/viewcheck.py $(O7VS)/run.sh tests/o7img/imgcheck.py tests/o7img/tjref.c
	@$(O7VS)/run.sh $(O4) $(EMU) $(O4)/o7view.mvx $(O4)/view.mvx "$(MAKE) -s -C $(CURDIR) view-mut"
.PHONY: o7view
# Н3.3 n33audius: Audius.mvx in the emulator against a made-up Audius API (tests/n33audius/srv.py)
N33S    := tests/n33audius
$(O4)/n33audius.mvx: $(N33S)/audmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/snd.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/n33main.o $(N33S)/audmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/n33blobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/n33audius.elf $(KOBJ) $(O4)/n33main.o $(O4)/n33blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/n33audius.elf $@ --cross $(CROSS) >/dev/null
n33audius: $(O4)/n33audius.mvx $(O4)/audius.mvx $(O4)/font.img $(EMU) $(AUAPP)/ru.cat $(N33S)/run.sh $(N33S)/srv.py $(N33S)/n33check.py $(wildcard $(N33S)/ref/*)
	@$(N33S)/run.sh $(O4) $(EMU) $(O4)/n33audius.mvx $(O4)/audius.mvx "$(MAKE) -s -C $(CURDIR) audius-mut" $(O4)/font.img
.PHONY: n33audius

# О7.4 o7play: Play.mvx (tests/o7play)
O7PS    := tests/o7play
$(O4)/o7play.mvx: $(O7PS)/playmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/snd.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/playmain.o $(O7PS)/playmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/playblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o7play.elf $(KOBJ) $(O4)/playmain.o $(O4)/playblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o7play.elf $@ --cross $(CROSS) >/dev/null
o7play: $(O4)/o7play.mvx $(O4)/play.mvx $(O4)/font.img $(EMU) $(PLAYAPP)/ru.cat $(O7PS)/playcheck.py $(O7PS)/run.sh $(O7DS)/mkmod.py $(O7DS)/modref.c tests/o7snd/sndcheck.py
	@$(O7PS)/run.sh $(O4) $(EMU) $(O4)/o7play.mvx $(O4)/play.mvx "$(MAKE) -s -C $(CURDIR) play-mut"
# Н2.3 n23play: Play.mvx with the emulator's ZiFi32 (MP3 by ID3, the tracker, IT refused, M3U, the radio, «Открыть
# адрес…») and without it (micromod's MOD); plist.c on the PC (plisttest.c)
N23S    := tests/n23play
$(O4)/n23play.mvx: $(N23S)/playmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/snd.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/n23main.o $(N23S)/playmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/n23blobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/n23play.elf $(KOBJ) $(O4)/n23main.o $(O4)/n23blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/n23play.elf $@ --cross $(CROSS) >/dev/null
n23play: $(O4)/n23play.mvx $(O4)/play.mvx $(O4)/font.img $(EMU) $(PLAYAPP)/ru.cat $(PLAYAPP)/plist.c $(PLAYAPP)/plist.h $(N23S)/run.sh $(N23S)/plisttest.c $(N23S)/mkfiles.py $(N23S)/n23check.py $(O7DS)/mkmod.py $(wildcard $(N23S)/ref/*)
	@$(N23S)/run.sh $(O4) $(EMU) $(O4)/n23play.mvx $(O4)/play.mvx "$(MAKE) -s -C $(CURDIR) play-mut" $(O4)/font.img
.PHONY: n23play
# Н3.0 n30full: full screen windows (tests/n30full; OS-API 80)
N30F    := tests/n30full
$(O4)/n30full.mvx: $(N30F)/fullmain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h os/wm/frame.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/fullmain.o $(N30F)/fullmain.c
	$(LD) $(LDFLAGS) -o $(O4)/n30full.elf $(KOBJ) $(O4)/fullmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/n30full.elf $@ --cross $(CROSS) >/dev/null
n30full: $(O4)/n30full.mvx $(O4)/font.img $(EMU) $(N30F)/fullcheck.py $(N30F)/run.sh os/wm/menu.h
	@$(N30F)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/fullmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: n30full
# Н3.2 n32audius: the Audius client's core on the PC (tests/n32audius: made-up answers, the requests, hosts, cache)
N32S    := tests/n32audius
n32audius: $(AUAPP)/aucore.c $(AUAPP)/aucore.h $(AUAPP)/aujson.c $(AUAPP)/aujson.h $(N32S)/auhost.c $(N32S)/mkjson.py $(N32S)/run.sh $(N32S)/mutants.sh
	@$(N32S)/run.sh $(CC) "$(OSCFLAGS)"
.PHONY: n32audius
.PHONY: o7play
# Б2.1 b2load: the sound under load measured (tests/b2load; a table) and its bounds (Б2.2)
B2LS    := tests/b2load
$(O4)/b2load.mvx: $(B2LS)/loadmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/snd.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/b2loadmain.o $(B2LS)/loadmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/b2loadblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b2load.elf $(KOBJ) $(O4)/b2loadmain.o $(O4)/b2loadblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b2load.elf $@ --cross $(CROSS) >/dev/null
# Б2.3: the program starts alone (B2_APPS_ONLY), for --prof-cycles (tests/b2load/prof.sh)
$(O4)/b2apps.mvx: $(B2LS)/loadmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/snd.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -DB2_APPS_ONLY -Ios/exec -Ios/wm -c -o $(O4)/b2appsmain.o $(B2LS)/loadmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/b2appsblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b2apps.elf $(KOBJ) $(O4)/b2appsmain.o $(O4)/b2appsblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b2apps.elf $@ --cross $(CROSS) >/dev/null
b2prof: $(O4)/b2apps.mvx $(O4)/play.mvx $(O4)/view.mvx $(O4)/paint.mvx $(O4)/notepad.mvx $(O4)/calc.mvx $(O4)/monitor.mvx $(O4)/font.img $(EMU)
	@$(B2LS)/prof.sh $(O4) $(EMU) $(O4)/b2apps
.PHONY: b2prof
b2load: $(O4)/b2load.mvx $(O4)/play.mvx $(O4)/view.mvx $(O4)/paint.mvx $(O4)/notepad.mvx $(O4)/calc.mvx $(O4)/monitor.mvx $(O4)/font.img $(EMU) $(B2LS)/mkfiles.py $(B2LS)/run.sh $(O7DS)/mkmod.py
	@$(B2LS)/run.sh $(O4) $(EMU) $(O4)/b2load.mvx $(O4)/play.mvx "$(MAKE) -s -C $(CURDIR) play-mut"
.PHONY: b2load
# О39 o39bar: the top bar's keymap and clock by the mouse (tests/o39bar)
O39B    := tests/o39bar
$(O4)/o39bar.mvx: $(O39B)/barmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/locale.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/barmain.o $(O39B)/barmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/barblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o39bar.elf $(KOBJ) $(O4)/barmain.o $(O4)/barblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o39bar.elf $@ --cross $(CROSS) >/dev/null
o39bar: $(O4)/o39bar.mvx $(O4)/font.img $(O4)/settings.mvx $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O39B)/barcheck.py $(O39B)/run.sh $(wildcard $(O39B)/ref/*)
	@$(O39B)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" 		"$(KOBJ) $(O4)/barmain.o $(O4)/barblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group" $(O4)/settings.mvx
.PHONY: o39bar
# О41 o41weather: the weather of the top bar (wxcore.h on the PC, wm's mark and popover, Settings' «Погода», the command
# weather -check) against tests/o41weather/wxsrv.py
O41T    := tests/o41weather
$(O4)/o41weather.mvx: $(O41T)/wxmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/locale.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/wxmain.o $(O41T)/wxmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/wxblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o41weather.elf $(KOBJ) $(O4)/wxmain.o $(O4)/wxblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o41weather.elf $@ --cross $(CROSS) >/dev/null
o41weather: $(O4)/o41weather.mvx $(O4)/font.img $(O4)/settings.mvx $(ROOT)/build/o41weather/weather.mvx os/wm/wxicons.png $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O41T)/wxhost.c $(O41T)/wxsrv.py $(O41T)/wxcheck.py $(O41T)/run.sh $(wildcard $(O41T)/ref/*)
	@$(O41T)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/wxmain.o $(O4)/wxblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group" $(O4)/settings.mvx $(ROOT)/build/o41weather/weather.mvx "$(MAKE) -s -C $(CURDIR) settings-mut"
.PHONY: o41weather
# О42 o42dock: the Dock's icons moved, by the mouse and from their menu (os/wm/dockmove.h; tests/o42dock)
O42T    := tests/o42dock
$(O4)/o42dock.mvx: $(O42T)/movemain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/o42main.o $(O42T)/movemain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/o42blobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o42dock.elf $(KOBJ) $(O4)/o42main.o $(O4)/o42blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o42dock.elf $@ --cross $(CROSS) >/dev/null
o42dock: $(O4)/o42dock.mvx $(O4)/settings.mvx $(O4)/calc.mvx $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O42T)/movecheck.py $(O42T)/run.sh $(wildcard $(O42T)/ref/*)
	@$(O42T)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/o42main.o $(O4)/o42blobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o42dock

# О7.4 o7vol: the volume in wm's top bar (tests/o7vol; OS-API 67 E)
O7VL    := tests/o7vol
$(O4)/o7vol.mvx: $(O7VL)/volmain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/snd.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/volmain.o $(O7VL)/volmain.c
	$(LD) $(LDFLAGS) -o $(O4)/o7vol.elf $(KOBJ) $(O4)/volmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o7vol.elf $@ --cross $(CROSS) >/dev/null
o7vol: $(O4)/o7vol.mvx $(O4)/font.img $(EMU) $(O7VL)/volcheck.py $(O7VL)/run.sh
	@$(O7VL)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/volmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o7vol
# Б1.1 b1calc: the Calculator (tests/b1calc): calccore.c on the PC, Calculator.mvx in the emulator
B1CS    := tests/b1calc
$(O4)/b1calc.mvx: $(B1CS)/calcmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/calcmain.o $(B1CS)/calcmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/calcblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b1calc.elf $(KOBJ) $(O4)/calcmain.o $(O4)/calcblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b1calc.elf $@ --cross $(CROSS) >/dev/null
b1calc: $(O4)/b1calc.mvx $(O4)/calc.mvx $(O4)/font.img $(EMU) $(CALCAPP)/ru.cat $(B1CS)/calchost.c $(B1CS)/calccheck.py $(B1CS)/mutants.sh $(B1CS)/run.sh $(wildcard $(B1CS)/ref/*)
	@$(B1CS)/run.sh $(O4) $(EMU) $(O4)/b1calc.mvx $(O4)/calc.mvx "$(MAKE) -s -C $(CURDIR) calc-mut"
.PHONY: b1calc
# Б1.3 b1clock: the Clock (tests/b1clock): clockcore.c on the PC, Clock.mvx in the emulator (--rtc: a fixed time)
B1KS    := tests/b1clock
$(O4)/b1clock.mvx: $(B1KS)/clockmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/clockmain.o $(B1KS)/clockmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/clockblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b1clock.elf $(KOBJ) $(O4)/clockmain.o $(O4)/clockblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b1clock.elf $@ --cross $(CROSS) >/dev/null
b1clock: $(O4)/b1clock.mvx $(O4)/clock.mvx $(O4)/font.img $(EMU) $(CLOCKAPP)/ru.cat tools/mksounds.py $(B1KS)/clockhost.c $(B1KS)/clockcheck.py $(B1KS)/mutants.sh $(B1KS)/run.sh $(wildcard $(B1KS)/ref/*)
	@$(B1KS)/run.sh $(O4) $(EMU) $(O4)/b1clock.mvx $(O4)/clock.mvx "$(MAKE) -s -C $(CURDIR) clock-mut"
.PHONY: b1clock

# Б1.5 b1mon: the system monitor (tests/b1mon): moncore.c on the PC, Monitor.mvx in the emulator (frames from a file's
# tasks, the live ones: a spinning task, stopping the Clock stub)
B1MS    := tests/b1mon
$(O4)/b1mon.mvx: $(B1MS)/monmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/monmain.o $(B1MS)/monmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/monblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b1mon.elf $(KOBJ) $(O4)/monmain.o $(O4)/monblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b1mon.elf $@ --cross $(CROSS) >/dev/null
b1mon: $(O4)/b1mon.mvx $(O4)/monitor.mvx $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(B1MS)/monhost.c $(B1MS)/moncheck.py $(B1MS)/mutants.sh $(B1MS)/run.sh $(wildcard $(B1MS)/ref/*)
	@$(B1MS)/run.sh $(O4) $(EMU) $(O4)/b1mon.mvx $(O4)/monitor.mvx "$(MAKE) -s -C $(CURDIR) monitor-mut" $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx
.PHONY: b1mon

# Б1.6 b1chars: the character map (tests/b1chars): charcore.c on the PC, CharMap.mvx in the emulator (frames, the live
# checks: the keys, the clipboard, «Перейти», charmap.cfg)
B1HS    := tests/b1chars
$(O4)/b1chars.mvx: $(B1HS)/charmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/charmain.o $(B1HS)/charmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/charblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b1chars.elf $(KOBJ) $(O4)/charmain.o $(O4)/charblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b1chars.elf $@ --cross $(CROSS) >/dev/null
b1chars: $(O4)/b1chars.mvx $(O4)/charmap.mvx $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh tools/mkcharnames.py $(B1HS)/charhost.c $(B1HS)/charcheck.py $(B1HS)/mutants.sh $(B1HS)/run.sh $(wildcard $(B1HS)/ref/*)
	@$(B1HS)/run.sh $(O4) $(EMU) $(O4)/b1chars.mvx $(O4)/charmap.mvx "$(MAKE) -s -C $(CURDIR) charmap-mut"
.PHONY: b1chars

# Б1.7 b1shot: the screenshot (tests/b1shot): shotcore.c on the PC, OS-API 73 (wm 30 / 31, PrtSc) and Screenshot.mvx
# in the emulator (the pictures taken against the emulator's frames, the program's frames, screenshot.cfg)
B1SS    := tests/b1shot
$(O4)/b1shot.mvx: $(B1SS)/shotmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/shotmain.o $(B1SS)/shotmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/shotblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b1shot.elf $(KOBJ) $(O4)/shotmain.o $(O4)/shotblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b1shot.elf $@ --cross $(CROSS) >/dev/null
b1shot: $(O4)/b1shot.mvx $(O4)/screenshot.mvx $(O4)/calc.mvx $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(B1SS)/shothost.c $(B1SS)/shotcheck.py $(B1SS)/mutants.sh $(B1SS)/run.sh $(wildcard $(B1SS)/ref/*)
	@$(B1SS)/run.sh $(O4) $(EMU) $(O4)/b1shot.mvx $(O4)/screenshot.mvx $(O4)/calc.mvx "$(MAKE) -s -C $(CURDIR) screenshot-mut" \
		$(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" "$(KOBJ) $(O4)/shotmain.o $(O4)/shotblobs.o" \
		"-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: b1shot
# Б1.8 b1mines: «Сапёр» (tests/b1mines): minecore.c on the PC, Mines.mvx in the emulator (minecore.c built in: the fields)
B1MN    := tests/b1mines
$(O4)/b1mines.mvx: $(B1MN)/minemain.c $(MINESAPP)/minecore.c $(MINESAPP)/minecore.h tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/minemain.o $(B1MN)/minemain.c
	$(CC) $(KCFLAGS) -c -o $(O4)/minecore_k.o $(MINESAPP)/minecore.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/mineblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b1mines.elf $(KOBJ) $(O4)/minemain.o $(O4)/minecore_k.o $(O4)/mineblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b1mines.elf $@ --cross $(CROSS) >/dev/null
b1mines: $(O4)/b1mines.mvx $(O4)/mines.mvx $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(B1MN)/minehost.c $(B1MN)/minecheck.py $(B1MN)/mutants.sh $(B1MN)/run.sh $(wildcard $(B1MN)/ref/*)
	@$(B1MN)/run.sh $(O4) $(EMU) $(O4)/b1mines.mvx $(O4)/mines.mvx "$(MAKE) -s -C $(CURDIR) mines-mut"
.PHONY: b1mines
# О21.2 o21ships: «Морской бой» (tests/o21ships): shipcore.c on the PC (shiphost.c), then Ships.mvx in the emulator
# (shipmain.c, shipcore.c built in) with the net task, against fakesrv.py and shipbot (the other player, on the PC)
O21S    := tests/o21ships
$(O4)/o21ships.mvx: $(O21S)/shipmain.c tests/o21games/netwait.h $(SHIPSAPP)/shipcore.c $(SHIPSAPP)/shipcore.h tests/o3fs/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/shipmain.o $(O21S)/shipmain.c
	$(CC) $(KCFLAGS) -c -o $(O4)/shipcore_k.o $(SHIPSAPP)/shipcore.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/shipblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o21ships.elf $(KOBJ) $(O4)/shipmain.o $(O4)/shipcore_k.o $(O4)/shipblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o21ships.elf $@ --cross $(CROSS) >/dev/null
o21ships: $(O4)/o21ships.mvx $(O4)/ships.mvx $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O21S)/run.sh $(O21S)/shiphost.c $(O21S)/shipbot.c $(O21S)/shipcheck.py $(wildcard $(O21S)/ref/*) tests/o21games/fakesrv.py $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h)
	@$(O21S)/run.sh $(ROOT)/build/o21ships $(O4) $(EMU) $(O4)/o21ships.mvx $(O4)/ships.mvx "$(MAKE) -s -C $(CURDIR) ships-mut"
.PHONY: o21ships
# О21.3 o21durak: «Дурак» (tests/o21durak): durcore.c on the PC (durhost.c), its mutants; then Durak.mvx in the
# emulator (durmain.c) with the net task, against fakesrv.py and durbot (the other player, on the PC)
O21D    := tests/o21durak
$(O4)/o21durak.mvx: $(O21D)/durmain.c tests/o21games/netwait.h tests/o3fs/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/durmain.o $(O21D)/durmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/durblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o21durak.elf $(KOBJ) $(O4)/durmain.o $(O4)/durblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o21durak.elf $@ --cross $(CROSS) >/dev/null
o21durak: $(O4)/o21durak.mvx $(O4)/durak.mvx $(O4)/ships.mvx $(O4)/cards.pak $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O21D)/run.sh $(O21D)/durhost.c $(O21D)/durbot.c $(O21D)/durcheck.py $(wildcard $(O21D)/ref/*) apps/durak/durcore.c apps/durak/durcore.h tests/mutgate.sh tests/o21games/fakesrv.py $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h)
	@$(O21D)/run.sh $(ROOT)/build/o21durak $(O4) $(EMU) $(O4)/o21durak.mvx $(O4)/durak.mvx "$(MAKE) -s -C $(CURDIR) durak-mut"
.PHONY: o21durak
# О21.4 o21chess: chess (tests/o21chess): chesscore.c + chessai.c on the PC (chhost.c), their mutants; the same engine on
# the 68000 (chspeed.c, a kernel test): the PC's moves, the speed
O21C    := tests/o21chess
$(O4)/chspeed.mvx: $(O21C)/chspeed.c $(CHESSAPP)/chesscore.c $(CHESSAPP)/chessai.c $(CHESSAPP)/chesscore.h $(CHESSAPP)/chessint.h $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -D__MALVINA_OS -iquote $(CHESSAPP) -c -o $(O4)/chspeed.o $(O21C)/chspeed.c
	$(CC) $(KCFLAGS) -iquote $(CHESSAPP) -c -o $(O4)/chesscore_k.o $(CHESSAPP)/chesscore.c
	$(CC) $(KCFLAGS) -iquote $(CHESSAPP) -c -o $(O4)/chessai_k.o $(CHESSAPP)/chessai.c
	$(LD) $(LDFLAGS) -o $(O4)/chspeed.elf $(KOBJ) $(O4)/chspeed.o $(O4)/chesscore_k.o $(O4)/chessai_k.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/chspeed.elf $@ --cross $(CROSS) >/dev/null
$(O4)/o21chess.mvx: $(O21C)/chmain.c tests/o21games/netwait.h tests/o3fs/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/chmain.o $(O21C)/chmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/chblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o21chess.elf $(KOBJ) $(O4)/chmain.o $(O4)/chblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o21chess.elf $@ --cross $(CROSS) >/dev/null
o21chess: $(O4)/chspeed.mvx $(O4)/o21chess.mvx $(O4)/chess.mvx $(O4)/chess.pak $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O21C)/run.sh $(O21C)/chhost.c $(O21C)/chbot.c $(O21C)/chcheck.py $(wildcard $(O21C)/ref/*) tests/mutgate.sh tests/o21games/fakesrv.py $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h)
	@$(O21C)/run.sh $(ROOT)/build/o21chess $(EMU) $(O4)/chspeed.mvx $(O4) $(O4)/o21chess.mvx $(O4)/chess.mvx "$(MAKE) -s -C $(CURDIR) chess-mut"
.PHONY: o21chess
# О21.5 o21checkers: checkers (tests/o21checkers), as o21chess
O21K    := tests/o21checkers
$(O4)/ckspeed.mvx: $(O21K)/ckspeed.c $(CKAPP)/ckcore.c $(CKAPP)/ckai.c $(CKAPP)/ckcore.h $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -D__MALVINA_OS -iquote $(CKAPP) -c -o $(O4)/ckspeed.o $(O21K)/ckspeed.c
	$(CC) $(KCFLAGS) -iquote $(CKAPP) -c -o $(O4)/ckcore_k.o $(CKAPP)/ckcore.c
	$(CC) $(KCFLAGS) -iquote $(CKAPP) -c -o $(O4)/ckai_k.o $(CKAPP)/ckai.c
	$(LD) $(LDFLAGS) -o $(O4)/ckspeed.elf $(KOBJ) $(O4)/ckspeed.o $(O4)/ckcore_k.o $(O4)/ckai_k.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/ckspeed.elf $@ --cross $(CROSS) >/dev/null
$(O4)/o21checkers.mvx: $(O21K)/ckmain.c tests/o21games/netwait.h tests/o3fs/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/ckmain.o $(O21K)/ckmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/ckblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o21checkers.elf $(KOBJ) $(O4)/ckmain.o $(O4)/ckblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o21checkers.elf $@ --cross $(CROSS) >/dev/null
o21checkers: $(O4)/ckspeed.mvx $(O4)/o21checkers.mvx $(O4)/checkers.mvx $(O4)/checkers.pak $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O21K)/run.sh $(O21K)/ckhost.c $(O21K)/ckbot.c $(O21K)/ckcheck.py $(wildcard $(O21K)/ref/*) tests/mutgate.sh tests/o21games/fakesrv.py $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h)
	@$(O21K)/run.sh $(ROOT)/build/o21checkers $(EMU) $(O4)/ckspeed.mvx $(O4) $(O4)/o21checkers.mvx $(O4)/checkers.mvx "$(MAKE) -s -C $(CURDIR) checkers-mut"
.PHONY: o21checkers
# О21.6 o21corners: corners (tests/o21corners), as o21chess
O21N    := tests/o21corners
$(O4)/cnspeed.mvx: $(O21N)/cnspeed.c $(CNAPP)/cncore.c $(CNAPP)/cnai.c $(CNAPP)/cncore.h $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -D__MALVINA_OS -iquote $(CNAPP) -c -o $(O4)/cnspeed.o $(O21N)/cnspeed.c
	$(CC) $(KCFLAGS) -iquote $(CNAPP) -c -o $(O4)/cncore_k.o $(CNAPP)/cncore.c
	$(CC) $(KCFLAGS) -iquote $(CNAPP) -c -o $(O4)/cnai_k.o $(CNAPP)/cnai.c
	$(LD) $(LDFLAGS) -o $(O4)/cnspeed.elf $(KOBJ) $(O4)/cnspeed.o $(O4)/cncore_k.o $(O4)/cnai_k.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/cnspeed.elf $@ --cross $(CROSS) >/dev/null
$(O4)/o21corners.mvx: $(O21N)/cnmain.c tests/o21games/netwait.h tests/o3fs/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/cnmain.o $(O21N)/cnmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/cnblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o21corners.elf $(KOBJ) $(O4)/cnmain.o $(O4)/cnblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o21corners.elf $@ --cross $(CROSS) >/dev/null
o21corners: $(O4)/cnspeed.mvx $(O4)/o21corners.mvx $(O4)/corners.mvx $(O4)/checkers.pak $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O21N)/run.sh $(O21N)/cnhost.c $(O21N)/cnbot.c $(O21N)/cncheck.py $(wildcard $(O21N)/ref/*) tests/mutgate.sh tests/o21games/fakesrv.py $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h)
	@$(O21N)/run.sh $(ROOT)/build/o21corners $(EMU) $(O4)/cnspeed.mvx $(O4) $(O4)/o21corners.mvx $(O4)/corners.mvx "$(MAKE) -s -C $(CURDIR) corners-mut"
.PHONY: o21corners
# О21.7 o21gomoku: gomoku (tests/o21gomoku), as o21chess
O21M    := tests/o21gomoku
$(O4)/gmspeed.mvx: $(O21M)/gmspeed.c $(GMAPP)/gmcore.c $(GMAPP)/gmai.c $(GMAPP)/gmcore.h $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -D__MALVINA_OS -iquote $(GMAPP) -c -o $(O4)/gmspeed.o $(O21M)/gmspeed.c
	$(CC) $(KCFLAGS) -iquote $(GMAPP) -c -o $(O4)/gmcore_k.o $(GMAPP)/gmcore.c
	$(CC) $(KCFLAGS) -iquote $(GMAPP) -c -o $(O4)/gmai_k.o $(GMAPP)/gmai.c
	$(LD) $(LDFLAGS) -o $(O4)/gmspeed.elf $(KOBJ) $(O4)/gmspeed.o $(O4)/gmcore_k.o $(O4)/gmai_k.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/gmspeed.elf $@ --cross $(CROSS) >/dev/null
$(O4)/o21gomoku.mvx: $(O21M)/gmmain.c tests/o21games/netwait.h tests/o3fs/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/gmmain.o $(O21M)/gmmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/gmblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o21gomoku.elf $(KOBJ) $(O4)/gmmain.o $(O4)/gmblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o21gomoku.elf $@ --cross $(CROSS) >/dev/null
o21gomoku: $(O4)/gmspeed.mvx $(O4)/o21gomoku.mvx $(O4)/gomoku.mvx $(O4)/gomoku.pak $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O21M)/run.sh $(O21M)/gmhost.c $(O21M)/gmbot.c $(O21M)/gmcheck.py $(O21M)/gmrules.py $(wildcard $(O21M)/ref/*) tests/mutgate.sh tests/o21games/fakesrv.py $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h)
	@$(O21M)/run.sh $(ROOT)/build/o21gomoku $(EMU) $(O4)/gmspeed.mvx $(O4) $(O4)/o21gomoku.mvx $(O4)/gomoku.mvx "$(MAKE) -s -C $(CURDIR) gomoku-mut"
.PHONY: o21gomoku
# О21.8 o21nardy: nardy (tests/o21nardy), as o21chess
O21L    := tests/o21nardy
$(O4)/ndspeed.mvx: $(O21L)/ndspeed.c $(NDAPP)/ndcore.c $(NDAPP)/ndai.c $(NDAPP)/ndcore.h $(NDAPP)/ndnet.h $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -D__MALVINA_OS -iquote $(NDAPP) -c -o $(O4)/ndspeed.o $(O21L)/ndspeed.c
	$(CC) $(KCFLAGS) -iquote $(NDAPP) -c -o $(O4)/ndcore_k.o $(NDAPP)/ndcore.c
	$(CC) $(KCFLAGS) -iquote $(NDAPP) -c -o $(O4)/ndai_k.o $(NDAPP)/ndai.c
	$(LD) $(LDFLAGS) -o $(O4)/ndspeed.elf $(KOBJ) $(O4)/ndspeed.o $(O4)/ndcore_k.o $(O4)/ndai_k.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/ndspeed.elf $@ --cross $(CROSS) >/dev/null
$(O4)/o21nardy.mvx: $(O21L)/ndmain.c tests/o21games/netwait.h tests/o3fs/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/ndmain.o $(O21L)/ndmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/ndblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o21nardy.elf $(KOBJ) $(O4)/ndmain.o $(O4)/ndblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o21nardy.elf $@ --cross $(CROSS) >/dev/null
o21nardy: $(O4)/ndspeed.mvx $(O4)/o21nardy.mvx $(O4)/nardy.mvx $(O4)/nardy.pak $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O21L)/run.sh $(O21L)/ndhost.c $(O21L)/ndbot.c $(O21L)/ndcheck.py $(O21L)/ndrules.py $(wildcard $(O21L)/ref/*) tests/mutgate.sh tests/o21games/fakesrv.py $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h)
	@$(O21L)/run.sh $(ROOT)/build/o21nardy $(EMU) $(O4)/ndspeed.mvx $(O4) $(O4)/o21nardy.mvx $(O4)/nardy.mvx "$(MAKE) -s -C $(CURDIR) nardy-mut"
.PHONY: o21nardy
# О21.9 o21tictac: tictac (tests/o21tictac), as o21chess
O21T    := tests/o21tictac
$(O4)/ttspeed.mvx: $(O21T)/ttspeed.c $(TTAPP)/ttcore.c $(TTAPP)/ttai.c $(TTAPP)/ttcore.h $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -D__MALVINA_OS -iquote $(TTAPP) -c -o $(O4)/ttspeed.o $(O21T)/ttspeed.c
	$(CC) $(KCFLAGS) -iquote $(TTAPP) -c -o $(O4)/ttcore_k.o $(TTAPP)/ttcore.c
	$(CC) $(KCFLAGS) -iquote $(TTAPP) -c -o $(O4)/ttai_k.o $(TTAPP)/ttai.c
	$(LD) $(LDFLAGS) -o $(O4)/ttspeed.elf $(KOBJ) $(O4)/ttspeed.o $(O4)/ttcore_k.o $(O4)/ttai_k.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/ttspeed.elf $@ --cross $(CROSS) >/dev/null
$(O4)/o21tictac.mvx: $(O21T)/ttmain.c tests/o21games/netwait.h tests/o3fs/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/ttmain.o $(O21T)/ttmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O4)/ttblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o21tictac.elf $(KOBJ) $(O4)/ttmain.o $(O4)/ttblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o21tictac.elf $@ --cross $(CROSS) >/dev/null
o21tictac: $(O4)/ttspeed.mvx $(O4)/o21tictac.mvx $(O4)/tictac.mvx $(O4)/tictac.pak $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(O21T)/run.sh $(O21T)/tthost.c $(O21T)/ttbot.c $(O21T)/ttcheck.py $(O21T)/ttrules.py $(wildcard $(O21T)/ref/*) tests/mutgate.sh tests/o21games/fakesrv.py $(foreach f,gameui mgnet mgsess mg1 mghttp,$(GAMESD)/$(f).c $(GAMESD)/$(f).h)
	@$(O21T)/run.sh $(ROOT)/build/o21tictac $(EMU) $(O4)/ttspeed.mvx $(O4) $(O4)/o21tictac.mvx $(O4)/tictac.mvx "$(MAKE) -s -C $(CURDIR) tictac-mut"
.PHONY: o21tictac
# Б1.8 b1cards: «Косынка» (tests/b1cards): cardcore.c on the PC, Solitaire.mvx in the emulator (cardcore.c built in: the game played there too)
B1KD    := tests/b1cards
$(O4)/b1cards.mvx: $(B1KD)/cardmain.c $(CARDSAPP)/cardcore.c $(CARDSAPP)/cardcore.h tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/cardmain.o $(B1KD)/cardmain.c
	$(CC) $(KCFLAGS) -DCC_REALLOC=k_test_realloc -DCC_FREE=k_test_free -c -o $(O4)/cardcore_k.o $(CARDSAPP)/cardcore.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/cardblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b1cards.elf $(KOBJ) $(O4)/cardmain.o $(O4)/cardcore_k.o $(O4)/cardblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b1cards.elf $@ --cross $(CROSS) >/dev/null
b1cards: $(O4)/b1cards.mvx $(O4)/cards.mvx $(O4)/cards.pak $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(B1KD)/cardhost.c $(B1KD)/cardcheck.py $(B1KD)/mutants.sh $(B1KD)/run.sh $(wildcard $(B1KD)/ref/*)
	@$(B1KD)/run.sh $(O4) $(EMU) $(O4)/b1cards.mvx $(O4)/cards.mvx "$(MAKE) -s -C $(CURDIR) cards-mut" $(O4)/cards.pak
.PHONY: b1cards
# Б1.8 b1fifteen: «Пятнашки» (tests/b1fifteen): fifcore.c on the PC, Fifteen.mvx in the emulator (fifcore.c built in)
B1FF    := tests/b1fifteen
$(O4)/b1fifteen.mvx: $(B1FF)/fifmain.c $(FIFAPP)/fifcore.c $(FIFAPP)/fifcore.h tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/fifmain.o $(B1FF)/fifmain.c
	$(CC) $(KCFLAGS) -c -o $(O4)/fifcore_k.o $(FIFAPP)/fifcore.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/fifblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b1fifteen.elf $(KOBJ) $(O4)/fifmain.o $(O4)/fifcore_k.o $(O4)/fifblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b1fifteen.elf $@ --cross $(CROSS) >/dev/null
b1fifteen: $(O4)/b1fifteen.mvx $(O4)/fifteen.mvx $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(B1FF)/fifhost.c $(B1FF)/fifcheck.py $(B1FF)/mutants.sh $(B1FF)/run.sh $(wildcard $(B1FF)/ref/*)
	@$(B1FF)/run.sh $(O4) $(EMU) $(O4)/b1fifteen.mvx $(O4)/fifteen.mvx "$(MAKE) -s -C $(CURDIR) fifteen-mut"
.PHONY: b1fifteen

# Б1.4 b1paint: the Paint (tests/b1paint): paintcore.c on the PC, Paint.mvx in the emulator (frames, the files it saves)
B1PS    := tests/b1paint
$(O4)/b1paint.mvx: $(B1PS)/paintmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/paintmain.o $(B1PS)/paintmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/paintblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b1paint.elf $(KOBJ) $(O4)/paintmain.o $(O4)/paintblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b1paint.elf $@ --cross $(CROSS) >/dev/null
b1paint: $(O4)/b1paint.mvx $(O4)/paint.mvx $(O4)/font.img $(EMU) $(RUCATS) tests/l10n/add_ru.sh $(B1PS)/painthost.c $(B1PS)/paintcheck.py $(B1PS)/mutants.sh $(B1PS)/run.sh $(wildcard $(B1PS)/ref/*)
	@$(B1PS)/run.sh $(O4) $(EMU) $(O4)/b1paint.mvx $(O4)/paint.mvx "$(MAKE) -s -C $(CURDIR) paint-mut"
.PHONY: b1paint
# Б1.2 b1note: Notepad (tests/b1note): notecore.c on the PC, Notepad.mvx in the emulator (the file dialog of ui too)
B1NS    := tests/b1note
$(O4)/b1note.mvx: $(B1NS)/notemain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/notemain.o $(B1NS)/notemain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/noteblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/b1note.elf $(KOBJ) $(O4)/notemain.o $(O4)/noteblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/b1note.elf $@ --cross $(CROSS) >/dev/null
b1note: $(O4)/b1note.mvx $(O4)/notepad.mvx $(O4)/font.img $(EMU) $(NOTEAPP)/ru.cat $(B1NS)/notehost.c $(B1NS)/notecheck.py $(B1NS)/run.sh $(wildcard $(B1NS)/mutants.sh) $(wildcard $(B1NS)/ref/*) $(wildcard $(B1NS)/docs/*)
	@$(B1NS)/run.sh $(O4) $(EMU) $(O4)/b1note.mvx $(O4)/notepad.mvx "$(MAKE) -s -C $(CURDIR) note-mut" $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" \
		"$(LD) $(LDFLAGS)" "$(KOBJ) $(O4)/notemain.o $(O4)/noteblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: b1note
# О7.4 o7set: Settings.mvx's Звук with snd (tests/o7set; OS-API 67)
O7ES    := tests/o7set
$(O4)/o7set.mvx: $(O7ES)/setsndmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/snd.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/setsndmain.o $(O7ES)/setsndmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/setsndblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o7set.elf $(KOBJ) $(O4)/setsndmain.o $(O4)/setsndblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o7set.elf $@ --cross $(CROSS) >/dev/null
o7set: $(O4)/o7set.mvx $(O4)/settings.mvx $(O4)/font.img $(EMU) $(SETAPP)/ru.cat $(O7ES)/setsndcheck.py $(O7ES)/run.sh
	@$(O7ES)/run.sh $(O4) $(EMU) $(O4)/o7set.mvx $(O4)/settings.mvx "$(MAKE) -s -C $(CURDIR) settings-mut"
.PHONY: o7set
# Н1.5 n15net: Settings.mvx's Сеть with the net task, the emulator's ESP8266 and ZiFi32 (tests/n15net; OS-API 78)
N15S    := tests/n15net
$(O4)/n15net.mvx: $(N15S)/netsetmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/net.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/netsetmain.o $(N15S)/netsetmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/netsetblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/n15net.elf $(KOBJ) $(O4)/netsetmain.o $(O4)/netsetblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/n15net.elf $@ --cross $(CROSS) >/dev/null
n15net: $(O4)/n15net.mvx $(O4)/settings.mvx $(O4)/font.img $(EMU) $(SETAPP)/ru.cat $(N15S)/n15check.py $(N15S)/run.sh
	@$(N15S)/run.sh $(O4) $(EMU) $(O4)/n15net.mvx $(O4)/settings.mvx "$(MAKE) -s -C $(CURDIR) settings-mut" $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/netsetmain.o $(O4)/netsetblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: n15net

# О6.3 o6settings: Settings.mvx (tests/o6settings); settings-mut: Settings.mvx from SET_SRC into SET_OUT.mvx (its mutants)
O6SS    := tests/o6settings
$(O4)/o6settings.mvx: $(O6SS)/setmain.c tests/o3fs/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h $(KB)/locale.h $(KB)/ui.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/setmain.o $(O6SS)/setmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O4)/setblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o6settings.elf $(KOBJ) $(O4)/setmain.o $(O4)/setblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o6settings.elf $@ --cross $(CROSS) >/dev/null
settings-mut:
	@mkdir -p $(SET_OUT).d
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(SETAPP) -iquote os/wm -iquote apps/weather -iquote apps/games -c -o $(SET_OUT).d/settings.o $(SET_SRC)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(SET_OUT).d/mvx2info.o os/exec/mvx2info.c
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote apps/games -c -o $(SET_OUT).d/mghttp.o apps/games/mghttp.c
	$(O2LD) -o $(SET_OUT).elf $(OP)/crt0.o $(SET_OUT).d/settings.o $(SET_OUT).d/mvx2info.o $(SET_OUT).d/mghttp.o $(OPIMP) $(KB)/gfx_imports.ld $(KB)/wm_imports.ld $(KB)/ui_imports.ld $(KB)/snd_imports.ld $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(SET_OUT).elf $(SET_OUT).mvx --name Settings --version "$(call PKGVER,settings)" --gui --icon $(SETAPP)/icon.png --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/gfx.imp --imp $(KB)/wm.imp --imp $(KB)/ui.imp --imp $(KB)/snd.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
o6settings: $(O4)/o6settings.mvx $(O4)/settings.mvx $(O4)/font.img $(EMU) $(SETAPP)/ru.cat $(foreach l,uk ol zm,$(SETAPP)/$(l).cat os/wm/$(l).cat) tests/l10n/add_ru.sh $(O6SS)/setcheck.py tests/o6ui/o6uicheck.py $(O4US)/uicheck.py os/locale/keymaps/RU.kmap os/locale/keymaps/UA.kmap
	@$(O6SS)/run.sh $(O4) $(EMU) $(O4)/o6settings.mvx $(O4)/settings.mvx "$(MAKE) -s -C $(CURDIR) settings-mut" \
		$(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" "$(KOBJ) $(O4)/setmain.o $(O4)/setblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o6settings settings-mut
# О6.3 the catalogs against the code (tools/catcheck.py, os/include/l10n.h os/include/theme.h): "<catalog>:<sources>" for each program, ru
CATS := apps/demos/ru.cat:apps/demos/demos.c apps/demos/loracat/ru.cat:apps/demos/demos.c:apps/demos/lora.h apps/power/ru.cat:apps/power/power.c apps/devices/ru.cat:apps/devices/devices.c apps/settings/ru.cat:apps/settings/settings.c os/wm/ru.cat:os/wm/wm.c:os/wm/wxbar.h:os/wm/dockmove.h os/ui/ru.cat:os/ui/ui.c apps/term/ru.cat:apps/term/term.c apps/files/ru.cat:apps/files/files.c apps/view/ru.cat:apps/view/view.c apps/play/ru.cat:apps/play/play.c apps/mc/ru.cat:apps/mc/mc.c apps/edit/ru.cat:apps/edit/edit.c apps/cmd/ru.cat:apps/cmd/more.c:apps/cmd/less.c apps/calc/ru.cat:apps/calc/calc.c apps/notepad/ru.cat:apps/notepad/note.c apps/clock/ru.cat:apps/clock/clock.c apps/paint/ru.cat:apps/paint/paint.c apps/monitor/ru.cat:apps/monitor/monitor.c apps/charmap/ru.cat:apps/charmap/charmap.c apps/screenshot/ru.cat:apps/screenshot/shot.c apps/mines/ru.cat:apps/mines/mines.c apps/ships/ru.cat:apps/ships/ships.c:apps/games/gameui.c apps/durak/ru.cat:apps/durak/durak.c:apps/games/gameui.c apps/chess/ru.cat:apps/chess/chess.c:apps/games/gameui.c apps/checkers/ru.cat:apps/checkers/checkers.c:apps/games/gameui.c apps/corners/ru.cat:apps/corners/corners.c:apps/games/gameui.c apps/gomoku/ru.cat:apps/gomoku/gomoku.c:apps/games/gameui.c apps/nardy/ru.cat:apps/nardy/nardy.c:apps/games/gameui.c apps/tictac/ru.cat:apps/tictac/tictac.c:apps/games/gameui.c apps/cards/ru.cat:apps/cards/cards.c apps/fifteen/ru.cat:apps/fifteen/fifteen.c apps/irc/ru.cat:apps/irc/irc.c apps/audius/ru.cat:apps/audius/audius.c apps/basic/ru.cat:apps/basic/tr.c:apps/basic/rt.c:apps/basic/repl.c:apps/basic/main.c:apps/basic/basui.c apps/mcode/ru.cat:apps/mcode/code.c:apps/mcode/mtext.c:apps/mcode/net.c:apps/mcode/local.c apps/catalog/ru.cat:apps/catalog/catalog.c apps/burrow/ru.cat:apps/burrow/burrow.c apps/plasma/ru.cat:apps/plasma/plasma.c:apps/online/online.h apps/videotex/ru.cat:apps/videotex/videotex.c:apps/online/online.h apps/bbs/ru.cat:apps/bbs/bbs.c:apps/bbs/zfiles.h:apps/online/online.h:apps/bbs/ripscr.h:apps/bbs/napscr.h apps/weather/ru.cat:apps/weather/weather.c apps/news/ru.cat:apps/news/news.c apps/tnfs/ru.cat:apps/tnfs/tnfs.c apps/share/ru.cat:apps/share/share.c apps/mail/ru.cat:apps/mail/mail.c apps/mesh/ru.cat:apps/mesh/mesh.c apps/telega/ru.cat:apps/telega/telega.c
catcheck:
	@for l in ru uk ol zm; do for c in $(CATS); do set -- $$(echo $$c | tr ':' ' '); f=$${1%/ru.cat}/$$l.cat; shift; python3 tools/catcheck.py $$l $$f "$$@" || exit 1; done; done
.PHONY: catcheck
# О6.1 o6sys: the menu at the sign, the programs of /disk/Programs (tests/o6sys)
O6YS    := tests/o6sys
$(O4)/o6sys.mvx: $(O6YS)/sysmain.c tests/o3fs/blobs.S $(O4)/tabpack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/sysmain.o $(O6YS)/sysmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/tabpack.pak"' -c -o $(O4)/sysblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o6sys.elf $(KOBJ) $(O4)/sysmain.o $(O4)/sysblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o6sys.elf $@ --cross $(CROSS) >/dev/null
$(O4)/o6sys.img: $(O6YS)/mkimg.sh $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx $(O5M)/term.mvx $(wildcard fonts/*.mvf) $(RUCATS) tests/l10n/add_ru.sh
	$(O6YS)/mkimg.sh $@ fonts $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx $(O5M)/term.mvx
	@tests/l10n/add_ru.sh $@   # О6.3: the Russian texts (ru catalogs, lang = ru)
o6sys: $(O4)/o6sys.mvx $(O3)/sd2a.img $(O4)/o6sys.img $(EMU) $(O6YS)/syscheck.py $(O6MS)/menucheck6.py $(O4MS)/menucheck.py $(O4KS)/deskcheck.py $(O4FS)/mvfdraw.py
	@$(O6YS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/sysmain.o $(O4)/sysblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group" $(O4)/o6sys.img $(O3)/sd2a.img
.PHONY: o6sys
# О6.1 o6dock: the programs pinned in the Dock (tests/o6dock)
O6DS    := tests/o6dock
$(O4)/o6dock.mvx: $(O6DS)/dockmain.c tests/o3fs/blobs.S $(O4)/tabpack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/dos.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O4)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/dockmain.o $(O6DS)/dockmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O4)/tabpack.pak"' -c -o $(O4)/dockblobs.o tests/o3fs/blobs.S
	$(LD) $(LDFLAGS) -o $(O4)/o6dock.elf $(KOBJ) $(O4)/dockmain.o $(O4)/dockblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o6dock.elf $@ --cross $(CROSS) >/dev/null
$(O4)/o6dock.img: $(O6DS)/mkimg.sh $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx $(wildcard fonts/*.mvf) $(RUCATS) tests/l10n/add_ru.sh
	$(O6DS)/mkimg.sh $@ fonts $(O4)/icon_paint.mvx $(O4)/icon_clock.mvx
	@tests/l10n/add_ru.sh $@   # О6.3: the Russian texts (ru catalogs, lang = ru)
o6dock: $(O4)/o6dock.mvx $(O4)/o6dock.img $(EMU) $(O6DS)/dockcheck.py $(O6MS)/menucheck6.py $(O4MS)/menucheck.py $(O4KS)/deskcheck.py $(O4TS)/tabcheck.py $(O4FS)/mvfdraw.py
	@$(O6DS)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/dockmain.o $(O4)/dockblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group" $(O4)/o6dock.img
.PHONY: o6dock
# О6.1 o6demo: the desktop to use on the board (no checks); tests/o6demo/mk_o6_img.sh makes the SD image
# Н1.3: its pack = c, lua and tls (О11.2: and script); /System/Certs/roots.ta (Mozilla's roots of 2026-12-03 + the Let's Encrypt
# intermediates; built = that date: a clock before it is not set)
$(ROOT)/build/o6board/pack.pak: $(O2)/c.mvx $(O5L)/lualib.mvx $(N1T)/tlslib.mvx $(O11)/scriptlib.mvx tools/mkpack.py
	@mkdir -p $(ROOT)/build/o6board
	python3 tools/mkpack.py $@ c.lib=$(O2)/c.mvx lua.lib=$(O5L)/lualib.mvx tls.lib=$(N1T)/tlslib.mvx script.lib=$(O11)/scriptlib.mvx >/dev/null
$(ROOT)/build/o6board/roots.ta: tools/mkta.py $(wildcard os/tls/certs/*.pem os/tls/certs/le/*.pem)
	@mkdir -p $(ROOT)/build/o6board
	python3 tools/mkta.py $@ --time 1796256000 $(wildcard os/tls/certs/*.pem) $(wildcard os/tls/certs/le/*.pem)
# О31 o31sys: a system on the SD2 card, the ROM - the starter - the desktop, one that does not start (tests/o31sys)
o31sys: $(ROOT)/build/o6board/o6demo.mvx $(ROOT)/build/o6board/malvina_o6demo.img $(STO)/start.mvx $(STO)/probe.mvx $(O4)/power.mvx $(B)/loader.rom os/pics/Boot.mvp $(EMU) $(wildcard tests/o31sys/* tests/o31sys/ref/*) apps/power/ru.cat
	@tests/o31sys/run.sh $(B) $(EMU) $(ROOT)/build/o6board/malvina_o6demo.img $< "$(MAKE) -s -C $(CURDIR)" $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(ROOT)/build/o6board/demomain.o $(ROOT)/build/o6board/demoblobs.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
$(ROOT)/build/o6board/malvina_o6demo.img:   # none yet: made; an older one will do (the test puts in what it looks at)
	tests/o6demo/mk_o6_img.sh
.PHONY: o31sys
$(ROOT)/build/o6board/o6demo.mvx: tests/o6demo/demomain.c $(O3S)/blobs.S $(ROOT)/build/o6board/pack.pak $(KOBJ) $(KHDR) ld/mvx.ld
	@mkdir -p $(ROOT)/build/o6board
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(ROOT)/build/o6board/demomain.o tests/o6demo/demomain.c
	$(CC) $(ARCH) -DO2_PACK='"$(ROOT)/build/o6board/pack.pak"' -c -o $(ROOT)/build/o6board/demoblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(ROOT)/build/o6board/o6demo.elf $(KOBJ) $(ROOT)/build/o6board/demomain.o $(ROOT)/build/o6board/demoblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(ROOT)/build/o6board/o6demo.elf $@ --cross $(CROSS) >/dev/null
# О13 bookshots: the book's frames (tests/o13shots) on the board's image, ru and en -> docs/book/img/<lang>/ (not in
# make check: the pictures of the book, made again when the look changes)
O13 := $(ROOT)/build/o13
$(O13)/o13shots.mvx: tests/o13shots/shotmain.c $(O3S)/blobs.S $(ROOT)/build/o6board/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O13)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O13)/shotmain.o tests/o13shots/shotmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(ROOT)/build/o6board/pack.pak"' -c -o $(O13)/shotblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O13)/o13shots.elf $(KOBJ) $(O13)/shotmain.o $(O13)/shotblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O13)/o13shots.elf $@ --cross $(CROSS) >/dev/null
bookshots: $(O13)/o13shots.mvx $(EMU) tests/o13shots/run.sh $(B)/loader.rom
	@MTOOLS_SKIP_CHECK=1 tests/o6demo/mk_o6_img.sh >/dev/null
	@tests/o13shots/run.sh $(O13) $(EMU) $(O13)/o13shots.mvx $(ROOT)/build/o6board/malvina_o6demo.img $(ROOT)/docs/book/img
.PHONY: bookshots
# О19 o19llm: the model's integer inference (apps/mcode/llm.c) = the same bytes on the host and in the emulator (tests/o19llm,
# a tiny model linked in); the host build also checks every accumulator against int64 (LLM_CHECK) under ASan / UBSan
O19 := $(ROOT)/build/o19llm
$(O19)/llmtest.mvx: tests/o19llm/llmtest.c tests/o19llm/blob.S tests/o19llm/tiny.mvl apps/mcode/llm.c apps/mcode/llm.h $(B)/crt0.o $(LIBGCC) $(LIBMV) ld/mvx.ld
	@mkdir -p $(O19)
	$(CC) $(CFLAGS) -O2 -iquote apps/mcode -c -o $(O19)/llmtest.o tests/o19llm/llmtest.c
	$(CC) $(CFLAGS) -O2 -iquote apps/mcode -c -o $(O19)/llm.o apps/mcode/llm.c
	$(CC) $(ARCH) -c -DMODEL='"tests/o19llm/tiny.mvl"' -o $(O19)/blob.o tests/o19llm/blob.S
	$(LD) $(LDFLAGS) -o $(O19)/llmtest.elf $(B)/crt0.o $(O19)/llmtest.o $(O19)/llm.o $(O19)/blob.o -L$(PICO)/lib -L$(B)/lib --start-group -lmv -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O19)/llmtest.elf $@ --cross $(CROSS)
$(O19)/llmtest_host: tests/o19llm/llmtest.c tests/o19llm/blob.S tests/o19llm/tiny.mvl apps/mcode/llm.c apps/mcode/llm.h
	@mkdir -p $(O19)
	gcc -DHOST -DLLM_CHECK -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -iquote apps/mcode -DMODEL='"tests/o19llm/tiny.mvl"' -o $@ tests/o19llm/llmtest.c apps/mcode/llm.c tests/o19llm/blob.S
# the model's tool on the host (tests/o19llm/llmhost.c): ask / enc / eval / bench a .mvl
$(O19)/llmhost: tests/o19llm/llmhost.c apps/mcode/llm.c apps/mcode/llm.h apps/mcode/local.c apps/mcode/mcode.h
	@mkdir -p $(O19)
	gcc -O2 -DLLM_CHECK -Wall -Wextra -iquote apps/mcode -o $@ tests/o19llm/llmhost.c apps/mcode/llm.c apps/mcode/local.c -lm
o19llm: $(O19)/llmtest.mvx $(O19)/llmtest_host $(EMU) tests/o19llm/run.sh tests/o19llm/ref.txt tests/o19llm/llmhost.c tests/o19llm/prompts.txt tests/o19llm/ref-code.txt llm/bpe.py llm/tok.json llm/code.mvl apps/mcode/local.c apps/mcode/mcode.h
	@tests/o19llm/run.sh $(O19) $(EMU)
.PHONY: o19llm
# О18 o18shots: Malvina Code's frames (tests/o18mcode/shotmain.c) on the board's image, ru and en -> build/o18mcode/<lang>
# (not in make check: frames to look at)
$(O18)/o18shots.mvx: tests/o18mcode/shotmain.c $(O3S)/blobs.S $(ROOT)/build/o6board/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h ld/mvx.ld
	@mkdir -p $(O18)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O18)/shotmain.o tests/o18mcode/shotmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(ROOT)/build/o6board/pack.pak"' -c -o $(O18)/shotblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O18)/o18shots.elf $(KOBJ) $(O18)/shotmain.o $(O18)/shotblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O18)/o18shots.elf $@ --cross $(CROSS) >/dev/null
o18shots: $(O18)/o18shots.mvx $(EMU) tests/o18mcode/shots.sh tests/o18mcode/fakesrv.py llm/code.mvl
	@MTOOLS_SKIP_CHECK=1 tests/o6demo/mk_o6_img.sh >/dev/null
	@tests/o18mcode/shots.sh $(O18) $(EMU) $(O18)/o18shots.mvx $(ROOT)/build/o6board/malvina_o6demo.img
.PHONY: o18shots

# О6.1 o6clock: the RTC empty after a reset for a while (tests/o6clock)
$(KB)/o6clock.mvx: tests/o6clock/clockmain.c $(KOBJ) $(KHDR) ld/mvx.ld
	$(CC) $(KCFLAGS) -c -o $(KB)/clockmain.o tests/o6clock/clockmain.c
	$(LD) $(LDFLAGS) -o $(KB)/o6clock.elf $(KOBJ) $(KB)/clockmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(KB)/o6clock.elf $@ --cross $(CROSS) >/dev/null
o6clock: $(KB)/o6clock.mvx $(EMU)
	@tests/o6clock/run.sh $(KB) $(EMU) $(CROSS) "$(KCFLAGS)" "$(LD) $(LDFLAGS)" "$(KOBJ) $(KB)/clockmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group"
.PHONY: o6clock

# О51 o51pak: the games' packed pictures (tests/o51pak): apps/games/gamepak.c on the PC
O51SETS := $(foreach f,chess.set checkers.set gomoku.set nardy.set tictac.set cards.deck,$(O4)/$(f)) $(foreach f,chess checkers gomoku nardy tictac cards,$(O4)/$(f).pak)
o51pak: $(O51SETS) $(wildcard tests/o51pak/*) $(GAMESD)/gamepak.c $(GAMESD)/gamepak.h os/gfx/mvp.c os/gfx/mvp.h tools/gamepak.py tools/mvp.py
	@tests/o51pak/run.sh $(O4)
.PHONY: o51pak
# О8.1 o8mvp: MVP1 pictures (os/pics: the boot screen, the wallpaper; docs/sketches/o8_boot.py --mvp os/pics), os/gfx/mvp.c
# on the PC with ASan against the packer (tools/mvp.py), broken files, mutants
o8mvp: tests/o8mvp/run.sh tests/o8mvp/mvptest.c os/gfx/mvp.c os/gfx/mvp.h tools/mvp.py $(wildcard os/pics/*.mvp)
	@tests/o8mvp/run.sh $(B)
.PHONY: o8mvp

# О8.5 o8boot: the start with the boot screen by the boot ROM (tests/o8boot): the kernel keeps it, wm takes it, the steps,
# the wallpaper; without the pictures the old start
O8BT    := tests/o8boot
$(O4)/o8boot.mvx: $(O8BT)/bootmain.c $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h os/wm/wmsrv.h ld/mvx.ld
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O4)/bootmain.o $<
	$(LD) $(LDFLAGS) -o $(O4)/o8boot.elf $(KOBJ) $(O4)/bootmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O4)/o8boot.elf $@ --cross $(CROSS) >/dev/null
o8boot: $(O4)/o8boot.mvx $(O4)/font.img $(B)/loader.rom $(EMU) $(O8BT)/bootcheck.py $(O8BT)/run.sh $(wildcard os/pics/*.mvp)
	@$(O8BT)/run.sh $(O4) $(EMU) $(CROSS) "$(KCFLAGS) -Ios/exec -Ios/wm" "$(LD) $(LDFLAGS)" \
		"$(KOBJ) $(O4)/bootmain.o" "-L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group" $(B)/loader.rom
.PHONY: o8boot
# disktest: a program for the board: does the machine flip bits (memory, SD2, the net)? tests/disktest; not in make check
DTT := $(ROOT)/build/disktest
$(DTT)/disktest.mvx: tests/disktest/disktest.c $(O5C)/cmd.o $(OP)/crt0.o $(O2)/c.imp tools/mkmvx2.py ld/os_mvx2.ld $(KB)/net.h
	@mkdir -p $(DTT)
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -I$(CMDAPP) -c -o $(DTT)/disktest.o $<
	$(O2LD) -o $(DTT)/disktest.elf $(OP)/crt0.o $(DTT)/disktest.o $(O5C)/cmd.o $(OPIMP) $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(DTT)/disktest.elf $@ --name disktest --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/net.imp >/dev/null
$(DTT)/dtmain.mvx: tests/disktest/dtmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/net.h ld/mvx.ld
	@mkdir -p $(DTT)
	$(CC) $(KCFLAGS) -Ios/exec -c -o $(DTT)/dtmain.o $<
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(DTT)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(DTT)/dtmain.elf $(KOBJ) $(DTT)/dtmain.o $(DTT)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(DTT)/dtmain.elf $@ --cross $(CROSS) >/dev/null
disktest: $(DTT)/disktest.mvx $(DTT)/dtmain.mvx $(EMU)
	@tests/disktest/run.sh $(DTT) $(EMU)
.PHONY: disktest

# О47 o47diag: the trouble on the screen (os/kernel/diag.c): a slow start, a panic, a system task crashed (tests/o47diag)
O47     := $(ROOT)/build/o47diag
$(O47)/diag.mvx: tests/o47diag/diagmain.c $(KOBJ) $(KHDR) $(KB)/dos.h ld/mvx.ld
	@mkdir -p $(O47)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O47)/diagmain.o $<
	$(LD) $(LDFLAGS) -o $(O47)/diag.elf $(KOBJ) $(O47)/diagmain.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O47)/diag.elf $@ --cross $(CROSS) >/dev/null
o47diag: $(O47)/diag.mvx $(O4)/font.img $(B)/loader.rom $(EMU) os/pics/Boot.mvp $(wildcard tests/o47diag/* tests/o47diag/ref/*)
	@tests/o47diag/run.sh $(O47)/diag.mvx $(EMU) $(B)/loader.rom $(O4)/font.img $(O47)
.PHONY: o47diag

# О9.4 mc.mvx: Malvina Commander (apps/mc; a terminal program: no window of its own)
MCAPP := apps/mc
O9 := $(ROOT)/build/o9mc
MCSRC := $(MCAPP)/mc.c $(MCAPP)/scr.c $(MCAPP)/keys.c $(MCAPP)/dlg.c $(MCAPP)/vw.c $(MCAPP)/menu.c $(MCAPP)/fjob.c $(COMMONAPP)/ftpcore.c $(COMMONAPP)/ops.c $(COMMONAPP)/copy.c $(COMMONAPP)/opens.c
$(O9)/mc.mvx: $(MCSRC) $(MCAPP)/scr.h $(MCAPP)/keys.h $(MCAPP)/dlg.h $(MCAPP)/vw.h $(MCAPP)/menu.h $(MCAPP)/fjob.h $(COMMONAPP)/ftpcore.h $(COMMONAPP)/fileops.h $(KB)/net.h os/exec/mvx2info.c os/include/os/mvx2info.h $(OP)/crt0.o $(O2)/c.imp $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O9)/mc
	for f in $(MCSRC); do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(MCAPP) -iquote $(COMMONAPP) -c -o $(O9)/mc/$$(basename $$f .c).o $$f || exit 1; done
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O9)/mc/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(O9)/mc.elf $(OP)/crt0.o $(addprefix $(O9)/mc/,$(notdir $(MCSRC:.c=.o))) $(O9)/mc/mvx2info.o $(OPIMP) $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(O9)/mc.elf $@ --name mc --stack 24576 --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
mcmvx: $(O9)/mc.mvx
# О9.6 edit.mvx: the console text editor (apps/edit; the editors' core apps/common/edcore.c, Commander's screen)
EDAPP := apps/edit
EDSRC := $(EDAPP)/edit.c $(COMMONAPP)/edcore.c $(MCAPP)/scr.c $(MCAPP)/keys.c $(MCAPP)/dlg.c
$(O9)/edit.mvx: $(EDSRC) $(COMMONAPP)/edcore.h $(MCAPP)/scr.h $(MCAPP)/keys.h $(MCAPP)/dlg.h os/exec/mvx2info.c os/include/os/mvx2info.h $(OP)/crt0.o $(O2)/c.imp $(KB)/exec.h $(KB)/dos.h $(KB)/locale.h os/include/l10n.h os/include/theme.h tools/mkmvx2.py ld/os_mvx2.ld
	@mkdir -p $(O9)/edit
	for f in $(EDSRC); do $(CC) $(OSCFLAGS) -Ios/include -I$(KB) -iquote $(MCAPP) -iquote $(COMMONAPP) -c -o $(O9)/edit/$$(basename $$f .c).o $$f || exit 1; done
	$(CC) $(OSCFLAGS) -Ios/include -I$(KB) -c -o $(O9)/edit/mvx2info.o os/exec/mvx2info.c
	$(O2LD) -o $(O9)/edit.elf $(OP)/crt0.o $(addprefix $(O9)/edit/,$(notdir $(EDSRC:.c=.o))) $(O9)/edit/mvx2info.o $(OPIMP) $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(O9)/edit.elf $@ --name edit --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/locale.imp >/dev/null
editmvx: $(O9)/edit.mvx
.PHONY: editmvx
# edit-mut: edit.mvx from ED_SRC (a broken edit.c) into ED_OUT.mvx, the other objects as built (tests/o9mc/run.sh)
edit-mut: $(O9)/edit.mvx
	$(CC) $(OSCFLAGS) -Wno-error -w -Ios/include -I$(KB) -iquote $(MCAPP) -iquote $(COMMONAPP) -c -o $(ED_OUT).o $(ED_SRC)
	$(O2LD) -o $(ED_OUT).elf $(OP)/crt0.o $(ED_OUT).o $(addprefix $(O9)/edit/,$(filter-out edit.o,$(notdir $(EDSRC:.c=.o)))) $(O9)/edit/mvx2info.o $(OPIMP) $(KB)/locale_imports.ld
	python3 tools/mkmvx2.py $(ED_OUT).elf $(ED_OUT).mvx --name edit --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/locale.imp >/dev/null
.PHONY: edit-mut
.PHONY: mcmvx
# mc-mut: mc.mvx from MC_SRC (a broken mc.c) into MC_OUT.mvx, the other objects as built (tests/o9mc/run.sh)
mc-mut: $(O9)/mc.mvx
	$(CC) $(OSCFLAGS) -Wno-error -w -Ios/include -I$(KB) -iquote $(MCAPP) -iquote $(COMMONAPP) -c -o $(MC_OUT).o $(MC_SRC)
	$(O2LD) -o $(MC_OUT).elf $(OP)/crt0.o $(MC_OUT).o $(addprefix $(O9)/mc/,$(filter-out mc.o,$(notdir $(MCSRC:.c=.o)))) $(O9)/mc/mvx2info.o $(OPIMP) $(KB)/locale_imports.ld $(KB)/net_imports.ld
	python3 tools/mkmvx2.py $(MC_OUT).elf $(MC_OUT).mvx --name mc --stack 24576 --cross $(CROSS) --imp $(O2)/c.imp --imp $(KB)/exec.imp --imp $(KB)/dos.imp --imp $(KB)/locale.imp --imp $(KB)/net.imp >/dev/null
.PHONY: mc-mut
# О9.4 o9mc: Malvina Commander in the terminal in the emulator (tests/o9mc), the o5term image + mc.mvx
O9MS := tests/o9mc
$(O9)/o9mc.mvx: $(O9MS)/mcmain.c $(O3S)/blobs.S $(O5L)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h ld/mvx.ld $(KB)/locale.h
	@mkdir -p $(O9)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O9)/mcmain.o $(O9MS)/mcmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(O5L)/pack.pak"' -c -o $(O9)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O9)/o9mc.elf $(KOBJ) $(O9)/mcmain.o $(O9)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O9)/o9mc.elf $@ --cross $(CROSS) >/dev/null
o9mc: $(O9)/o9mc.mvx $(O9)/mc.mvx $(O9)/edit.mvx $(O5M)/commander.mvx $(O5M)/disk.img $(O3)/sd2a.img $(EMU) $(O9MS)/mccheck.py $(O9MS)/run.sh
	@$(O9MS)/run.sh $(O9) $(EMU) $(O5M)/disk.img $(O9)/mc.mvx "$(MAKE) -s -C $(CURDIR) mc-mut" $(O3)/sd2a.img
.PHONY: o9mc

# О70.4 o70ssh: the SSH client's core on the PC (tests/o70ssh/core.sh), BearSSL built for the PC
O70H := tests/o70ssh
O70HB := $(ROOT)/build/o70ssh
BSSLHOBJ := $(patsubst $(BSSL)/src/%.c,$(O70HB)/o/%.o,$(BSSLSRC))
$(O70HB)/o/%.o: $(BSSL)/src/%.c
	@mkdir -p $(dir $@)
	@gcc -O1 -w -I$(BSSL)/inc -I$(BSSL)/src -c -o $@ $<
$(O70HB)/libbearssl.a: $(BSSLHOBJ)
	@rm -f $@
	@ar rcs $@ $^

$(O70HB)/o70ssh.mvx: $(O70H)/sshmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/net.h ld/mvx.ld
	@mkdir -p $(O70HB)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O70HB)/sshmain.o $(O70H)/sshmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O70HB)/blobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O70HB)/o70ssh.elf $(KOBJ) $(O70HB)/sshmain.o $(O70HB)/blobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O70HB)/o70ssh.elf $@ --cross $(CROSS) >/dev/null
o70ssh: $(O70HB)/o70ssh.mvx $(O5C)/ssh.mvx $(O70HB)/libbearssl.a $(O5M)/disk.img $(EMU) tests/o65news/newscheck.py $(wildcard $(O70H)/*.* $(O70H)/ref/*)
	@$(O70H)/run.sh $(O70HB) $(EMU) $(O5M)/disk.img $(O5C)/ssh.mvx $(O70HB)/libbearssl.a "$(MAKE)"
.PHONY: o70ssh

# О70.3 o70ftp: an FTP server in a panel of Malvina Commander (tests/o70ftp); common/ftpcore.c and mc/fjob.c on the PC
O70F := tests/o70ftp
$(O9)/o70ftp.mvx: $(O70F)/ftpmain.c $(O3S)/blobs.S $(N1T)/pack.pak $(KOBJ) $(KHDR) $(KB)/gfx.h $(KB)/wm.h $(KB)/net.h ld/mvx.ld
	@mkdir -p $(O9)
	$(CC) $(KCFLAGS) -Ios/exec -Ios/wm -c -o $(O9)/ftpmain.o $(O70F)/ftpmain.c
	$(CC) $(ARCH) -DO2_PACK='"$(N1T)/pack.pak"' -c -o $(O9)/ftpblobs.o $(O3S)/blobs.S
	$(LD) $(LDFLAGS) -o $(O9)/o70ftp.elf $(KOBJ) $(O9)/ftpmain.o $(O9)/ftpblobs.o -L$(B)/lib -L$(PICO)/lib --start-group -lc -lgcc --end-group
	python3 tools/mkmvx.py $(O9)/o70ftp.elf $@ --cross $(CROSS) >/dev/null
o70ftp: $(O9)/o70ftp.mvx $(O9)/mc.mvx $(O5M)/disk.img $(EMU) tests/o65news/newscheck.py $(wildcard $(O70F)/*.* $(O70F)/ref/*)
	@$(O70F)/run.sh $(O9) $(EMU) $(O5M)/disk.img $(O9)/mc.mvx "$(MAKE) -s -C $(CURDIR) mc-mut"
.PHONY: o70ftp

# О9.3 o9sc: Malvina Commander's screen layer and keys on the host against the terminal's model (tests/o9mc)
o9sc:
	@tests/o9mc/sc.sh $(ROOT)/build/o9mc
.PHONY: o9sc

# the board image's products (tests/o6demo/mk_o6_img.sh makes them by o6img-parts, then copies them)
O6IMG_PARTS := $(ROOT)/build/o6board/o6demo.mvx \
	$(ROOT)/build/o5term/disk.img \
	$(ROOT)/build/sdk/o4/icon_paint.mvx \
	$(ROOT)/build/sdk/o4/icon_clock.mvx \
	$(ROOT)/build/o5term/term.mvx \
	$(ROOT)/build/sdk/o4/power.mvx \
	$(ROOT)/build/sdk/o4/files.mvx \
	$(ROOT)/build/sdk/o4/settings.mvx \
	$(ROOT)/build/o41weather/weather.mvx \
	$(ROOT)/build/sdk/o4/view.mvx \
	$(ROOT)/build/sdk/o4/play.mvx \
	$(ROOT)/build/o9mc/mc.mvx \
	$(ROOT)/build/o9mc/edit.mvx \
	$(ROOT)/build/o5term/commander.mvx \
	$(ROOT)/build/sdk/o4/calc.mvx \
	$(ROOT)/build/sdk/o4/notepad.mvx \
	$(ROOT)/build/sdk/o4/clock.mvx \
	$(ROOT)/build/sdk/o4/paint.mvx \
	$(ROOT)/build/sdk/o4/monitor.mvx \
	$(ROOT)/build/sdk/o4/charmap.mvx \
	$(ROOT)/build/sdk/o4/devices.mvx \
	$(ROOT)/build/sdk/o4/screenshot.mvx \
	$(ROOT)/build/sdk/o4/mines.mvx \
	$(ROOT)/build/sdk/o4/ships.mvx \
	$(ROOT)/build/sdk/o4/durak.mvx \
	$(ROOT)/build/sdk/o4/chess.mvx \
	$(ROOT)/build/sdk/o4/chess.pak \
	$(ROOT)/build/sdk/o4/checkers.mvx \
	$(ROOT)/build/sdk/o4/checkers.pak \
	$(ROOT)/build/sdk/o4/corners.mvx \
	$(ROOT)/build/sdk/o4/gomoku.mvx \
	$(ROOT)/build/sdk/o4/gomoku.pak \
	$(ROOT)/build/sdk/o4/nardy.mvx \
	$(ROOT)/build/sdk/o4/nardy.pak \
	$(ROOT)/build/sdk/o4/tictac.mvx \
	$(ROOT)/build/sdk/o4/tictac.pak \
	$(ROOT)/build/sdk/o4/cards.mvx \
	$(ROOT)/build/sdk/o4/cards.pak \
	$(ROOT)/build/sdk/o4/fifteen.mvx \
	$(ROOT)/build/sdk/o4/irc.mvx \
	$(ROOT)/build/sdk/o4/audius.mvx \
	$(ROOT)/build/sdk/o4/catalog.mvx \
	$(ROOT)/build/o6board/roots.ta \
	$(ROOT)/build/o10basic/basic.mvx \
	$(ROOT)/build/o18mcode/code.mvx
o6img-parts: $(O6IMG_PARTS)
.PHONY: o6img-parts
# О13.6: the parts an OS program outside the tree links with (mk/app.mk, template-app): crt0, the static libc, the
# headers / .imp / imports of the libraries, the boot ROM for the emulator
appsdk: $(OP)/crt0.o $(O2)/libcstatic.a $(O2)/c.imp $(foreach l,exec dos gfx wm ui snd locale net,$(KB)/$(l).h) $(B)/loader.rom
# the template of an OS program built as a project outside the tree, started from the Terminal of the demo image:
# its window's content = tests/apptpl/ref.png (the clock and the rest of the screen are not compared)
apptemplatetest: appsdk $(EMU) $(O6IMG_PARTS) template-app/main.c template-app/Makefile mk/app.mk tools/typekeys.py tests/apptpl/check.py tests/apptpl/ref.png tests/o6demo/mk_o6_img.sh
	@rm -rf $(B)/tplapp && mkdir -p $(B)/tplapp && cp template-app/* $(B)/tplapp/
	@$(MAKE) -s -C $(B)/tplapp SDK=$(CURDIR) SHOT_KEYS= shot >/dev/null
	@python3 tests/apptpl/check.py $(B)/tplapp/build/shot.png tests/apptpl/ref.png
.PHONY: appsdk apptemplatetest
