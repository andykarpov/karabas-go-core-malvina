# Building

Malvina is built from one repository (`karabas-go-core-malvina`). Three things come out: the FPGA core with the
boot ROM (`malvina.kg`), the disk image with the OS and the programs (`disk.img`), and the build for testers, a zip
with both of them and this book.

| what | command | result |
|---|---|---|
| the FPGA core | `make -C src minig` | `src/malvina.kg` |
| the boot ROM | `make -C src rom` | `src/roms/boot.rom` (= `build/sdk/loader.rom`) |
| the disk image | `sdk/tests/o6demo/mk_o6_img.sh` | `build/o6board/malvina_o6demo.img` |
| the book (needs pandoc, Google Chrome, graphviz) | `make -C sdk book` | `build/book/malvina-ru.pdf`, `malvina-en.pdf` |
| the build for testers | `sdk/tools/mkrelease.sh YYMMDDNN` | `build/release/malvina-YYMMDDNN.zip` |

## The repository

| folder | what is in it |
|---|---|
| `src/rtl` | the machine's RTL: `karabas_minig_top.v`, `mv_soc.v` (the CPU, memory, buses), `gpu/` (the compositor and the blitter), sound, input, network; `tg68k/` is the TG68K CPU |
| `modules` | the git submodule `karabas-go-modules`: modules shared by the Karabas Go cores (the MCU link, memory, video and HDMI, sound, keyboard and mouse) |
| `sdk/ext/malvina-workshop` | the git submodule `malvina-workshop`: the game Malvina's Workshop for the build for testers |
| `src/sim` | simulation: the CPU in GHDL, the whole machine in Verilator |
| `src/emu` | the emulator |
| `src/sw` | the Ф1 programs (hardware checks) and the ROM loader (`src/sw/loader`) |
| `sdk` | the SDK, the OS (`sdk/os`), the programs (`sdk/apps`), the tests (`sdk/tests`) |
| `docs` | the hardware contract `HW.md`, the plans `PLAN.md` and `OS-PLAN.md` (in Russian), this book (`docs/book`) |
| `tests` | the Ф1 checks (`run_f1.sh`) and the loader's |

The repository is open: `git clone --recursive https://github.com/andykarpov/karabas-go-core-malvina` (one cloned without the submodules: `git submodule update --init`).

## The FPGA core

Xilinx ISE 14.7 is needed (WebPACK, a free licence), the last one that knows the Spartan-6. Its path is set by
`ISE_SETTINGS` (by default `/opt/Xilinx/14.7/ISE_DS/settings64.sh`).

The boards: `minig`, `mini` (the Karabas Mini before rev.G) and `go`. The tops, the timing part of the `.ucf` and
the XST files of the Mini and the Go are made by `python3 src/tools/mktops.py` from those of the Mini G: one machine,
only the board glue differs (VGA instead of HDMI on the Go, the sound DAC, the pins). Edit the Mini G files and run
it. All three bitstreams are in the one `malvina.kg`; below, `minig` as the example.

`make -C src minig` goes the whole ISE way: XST (`karabas_minig.prj` lists the sources), `ngdbuild`, `map` and
`par`, `trce` (the timing check), `bitgen`. Then `make_core.py` makes `malvina.kg`: the bitstream, the boot ROM and
the OSD menu's description from `core.json` (reset on F12, the choice of the disk image). Single steps:
`minig-xst`, `minig-impl`, `minig-core`; `minig-report` is the summary of the last build:

| resource | used |
|---|---|
| Slice LUT | 12,785 of 15,032 (85 %) |
| Slices | 3,527 of 3,758 (93 %) |
| RAMB16 / RAMB8 | 29 of 52 / 14 of 104 |
| DSP48A1 | 28 of 38 |

A build takes tens of minutes (one `par` is 15–22 minutes) and the chip is filled densely, so the rules are: before
a build, the checks in simulation and in the emulator; `map` first with cost table 2 (`MAP_T_minig`); one heavy
build at a time, with `nice`. The build number (`YYMMDDNN`) is written in `core.json`.

`malvina.kg` goes on the card beside the other cores. The board's microcontroller firmware and the cores menu are
shared by all the Karabas Go cores (`karabas-go-firmware`); Malvina needs no firmware of its own.

## Hardware checks

Before the board the RTL is checked in simulation:

- `src/sim/cpu/run_cpu.sh`: TG68K in GHDL, how many clocks a loop takes with memory of N wait clocks;
- `src/sim/soc/run_soc.sh`: the whole machine in Verilator with ROM programs; the output, the disk image and the
  frames must equal the emulator's (and so must the OS kernel, libc, processes and the loader on TG68K);
- `tests/run_f1.sh`: the Ф1 checks on the emulator in a fraction of a second: division, input and output, one-frame
  latency, frames by hash.

The emulator and the RTL follow one contract, `docs/HW.md`: a register change is made in both at once.

## The disk image

`sdk/tests/o6demo/mk_o6_img.sh` builds whatever is missing (the OS, libraries, programs, fonts, translations) and
makes a FAT16 image of 16 MB:

- `/AUTORUN.MVX` is the OS: the kernel, the built-in libraries and the pack of `c`, `lua`, `tls`, `script`; the ROM
  starts it;
- `/Programs`, `/System`, `/Documents` as in the chapter "User guide".

The image goes on the SD1 card as `/malvina/disk.img` (another image is chosen in the OSD menu, item "Disk"). If the
OS changed but the programs did not, replacing only `/AUTORUN.MVX` in the image is enough:
`mcopy -o -i disk.img build/o6board/o6demo.mvx ::AUTORUN.MVX`.

## The build for testers

`sdk/tools/mkrelease.sh 26121601` makes `build/release/malvina-26121601.zip`:

- `malvina.kg`, the core as checked on the board;
- `malvina/disk.img`, the image, but with the English interface: `locale.cfg` is removed, so the built-in language
  holds, and Russian is turned on in Settings;
- the image also has the game Malvina's Workshop, a repository of its own, the git submodule `sdk/ext/malvina-workshop`
  (its build needs Python with Pillow and numpy, `rsvg-convert`); the usual demo image is without it;
- `malvina-en.pdf`, this book in English;
- `README.txt`, how to install it.

So besides the core and the image it needs pandoc, Google Chrome and graphviz, as the book does.

The script refuses to make the archive if Wi-Fi settings are left in the image (`/System/esp32.net`): the network's
password must not get into a build.
