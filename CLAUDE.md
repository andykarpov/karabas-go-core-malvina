# CLAUDE.md

Malvina: an own machine for an own new OS on the Karabas Mini G (Xilinx Spartan-6 XC6SLX25, ISE 14.7, XST): TG68K (68k) CPU in the SRAM, video accelerator (window compositor + blitter) on the SDRAM. No compatibility with any existing machine. Plan and measurements, in Russian: `docs/PLAN.md`. Follow its phases; record a changed decision there.

**The repository is local only (user, 2026-12-03): no GitHub repo, no push, no publishing.**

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

## Memory

The Claude Code memory is shared with all karabas-go repos (symlink to `../karabas-go-notes`); commit and push the notes after every memory change.
