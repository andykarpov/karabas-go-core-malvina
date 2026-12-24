# Malvina Megademo (docs/PLAN.md, О57): build/megademo.mvx (MVX1, the bare machine). make / make disk / make art
SDK  := ../sdk
PROG := megademo
SRCS := main.c music.c beam.S part1.c part2.c art/part1.c art/part2.c art/song1.c art/song2.c
CFLAGS_EXTRA := -I. $(DEFS)
include $(SDK)/mk/program.mk
build/art/part1.o build/art/part2.o build/art/song1.o build/art/song2.o: | build/art
build/main.o build/music.o build/part1.o build/part2.o: build/defs
build/defs: FORCE                       # other DEFS: these are made again
	@mkdir -p build; echo '$(DEFS)' | cmp -s - $@ || echo '$(DEFS)' > $@
FORCE:
build/art:
	mkdir -p $@
art:                                    # again from tools/ and text/, music/ (cairo, numpy, PIL, Lato, DejaVu); committed
	python3 tools/mkart1.py text/part1.txt art/part1.c
	python3 tools/mkart2.py text/part2.txt art/part2.c
	python3 tools/mksong.py music/part1.txt song1 art/song1.c
	python3 tools/mksong.py music/part2.txt song2 art/song2.c
.PHONY: art FORCE
