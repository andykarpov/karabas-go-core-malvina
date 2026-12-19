# Malvina's tech demo: build/malvdemo.mvx (MVX1, the bare machine). make / make disk (AUTORUN.MVX) / make art
SDK  := ../sdk
PROG := malvdemo
SRCS := main.c tape.c bars.c tape_run.S beam.S art/art.c
CFLAGS_EXTRA := -O2 -Iart $(DEFS)
include $(SDK)/mk/program.mk
build/art/art.o: | build/art
build/art:
	mkdir -p $@
art:                                    # the pictures again (needs Liberation Sans, PIL, numpy); art.c is committed
	python3 tools/mkart.py art
.PHONY: art
