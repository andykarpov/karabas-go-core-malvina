#!/bin/bash
# О6.1: the board's SD image /malvina_o6demo.img (FAT16 16 MB, AUTORUN.MVX = o6demo): o5term's disk (the fonts,
# /System/Bin: sh, the commands, lua) + /Programs (Terminal, Рисовалка, Часы) + /System/Settings/dock.cfg (Terminal
# and Рисовалка pinned; Часы not, to pin by the menu). Checked once on the emulator (boots, the terminal opens).
# О6.2: + /Programs/Files.mvx (pinned first) and files to try it on (Documents: a text, a Lua and a sh script; О17: the
# folder with a folder and the 1 MB file for «Копирование» gone, the user: not needed).
# О7.3: + /Programs/View.mvx («Просмотр», Files opens pictures with it) and Documents/Pictures (a screen 1024 x 640 as
# PNG, JPEG and BMP).
# О7.4: + /Programs/Play.mvx («Проигрыватель», Files opens WAV / MOD / MIDI with it) and Documents/Sounds
# (tests/o6demo/mkdemosnd.py: WAVs, a MIDI waltz; О15.9: + tests/o6demo/media: two MODs, an MP3, radio.m3u).
# 2026-12-21 (user): Documents/Pictures and Documents/Sounds taken out again (2.2 MB of the image).
# О15.5: the content (names, texts) in English in any locale.
# О8: + /System/Boot.mvp (the boot screen) and /System/Wallpaper.mvp.
# О9.7: + /System/Bin/mc.mvx and edit.mvx (Malvina Commander from the shell, its F4 editor) and /Programs/Commander.mvx
# (the terminal running mc, icon o97-commander.png A; pinned after Terminal).
# Б1.1: + /Programs/Calculator.mvx («Калькулятор»; in the sign's menu, not pinned).
# Б1.3: /Programs/Clock.mvx the real «Часы», /System/Sounds/timer-*.wav.
# Б1.2: + /Programs/Notepad.mvx («Блокнот»: .txt .md .log .cfg .ini from Files), /Documents/заметки.txt.
# Б1.4: /Programs/Paint.mvx the real «Рисовалка» (png bmp jpg jpeg from Files: «Открыть в…»).
# Б1.5: /Programs/Monitor.mvx «Системный монитор».
# Б1.6: /Programs/CharMap.mvx «Таблица символов».
# О25.4: /Programs/Devices.mvx «Проверка устройств».
# Б1.7: /Programs/Screenshot.mvx «Снимок экрана» (PrtSc / Alt+PrtSc / Shift+PrtSc start it).
# Б1.8: /Programs/Mines.mvx «Сапёр», /Programs/Solitaire.mvx «Косынка» + /System/Games/cards.pak, /Programs/Fifteen.mvx «Пятнашки».
# Б1.9: the games in /Programs/Games (the sign's submenu «Игры»); the Dock + Блокнот, Монитор.
# О21.2: + /Programs/Games/Ships.mvx «Морской бой» (with the computer, here, over the net through karabas.uk).
# О21.3: + /Programs/Games/Durak.mvx «Дурак» (with the computer, over the net; the cards of Косынка's cards.pak).
# О21.4: + /Programs/Games/Chess.mvx «Шахматы» (with the computer, here, over the net) + /System/Games/chess.pak.
# О21.5: + /Programs/Games/Checkers.mvx «Шашки» + /System/Games/checkers.pak.
# О21.6: + /Programs/Games/Corners.mvx «Уголки» (the pieces: checkers.pak).
# О21.7: + /Programs/Games/Gomoku.mvx «Гомоку» + /System/Games/gomoku.pak.
# О21.8: + /Programs/Games/Nardy.mvx «Длинные нарды» + /System/Games/nardy.pak.
# О21.9: + /Programs/Games/TicTac.mvx «Крестики-нолики» + /System/Games/tictac.pak.
# Н1.3: /System/Certs/roots.ta (the roots of lib tls; tls.lib is in o6demo's pack).
# Н1.6: /Programs/IRC.mvx «Чат IRC».
# Н3.4: /Programs/Audius.mvx «Audius» (music by ZiFi32; not pinned).
# О10.5: /System/Bin/basic.mvx (Files, mc, the Terminal run .bas with it) and /Documents/BASIC: the approved sketches
# (docs/sketches/o10-basic: guess, words, counter, spiral, money + expenses.csv, draw) - not /Programs/BASIC: a
# directory there is a submenu of the sign's «Программы», of .mvx only.
# О11.5: /Documents/Lua: the sketches docs/sketches/o11-lua (counter, snake); the library script is in the kernel's pack.
# -> build/o6board/
set -e
SDK=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$SDK/../build" && pwd)
OUT=$B/o6board
EMU=$SDK/../src/emu/build/malvina-emu
make -s -C "$SDK" o6img-parts >/dev/null   # the list: O6IMG_PARTS of sdk/Makefile (apptemplatetest needs it too)
export MTOOLS_SKIP_CHECK=1
img=$OUT/malvina_o6demo.img
rm -f -- "$img"
cp "$B/o5term/disk.img" "$img"
mmd -i "$img" ::Programs
mmd -i "$img" ::System/Settings 2>/dev/null || true   # О6.3: tests/l10n/add_ru.sh made it (locale.cfg lang = ru)
mcopy -i "$img" "$B/o5term/term.mvx" ::Programs/Terminal.mvx
mcopy -i "$img" "$B/sdk/o4/paint.mvx" ::Programs/Paint.mvx           # Б1.4 «Рисовалка» (the О4 stub icon_paint.mvx: the tests only)
mcopy -i "$img" "$B/sdk/o4/clock.mvx" ::Programs/Clock.mvx           # Б1.3 «Часы» (the О4 stub icon_clock.mvx: the tests only)
mcopy -i "$img" "$B/sdk/o4/power.mvx" ::System/Power.mvx          # О28: switching off, the safe mode
mcopy -i "$img" "$B/sdk/o4/files.mvx" ::Programs/Files.mvx
mcopy -i "$img" "$B/sdk/o4/settings.mvx" ::Programs/Settings.mvx   # О6.3 «Настройки» (pinned after Paint)
mcopy -i "$img" "$B/sdk/o4/view.mvx" ::Programs/View.mvx           # О7.3 «Просмотр»
mcopy -i "$img" "$B/sdk/o4/play.mvx" ::Programs/Play.mvx           # О7.4 «Проигрыватель»
mcopy -i "$img" "$B/o5term/commander.mvx" ::Programs/Commander.mvx # О9.7 «Commander» (the terminal with mc)
mcopy -i "$img" "$B/sdk/o4/calc.mvx" ::Programs/Calculator.mvx     # Б1.1 «Калькулятор»
mcopy -i "$img" "$B/sdk/o4/monitor.mvx" ::Programs/Monitor.mvx     # Б1.5 «Системный монитор»
mcopy -i "$img" "$B/sdk/o4/irc.mvx" ::Programs/IRC.mvx             # Н1.6 «Чат IRC»
mcopy -i "$img" "$B/sdk/o4/audius.mvx" ::Programs/Audius.mvx       # Н3.4 «Audius»
mcopy -i "$img" "$B/sdk/o4/catalog.mvx" ::Programs/Catalog.mvx     # О24 «Каталог программ»
python3 "$SDK/tools/mkcatalog.py" "$SDK/packages" --image --without workshop --without burrow --without plasma --without videotex --without bbs --without news --without mesh --without telega --without tnfs --without mail --without shick --without lora | mcopy -i "$img" - ::System/packages.txt   # the image's versions (os/dos/pkg.h)
mcopy -i "$img" "$B/sdk/o4/charmap.mvx" ::Programs/CharMap.mvx     # Б1.6 «Таблица символов»
mcopy -i "$img" "$B/sdk/o4/devices.mvx" ::Programs/Devices.mvx     # О25.4 «Проверка устройств»
mcopy -i "$img" "$B/sdk/o4/screenshot.mvx" ::Programs/Screenshot.mvx   # Б1.7 «Снимок экрана» (wm's PrtSc keys start it)
mmd -i "$img" ::Programs/Games
mcopy -i "$img" "$B/sdk/o4/mines.mvx" ::Programs/Games/Mines.mvx             # Б1.8 «Сапёр»
mcopy -i "$img" "$B/sdk/o4/ships.mvx" ::Programs/Games/Ships.mvx             # О21.2 «Морской бой»
mcopy -i "$img" "$B/sdk/o4/durak.mvx" ::Programs/Games/Durak.mvx             # О21.3 «Дурак»
mcopy -i "$img" "$B/sdk/o4/cards.mvx" ::Programs/Games/Solitaire.mvx         # Б1.8 «Косынка»
mmd -i "$img" ::System/Games 2>/dev/null || true
mcopy -i "$img" "$B/sdk/o4/cards.pak" ::System/Games/cards.pak
mcopy -i "$img" "$B/sdk/o4/chess.mvx" ::Programs/Games/Chess.mvx             # О21.4 «Шахматы»
mcopy -i "$img" "$B/sdk/o4/chess.pak" ::System/Games/chess.pak
mcopy -i "$img" "$B/sdk/o4/checkers.mvx" ::Programs/Games/Checkers.mvx       # О21.5 «Шашки»
mcopy -i "$img" "$B/sdk/o4/checkers.pak" ::System/Games/checkers.pak
mcopy -i "$img" "$B/sdk/o4/corners.mvx" ::Programs/Games/Corners.mvx         # О21.6 «Уголки»
mcopy -i "$img" "$B/sdk/o4/gomoku.mvx" ::Programs/Games/Gomoku.mvx           # О21.7 «Гомоку»
mcopy -i "$img" "$B/sdk/o4/gomoku.pak" ::System/Games/gomoku.pak
mcopy -i "$img" "$B/sdk/o4/nardy.mvx" ::Programs/Games/Nardy.mvx             # О21.8 «Длинные нарды»
mcopy -i "$img" "$B/sdk/o4/nardy.pak" ::System/Games/nardy.pak
mcopy -i "$img" "$B/sdk/o4/tictac.mvx" ::Programs/Games/TicTac.mvx           # О21.9 «Крестики-нолики»
mcopy -i "$img" "$B/sdk/o4/tictac.pak" ::System/Games/tictac.pak
mcopy -i "$img" "$B/sdk/o4/fifteen.mvx" ::Programs/Games/Fifteen.mvx           # Б1.8 «Пятнашки»
mcopy -i "$img" "$B/sdk/o4/notepad.mvx" ::Programs/Notepad.mvx     # Б1.2 «Блокнот»
mmd -i "$img" ::Documents 2>/dev/null || true
printf 'Malvina Notepad.\nWord wrap, find and replace (Ctrl+H), undo (Ctrl+Z).\n' > "$img.txt"   # О15.5: the content in English
mcopy -o -i "$img" "$img.txt" "::Documents/notes.txt"
rm -f -- "$img.txt"
mcopy -i "$img" "$B/o9mc/mc.mvx" "$B/o9mc/edit.mvx" ::System/Bin/  # О9.7 mc and its editor, for the shell too
mcopy -i "$img" "$SDK/os/locale/keymaps/UA.kmap" ::System/Keymaps/   # О6.3 (RU: in o5term's disk)
mcopy -i "$img" "$SDK/os/pics/Boot.mvp" ::System/Boot.mvp           # О8: the boot screen (the boot ROM, then wm)
mcopy -i "$img" "$SDK/os/pics/Wallpaper.mvp" ::System/Wallpaper.mvp # О8: the desktop's wallpaper
L10N_LANGS="uk ol zm" "$SDK/tests/l10n/add_ru.sh" "$img" --no-cfg      # О33 (ru: in o5term's disk)
mmd -i "$img" ::System/Certs
mcopy -i "$img" "$B/o6board/roots.ta" ::System/Certs/roots.ta   # Н1.3: the roots of lib tls
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir -p "$T/d/Documents"
printf 'This is a text file of Malvina OS.\nDouble-click it to open it in Notepad.\n' > "$T/d/Documents/readme.txt"
printf 'print("Hello from Lua!")\nfor i = 1, 3 do print(i) end\n' > "$T/d/Documents/hello.lua"
printf 'echo "Hello from sh"\nls\n' > "$T/d/Documents/demo.sh"
# 2026-12-21 (user): no Pictures / Sounds in the image (2.2 MB); the book's frames bring their own (tests/o13shots/run.sh)
mcopy -s -i "$img" "$T/d/Documents" ::
mtype -i "$img" ::lua.mvx > "$T/lua.mvx"                  # Files opens .lua with /disk/System/Bin/lua.mvx
mcopy -i "$img" "$T/lua.mvx" ::System/Bin/lua.mvx
mdel -i "$img" ::term.mvx ::sessprog.mvx ::lua.mvx   # О17: o5term's test files (Terminal.mvx, System/Bin/lua.mvx are the real ones)
mcopy -i "$img" "$B/o10basic/basic.mvx" ::System/Bin/basic.mvx   # О10.5
mcopy -i "$img" "$B/o18mcode/code.mvx" ::System/Bin/code.mvx      # О18 Malvina Code: code
mcopy -i "$img" "$B/o18mcode/code.mvx" ::System/Bin/mcode.mvx     # ... and mcode
mcopy -i "$img" "$B/o41weather/weather.mvx" ::System/Bin/weather.mvx   # О41: the top bar's weather (wm starts weather -check)
mmd -i "$img" ::System/Weather
python3 "$SDK/tools/mkicons.py" "$SDK/os/wm/wxicons.png" --raw "$img.wxi"
mcopy -i "$img" "$img.wxi" ::System/Weather/icons.wxi   # ... its pictures (wm reads them without decoding)
rm -f -- "$img.wxi"
mmd -i "$img" ::Documents/BASIC
for p in guess words counter spiral money draw; do mcopy -i "$img" "$SDK/../docs/sketches/o10-basic/$p.bas" ::Documents/BASIC/; done
mcopy -i "$img" "$SDK/tests/o10ui/expenses.csv" ::Documents/BASIC/
mmd -i "$img" ::Documents/Lua                               # О11.5: the approved sketches (windows from Lua)
for p in counter snake; do mcopy -i "$img" "$SDK/../docs/sketches/o11-lua/$p.lua" ::Documents/Lua/; done
printf '# the programs pinned in the Dock, in order (wm writes it)\npin = /disk/Programs/Files.mvx\npin = /disk/Programs/Terminal.mvx\npin = /disk/Programs/Commander.mvx\npin = /disk/Programs/Notepad.mvx\npin = /disk/Programs/Paint.mvx\npin = /disk/Programs/Monitor.mvx\npin = /disk/Programs/Settings.mvx\n' > "$T/dock.cfg"
mcopy -i "$img" "$T/dock.cfg" ::System/Settings/dock.cfg
python3 "$SDK/tools/mksounds.py" "$T/sounds"                 # О7.2: mv_beep's sounds (tools/mksounds.py)
mmd -i "$img" ::System/Sounds
mcopy -i "$img" "$T/sounds/info.wav" "$T/sounds/warning.wav" "$T/sounds/error.wav" ::System/Sounds/
mcopy -i "$img" "$T/sounds/timer-bell.wav" "$T/sounds/timer-chime.wav" "$T/sounds/timer-gong.wav" ::System/Sounds/   # Б1.3 the Clock's timer
mcopy -i "$img" "$B/o6board/o6demo.mvx" ::AUTORUN.MVX
fsck.fat -n "$img" >/dev/null
cp "$img" "$T/run.img"
(cd "$T" && timeout 300 "$EMU" --load "$B/o6board/o6demo.mvx" --disk "$T/run.img" --frames 1500 --quiet --debug-fifo 8 > "$OUT/o6demo_emu.txt" 2>&1 && true) || true
grep -q '^o6demo: started at the start: 0$' "$OUT/o6demo_emu.txt" || { echo "mk_o6_img: o6demo does not come to its end on the emulator (О26: nothing in autostart.cfg)"; cat "$OUT/o6demo_emu.txt"; exit 1; }
echo "mk_o6_img: $img"
