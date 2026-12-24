# Malvina Megademo (docs/PLAN.md, О57): build/megademo.mvx (MVX1, the bare machine). make / make disk / make art
SDK  := ../sdk
PROG := megademo
SRCS := main.c music.c part1.c art/part1.c art/song1.c
CFLAGS_EXTRA := -I. $(DEFS)
include $(SDK)/mk/program.mk
build/art/part1.o build/art/song1.o: | build/art
build/art:
	mkdir -p $@
art:                                    # again from tools/ and text/, music/ (cairo, numpy, PIL, Lato, DejaVu); committed
	python3 tools/mkart1.py text/part1.txt art/part1.c
	python3 tools/mksong.py music/part1.txt song1 art/song1.c
.PHONY: art
