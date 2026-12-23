# Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt
# Malvina SDK: the build of one OS program (MVX2: windows, ui, libc through the slots), for a project outside the SDK
# tree (sdk/template-app/Makefile; programs without the OS, run by the boot ROM: mk/program.mk). The project's Makefile
# sets SDK (the sdk/ directory) and PROG (the file name), optionally NAME (shown in the top bar and the menus; default
# PROG), VERSION (its text for the window "About", os/include/about.h), LIBS (the OS libraries it calls besides exec, dos and c; default gfx wm ui), ICON (a PNG, 48 x 48 or scaled),
# GROUP (its group in the sign's menu: internet, media or utilities; none: in the list itself),
# SRCS (default: every .c here), CFLAGS_EXTRA; then includes this file. Targets:
#   make         build/$(PROG).mvx
#   make disk    build/disk.img: the demo image of the board with the program in /Programs and pinned in the Dock,
#                its ru.cat (if there is one: the texts of l10n.h's T(n, "…")) as /System/Locale/ru/$(PROG).cat
#                (put it on the card as /malvina/disk.img, or copy only the .mvx to /Programs of your image)
#   make run     the emulator in a window with build/disk.img (needs malvina-emu-win: make -C src/emu win); RUN_ARGS:
#                more options (--scale 2, --sd2 card.img, --frames N)
#   make shot    headless: the image booted, the program started from the Terminal, build/shot.png (SHOT_FRAMES;
#                SHOT_KEYS= : Enter pressed in the program's window)
#   make clean
SDK     := $(abspath $(SDK))
ROOT    := $(abspath $(SDK)/..)
CROSS   ?= m68k-linux-gnu-
CC      := $(CROSS)gcc
LD      := $(CROSS)ld
KB      := $(ROOT)/build/sdk/os
O2      := $(ROOT)/build/o2
OP      := $(ROOT)/build/o2proc
OSPICO  := $(ROOT)/build/sdk/picolibc-os
EMU     := $(ROOT)/src/emu/build/malvina-emu
EMUWIN  := $(ROOT)/src/emu/build/malvina-emu-win
LOADER  := $(ROOT)/build/sdk/loader.rom
DEMO    := $(ROOT)/build/o6board/malvina_o6demo.img
NAME    ?= $(PROG)
LIBS    ?= gfx wm ui
SRCS    ?= $(wildcard *.c)
OBJS    := $(patsubst %.c,build/%.o,$(SRCS))
ARCH    := -m68000 -fno-pic -fno-pie -fno-stack-protector -fno-builtin -ffreestanding -U_FORTIFY_SOURCE -U__linux__ -Ulinux
CFLAGS  := $(ARCH) -Os -Wall -Wextra -nostdinc -isystem $(OSPICO)/include -isystem $(shell $(CC) -print-file-name=include) \
           -D__MALVINA_OS -I$(SDK)/os/include -I$(KB) $(CFLAGS_EXTRA)
IMPS    := $(O2)/c.imp $(KB)/exec.imp $(KB)/dos.imp $(patsubst %,$(KB)/%.imp,$(LIBS))
LINK    := $(OP)/crt0.o $(O2)/libcstatic.a $(O2)/c_imports.ld $(KB)/exec_imports.ld $(KB)/dos_imports.ld \
           $(patsubst %,$(KB)/%_imports.ld,$(LIBS))
SDKPARTS := $(OP)/crt0.o $(O2)/libcstatic.a $(IMPS) $(LOADER)
SHOT_FRAMES ?= 900
SHOT_KEYS ?= --no-enter          # --no-enter: nothing typed in the window; "" types Enter at frame 850

all: build/$(PROG).mvx

# the SDK's parts, built once (picolibc takes a few minutes the first time)
$(SDKPARTS) $(patsubst %,$(KB)/%.h,$(LIBS)) &:
	$(MAKE) -C $(SDK) appsdk

build/%.o: %.c $(patsubst %,$(KB)/%.h,$(LIBS)) | $(SDKPARTS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/$(PROG).mvx: $(OBJS) $(SDKPARTS) $(ICON)
	$(LD) -T $(SDK)/ld/os_mvx2.ld --emit-relocs --build-id=none --no-warn-rwx-segments -z noexecstack \
		-o build/$(PROG).elf $(filter %.o,$(LINK)) $(OBJS) $(filter-out %.o,$(LINK))
	python3 $(SDK)/tools/mkmvx2.py build/$(PROG).elf $@ --name "$(NAME)" --gui $(if $(ICON),--icon $(ICON)) \
		$(if $(VERSION),--version "$(VERSION)") $(if $(GROUP),--group $(GROUP)) \
		--cross $(CROSS) $(foreach i,$(IMPS),--imp $(i))

# the demo image, brought up to date every time (two seconds when nothing changed; the first time builds every program)
$(DEMO): FORCE
	+$(SDK)/tests/o6demo/mk_o6_img.sh >/dev/null
FORCE:

# the demo image + the program, pinned first in the Dock (wm rewrites dock.cfg when pins change)
build/disk.img: build/$(PROG).mvx $(DEMO) $(wildcard ru.cat)
	cp $(DEMO) $@.tmp
	MTOOLS_SKIP_CHECK=1 mcopy -o -i $@.tmp build/$(PROG).mvx ::Programs/$(PROG).mvx
	$(if $(wildcard ru.cat),MTOOLS_SKIP_CHECK=1 mcopy -o -i $@.tmp ru.cat ::System/Locale/ru/$(PROG).cat)
	MTOOLS_SKIP_CHECK=1 mtype -i $@.tmp ::System/Settings/dock.cfg | grep -v '^pin = /disk/Programs/$(PROG).mvx$$' \
		| sed '0,/^pin = /s||pin = /disk/Programs/$(PROG).mvx\npin = |' > build/dock.cfg
	MTOOLS_SKIP_CHECK=1 mcopy -o -i $@.tmp build/dock.cfg ::System/Settings/dock.cfg
	mv $@.tmp $@
disk: build/disk.img

run: build/disk.img
	@[ -x $(EMUWIN) ] || { echo "no $(EMUWIN): make -C $(ROOT)/src/emu win (needs SDL2)"; exit 1; }
	$(EMUWIN) --rom $(LOADER) --disk build/disk.img --window $(RUN_ARGS)

# the Terminal opened at the start (autostart.cfg, in this image only) has the focus: the program's path typed there, Enter
build/shot.png: build/disk.img $(EMU)
	cp build/disk.img build/shot.img
	echo "run = /disk/Programs/Terminal.mvx" > build/autostart.cfg
	MTOOLS_SKIP_CHECK=1 mcopy -o -i build/shot.img build/autostart.cfg ::System/Settings/autostart.cfg
	echo "600 mouse 360 260 0" > build/keys.txt                  # the pointer to the bottom right, out of the way
	python3 $(SDK)/tools/typekeys.py 600 "/disk/Programs/$(PROG).mvx" >> build/keys.txt
	python3 $(SDK)/tools/typekeys.py 850 "" $(SHOT_KEYS) >> build/keys.txt
	$(EMU) --rom $(LOADER) --disk build/shot.img --frames $(SHOT_FRAMES) --script build/keys.txt \
		--final-shot $@ --quiet > build/shot.log
shot: build/shot.png

clean:
	rm -rf build

.PHONY: all disk run shot clean FORCE
