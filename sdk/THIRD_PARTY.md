# Third-party code in the SDK

| Directory | What | Source, version | Licence |
|---|---|---|---|
| `third_party/gcc-13.3.0/` | `lb1sf68.S` (only the 32-bit `__mulsi3` / `__divsi3` / `__udivsi3` / `__modsi3` / `__umodsi3` are built), `fpgnulib.c` (built with `EXTFLOAT`: 96-bit `long double` through `double`) | GCC, tag `releases/gcc-13.3.0`, `libgcc/config/m68k/` (github.com/gcc-mirror/gcc) | GPL 3 with the GCC Runtime Library Exception (`COPYING.RUNTIME`): programs linked with it may use any licence |
| `third_party/compiler-rt-18.1.8/` | 64-bit integer helpers, soft float (`float` / `double`: add, sub, mul, compare, conversions) | LLVM, tag `llvmorg-18.1.8`, `compiler-rt/lib/builtins/` | Apache 2.0 with LLVM exception (`LICENSE.TXT`) |

Files are unchanged copies. Our own runtime code: `rt/divdf3.c`, `rt/divsf3.c` (division, bit by bit, faster on the
68000 than compiler-rt's).

Why not all of `lb1sf68.S`: its soft float is not exact at the edges (sign of zero after an underflow, `-inf / 1 =
+inf`, `inf / x = NaN`, float overflow = NaN), and `fpgnulib.c` converts inf / NaN between float and double into
finite numbers. `tests/rttest` (host vs Malvina, bit for bit) shows it; qemu `-cpu m68000` gives the same results as
the emulator, so it is the library, not the emulator.
