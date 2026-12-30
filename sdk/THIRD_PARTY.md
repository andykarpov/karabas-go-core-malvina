# Third-party code in the SDK

| Directory | What | Source, version | Licence |
|---|---|---|---|
| `third_party/gcc-13.3.0/` | `lb1sf68.S` (only the 32-bit `__mulsi3` / `__divsi3` / `__udivsi3` / `__modsi3` / `__umodsi3` are built), `fpgnulib.c` (built with `EXTFLOAT`: 96-bit `long double` through `double`) | GCC, tag `releases/gcc-13.3.0`, `libgcc/config/m68k/` (github.com/gcc-mirror/gcc) | GPL 3 with the GCC Runtime Library Exception (`COPYING.RUNTIME`): programs linked with it may use any licence |
| picolibc (fetched by `picolibc/build.sh` into `build/sdk/picolibc-src`, not kept in the repo) | C library: stdio, strings, malloc, math, setjmp | github.com/picolibc/picolibc, tag `1.8.12` (commit `2ae376c`, checked by the script) | BSD-style licences (`COPYING.picolibc` of the release) |
| `third_party/fatfs-R0.16/` | FAT file system (`ff.c`, `ff.h`, `ffunicode.c`, `diskio.h`); our configuration is `fs/ffconf.h` (the original `ffconf.h` is not kept: `ff.h` would pick it from its own directory) | elm-chan.org/fsw/ff, `ff16.zip`, sha256 `99f7dc1f7e095356e4a9e3dbe29959090d8b948afe2bbc5441e52fdf4b85449e` | FatFs licence (1-clause BSD style, `LICENSE.txt`) |
| `third_party/bearssl-7bea48e/` | TLS 1.2 client of the library `tls` (Н1.3): `src/`, `inc/` unchanged; MUL15 = `mulu.w` in a build copy of `inner.h` (`README.karabas`) | www.bearssl.org/git/BearSSL, master at `7bea48e` (after 0.6), cloned 2026-12-12 | MIT (`LICENSE.txt`) |
| `third_party/compiler-rt-18.1.8/` | 64-bit integer helpers, soft float (`float` / `double`: add, sub, mul, compare, conversions) | LLVM, tag `llvmorg-18.1.8`, `compiler-rt/lib/builtins/` | Apache 2.0 with LLVM exception (`LICENSE.TXT`) |
| `third_party/samba-server-0f9e9f3/` | The SMB server for the ZiFi32 (`SMB.ELF`, as published, inside `Share.mvx`: `apps/share/smbelf.S`) and its source (`elf/`, `tools/`, `abi/`), unchanged; `MALVINA.md` there: how to put another libsmb2 in | git.alexkorochinskiy.ru/alex/SAMBA-Server, `0f9e9f3`, taken 2026-12-28; in it libsmb2 by Ronnie Sahlberg | MIT (`LICENSE`), LGPL 2.1 (libsmb2: `licenses/`, `elf/third_party/libsmb2`) |
| `apps/chess/pieces/` | The chess pieces (three sets, SVG unchanged; the program has them scaled) and the knight of its icon (`README.md` there) | lichess (github.com/lichess-org/lila, `public/piece`, taken 2026-12-18): merida by Armando Hernandez Marroquin, mpchess by Maxime Chupin, papercut by Nikolay Anzarov | GPL 2+ (merida), GPL 3+ (mpchess), CC BY 4.0 (papercut) |
| `apps/checkers/pieces/` | The pieces of Checkers (three sets, unchanged; `README.md` there) | lidraughts (github.com/RoepStoep/lidraughts, `public/piece`, taken 2026-12-18); no separate author named there | AGPL 3.0 (the repository's) |
| `apps/gomoku/pieces/` | The stones of Gomoku and, of its Bovo set, the marks of `apps/tictac/marks.png` (three sets, SVG unchanged; the program has them scaled) and its icon (`README.md` there) | KDE Kigo (github.com/KDE/kigo, `data/themes/kigo_plain.svg`: Frederik Gladhorn after Arturo Silva), Shudan (github.com/SabakiHQ/Shudan, `css/`: Yichuan Shen), KDE Bovo (github.com/KDE/bovo, `themes/scribble`); taken 2026-12-18 | GPL 2 or 3 (Kigo's; none named for the theme), MIT (Shudan), GPL (Bovo's; none named for the theme) |
| `apps/nardy/pieces/` | The boards, pieces and dice of Nardy (three sets, SVG unchanged; the program has them scaled) and its icon (`README.md` there) | PlayStrategy (github.com/Mind-Sports-Games/lila, `public/piece/backgammon`, `public/images/board/backgammon/svg`), taken 2026-12-18 | AGPL 3 or later (the repository's; none named for the files) |
| `apps/plasma/platofont.h` | The characters of a PLATO terminal, 8 x 16 (`font.h`, the same bytes in our table) | PLATOTerm for the X68000 (github.com/tschak909/platotermx68000, Thomas Cherryhomes), taken 2026-12-23 | GPL 3 |
| `apps/videotex/vdfont.h` | The characters of the SAA5050 (`apps/videotex/mkvdfont.py` from `bedstead.c`) | Bedstead (bjh21.me.uk/bedstead, Ben Harris, Simon Tatham and others), taken 2026-12-23 | CC0 |
| `apps/bbs/bbfont.h` | The characters of a PC, 8 x 16 (`apps/bbs/mkbbfont.py` from `u_vga16.bdf`; the licence is in the file) | The Unicode VGA font by Dmitry Bolkhovityanov, from the Debian package console-setup, taken 2026-12-23 | MIT |
| `apps/bbs/napfont.h` | The letters of NAPLPS, 8 x 16 to 16 x 32 (`apps/bbs/mknapfont.py`) | Terminus Font Bold by Dimitar Zhekov, from the Debian package console-setup, taken 2026-12-24 | SIL OFL 1.1, `apps/bbs/OFL-Terminus.txt` |
| `apps/telega/emoji.bin` | The emoji of Telega, 16 x 16 in 15 colours each (`apps/telega/mkemoji.py`) | Noto Color Emoji 2.047 (github.com/googlefonts/noto-emoji, Google), from the Debian package fonts-noto-color-emoji, taken 2026-12-30 | SIL OFL 1.1, `apps/telega/EMOJI-LICENSE.txt` |
| `apps/plasma/platocore.c` | The PLATO protocol, written again after PAD (`protocol.c`): the same behaviour, our code | PAD by Steve Peltz, 1990, in PLATOTermAmiga (github.com/tschak909/platotermamiga); its header: "can be considered public domain" | ours |
| `ext/fujinet/` | The network and application key calls of fujinet-lib on Malvina's own network: the names, the arguments and the numbers of its API, the code written anew | fujinet-lib (github.com/FujiNetWIFI/fujinet-lib, 044e705, looked at 2026-12-27), GPL 3 | ours |
| `tests/o6demo/media/` | The demo image's music: two MODs, one MP3, a radio playlist (`README.md` there: authors, sources) | OpenGameArt (Victor M. Leao, "Bitcrushing"), Wikimedia Commons (Musopen) | CC BY 4.0 (the MODs), CC0 (the MP3) |

The c library of Malvina OS (О2) is the same picolibc release, exported by `picolibc/build_os.sh` into
`build/sdk/picolibc-os-src` with `picolibc/patches/*.patch` applied and built with `__MALVINA_OS` (without it the
patches change nothing): `0001-malvina-os-stdio.patch` makes `stdin` / `stdout` / `stderr` the three FILEs of the
calling process (`__mv_stdio()`, `stdio.h`), the list of open FILEs per process (`__mv_file_list()`,
`local-stdio.h`), `fflush(NULL)` every FILE of the process without closing them (`__mv_flush_all()`), no exit
flush registered by picolibc (the OS's `exit` does it), no global streams in `libos/dummyhost`.; `0002-malvina-os-lock-fenv.patch`
makes picolibc's `__LIBC_LOCK` the OS's forbid (`sys/lock.h`: the time zone, a list of FILEs) and `_fe_dfl_env`
constant (`fenv.h`, `fe_dfl_env.c`: one copy for every process, so not writable).

Other files are unchanged copies. Our own runtime code (68000-specific, faster than compiler-rt's generic C):
`rt/divdf3.c`, `rt/divsf3.c` (float division bit by bit), `rt/divdi3.c` (64-bit division: divu.w for divisors
under 65536, `__clzsi2` by table), `rt/muldi3.c` (64-bit multiply from mulu.w).

picolibc prints floats with the shortest digits that read back exactly, then zeros (`%.17g` of 0.1 = `0.1`; glibc
prints the exact decimal `0.10000000000000001`).

Why not all of `lb1sf68.S`: its soft float is not exact at the edges (sign of zero after an underflow, `-inf / 1 =
+inf`, `inf / x = NaN`, float overflow = NaN), and `fpgnulib.c` converts inf / NaN between float and double into
finite numbers. `tests/rttest` (host vs Malvina, bit for bit) shows it; qemu `-cpu m68000` gives the same results as
the emulator, so it is the library, not the emulator.
