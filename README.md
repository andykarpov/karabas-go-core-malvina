# Malvina: a machine and an OS for the Karabas boards

[Русская версия](README.ru.md)

Malvina is a computer of its own with an operating system of its own, built inside the FPGA of the Karabas boards
(Xilinx Spartan-6 XC6SLX25). It is compatible with nothing on purpose: everything, from the hardware registers to
the programs, is made for one aim, a beautiful picture and fast windows on modest hardware.

![The desktop](docs/book/img/en/desktop.png)

- **The machine:** a TG68K 68000 CPU at 25 MHz in 4 MB of SRAM; a video accelerator in 32 MB of SDRAM: a compositor
  of 8 hardware windows with transparency and shadows, sprites, a blitter; 800 × 600 at 60 Hz on HDMI; sound voices,
  MIDI, two SD cards, a clock, Wi-Fi (ESP8266 and ZiFi32).
- **Malvina OS:** preemptive multitasking, processes, shared libraries by slot, a desktop with windows, menus and a
  Dock, files on FAT, a terminal with a shell and the usual commands, `mc`, an editor, programs (Files, Notepad,
  Paint, Clock, a player, games, IRC, an Audius client), BASIC and Lua with windows, TLS, Russian and English.
- **The SDK:** C programs built on a PC (gcc for the 68000, picolibc), an emulator that matches the FPGA pixel for
  pixel, a template for an OS program, tests in seconds.

Status: built for the **Karabas Mini G**, **Mini** (before rev.G) and **Go**; checked on the board only on the Mini G so far. The Go gives the picture on its VGA output.

## Getting started

1. Copy `src/malvina.kg` to the SD card, where the other cores are.
2. Put the disk image at `/malvina/disk.img` on the card (`sdk/tests/o6demo/mk_o6_img.sh` makes it, see below).
3. Choose Malvina in the core menu.

## Modern sites in Burrow

Burrow, the browser, opens sites built by scripts through a gateway: a program on a computer of the home network. How to set it
up: [tools/gate/README.md](tools/gate/README.md).

## The book

All of it is in the book, in Russian and English: the user guide, BASIC and Lua, the machine and its registers, the
OS, the API reference, the SDK, the build. Its sources are `docs/book/{ru,en}`; `make -C sdk book` makes
`build/book/malvina-ru.pdf` and `malvina-en.pdf` (needs pandoc, Google Chrome, graphviz).

## Building

```
git clone --recursive https://github.com/andykarpov/karabas-go-core-malvina
make -C sdk check CHECK_J=3          # the SDK, the OS, all tests in the emulator
sdk/tests/o6demo/mk_o6_img.sh        # the disk image: build/o6board/malvina_o6demo.img
make -C src minig                    # the FPGA core (Xilinx ISE 14.7): src/malvina.kg
```

The tools to install are in the book, chapters "SDK" and "Building".

## Licence and sources

Malvina's own code (the RTL, the OS, the SDK, the programs, the tools, the book) is under the GNU GPL 3.0
([LICENSE](LICENSE)). Third-party code keeps its own licences; the list is in the book's appendix and in
[sdk/THIRD_PARTY.md](sdk/THIRD_PARTY.md): among others TG68K (LGPL 3), the HDMI transmitter zhdmi (GPL 3, in the
`modules` submodule), picolibc, FatFs, BearSSL, Lua, micromod, TJpgDec, Musashi, TinySoundFont, the Fluid (R3) instruments, the Liberation and DejaVu fonts, Noto Color Emoji.

**Your own programs and games for Malvina may have any licence**, open or closed: the SDK and the calls of the system do
not limit it ([the exception to the GPL](sdk/LICENSE-EXCEPTION.txt)).
