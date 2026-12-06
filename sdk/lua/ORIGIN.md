# Lua 5.4.9, imported unchanged

- `src/`, `README` — https://www.lua.org/ftp/lua-5.4.9.tar.gz, sha256 `2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6`
- `../tests/o5lua/lua-5.4.9-tests/` — https://www.lua.org/tests/lua-5.4.9-tests.tar.gz, sha256 `7d971845f545ffc09fbb3128a86b2c6524161c70d0fdf0154a16e8c00c343fca`
- Licence: MIT (the end of `src/lua.h`), Copyright (C) 1994-2025 Lua.org, PUC-Rio.
- Downloaded 2026-12-06 (spec correction 56). The files here are not edited: Malvina's part (the configuration,
  `os`, the library's table) lives in `sdk/os/lua/`; `make check` compares `src/` with the sums in `SHA256SUMS`.
