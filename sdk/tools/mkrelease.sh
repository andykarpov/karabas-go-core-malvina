#!/bin/bash
# A Malvina build for the testers: build/release/malvina-<build>.zip with
#   malvina.kg          the core (src/malvina.kg, as built and checked on the board)
#   malvina/disk.img    the OS, 64 MB: the board's demo image (tests/o6demo/mk_o6_img.sh), the UI in English by default
#                       (no locale.cfg: the built-in language; the ru catalogs stay, Settings switch to Russian)
#                       + the game Malvina's Workshop, a repository of its own (submodule sdk/ext/malvina-workshop), here
#                       only, not in the demo image: the tests' reference frames stay; so are «Норка» (Burrow, О37)
#                       and «Плазма», «Видеотекс» (Plasma, Videotex, О46), «BBS» (О49), and the packages "outside": Malvina DAW, ZX Valley, «Тесей», «Кис-кис концерт», «Инопланетяне и земляне»
#   malvina-en.pdf      the book in English (sdk/tools/mkbook.sh: the user guide, scripts, the machine, the OS, the API,
#                       the SDK, the build)
#   README.txt          how to put it on the SD card
#   mkrelease.sh <build, e.g. 26121601>
set -e
BUILD=${1:?the build: YYMMDDNN}
SDK=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$SDK/.." && pwd)
OUT=$ROOT/build/release
D=$OUT/malvina-$BUILD
GAME=$SDK/ext/malvina-workshop
export MTOOLS_SKIP_CHECK=1
[ -f "$GAME/Makefile" ] || { echo "mkrelease: no $GAME: git submodule update --init sdk/ext/malvina-workshop"; exit 1; }
[ -f "$SDK/apps/catalog/key.h" ] || { echo "mkrelease: no sdk/apps/catalog/key.h (the catalogue's public key: tools/mkcatalog.py --pub)"; exit 1; }   # else the tests' key
mkdir -p "$ROOT/build"                 # a fresh clone has neither the build directory nor the emulator
make -s -C "$ROOT/src/emu" >/dev/null
"$SDK/tests/o6demo/mk_o6_img.sh" >/dev/null
make -s -C "$GAME" SDK="$SDK" build/Workshop.mvx
IMG=$ROOT/build/o6board/malvina_o6demo.img
[ -d "$OUT" ] && [ -d "$D" ] && rm -r -- "${D:?}"
mkdir -p "$D/malvina"
cp "$ROOT/src/malvina.kg" "$D/malvina.kg"
# the user, 2026-12-23: 32 MB, 2026-12-27: 64 (the demo image and the tests' stay 16: their frames show the disk's size); its tree moved into an empty one
TREE=$(mktemp -d)
trap 'rm -r -- "${TREE:?}"' EXIT
mcopy -s -m -n -i "$IMG" "::*" "$TREE/"
mkfs.fat -C -F 16 -s 4 -n MALVINA "$D/malvina/disk.img" 65536 >/dev/null
mcopy -s -m -i "$D/malvina/disk.img" "$TREE"/* ::
[ "$(mdir -/ -b -i "$IMG" :: | sort)" = "$(mdir -/ -b -i "$D/malvina/disk.img" :: | sort)" ] || { echo "mkrelease: the 64 MB image has not the files of $IMG"; exit 1; }
"$SDK/tools/mkbook.sh" >/dev/null
cp "$ROOT/build/book/malvina-en.pdf" "$D/malvina-en.pdf"
mdel -i "$D/malvina/disk.img" ::System/Settings/locale.cfg 2>/dev/null || true   # English: the built-in language
"$SDK/tools/imgstart.sh" "$D/malvina/disk.img" "$BUILD"   # О15.6, О31: the build into the kernel, the starter before it
mcopy -o -i "$D/malvina/disk.img" "$SDK/llm/code.mvl" ::System/Bin/code.mvl   # О19: Malvina Code's own model
# the demos (О57.10; the user, 2026-12-25: in Programs/Demos, so in the menu): programs for the bare machine in System/Games, their starters in Programs/Demos
make -s -C "$ROOT/demo" >/dev/null
make -s -C "$ROOT/megademo" >/dev/null
make -s -C "$ROOT/lora" >/dev/null
make -s -C "$SDK" "$ROOT/build/sdk/o4/demo_shick.mvx" "$ROOT/build/sdk/o4/demo_lora.mvx" "$ROOT/build/sdk/o4/demo_tech.mvx"
mmd -i "$D/malvina/disk.img" ::Programs/Demos
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/demo_tech.mvx" ::Programs/Demos/TechDemo.mvx
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/demo_shick.mvx" ::Programs/Demos/Shick.mvx
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/demo_lora.mvx" ::Programs/Demos/Lora.mvx
mcopy -o -i "$D/malvina/disk.img" "$ROOT/demo/build/malvdemo.mvx" ::System/Games/malvdemo.mvx
mcopy -o -i "$D/malvina/disk.img" "$ROOT/megademo/build/megademo.mvx" ::System/Games/shick.mvx
mcopy -o -i "$D/malvina/disk.img" "$ROOT/megademo/build/shick.dat" ::System/Games/shick.dat
mcopy -o -i "$D/malvina/disk.img" "$ROOT/lora/build/lora.mvx" ::System/Games/lora.mvx
mcopy -o -i "$D/malvina/disk.img" "$ROOT/lora/build/lora.dat" ::System/Games/lora.dat
for l in ru uk ol zm; do mcopy -o -i "$D/malvina/disk.img" "$SDK/apps/demos/$l.cat" "::System/Locale/$l/demos.cat"; mcopy -o -i "$D/malvina/disk.img" "$SDK/apps/demos/$l.cat" "::System/Locale/$l/techdemo.cat"; mcopy -o -i "$D/malvina/disk.img" "$SDK/apps/demos/loracat/$l.cat" "::System/Locale/$l/lora.cat"; done   # the second: the tech demo's, it comes with the system update
mcopy -o -i "$D/malvina/disk.img" "$GAME/build/Workshop.mvx" ::Programs/Games/Workshop.mvx
mcopy -o -i "$D/malvina/disk.img" "$GAME/build/Workshop.dat" ::System/Games/Workshop.dat       # its pictures and sounds, of the same build
mcopy -o -i "$D/malvina/disk.img" "$GAME/ru.cat" ::System/Locale/ru/workshop.cat               # its Russian name in the menus
make -s -C "$SDK" "$ROOT/build/sdk/o4/burrow.mvx"
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/burrow.mvx" ::Programs/Burrow.mvx         # О37 «Норка»: here only (the tests' menus stay)
make -s -C "$SDK" "$ROOT/build/sdk/o4/plasma.mvx"
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/plasma.mvx" ::Programs/Plasma.mvx         # О46 «Плазма»: the same
make -s -C "$SDK" "$ROOT/build/sdk/o4/videotex.mvx"
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/videotex.mvx" ::Programs/Videotex.mvx     # О46 «Видеотекс»: the same
make -s -C "$SDK" "$ROOT/build/sdk/o4/bbs.mvx"
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/bbs.mvx" ::Programs/BBS.mvx               # О49 «BBS»: the same
make -s -C "$SDK" "$ROOT/build/sdk/o4/news.mvx"
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/news.mvx" ::Programs/News.mvx             # О65 «Новости»: the same
make -s -C "$SDK" "$ROOT/build/sdk/o4/mesh.mvx"
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/mesh.mvx" ::Programs/Mesh.mvx             # О64 «Меш-чат»: the same
make -s -C "$SDK" "$ROOT/build/sdk/o4/telega.mvx"
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/telega.mvx" ::Programs/Telega.mvx         # О72 «Телега»: the same
make -s -C "$SDK" "$ROOT/build/sdk/o4/tnfs.mvx"
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/tnfs.mvx" ::Programs/TNFS.mvx             # О67 «TNFS»: the same
make -s -C "$SDK" "$ROOT/build/sdk/o4/share.mvx"
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/share.mvx" ::Programs/Share.mvx           # О70 «Общий доступ»: the same
make -s -C "$SDK" "$ROOT/build/sdk/o4/mail.mvx"
mcopy -o -i "$D/malvina/disk.img" "$ROOT/build/sdk/o4/mail.mvx" ::Programs/Mail.mvx             # О68 «Почта»: the same
# the packages of other repositories ("outside": Malvina DAW, ZX Valley, Theseus, Kis-Kis Concert, Aliens vs Humans; the user, 2026-12-23): their files as published
for p in "$SDK"/packages/*/package.txt; do
	grep -qx outside "$p" || continue
	id=$(basename "$(dirname "$p")")
	while read -r _ src place; do
		[ -f "$ROOT/$src" ] || { echo "mkrelease: $id: no $src (built in its own repository)"; exit 1; }
		sum=$(sha256sum "$ROOT/$src" | cut -d' ' -f1)
		[ ! -f "$ROOT/build/store/catalog.txt" ] || grep -q "^file $sum [0-9]* $place$" "$ROOT/build/store/catalog.txt" \
			|| { echo "mkrelease: $id: $src is not the one in the catalogue"; exit 1; }
		mcopy -o -i "$D/malvina/disk.img" "$ROOT/$src" "::$place" < /dev/null
	done < <(grep '^file ' "$p")
done
python3 "$SDK/tools/mkcatalog.py" "$SDK/packages" --image --outside > "$D/packages.txt"      # a file, not a pipe: its error stops here
mcopy -o -i "$D/malvina/disk.img" "$D/packages.txt" ::System/packages.txt   # О24: with the game
rm -- "$D/packages.txt"
if mdir -i "$D/malvina/disk.img" ::System/esp32.net >/dev/null 2>&1; then echo "mkrelease: Wi-Fi settings in the image"; exit 1; fi
fsck.fat -n "$D/malvina/disk.img" >/dev/null
cat > "$D/README.txt" <<EOF
Malvina $BUILD - a test build for the Karabas Mini G, Mini and Go
(checked on the board on the Mini G only so far; the Go shows the picture on VGA)

Malvina is an own machine (a 68000 CPU, a window compositor and a blitter in the FPGA)
with its own new OS. Early work: please report what breaks, with a photo or a capture
of the screen and the steps that led to it.

Install (SD card 1 of the board):
  1. Copy malvina.kg to the card, where the other cores are.
  2. Copy the folder malvina (with disk.img) to the root of the card: /malvina/disk.img.
  3. Pick Malvina in the boot menu. The OS starts from /malvina/disk.img
     (another image: the core's OSD menu, Disk).

SD card 2 (FAT16 or FAT32; recommended): the settings, the Documents and the programs you install live on it, in /malvina,
and a new disk.img does not touch them. Coming from 0.6.1 or older, the settings kept inside the old disk.img are lost
this one last time. The Wi-Fi password is on the card as plain text.
New programs and updates, of the system too: Programs, Catalogue of programs (needs the network and SD card 2).

The system starts with an empty desktop: Settings, "Startup" has the programs to open with it.
Switch off: the sign's menu, "Switch off...". F8 on the start screen: safe mode (repairs the settings, the programs).
The UI is in English. Russian: Settings, "Language & keyboard".
Keys: F12 resets the machine; the mouse and the keyboard of the board.

The book malvina-en.pdf: how to use the system, BASIC and Lua, the machine, the OS,
the API reference and how to write programs.

Try: Files, Terminal (sh, lua, basic), Notepad, Paint, the games, Documents/Lua and
Documents/BASIC (programs with windows, opened from Files), the player (your music on SD card 2).
Malvina DAW (Programs, Multimedia) is a MIDI sequencer (MIT licence). ZX Valley (Programs, Games) is arcade volleyball, against
the computer or for two (MIT licence; music by Shiru, CC BY 3.0). Theseus (Programs, Games): a mouse learns a maze by relays, after Claude Shannon's machine
of 1950; its sources: https://github.com/andykarpov/malvina-theseus (GPL 3.0). Kis-Kis Concert (Programs, Games): a children's game about
cats from a child's drawings; its words are in Russian. Aliens vs Humans (Programs, Games): a space shooter with ten levels
(CC BY-NC-ND 4.0: share it unchanged, with the authors named, not for money).
Malvina's Workshop (Programs, Games) is a puzzle game about chain reactions with a level designer;
its sources: https://github.com/andykarpov/malvina-workshop (GPL 3.0).
The demos (Programs, Demos), with music on the board's MIDI synthesizer: Malvina Tech Demo, about 4 minutes, and Shick Megademo, a remake
of Shock Megademo for the ZX Spectrum (E.S.I., 1992; the pictures and the music follow the authors'), eight parts. A demo takes the whole
machine: save your work first; Space goes to the next part, Esc or F12 brings Malvina back.
Gamepads, a USB MIDI keyboard (it plays at once: Settings, Sound), the LED matrix: Programs, "Device check".
Network (Wi-Fi of the ESP32 / ZiFi32): Settings, Network. Programs, Internet: Burrow (Gopher and Gemini), IRC chat, Plasma (a
terminal of PLATO, the learning network of the 1970s: choose IRATA.ONLINE; its line in the list has the guest's name), Videotex (viewdata pages of the 1980s: NXtel, Telstar, TeeFax),
BBS (a telnet terminal for bulletin boards with ANSI pictures, RIPscrip and NAPLPS graphics, files by ZMODEM),
News (world news in nine topics from the FujiNews server of the FujiNet project, in English),
File Sharing (SD card 2 as a folder of your home network, by the ZiFi32 only; no password: while it is on, the whole card is
open to everybody in that network, the settings too),
Telega (an unofficial client of Telegram; needs the Malvina gateway 1.1 on a computer of your home network: tools/gate in the sources),
Mesh Chat (messages by radio through a Meshtastic node, LoRa, plugged into the USB).
The games with an opponent (Chess, Checkers, Corners, Gomoku, Battleship, Durak, Nardy, Noughts and crosses): against
the computer, two players at one machine, or over the network by an invitation code. A network game goes through
karabas.uk over plain HTTP: the server keeps the name you type there and the moves, for days.

Sources: https://github.com/andykarpov/karabas-go-core-malvina (GPL 3.0; third-party code under its own
licences: the book's appendix, sdk/THIRD_PARTY.md).
Your own programs and games for Malvina may have any licence, open or closed: sdk/LICENSE-EXCEPTION.txt there.
EOF
(cd "$OUT" && rm -f "malvina-$BUILD.zip" && zip -qr "malvina-$BUILD.zip" "malvina-$BUILD")
ls -la "$OUT/malvina-$BUILD.zip"
