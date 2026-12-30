# Malvina in the browser (О73): ../../build/web/site. emcc: EMSDK (its folder); shared with zx-valley and malvina-cats.
#   make -C src/web IMG=<a release's disk.img> SHOW=0.35     make -C src/web test IMG=...     make -C src/web serve
EMSDK ?= $(HOME)/.local/share/emsdk
export EM_CONFIG ?= $(EMSDK)/.emscripten
EMCC ?= $(EMSDK)/upstream/emscripten/emcc
R := ../..
B := $(R)/build/web
E := $(R)/src/emu
ROM ?= $(R)/build/sdk/loader.rom
IMG ?= $(lastword $(sort $(wildcard $(R)/build/release/malvina-*/malvina/disk.img)))
SF2 ?= /usr/share/sounds/sf2/FluidR3_GM.sf2
SHOW ?= 0.35
PORT ?= 8073
SRCS := web.c render.c nonet.c $(E)/machine.c $(E)/gpu.c $(E)/snd.c $(E)/net.c
MUS := $(E)/musashi/m68kcpu.c $(E)/build/m68kops.c $(E)/musashi/softfloat/softfloat.c
INC := -I$(E) -I$(E)/musashi -I$(E)/build
LF := -sENVIRONMENT=web,node -sFILESYSTEM=0 -sINITIAL_MEMORY=67108864 -sSTACK_SIZE=1048576 -sMODULARIZE -sEXPORT_ES6 \
      -sEXPORT_NAME=Malvina -sEXPORTED_FUNCTIONS=_malloc,_free -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU32,stringToNewUTF8
PAGE := $(addprefix $(B)/site/,$(notdir $(wildcard site/*)))

all: $(B)/site/malvina.js $(B)/site/synth.js $(B)/site/disk.json $(PAGE)

$(B)/o/mus.o: $(MUS) $(E)/musashi/m68kconf.h Makefile
	mkdir -p $(B)/o/m
	for f in $(MUS); do nice -n 19 $(EMCC) -O3 -flto -w $(INC) -DM68K_EMULATE_TRACE=M68K_OPT_ON -c -o $(B)/o/m/$$(basename $$f .c).o $$f || exit 1; done
	$(EMCC) -flto -r -o $@ $(B)/o/m/*.o
$(E)/build/m68kops.c:
	$(MAKE) -s -C $(E)
$(B)/site/malvina.js: $(SRCS) render.h $(E)/malvina.h $(E)/net.h $(R)/sdk/os/include/os/kabi.h $(B)/o/mus.o Makefile
	mkdir -p $(B)/site
	nice -n 19 $(EMCC) -O3 -flto -msimd128 -std=gnu11 -Wall -Wextra $(INC) $(SRCS) $(B)/o/mus.o $(LF) -lm -o $@
# the board's MIDI synth: a program of its own, its memory grows with the instruments
$(B)/site/synth.js: synth.c tsf/tsf.h tsf/stb_vorbis.c Makefile
	mkdir -p $(B)/site
	nice -n 19 $(EMCC) -O3 -ffast-math -msimd128 -std=gnu11 -w synth.c -sENVIRONMENT=web,node -sFILESYSTEM=0 -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=16777216 \
	  -sMODULARIZE -sEXPORT_ES6 -sEXPORT_NAME=Synth -sEXPORTED_FUNCTIONS=_malloc,_free -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAP16,HEAPU32 -lm -o $@
$(B)/gm/ok: mkgm.py $(SF2)
	nice -n 19 python3 -I mkgm.py $(SF2) $(B)/gm
	touch $@
$(B)/sd2.img:
	mkdir -p $(B)
	mkfs.fat -C -F 32 -i 4D564C32 -n SD2 $@ 65536 >/dev/null
# twice: the first has no list of the pieces the start reads, test/node.mjs makes it
$(B)/site/disk.json: mkdisk.py $(IMG) $(ROM) $(B)/sd2.img $(B)/gm/ok $(B)/site/malvina.js $(B)/site/emu.js $(B)/site/card.js $(B)/site/gm.js test/node.mjs
	test -f "$(IMG)"
	rm -rf $(B)/site/files
	python3 mkdisk.py $(B)/site $(SHOW) $(ROM) $(IMG) $(B)/sd2.img $(B)/gm
	node test/node.mjs $(B)/site boot 1500 $(B)/boot.txt
	python3 mkdisk.py $(B)/site $(SHOW) $(ROM) $(IMG) $(B)/sd2.img $(B)/gm $(B)/boot.txt
$(B)/site/%: site/%
	mkdir -p $(B)/site
	cp $< $@
test: all
	./test/run.sh $(abspath $(IMG)) $(abspath $(ROM))
serve: all
	python3 -m http.server -b 127.0.0.1 -d $(B)/site $(PORT)
.PHONY: all test serve
.DELETE_ON_ERROR:
