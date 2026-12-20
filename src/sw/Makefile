# Malvina 68000 software: boot ROM demo. make -> build/demo.rom (32 KB max)
CROSS ?= m68k-linux-gnu-
CC := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
CFLAGS := -m68000 -Os -ffreestanding -fno-pic -fomit-frame-pointer -Wall -Wextra -I. -Ibuild
LDFLAGS = -m68000 -nostdlib -static -T link.ld -Wl,--gc-sections -Wl,-Map=$@.map -Wl,--build-id=none
FONT_UI := /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
FONT_BOLD := /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf
B := build
OBJS := $(B)/crt0.o $(B)/libgcc68k.o $(B)/lib.o $(B)/gfx.o $(B)/font_ui.o $(B)/font_bold.o $(B)/demo.o

all: $(B)/demo.rom $(B)/divtest.rom $(B)/iotest.rom $(B)/iotest_soc.rom $(B)/linktest.rom $(B)/boardtest.rom

LIBOBJS := $(B)/crt0.o $(B)/libgcc68k.o $(B)/lib.o

# test ROMs: src/sw/test/<name>.c -> build/<name>.rom
$(B)/divcases.h: test/mkdivcases.py | $(B)
	python3 $< $@
$(B)/divtest.o: $(B)/divcases.h
$(B)/%test.o: test/%test.c hw.h lib.h | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<
$(B)/%test.elf: $(LIBOBJS) $(B)/%test.o link.ld
	$(CC) $(LDFLAGS) -o $@ $(LIBOBJS) $(B)/$*test.o
$(B)/%test.rom: $(B)/%test.elf
	$(OBJCOPY) -O binary $< $@

# iotest for the RTL SoC simulation (src/sim/soc, ~150k clocks/s): a 10 ms timer window instead of 100
$(B)/iotest_soc.o: test/iotest.c hw.h lib.h | $(B)
	$(CC) $(CFLAGS) -DTIMER_MS=10 -c -o $@ $<
$(B)/iotest_soc.elf: $(LIBOBJS) $(B)/iotest_soc.o link.ld
	$(CC) $(LDFLAGS) -o $@ $(LIBOBJS) $(B)/iotest_soc.o
$(B)/iotest_soc.rom: $(B)/iotest_soc.elf
	$(OBJCOPY) -O binary $< $@

$(B)/demo.rom: $(B)/demo.elf
	$(OBJCOPY) -O binary $< $@
	@s=$$(stat -c %s $@); echo "demo.rom: $$s bytes of 32768"; test $$s -le 32768

$(B)/demo.elf: $(OBJS) link.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

# fonts/*.c are generated but committed (frames must not change with the host FreeType): make fonts
fonts:
	python3 ../tools/mkfont.py $(FONT_UI) 13 font_ui fonts/font_ui.c
	python3 ../tools/mkfont.py $(FONT_BOLD) 13 font_bold fonts/font_bold.c
$(B)/font_%.o: fonts/font_%.c font.h | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<

$(B)/%.o: %.S | $(B)
	$(CC) -m68000 -c -o $@ $<
$(B)/%.o: %.c hw.h lib.h gfx.h font.h | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<
$(B)/demo.o: demo/demo.c hw.h lib.h gfx.h font.h | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<

$(B):
	mkdir -p $(B)

clean:
	rm -rf build

.PHONY: all clean fonts
