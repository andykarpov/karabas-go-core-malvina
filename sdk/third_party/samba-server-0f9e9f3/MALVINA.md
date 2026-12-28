# SAMBA-Server 0f9e9f3 in Malvina

The SMB 3 server that runs in the ESP32-S3 of the ZiFi32 (О70, «Общий доступ» / File Sharing). By Alex Korochinskiy, MIT (`LICENSE`);
it contains libsmb2, LGPL-2.1 (`licenses/`, `elf/third_party/libsmb2/COPYING`).

- `SMB.ELF` — the module as its author published it: taken out of `dist/SMBVFS.WMF` of the same commit, not rebuilt; its SHA-256 is the one of the
  author's `dist/manifest.json`: 4ee63d69afd10617af63023cafde06deab8310a20200903135b04f93aef123ca. It is inside `Share.mvx` whole (`sdk/apps/share/smbelf.S`).
- `elf/`, `tools/`, `abi/` — its source, unchanged (of libsmb2: `lib`, `libdcerpc`, `include` and the licences). To build a module with a changed libsmb2:
  `tools/build-elf.py` with ESP-IDF 6.1 (the author's repository has the documentation).
- `sdk/tests/o70share/host.cpp` builds the same source for the PC: the server of the test.
