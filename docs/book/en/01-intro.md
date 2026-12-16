# Introduction

## What Malvina is

Malvina is a machine of its own with an operating system of its own for the **Karabas** boards; it is built for the
**Karabas Mini G**, **Mini** and **Go**, and checked on the board so far only on the Mini G. The machine lives inside the board's FPGA (Xilinx Spartan-6): a 68000-family processor, a video accelerator with hardware
windows, sound, MIDI, a clock, a disk and a network. It is compatible with no existing computer, on purpose:
everything, from the hardware registers to the programs, is made for one aim — **a beautiful picture and fast
windows** on modest hardware.

The operating system, Malvina OS, is written for this machine from scratch. It has preemptive multitasking, a
desktop with windows, a terminal with a shell, files on SD cards, sound, a network and two scripting languages —
Lua and BASIC. Programs for it are written in C on an ordinary computer and tried in the emulator before they run
on the board.

## The machine in short

| part | what is inside |
|---|---|
| processor | 68000 (the TG68K core), 25 MHz; per clock it does 2–3 times more than the classic 68000 |
| memory | 4 MB SRAM — code and data; 32 MB SDRAM — video memory |
| screen | 800×600, 60 Hz, 16 bits per pixel (RGB565) or 8 bits with a palette; HDMI output |
| windows | 8 hardware layers, each with its own picture, transparency and shadow; 4 sprites above all (the cursor) |
| blitter | fill, copy, alpha blending, antialiased text, gradients — without the processor |
| sound | stereo 48 kHz: a stream and 2 hardware voices; the SAM2695 MIDI synthesizer |
| disk | an image on the SD1 card (the system volume) and the SD2 card (data) — through the board's microcontroller |
| the rest | a real-time clock, keyboard and mouse (USB), a network through an ESP8266 / ESP32 module |

The machine is described in detail in the chapter "The machine", its registers in that chapter's reference.

## The system in short

- **The kernel** in the spirit of AmigaOS exec: tasks with priorities, signals, message ports, timers, memory with
  owners. There is no memory protection (the 68000 has no MMU); reliability rests on rules: every resource has an
  owner, and it is freed when the program ends.
- **Libraries** are called directly from the program: the C library (one for all), graphics, windows, window
  controls, sound, files, language and keyboard layouts, network. Programs are `.mvx` files of the system's own
  relocatable format, MVX2.
- **Servers** are separate tasks for the shared hardware: the file system (volumes `/disk`, `/sd2`, `/ram`), the
  window server (windows, focus, cursor, shadows), sound.
- **The desktop**: a top bar with the menu and the clock, disk icons, the Dock, a wallpaper. The interface is in
  English and Russian; Ctrl+Shift switches the keyboard layout.

## Programs

The system has the Files manager, the Terminal with the `sh` shell and commands, the two-panel Malvina Commander
(`mc`) with the `edit` editor, Notepad, Calculator, Clock, Paint, System Monitor (tasks and memory), Character Map,
Screenshot, View for pictures, Play for MOD / MIDI / WAV, Audius (music from the network), IRC chat, games (Mines,
Solitaire, Fifteen) and Settings. Lua and BASIC scripts open from Files and the Terminal and can show windows of
their own.

## How the book is organised

| chapter | for whom | what about |
|---|---|---|
| User guide | everyone | putting it on the board, the desktop, programs, settings |
| Scripts | everyone who writes programs | Lua and BASIC: the language, windows, drawing, sound |
| The machine | developers | processor, memory, video, sound, disk, registers |
| The operating system | developers | kernel, tasks, programs and libraries, files, windows, startup |
| API reference | developers | every function of the OS libraries |
| SDK | developers | tools, building programs, the emulator, debugging, tests |
| Building | developers | the FPGA core, the disk image, the testers' build |
| Appendices | everyone | licences, third-party code, glossary |

The book is made from the `docs/book` files of the repository. Its code is the real example files: `make check`
compares them, builds them and runs them in the emulator.
