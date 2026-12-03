#!/usr/bin/env python3
"""Ф0: SDRAM bandwidth model of the Malvina video side.

One 16-bit SDRAM (AS4C16M16 class: 4 banks x 8192 rows x 512 columns = 1 KB per row)
holds every window buffer and the blitter data. Per video line the compositor reads only
the visible spans of the windows (top-down, covered pixels are never read); translucent
pixels (shadows, alpha windows) read the pixel below too. The rest of the line time is
left for the blitter and the CPU window.

Costs (SDRAM clocks): a span that opens a row = tRP + tRCD + CL, then one word per clock
while it stays in the row; crossing a row boundary costs the open again (bank interleave
would hide part of it: not counted = pessimistic). Refresh: 8192 rows / 64 ms.

Usage: ./sdram_bw.py            prints the table used in docs/PLAN.md
"""
import random

T_RP, T_RCD, CL = 2, 2, 2          # at 100 MHz, -6 / -7 parts
T_RFC = 7
ROW_WORDS = 512                    # 1 KB row of a x16 part
OPEN = T_RP + T_RCD + CL


def span_cost(addr_words, n):
    """Clocks to read n words starting at word address addr_words (one open per row touched)."""
    cost, a, left = 0, addr_words, n
    while left > 0:
        in_row = min(left, ROW_WORDS - a % ROW_WORDS)
        cost += OPEN + in_row
        a += in_row
        left -= in_row
    return cost


MODES = {
    # name: (h_active, v_active, h_total, pixel MHz)
    "640x480@60": (640, 480, 800, 25.175),
    "800x600@60": (800, 600, 1056, 40.0),
    "1024x768@60": (1024, 768, 1344, 65.0),
}


def line_budget(mode, f_mem):
    h, v, ht, fpix = MODES[mode]
    t_line = ht / fpix                    # us
    clocks = t_line * f_mem
    refresh = 8192 / 64000.0 * t_line * T_RFC   # refresh clocks per line
    return clocks - refresh, t_line


def scene(h, n_windows, rng, translucent_frac):
    """Random window stack crossing one line: returns spans (addr, n, extra_read) top-down."""
    wins = []
    for i in range(n_windows):
        w = rng.randint(h // 6, h // 2)
        x = rng.randint(0, h - w)
        base = rng.randint(0, 31 * 1024 * 1024 // 2)   # word address of this line in its buffer
        wins.append((x, w, base))
    covered = [False] * h
    spans = []
    for (x, w, base) in wins:                     # topmost first
        run = None
        for px in range(x, x + w + 1):
            vis = px < x + w and not covered[px]
            if vis:
                covered[px] = True
                if run is None:
                    run = px
            elif run is not None:
                spans.append((base + (run - x), px - run))
                run = None
    # desktop (wallpaper) fills the rest
    run = None
    for px in range(h + 1):
        vis = px < h and not covered[px]
        if vis and run is None:
            run = px
        elif not vis and run is not None:
            spans.append((rng.randint(0, 1 << 24) + run, px - run))
            run = None
    extra = int(h * translucent_frac)             # pixels read twice (shadow / alpha)
    return spans, extra


def scanout_cost(mode, bpp, n_windows, translucent_frac, seed=1, lines=200):
    h = MODES[mode][0]
    rng = random.Random(seed)
    worst = total = 0
    words_per_px = bpp / 16.0
    for _ in range(lines):
        spans, extra = scene(h, n_windows, rng, translucent_frac)
        c = 0
        for addr, n in spans:
            c += span_cost(int(addr * words_per_px), max(1, int(round(n * words_per_px))))
        # translucent: one more span per window edge region, read as 8 short spans
        if extra:
            c += 8 * OPEN + int(extra * words_per_px)
        worst = max(worst, c)
        total += c
    return worst, total / lines


def blit_rates(free_clocks_per_s):
    """Pixel rates (16 bpp) of the blitter in the free clocks: fill, copy, alpha blend."""
    burst = 64                                    # words per run in one row
    fill = burst / (OPEN + burst)                 # writes only
    copy = burst / (2 * (OPEN + burst) + 2)       # read run + write run + turnaround
    blend = burst / (3 * (OPEN + burst) + 4)      # src + dst read, dst write
    return {k: v * free_clocks_per_s / 1e6 for k, v in
            (("fill", fill), ("copy", copy), ("blend", blend))}


def main():
    print("Malvina Ф0 SDRAM model (x16, CL2, rows 1 KB, every span opens a row)\n")
    for f_mem in (100.0, 120.0):
        print(f"== SDRAM {f_mem:.0f} MHz")
        print(f"{'mode':12} {'bpp':>3} {'win':>3} {'alpha':>5} {'line clk':>8} "
              f"{'scan worst':>10} {'avg':>6} {'free %':>6} {'fill Mpx/s':>10} {'copy':>6} {'blend':>6}")
        for mode in MODES:
            budget, t_line = line_budget(mode, f_mem)
            for bpp in (8, 16):
                for n_win, alpha in ((0, 0.0), (8, 0.0), (16, 0.0), (16, 0.25)):
                    worst, avg = scanout_cost(mode, bpp, n_win, alpha)
                    free = budget - worst
                    v_act = MODES[mode][1]
                    # free clocks per second: lines in vblank are all free
                    v_tot = v_act * 1.04 + 25
                    lines_s = 1e6 / t_line
                    free_s = lines_s * (v_act / v_tot) * (budget - avg) + lines_s * (1 - v_act / v_tot) * budget
                    r = blit_rates(free_s)
                    flag = "" if free > 0 else "  OVER"
                    print(f"{mode:12} {bpp:>3} {n_win:>3} {alpha:>5.2f} {budget:>8.0f} {worst:>10} {avg:>6.0f} "
                          f"{100 * free / budget:>6.1f} {r['fill']:>10.1f} {r['copy']:>6.1f} {r['blend']:>6.1f}{flag}")
        print()
    print("Blitter rates are in 16 bpp pixels (8 bpp: x2). A full 800x600 frame = 0.48 Mpx.")


if __name__ == "__main__":
    main()
