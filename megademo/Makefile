# Malvina Megademo (docs/PLAN.md, О57): build/megademo.mvx (MVX1, the bare machine). make / make disk / make art
SDK  := ../sdk
PROG := megademo
SRCS := main.c music.c res.c disk/ff.c disk/diskio.c beam.S part1.c part2.c part3.c dots.S part4.c part5.c art/part1.c art/part2.c art/part3.c art/part4.c art/part5.c art/song1.c art/song2.c art/song3.c art/song4.c art/song5.c
CFLAGS_EXTRA := -I. $(DEFS)
include $(SDK)/mk/program.mk
build/art/part1.o build/art/part2.o build/art/part3.o build/art/part4.o build/art/part5.o build/art/song1.o build/art/song2.o build/art/song3.o build/art/song4.o build/art/song5.o: | build/art
build/main.o build/music.o build/part1.o build/part2.o build/part3.o build/part4.o build/part5.o: build/defs
build/defs: FORCE                       # other DEFS: these are made again
	@mkdir -p build; echo '$(DEFS)' | cmp -s - $@ || echo '$(DEFS)' > $@
FORCE:
# the big pictures: build/shick.dat goes beside the program (SD2, or the image's root); the program knows its sum (art/dat.h)
build/res.o build/disk/ff.o build/disk/diskio.o: CFLAGS := -Idisk $(CFLAGS)
build/disk/ff.o: $(SDK)/third_party/fatfs-R0.16/ff.c disk/ffconf.h | build/disk
	$(CC) $(CFLAGS) -MMD -c -o $@ $<
build/disk/diskio.o: | build/disk
build/disk:
	mkdir -p $@
build/wall5.bin: tools/mkart5.py text/part5.txt | build
	python3 tools/mkart5.py text/part5.txt build/part5-again.c $@
build/shick.dat art/dat.h &: build/wall5.bin tools/mkdat.py
	python3 tools/mkdat.py build/shick.dat art/dat.h wall5=build/wall5.bin
build/res.o: art/dat.h
all: build/shick.dat
build/art:
	mkdir -p $@
art:                                    # again from tools/ and text/, music/ (cairo, numpy, PIL, Lato, DejaVu); committed
	python3 tools/mkart1.py text/part1.txt art/part1.c
	python3 tools/mkart2.py text/part2.txt art/part2.c
	python3 tools/mkart3.py text/part3.txt art/part3.c
	python3 tools/mkart4.py text/part4.txt art/part4.c
	python3 tools/mkart5.py text/part5.txt art/part5.c build/wall5.bin
	python3 tools/mksong.py music/part1.txt song1 art/song1.c
	python3 tools/mksong.py music/part2.txt song2 art/song2.c
	python3 tools/mksong.py music/part3.txt song3 art/song3.c
	python3 tools/mksong.py music/part4.txt song4 art/song4.c
	python3 tools/mksong.py music/part5.txt song5 art/song5.c
.PHONY: art FORCE
