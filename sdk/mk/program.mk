# Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt
# Malvina SDK: the build of one program (.mvx), for a project outside the SDK tree (sdk/template/Makefile).
# The project's Makefile sets SDK (the sdk/ directory), PROG (the name) and optionally SRCS (default:
# every .c / .S here), CFLAGS_EXTRA, then includes this file. Targets:
#   make           build/$(PROG).mvx
#   make run       the program in the emulator (window on the screen as PNG frames: see RUN_ARGS)
#   make disk      build/disk.img: FAT16, 32 MB, the program as AUTORUN.MVX (mount it in the OSD "Disk",
#                  or copy the .mvx to your image with mcopy / a card reader)
#   make clean
SDK     := $(abspath $(SDK))
ROOT    := $(abspath $(SDK)/..)
SB      := $(ROOT)/build/sdk
CROSS   ?= m68k-linux-gnu-
CC      := $(CROSS)gcc
LD      := $(CROSS)ld
PICO    := $(SB)/picolibc
EMU     := $(ROOT)/src/emu/build/malvina-emu
SRCS    ?= $(wildcard *.c *.S)
OBJS    := $(patsubst %,build/%.o,$(basename $(SRCS)))
ARCH    := -m68000 -fno-pic -fno-pie -fno-stack-protector -fno-builtin -ffreestanding -U_FORTIFY_SOURCE -U__linux__ -Ulinux
CFLAGS  := $(ARCH) -Os -Wall -Wextra -I$(SDK)/include -I$(SDK)/fs -I$(SDK)/third_party/fatfs-R0.16 \
           -nostdinc -isystem $(PICO)/include -isystem $(shell $(CC) -print-file-name=include) $(CFLAGS_EXTRA)
LDFLAGS := -T $(SDK)/ld/mvx.ld -no-pie --build-id=none --no-warn-rwx-segments -z noexecstack
LIBS    := -L$(PICO)/lib -L$(SB)/lib --start-group -lmvfs -lmv -lc -lgcc --end-group -lm
SDKLIBS := $(SB)/crt0.o $(SB)/lib/libmv.a $(SB)/lib/libmvfs.a $(SB)/lib/libgcc.a
RUN_ARGS ?= --frames 600

all: build/$(PROG).mvx

# the SDK's libraries, built once (picolibc takes a few minutes the first time)
$(SDKLIBS):
	$(MAKE) -C $(SDK) $(SB)/crt0.o $(SB)/lib/libmv.a $(SB)/lib/libmvfs.a $(SB)/lib/libgcc.a

build:
	mkdir -p $@
build/%.o: %.c $(SDKLIBS) | build
	$(CC) $(CFLAGS) -MMD -c -o $@ $<
build/%.o: %.S | build
	$(CC) $(ARCH) -c -o $@ $<
-include $(OBJS:.o=.d)

build/$(PROG).elf: $(OBJS) $(SDKLIBS) $(SDK)/ld/mvx.ld
	$(LD) $(LDFLAGS) -Map=build/$(PROG).map -o $@ $(SB)/crt0.o $(OBJS) $(LIBS)
build/$(PROG).mvx: build/$(PROG).elf
	python3 $(SDK)/tools/mkmvx.py $< $@ --cross $(CROSS)

$(EMU):
	$(MAKE) -C $(ROOT)/src/emu
run: build/$(PROG).mvx $(EMU)
	$(EMU) --load $< --final-shot build/$(PROG).png $(RUN_ARGS)

disk: build/$(PROG).mvx
	rm -f build/disk.img
	mkfs.fat -C -F 16 -n MALVINA build/disk.img 32768 >/dev/null
	MTOOLS_SKIP_CHECK=1 mcopy -i build/disk.img $< ::AUTORUN.MVX
	@echo "build/disk.img: $(PROG).mvx as AUTORUN.MVX"

clean:
	rm -rf build

.PHONY: all run disk clean
