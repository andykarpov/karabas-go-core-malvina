# Appendices

## Third-party code and licences

The rest was written for Malvina or taken from other Karabas Go cores (the shared `modules`, the sound
`mv_audio.v`, the Audius client). Third-party code lies in folders of its own, unchanged (except where marked
`karabas:`), with where it came from, its version and its checksum beside it.

| what | where | origin, version | licence |
|---|---|---|---|
| the TG68K CPU | `src/rtl/tg68k` | Tobias Gubener et al., from karabas-go-core-nanomig-aga | LGPL 3 or later |
| the HDMI transmitter | `modules/rtl/video/hdmi` | zhdmi, Francois Galea; `dvi_encoder` by MVV | GPL 3 or later |
| the emulator's 68000 core | `src/emu/musashi` | Musashi, Karl Stenerud, 313ebf1; our own `m68kconf.h` | MIT |
| the emulator's floating point | `src/emu/musashi/softfloat` | SoftFloat 2b, John R. Hauser (part of Musashi, from MAME) | the SoftFloat licence (free use keeping the notice) |
| the MIDI synth in the browser | `src/web/tsf` | TinySoundFont, Bernhard Schelling, a3621a1 (one fix); stb_vorbis, Sean Barrett | MIT |
| its instruments | cut by the build (`src/web/mkgm.py`) | Fluid (R3) GM, Frank Wen | MIT |
| the C library | downloaded by the build | picolibc 1.8.12; for the OS with two patches (`sdk/picolibc/patches`) | BSD |
| compiler helper functions | `sdk/third_party/gcc-13.3.0` | `lb1sf68.S`, `fpgnulib.c` of GCC 13.3.0 | GPL 3 with the GCC Runtime Library exception |
| 64-bit arithmetic, soft floating point | `sdk/third_party/compiler-rt-18.1.8` | LLVM 18.1.8 | Apache 2.0 with the LLVM exception |
| the FAT file system | `sdk/third_party/fatfs-R0.16` | FatFs R0.16, ChaN | BSD (1 clause) |
| TLS 1.2 | `sdk/third_party/bearssl-7bea48e` | BearSSL 7bea48e | MIT |
| Lua | `sdk/lua` | Lua 5.4.9, Lua.org, PUC-Rio | MIT |
| the MOD player | `sdk/third_party/micromod-20260303` | micromod, Martin Cameron, 83b5d9a; sped up for the 68000 | BSD (3 clauses) |
| the JPEG decoder | `sdk/third_party/tjpgd-R0.03` | TJpgDec R0.03, ChaN | free use keeping the notice |
| the OS fonts Malvina Sans and Mono | `sdk/fonts` | rendered glyphs of Liberation Sans and Mono 2.1.5; the name "Liberation" is reserved in the OFL, hence their own | SIL OFL 1.1 |
| the ROM and `libmv` fonts | `src/sw/fonts` | DejaVu Sans 13 px (rendered glyphs) | the Bitstream Vera licence |
| the pieces of Chess | `sdk/apps/chess/pieces` | lichess sets: merida (A. H. Marroquin), mpchess (M. Chupin), papercut (N. Anzarov); scaled in the program | GPL 2+, GPL 3+, CC BY 4.0 |
| the pieces of Checkers and Corners | `sdk/apps/checkers/pieces` | three lidraughts sets: fabirovsky, flat, wide_crown; scaled in the program | AGPL 3.0 |
| the stones of Gomoku, the marks of Noughts and crosses | `sdk/apps/gomoku/pieces` | KDE Kigo (kigo_plain), Shudan, KDE Bovo (scribble); scaled in the program | GPL, MIT, GPL |
| the boards, pieces and dice of Nardy | `sdk/apps/nardy/pieces` | PlayStrategy (lila, backgammon); scaled in the program | AGPL 3 |
| root certificates | `sdk/os/tls/certs` | Mozilla's set (through curl) and Let's Encrypt intermediates | MPL 2.0 |

The licences of the code the SDK adds to a program do not extend to the program itself. When programs and images are given away, the
copyright notices of BSD, MIT and the fonts must be kept. The core `malvina.kg` contains TG68K (LGPL) and the HDMI
transmitter (GPL 3), so the sources of its RTL must be offered with it: they are open, https://github.com/andykarpov/karabas-go-core-malvina. Malvina's own
code, the RTL, the OS, the SDK, the programs, the tools and this book, is under the GNU GPL 3.0 (`LICENSE`).

### The licence of your own program

Any. A program or a game for Malvina may be open or closed, free or paid, with its sources or without them. The GPL 3.0
has an exception for this, `sdk/LICENSE-EXCEPTION.txt` (the exact terms are there):

- the parts of the SDK that get into a program (the start code, `libmv`, the static part of libc, the headers, the
  import tables) do not change its licence;
- calling the OS and its libraries and running programs in BASIC, Lua and `sh` is normal use of the system;
- a program may be given away together with Malvina: in one image, on one card, in the catalogue of programs;
- the templates, the examples and the code fragments of this book may be copied and changed under any terms.

A program that takes other code of Malvina (the kernel, the windows, `ui`, the ready programs) must be under the GPL 3.0.
The SDK itself and its changed versions stay under the GPL 3.0 too. The author of a program answers for the third-party
code, pictures and sounds in it.

The details: `sdk/THIRD_PARTY.md` and the `ORIGIN.md` and `README` files in the folders.

## The repository's documents

The book retells them as one story; when bit-exact precision or the history of a decision is needed, here they are:

| document | what is in it |
|---|---|
| `docs/HW.md` | the hardware contract: the memory map, all registers. The emulator, the RTL and the OS follow it |
| `docs/PLAN.md` | the machine's plan and measurements (phases Ф0–Ф6) |
| `docs/OS-PLAN.md` | the OS plan (phases О0–О13, Б, Н): decisions, the course of work, measurements |
| `docs/OS-API.md` | the OS API with the corrections made along the way (its slot counts are old: the right ones are in the `.def` files) |
| `docs/OS-ARCH.md` | the OS architecture with one diagram (written before the network and `script`) |
| `docs/SDK.md` | `libmv` and programs without the OS, with examples |
| `docs/BASIC.md`, `docs/LUA.md` | the references of BASIC and of the `mv` module for Lua |
| `sdk/os/lib/*.def` | the signatures of the OS libraries' functions: the headers and the chapter "API reference" are made from them |

All documents except the book are in Russian.

## Glossary

**A4, ARGB4444, CLUT8, RGB565**: surface formats: 4 bits of opacity; 4 bits for opacity and each colour; 8 bits,
a colour's number in the palette; 16 bits of colour without opacity.

**AUTORUN.MVX**: the file in the disk's root the ROM starts after a reset; in Malvina's image it is the OS itself.

**Dock**: the panel at the bottom or a side of the screen: pinned and running programs.

**MCU**: the board's microcontroller: the SD cards, the keyboard, the mouse, the clock, the OSD menu; it talks to the
FPGA over a link of its own.

**MVX, MVX2**: program formats: MVX is an image for the ROM at a fixed address; MVX2 is an OS program or library
with relocations and imports by slot.

**OSD**: the core's menu over the picture, common to the Karabas Go cores: reset, the choice of the disk image.

**TG68K**: the 68000 CPU in the FPGA that Malvina runs on.

**ZiFi32, ESP8266**: the board's Wi-Fi modules: the ESP8266 over a UART (AT commands), the ZiFi32 (ESP32) over SPI,
which does HTTPS and a player itself.

**`.kg`**: a Karabas Go core file: the FPGA bitstream, the ROM and the menu's description.

**Blitter**: the part of the video accelerator that fills, copies and blends rectangles in video memory without the
CPU.

**Catalog**: a program's translation file `/System/Locale/<language>/<name>.cat`.

**Compositor**: the part of the video that every frame puts the layers (windows), sprites and the background
together into the picture on the screen; the windows are not copied for that.

**Layer**: a hardware window of the compositor; OS windows have six of them, the other windows are baked into the
desktop's layer.

**Library**: a `.lib` file (or a part of the OS image) with a slot table; a program calls its functions directly.

**Pack**: the libraries `c`, `lua`, `tls`, `script` inside `AUTORUN.MVX`: loaded from memory, not from the disk.

**Phases Ф, О, Б, Н**: the steps of the plans: Ф the machine (`PLAN.md`), О the OS, Б programs from the backlog,
Н the network (`OS-PLAN.md`). They show in code comments and in test names.

**Port, message, signal**: the ways tasks talk to each other: a signal is a bit that wakes a task; a port is a
message queue; a message is a structure that goes into a port and comes back as the answer.

**Process, task**: a task is a thread with its own stack and priority; a process is a program's first task and all
its tasks, and memory, files and windows belong to it.

**Slot**: a function's number in a library's table; it never changes between versions, new functions are added at
the end.

**Sprite**: a small 32 × 32 picture over everything; sprite 0 is the mouse pointer.

**Surface**: a rectangle of pixels in video memory: a window, a picture, a buffer.

**Volume**: a mounted disk: `/disk` (the image on SD1), `/sd2` (the second card), `/ram` (a disk in video memory).
