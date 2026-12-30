# CLAUDE.md

Malvina: an own machine for an own new OS on the Karabas Mini G (Xilinx Spartan-6 XC6SLX25, ISE 14.7, XST): TG68K (68k) CPU in the SRAM, video accelerator (window compositor + blitter) on the SDRAM. No compatibility with any existing machine. Plan and measurements, in Russian: `docs/PLAN.md`. Follow its phases; record a changed decision there.

**The repository is public on GitHub (https://github.com/andykarpov/karabas-go-core-malvina, GPL-3.0; user, 2026-12-16; it was local only before).** Push only on
the user's word; phases still merge into master locally on the user's word.

## Rules

The rules of the other karabas-go cores apply: standard video timing with syncs always present, `FT_CLK_OUT` about 8 MHz, Mini G drives T3 (`FLASH_CS_N`) = 0, Verilog-2001 for XST, imported code marked `karabas:`.

- Ask the user before every board check (and the HDMI capture) and before a firmware flash.
- One branch per phase of `docs/PLAN.md`; merged into master locally on the user's word.
- Heavy builds: one at a time, `nice -n 19`, map with cost table 2 first; tests and sims run in seconds.

## Layout

- `src/rtl/tg68k` — TG68K (LGPL-3, Tobias Gubener), copied unchanged from karabas-go-core-nanomig-aga 54cc180.
- `src/fit/run_xst.sh` — XST of TG68K variants alone.
- `src/sim/cpu/run_cpu.sh` — GHDL: TG68K clocks per loop on a memory with N wait clocks (needs `m68k-linux-gnu-as`).
- `src/model/sdram_bw.py` — SDRAM bandwidth model of the compositor + blitter.
- `docs/HW.md` — hardware contract (memory map, registers); emulator, RTL and OS follow it, change them together.
- `src/emu` — headless emulator (Musashi 68000 + compositor + blitter), frames to PNG; never opens a window. `make -C src/emu`.
- `src/web` — the emulator for the browser (О73, Emscripten in `~/.local/share/emsdk`): `make -C src/web` / `serve` / `test`; `render.c` must stay equal to `video_render` of `src/emu/gpu.c`. MIDI: `synth.c` (its own wasm) with instruments cut by `mkgm.py` from the package fluid-soundfont-gm.
- `src/sw` — 68000 software: crt0, link.ld, libgcc68k.S (Ubuntu's libgcc is 68020-only: never `-lgcc`), lib, gfx, demo boot ROM. `make -C src/sw`.
- `sdk/ext/malvina-workshop` — git submodule: the game Malvina's Workshop (own repo); only `sdk/tools/mkrelease.sh` puts it in an image.
- `sdk/packages/valley` — the game ZX Valley, catalogue only (`outside`): its files come from `../zx-valley/build/malvina` (private repo beside this one).
- `src/sw/fonts` — generated glyph tables (`make -C src/sw fonts`), committed: frames must not depend on the host FreeType.
- `make -C sdk check CHECK_J=3` — all OS tests without mutants (~1.5 min; a test whose inputs did not change since its
  green run is skipped, `CHECK_FORCE=1` runs all); `make -C sdk mutants CHECK_J=3` — the mutants of the files changed
  against master (`MUT_ALL=1`: all; ask before, it runs long).
- **How much to test (user, 2026-12-21: no long runs for trivial changes).** A small change: only the test of what changed,
  once (`make -C sdk <test>`, no mutants). Text, version, package or docs only: no OS tests. The full check: once, before a merge
  into master; not again after a small fix found by it, only the test that failed. Mutants: only for a new or rewritten test, of that
  test (`MUTANTS=1 make -C sdk <test>`). Anything over ~5 minutes: say how long and ask first. No repeats "to be sure".
- `tools/gate/gate.py` — the web gateway of «Норка» (О59.2): runs on a PC of the home network, makes a modern site a small plain page;
  `tiles.py`, `chrome.py` (О59.3): the page as a picture, by a living Chrome; `sdk/tests/o37burrow/real.sh` opens a real site in the emulator.
  `tg.py`, `tgnet.py` (О72): chats of Telegram for «Телега», Telethon in `~/.venvs/gate`; `make -C sdk o72telega` (`O72_ONLY=win`: the window alone, ~15 s), no network and no account.
  `test_gate.py` beside it (run by `o37burrow` too). Its address goes to `System/Settings/burrow.cfg`: `gateway http://<PC>:8059`.
- `tests/run_f1.sh` — Ф1 checks, ~0.3 s: divtest, iotest, one-frame latency, frames by hash (`--update` after a look check).

## Memory

The Claude Code memory of this repo is shared with all karabas-go repos: `~/.claude/projects/<this project>/memory`
is a symlink to `../karabas-go-notes` (private repo `andykarpov/karabas-go-notes`). Its `MEMORY.md` is split by
repo; this repo's area index is `idx-soc.md` (read it first), the project's own note `malvina-core.md`; the bench rules
are `hw-queue.md` and `hw-test-automation.md` (frames from `/dev/video10`). Commit and push the notes after every memory change.
