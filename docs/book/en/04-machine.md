# The machine

This chapter is for those who write programs right for the hardware or want to know what the system runs on. An
ordinary program needs no registers: the OS libraries talk to the hardware. The register tables here come from the
hardware contract `docs/HW.md`, which the FPGA, the emulator and the OS all follow; the book's check keeps them
from drifting apart.

![The machine](../img/en/machine.svg){width=125mm}

## The board and the FPGA

Malvina is built for the **Karabas Mini G**, **Mini** and **Go** boards (the same machine; the board glue differs: VGA
instead of HDMI on the Go, the sound DAC; checked on the board so far only on the Mini G). The whole machine — the CPU, video, sound and the link to the
peripherals — is built inside its Xilinx Spartan-6 XC6SLX25 FPGA. Around the FPGA, the board has:

| what | what Malvina uses it for |
|---|---|
| SRAM 4 MB, 16 bits, 10 ns | the CPU's memory: the code and data of the OS and the programs |
| SDRAM 32 MB | video memory: window pictures, fonts, wallpapers |
| HDMI output | the 800×600 picture and the sound |
| DAC PCM5102, ADC PCM1808 | the sound output; the synthesizer is mixed into the machine's sound |
| SAM2695 synthesizer | MIDI: the machine sends it notes, its sound comes back through the ADC |
| the board's MCU | the SD1 and SD2 cards, the USB keyboard and mouse, the DS3231 clock, loading the FPGA core |
| ESP8266, the ZiFi32 (ESP32) socket | Wi-Fi |

The FPGA is almost full. That is why the compositor has 8 windows, not 16, and the sound has 2 hardware voices,
not 4: with more, the design did not route.

One PLL gives the clocks: memory 100 MHz, pixels 40 MHz (800×600, 60 Hz), HDMI 200 MHz, the CPU 25 MHz.

## The CPU

The CPU is a **68000** on the TG68K core (VHDL, by Tobias Gubener) at 25 MHz. The address bus is 24 bits, the data
bus 16 bits, the byte order big-endian. An SRAM access takes 2 clocks, and per clock TG68K does 2–3 times the work
of a classic 68000.

The CPU has no MMU and no address or bus error traps. So the OS has no memory protection: reliability rests on the
rules of resource ownership (the chapter "The operating system").

## Memory map

<!-- hw: Карта памяти -->

| address | size | what |
|---|---|---|
| `000000–3FFFFF` | 4 MB | SRAM (the CPU's fast memory). After a reset `SYS.CTRL.OVL = 1`: reads of `000000–007FFF` come from the ROM (the reset vectors), writes go to the SRAM |
| `800000–BFFFFF` | 4 MB | a window into video memory (SDRAM 32 MB); `VIDEO.VRAM_BANK` (0–7) picks the 4 MB piece |
| `E00000–EFFFFF` | | registers (words and longs only; bytes only for `SYS.DEBUG`) |
| `F00000–F07FFF` | 32 KB | boot ROM (BRAM) |
| the rest | | reads give `FFFF`, writes are ignored |

Video memory addresses in the video and blitter registers are byte addresses, 25 bits, independent of the CPU's
window. The CPU sees video memory slower than the SRAM because it shares the SDRAM with the picture output; drawing
is the blitter's job.

## Interrupts

Interrupts are autovectored. A level is held while its bit is set in both `IRQ_STAT` and `IRQ_MASK`; the bit is
cleared by writing 1 to `IRQ_STAT`.

<!-- hw: Прерывания -->

| bit | source | level |
|---|---|---|
| 0 | INPUT: a keyboard / mouse / gamepad / button event | 2 |
| 1 | BLK: a disk transfer finished | 3 |
| 2 | VBL: the vertical blank starts | 4 |
| 3 | BLIT: the blitter finished | 5 |
| 4 | TIMER | 6 |
| 5 | SND: the sound FIFO went below its threshold | 6 |
| 6 | NET: a byte from the ESP8266, at least `RX_THRESH` in the receive FIFO | 3 |
| 7 | LINK: an enabled queue (MIDI, SER) has bytes; the bit is set again while it has | 3 |

## System registers

<!-- hw: SYS -->

| offset | | |
|---|---|---|
| `00` | R | ID = `4D56` ('MV') |
| `02` | R | version = `0001` |
| `04` | RW | CTRL: bit 0 OVL (1 after a reset) |
| `08` | R / W1C | IRQ_STAT |
| `0A` | RW | IRQ_MASK |
| `0C` | RW long | TIMER: period in µs, 0 = off (a write of the high word takes effect with the write of the low one) |
| `10` | R long | US: microsecond counter |
| `14` | R long | FRAME: frame counter |
| `18` | W | DEBUG: the low byte is a character to the debug console (emulator: stdout; board: UART through the MCU) |
| `1A` | R | FEATURES: what this core has: bit 0 gamepads, 1 MIDI in, 2 SER in, 3 the matrix, 4 buttons, 5 the core's reload, 6 MIDI to the PC. Cores before it (26122002 and older) read `FFFF`: nothing. Bit 15 is always 0 |
| `1C` | R | BOARD: 1 Go, 2 Mini, 3 Mini G (0: the firmware has not told yet) |
| `20`–`26` | R | BUILD: the core's build number, 8 ASCII characters, the first in the high byte of `20` |

The long counters `US` and `FRAME` are read with one `move.l`: reading the high word latches the low one, so the
value never tears on a carry.

## Video

Malvina's video is a **window compositor**. Each of the 8 windows is a rectangle with its own buffer in video
memory, its own position, transparency and soft shadow. The screen is assembled from the windows on the fly, as
each line is output. So moving a window, raising it or scrolling it is a write of a few registers, with no
redrawing. Above the windows are 4 sprites of 32×32; one of them is the mouse pointer.

<!-- hw: VIDEO -->

| offset | | |
|---|---|---|
| `00` | RW | MODE: 0 = 800×600@60, 1 = 640×480@60 |
| `02` | R | LINE: the current line; bit 15 = blank |
| `04` | RW long | BACKCOL: the colour `00RRGGBB` where there are no windows |
| `08` | RW | VRAM_BANK: 0–7 |
| `400–7FF` | W long | PALETTE: 256 × `00RRGGBB` (the CLUT8 format) |
| `1000 + n·20h` | | windows, n = 0–7; **0 is the topmost** (writes to 8–15 are ignored) |
| `1200 + n·10h` | | sprites, n = 0–3, above all windows; 0 is the top one |

A window's registers (32 bytes):

<!-- hw: VIDEO #2 -->

| offset | | |
|---|---|---|
| `00` | CTRL | bit 0 EN; bits 2–1 FMT: 0 RGB565, 1 CLUT8, 2 ARGB4444; bit 3 SHADOW; bits 15–8 ALPHA (255 = opaque) |
| `02` | X | signed, −2048…2047 (12 bits; the RTL takes the low 12) |
| `04` | Y | signed, −2048…2047 |
| `06` | W | 1–2047 |
| `08` | H | 1–2047 |
| `0C` | BASE long | the address of the top left pixel in video memory |
| `10` | STRIDE | bytes per buffer line |

How a screen pixel is assembled:

1. The top window covering it is taken, with the shadow of the nearest window above it, if that reaches the pixel.
2. If the window's pixel is opaque, that is the result. Otherwise it is blended by its transparency with the next
   window below (or the background colour). There is at most one translucent layer under a pixel: that way two
   memory reads per pixel are enough for the compositor.
3. The shadow goes on top, then the sprite.

The window and sprite registers are latched at the end of the vertical blank. What a program wrote in frame N shows
in frame N+1: windows move without tearing. The VBL interrupt comes at the start of the blank.

A window's picture formats: RGB565 (16 bits), CLUT8 (8 bits with a 256-colour palette) and ARGB4444 (16 bits with
per-pixel transparency). The pixel arithmetic — blending, shadows, gradients — is integer and the same in the FPGA
and in the emulator: their frames match pixel for pixel.

## The blitter

The blitter draws in video memory without the CPU: it fills, copies, blends and outputs antialiased text.

<!-- hw: BLIT -->

| offset | | |
|---|---|---|
| `00` | W | CMD: start an operation |
| `02` | R | STATUS: bit 0 busy |
| `04` | long | SRC (byte address in video memory) |
| `08` | long | DST |
| `0C` | | SSTRIDE (bytes) |
| `0E` | | DSTRIDE |
| `10` | | W (pixels) |
| `12` | | H |
| `14` | long | COLOR `AARRGGBB` |
| `18` | long | COLOR2 `AARRGGBB` |
| `1C` | | KEY (RGB565) |

<!-- hw: BLIT #2 -->

| CMD | operation |
|---|---|
| 1 FILL | fill with COLOR; with A < 255, blended with the destination |
| 2 COPY | RGB565 copy, overlap allowed |
| 3 COPY_KEY | copy, pixels equal to KEY are skipped |
| 4 BLEND | an ARGB4444 source over the destination |
| 5 GLYPH | an A4 source (2 pixels a byte, the high nibble left) as the alpha of COLOR over the destination; antialiased text |
| 6 GRADV | a vertical gradient COLOR → COLOR2 over H lines, 4×4 ordered dither to RGB565 |

The destination is always RGB565. A copy may overlap, like `memmove`. When an operation ends, the BLIT interrupt
comes. The speed on the board, sharing memory with the output, is about 20 million pixels a second for a fill, 18
for a copy and 13–16 for blending and text.

## Sound

The sound is stereo, 16 bits, 48,000 frames a second. It is made of three sources: a FIFO of 1024 frames the CPU
writes itself, two hardware voices and the ESP32 module's sound. The sum is mixed with saturation, multiplied by the
master volume and goes to the board's output and to HDMI.

<!-- hw: SND `E03000` -->

| offset | | |
|---|---|---|
| `00` | W long | DATA: the high word is left, the low one right. The frame goes into the FIFO with the write of the low word; a full FIFO drops it |
| `04` | R | LEVEL: frames in the FIFO (0–1024) |
| `06` | W | THRESH: the SND interrupt threshold (0 = off) |
| `08` | W | CTRL: bit 0 play (0: the FIFO is not consumed and adds 0; the voices still sound); bit 1 clear the FIFO (write 1, clears itself) |
| `0A` | W | VOL: volume 0–255, output = sample × (VOL + 1) / 256 (shift right, rounding towards −∞); 255 after a reset |
| `0C` | R | UNDERRUN: how many times the FIFO was empty when a frame was due (16 bits, wrapping; with CTRL.0 = 1) |
| `0E` | RW | ESP: bit 0 mix in the ESP32's sound (0 after a reset; with no ZiFi32 the inputs float: noise); bit 15 (R) I2S frames arrive (a frame within the last 63 SND frames, ~1.3 ms) |

The **voices** read their own frames from rings in the SRAM, each with its own rate and volume, with linear
interpolation. So the MOD player and the OS mixer spend almost no CPU. Voice `v` (0 or 1) is 32 bytes at
`E03100 + 32v`:

<!-- hw: SND, голоса -->

| offset | | |
|---|---|---|
| `00` / `02` | W | ADDR: the ring's start in the SRAM (byte address, even, 22 bits; long). A frame's address wraps at 4 MB |
| `04` | W | LEN: the ring's length in frames (1–65535) |
| `06` | RW | POS: the frame playing (0..LEN−1); written while the voice is off |
| `08` | R / W+ | AVAIL: frames ready to play; a write **adds** (the CPU wrote n frames after the old ones); the voice uses one at a time; 0: silent, POS stays |
| `0A` | W | STEP: rate / 48000, fraction 0.16; 0 = exactly 48000 (frame for frame) |
| `0C` | RW | VOLL: 0–256 (more = 256) |
| `0E` | RW | VOLR: 0–256 (more = 256) |
| `10` | RW | CTRL: bit 0 on (0: AVAIL = 0 and the position fraction = 0); bit 1 U8 (else S16 big-endian); bit 2 stereo (else mono to both); bit 3 pause (silent, POS and AVAIL stay) |
| `12` | W | LOW: an interrupt when AVAIL goes below LOW (a crossing, once; 0 = none) |

`E03020` VSTAT tells which voices crossed their `LOW`; `E03022` VGO lifts the pause of several voices in one clock
(a synchronous start for MOD).

**MIDI** is a 31,250 baud UART on the board's MIDI output, to the SAM2695 synthesizer:

<!-- hw: MIDI -->

| offset | | |
|---|---|---|
| `10` | W | DATA: the low byte into the transmit FIFO (16 bytes); a full FIFO drops it |
| `12` | R | STATUS: bits 4–0 bytes in the FIFO (with the one being sent), 0 = all sent |

## Disk

The machine's disk is an image on the SD1 card (`/malvina/disk.img`), attached by the board's MCU. Transfers go in
512-byte sectors straight into the SRAM, without the CPU; at the end the BLK interrupt comes.

<!-- hw: BLK -->

| offset | | |
|---|---|---|
| `00` | RW long | LBA |
| `04` | RW long | ADDR: byte address in the SRAM (even) |
| `08` | RW | COUNT: sectors of 512 bytes |
| `0A` | W | CMD: 1 = read, 2 = write |
| `0C` | R | STATUS: bit 0 busy, bit 1 error, bit 2 disk present |
| `10` | R long | SECTORS: the image's size in sectors |

The board's firmware can also give a second disk, the whole SD2 card. Then the sector numbers split like this:

<!-- hw: BLK #2 -->

| sectors | |
|---|---|
| `0` – `7FFFFFFF` | the image on SD1 (attached in the OSD) |
| `80000000` – `FFFFFFFD` | the whole SD2 card: sector n is `80000000 + n` |
| `FFFFFFFE` | the service sector, read-only: `struct sd2svc` in `sdk/os/include/os/sd2svc.h` (big-endian) |

After a media change, the firmware refuses writes to that disk until the CPU reads the service sector. That way
unwritten data of the old card never reaches the new one; the OS reads the service sector on every error and at
least every 100 ms. Reading through the MCU runs at about 440 KB/s.

## Clock, keyboard and mouse

**The clock** is 256 registers in the MC146818 format, as in Karabas's Spectrum cores: register `n` is the low
byte of the word `E04000 + 2n`. The MCU keeps them in step with the board's DS3231 clock. Registers 0, 2, 4 are the
seconds, minutes, hours, 6 the day of the week, 7, 8, 9 the day, month, year; the rest is memory the MCU also keeps.

**The USB keyboard and mouse** are attached to the MCU; the machine sees their events:

<!-- hw: INPUT -->

| offset | | |
|---|---|---|
| `00` | R | KBD_COUNT: events in the FIFO (16 deep) |
| `02` | R | KBD_DATA: take an event; bit 15 = release, bits 7–0 = USB HID code; 0 = empty |
| `04` | R | MOUSE_X: movement counter (16 bits, wrapping) |
| `06` | R | MOUSE_Y |
| `08` | R | MOUSE_BTN: bit 0 left, 1 right, 2 middle |
| `0A` | R | MOUSE_WHEEL: wheel counter |
| `0C` | R | JOY_L: gamepad 0, what is pressed now |
| `0E` | R | JOY_R: gamepad 1 |
| `10` | R | BUTTONS: bits 0, 1 the board's buttons (if the firmware's settings give them to the core), 2–5 the LED matrix's buttons |

JOY: bit 0 the gamepad is connected, 1 up, 2 down, 3 left, 4 right, 5 Start, 6 A, 7 B, 8 C, 9 X, 10 Y, 11 Z, 12 Mode.
A gamepad connected before the core was loaded is seen from its first press.

## MIDI, the USB port, the LED matrix

Bytes from a USB MIDI keyboard and from the computer, the USB port's input, the 16×8 LED matrix and the core's reload
are the LINK block (`E06000`). `SYS.FEATURES` tells which of them there are; programs for Malvina OS use not the
registers but the calls `mv_joy`, `mv_matrix`, `mv_midi_read` and the file `/dev/usb`.

<!-- hw: LINK -->

| offset | | |
|---|---|---|
| `00` | R | MIDI_COUNT: bytes received in the queue (up to 1024) |
| `02` | R | MIDI_DATA: take a byte; bit 8 = there was one, 0: the queue is empty |
| `04` | W | MIDI_PC: a byte to the PC (the board's USB MIDI interface "Karabas MIDI"); the SAM2695 does not hear it |
| `06` | R | STATUS: bit 0 the queue to the PC is full (a byte would be lost), bit 1 the DEBUG queue is full |
| `08` | R | SER_COUNT: bytes from the USB serial port (the one DEBUG goes to) |
| `0A` | R | SER_DATA: as MIDI_DATA |
| `0E` | RW | CTRL: bit 0 the interrupt of MIDI, 1 of SER; a write of 1 to bit 8 empties the MIDI queue, to 9 the SER queue |
| `10` | W | MTX_CTL: bit 0 clear, 1 show what was drawn, 2 set the brightness (bits 7–4), 3 = 1 the level meter, 0 drawing |
| `12` | W | MTX_PIXEL: bits 14–12 Y, 11–8 X, 1–0 the colour (0 dark, 1 red, 2 yellow, 3 green) |
| `14` | W | MTX_ROW: bits 12–8 the byte's number, 7–0 the dots (bit n is column n): 0–7 the red rows of the left matrix, 8–15 its green ones, 16–31 the same of the right one |
| `16` | W | RELOAD: `4B47`: the MCU loads the Malvina core from the card again (through the boot core; the memory is cleared) |

## Network

Every board has an ESP8266, attached by UART:

<!-- hw: NET -->

| offset | | |
|---|---|---|
| `00` | W | TX: the low byte into the transmit FIFO (256 bytes); a full FIFO drops it |
| `02` | R | RX: take a byte from the receive FIFO (2048 bytes): bit 15 = 1 a byte is there, bits 7–0 the byte; `0000` = empty |
| `04` | R | RX_COUNT: bytes in the receive FIFO (0–2048) |
| `06` | R | TX_COUNT: bytes in the transmit FIFO with the one leaving (0–256), 0 = all sent |
| `08` | RW | DIV: `f` clocks per bit, 8–65535; rate = f / DIV (115200: 217, 921600: 27); 217 after a reset |
| `0A` | W | CTRL: bit 0 clear the receive FIFO, bit 1 clear the transmit FIFO (write 1) |
| `0C` | R | RX_LOST: bytes lost (the receive FIFO was full; 16 bits, wrapping) |
| `0E` | RW | RX_THRESH: a NET interrupt on each byte received if at least RX_THRESH bytes are then in the FIFO; 0 = off (after a reset) |

The ZiFi32 module (ESP32) is not on every board and is attached by SPI. A program learns whether it is there from
the answer to the protocol version command. The machine mixes its sound (I2S) into its own: the `ESP` register of
the SND block.

<!-- hw: NET #2 -->

| offset | | |
|---|---|---|
| `10` | RW | SPI_DATA: a write sends the low byte, an 8-bit transfer starts; a read gives the byte of the last transfer (bits 7–0) |
| `12` | RW | SPI_DATA16: a write sends the word (high byte first), a 16-bit transfer; a read gives the 16 bits of the last transfer (bits 7–0 after an 8-bit one) |
| `14` | RW | SPI_CTRL: bit 0 CS (1: `ESP32_SPI_CS_N` = 0); bits 11–8 DIV: SCK = f / (2 × (DIV + 1)), 0 = 12.5 MHz; after a reset 0, DIV 3; bit 15 (R) a transfer is running |

## Booting the machine

After a reset the `OVL` bit of `SYS.CTRL` is 1: reads of the first 32 KB of memory come from the ROM, which holds
the reset vectors. The ROM loader:

1. draws the boot screen `/System/Boot.mvp` from the disk image;
2. waits a second for Esc: with it, instead of the system it shows a menu of the `.mvx` programs in the disk's root
   (arrows and Enter); F8, also while the system is being read: a start in safe mode;
3. reads the system image `AUTORUN.MVX`, moving the bar by the bytes read;
4. hands control to the OS kernel together with the boot picture.

Then the system starts itself (the chapter "The operating system"). In the emulator the boot picture appears ~0.9 s
after a reset and the desktop by ~4.5 s.

## The emulator

Malvina's emulator (`src/emu`) follows the same hardware contract: the 68000 CPU (Musashi), the compositor,
sprites, the blitter, sound, a disk image, the clock and the network. Its usual build opens no window: it writes
frames to PNG and sound to WAV, and takes keys and the mouse from a script; the `malvina-emu-win` build shows the
screen in a window. The frames of the emulator and the FPGA match pixel
for pixel; all OS tests run on it, and this book's frames were taken with it. How to use it is in the chapter
"SDK".
