# Malvina 68000 software: boot ROM demo. make -> build/demo.rom (32 KB max)
CROSS ?= m68k-linux-gnu-
CC := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
CFLAGS := -m68000 -Os -ffreestanding -fno-pic -fomit-frame-pointer -Wall -Wextra -I. -Ibuild
LDFLAGS := -m68000 -nostdlib -static -T link.ld -Wl,--gc-sections -Wl,-Map=build/demo.map -Wl,--build-id=none
FONT_UI := /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
FONT_BOLD := /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf
B := build
OBJS := $(B)/crt0.o $(B)/libgcc68k.o $(B)/lib.o $(B)/gfx.o $(B)/font_ui.o $(B)/font_bold.o $(B)/demo.o

all: $(B)/demo.rom $(B)/divtest.rom

LIBOBJS := $(B)/crt0.o $(B)/libgcc68k.o $(B)/lib.o

$(B)/divcases.h: test/mkdivcases.py | $(B)
	python3 $< $@
$(B)/divtest.o: test/divtest.c $(B)/divcases.h hw.h lib.h | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<
$(B)/divtest.elf: $(LIBOBJS) $(B)/divtest.o link.ld
	$(CC) $(LDFLAGS) -o $@ $(LIBOBJS) $(B)/divtest.o
$(B)/divtest.rom: $(B)/divtest.elf
	$(OBJCOPY) -O binary $< $@

$(B)/demo.rom: $(B)/demo.elf
	$(OBJCOPY) -O binary $< $@
	@s=$$(stat -c %s $@); echo "demo.rom: $$s bytes of 32768"; test $$s -le 32768

$(B)/demo.elf: $(OBJS) link.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

$(B)/font_ui.c: ../tools/mkfont.py | $(B)
	python3 ../tools/mkfont.py $(FONT_UI) 13 font_ui $@
$(B)/font_bold.c: ../tools/mkfont.py | $(B)
	python3 ../tools/mkfont.py $(FONT_BOLD) 13 font_bold $@

$(B)/%.o: %.S | $(B)
	$(CC) -m68000 -c -o $@ $<
$(B)/%.o: %.c hw.h lib.h gfx.h font.h | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<
$(B)/%.o: $(B)/%.c font.h
	$(CC) $(CFLAGS) -c -o $@ $<
$(B)/demo.o: demo/demo.c hw.h lib.h gfx.h font.h | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<

$(B):
	mkdir -p $(B)

clean:
	rm -rf build

.PHONY: all clean
