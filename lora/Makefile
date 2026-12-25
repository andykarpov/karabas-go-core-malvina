# The Lora (docs/PLAN.md, О58): build/lora.mvx (MVX1, the bare machine) and build/lora.dat beside it. make / make art
SDK  := ../sdk
PROG := lora
N    := 1 2 3 4 5 6 7 8 9
HAVE := $(foreach n,$(N),$(if $(wildcard part$(n).c),$(n)))
SRCS := main.c music.c res.c text.c fast.S art/sine.c disk/ff.c disk/diskio.c $(HAVE:%=part%.c)
CFLAGS_EXTRA := -I. $(DEFS)
include $(SDK)/mk/program.mk
empty :=
comma := ,
build/main.o: CFLAGS += -DPARTS="$(subst $(empty) $(empty),$(comma),$(foreach n,$(N),$(if $(filter $(n),$(HAVE)),part$(n),0)))"
$(OBJS): | build/art build/disk
build/main.o build/music.o $(HAVE:%=build/part%.o): build/defs
build/defs: FORCE                       # other DEFS: these are made again
	@mkdir -p build; echo '$(DEFS) $(HAVE)' | cmp -s - $@ || echo '$(DEFS) $(HAVE)' > $@
FORCE:
D := ../megademo/disk
build/res.o build/disk/ff.o build/disk/diskio.o: CFLAGS := -I$(D) $(CFLAGS)
build/disk/ff.o: $(SDK)/third_party/fatfs-R0.16/ff.c $(D)/ffconf.h
	$(CC) $(CFLAGS) -MMD -c -o $@ $<
build/disk/diskio.o: $(D)/diskio.c
	$(CC) $(CFLAGS) -MMD -c -o $@ $<
build/art build/disk build/res:
	mkdir -p $@
# the pictures, letters and songs: everything build/res/*.bin goes into lora.dat; a tool writes its files and build/art<n>.done
build/lzpack: tools/lzpack.c | build
	cc -O2 -o $@ $<
build/art%.done: tools/mkart%.py tools/kit.py text/part%.txt | build/res
	python3 tools/mkart$*.py text/part$*.txt art/part$*.h build/res
	@touch $@
build/songs.done: $(wildcard art/song*.c) tools/mkbin.py | build/res
	python3 tools/mkbin.py build/res art/song*.c
	@touch $@
build/lora.dat art/dat.h &: build/lzpack build/songs.done $(HAVE:%=build/art%.done)
	build/lzpack build/lora.dat art/dat.h $(foreach n,$(N),song$(n)=build/res/song$(n).bin) $$(ls build/res/*.bin | grep -v /song | sed 's#.*/\(.*\).bin#\1=&#')
$(HAVE:%=art/part%.h): art/part%.h: build/art%.done
$(foreach n,$(HAVE),$(eval build/part$(n).o: art/part$(n).h))
build/res.o: art/dat.h
all: build/lora.dat
songs:                                  # again from music/; committed
	for n in $(N); do python3 tools/mksong.py $$n music/part$$n.txt art/song$$n.c; done
.PHONY: songs FORCE
