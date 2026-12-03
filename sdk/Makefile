# Malvina SDK (Ф6). make          -> build/sdk/*.mvx of the examples
#                   make check    -> every example run in the emulator, its DEBUG output = examples/*/expect.txt
CROSS   ?= m68k-linux-gnu-
CC      := $(CROSS)gcc
LD      := $(CROSS)ld
ROOT    := $(abspath ..)
B       := $(ROOT)/build/sdk
EMU     := $(ROOT)/src/emu/build/malvina-emu
# plain 68000 code, no host (glibc / Linux) defaults
ARCH    := -m68000 -fno-pic -fno-pie -fno-stack-protector -fno-builtin -ffreestanding -U_FORTIFY_SOURCE -U__linux__ -Ulinux
CFLAGS  := $(ARCH) -Os -Wall -Wextra -nostdinc -isystem $(shell $(CC) -print-file-name=include)
LDFLAGS := -T ld/mvx.ld -no-pie --build-id=none --no-warn-rwx-segments

EXAMPLES := $(notdir $(wildcard examples/*))

all: $(patsubst %,$(B)/%.mvx,$(EXAMPLES))

$(B):
	mkdir -p $@

$(B)/crt0.o: crt/crt0.S | $(B)
	$(CC) $(ARCH) -c -o $@ $<

# one example = examples/<name>/*.c
.SECONDEXPANSION:
$(B)/%.elf: $(B)/crt0.o $$(wildcard examples/%/*.c) ld/mvx.ld | $(B)
	$(CC) $(CFLAGS) -c -o $(B)/$*.o $(wildcard examples/$*/*.c)
	$(LD) $(LDFLAGS) -o $@ $(B)/crt0.o $(B)/$*.o

$(B)/%.mvx: $(B)/%.elf tools/mkmvx.py
	python3 tools/mkmvx.py $< $@ --cross $(CROSS)

$(EMU):
	$(MAKE) -C $(ROOT)/src/emu

check: all $(EMU)
	@fail=0; for e in $(EXAMPLES); do \
	  out=$$(timeout 60 $(EMU) --load $(B)/$$e.mvx --frames 600 --quiet); \
	  if [ "$$out" = "$$(cat examples/$$e/expect.txt)" ]; then echo "ok   $$e"; else echo "FAIL $$e"; echo "$$out" | head -20; fail=1; fi; \
	done; exit $$fail

.PHONY: all check
