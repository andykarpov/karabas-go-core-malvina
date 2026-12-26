# Malvina's tech demo: build/malvdemo.mvx (MVX1, the bare machine). make / make disk (AUTORUN.MVX) / make art
SDK  := ../sdk
PROG := malvdemo
SRCS := main.c lang.c disk/ff.c disk/diskio.c tape.c bars.c gen.c plasma.c bobs.c solid.c finale.c music.c spans.S tape_run.S beam.S art/art.c art/tunnel.c art/bob.c art/logo3.c art/greet.c art/song.c $(SRCS_EXTRA)
CFLAGS_EXTRA := -O2 -Iart -I. $(DEFS)
include $(SDK)/mk/program.mk
build/art/art.o build/art/tunnel.o build/art/bob.o build/art/logo3.o build/art/greet.o build/art/song.o: | build/art
# FatFs on the image and the SD2 card: for lang.c
D := $(ROOT)/megademo/disk
build/lang.o build/disk/ff.o build/disk/diskio.o: CFLAGS := -I$(D) $(CFLAGS)
build/disk/ff.o: $(SDK)/third_party/fatfs-R0.16/ff.c $(D)/ffconf.h | build/disk
	$(CC) $(CFLAGS) -MMD -c -o $@ $<
build/disk/diskio.o: $(D)/diskio.c | build/disk
	$(CC) $(CFLAGS) -MMD -c -o $@ $<
build/art build/disk:
	mkdir -p $@
art:                                    # the pictures again (needs Liberation Sans, PIL, numpy); art.c is committed
	python3 tools/mkart.py art
	python3 tools/mktun.py art/tunnel.c
	python3 tools/mkbob.py art/bob.c
	python3 tools/mklogo.py art/logo3.c
	python3 tools/mkgreet.py greets.txt greets-en.txt art/greet.c
	python3 tools/mksong.py art/song.c
.PHONY: art
