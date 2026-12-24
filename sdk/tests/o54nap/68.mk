# О54: naphost.c and nap.c for the 68000, a program without the OS; made in $(ROOT)/build/o54nap/m68k (sdk/Makefile's o54nap)
PROG := naphost
SRCS := naphost.c nap.c
VPATH := $(SDK)/tests/o54nap:$(SDK)/apps/bbs
CFLAGS_EXTRA := -I$(SDK)/apps/bbs
include $(SDK)/mk/program.mk
