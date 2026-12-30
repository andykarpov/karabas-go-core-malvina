# User guide

## Installing on the board

Malvina is built for the Karabas Mini G, Mini (before rev.G) and Go boards: one core file for all three, checked on
the board so far only on the Mini G. On the Go the picture goes to the VGA output, on the Mini G and Mini to HDMI; the
ESP32 shield (ZiFi32) is of the Mini G only, the network through the ESP8266 works on all three. A build is the archive `malvina-<build>.zip`; it holds:

| file | what it is |
|---|---|
| `malvina.kg` | the FPGA core: the machine itself |
| `malvina/disk.img` | the system disk image: Malvina OS, programs, examples |
| `README.txt` | a short note |

1. Copy `malvina.kg` to the SD1 card, where the other cores are.
2. Copy the whole `malvina` folder to the root of the card, so that it is `/malvina/disk.img`.
3. Pick Malvina in the board's boot menu.

The core itself attaches `/malvina/disk.img` as the system disk. Another image is chosen in the core's menu (OSD),
item **Disk**. The item **Reset** (and the **F12** key) restarts the machine.

The second card, SD2, is the volume `/sd2` in the system: a good place for your own files. The card must be
formatted FAT16 or FAT32.

## The first start

First the machine's boot ROM reads the system from the disk and shows the boot screen with a progress bar. Then
the desktop appears.

![The desktop](../img/en/desktop.png)

The interface language is English in the testers' build and Russian in the developers' image. Settings changes it
(the page "Language & keyboard"); the language applies to the programs started after.
Besides English and Russian there are Ukrainian and two joke languages, Olbanian and Zhmerynian.

## The desktop

- **The top bar.** On the left, the Malvina sign: a click opens the programs' menu. Next to it, the name of the
  program whose window is active and its menus (File, Edit, Help…); F10 opens the first menu from the keyboard. On
  the right, the volume icon, the keyboard layout (`EN` / `RU`) and the clock.
- **Disk icons** at the top right: a double click opens the disk in Files.
- **The Dock** at the bottom of the screen: the pinned programs and the running ones. A click starts the program or
  raises its window; the right button opens the icon's menu: "New window", "Keep in Dock",
  "Open at startup", "Close all windows", "Move left", "Move right", "Move to the start". An icon can also be dragged
  along the Dock: its place is kept, and a program not pinned becomes pinned. Drag an icon off the Dock and let go to
  unpin it; Esc cancels the drag. The right button on the trash opens the Dock's own menu: at the bottom, at
  the left, at the right, hide beyond the edge. Windows go under the Dock, and a maximised one ends at it. A hidden
  Dock comes out when the pointer is pushed against its edge.
- **Windows.** Drag a window by its title, resize it by an edge or a corner. The title buttons: close, minimise to
  the Dock, maximise to the desktop (a double click on the title does it too). A window of one size has no
  maximise button. **Alt+Tab** switches windows; F11
  makes a window full screen and back.

![The programs' menu](../img/en/menu.png)

The sign's menu has "About Malvina", "Programs", "Files", "Settings…" and "Switch off…". "Programs" has groups ("Games",
"Internet", "Multimedia", "Utilities") and the other programs under them. A folder of your own in `/disk/Programs` is one more group.
The programs live in the folder `/disk/Programs`, the games in `/disk/Programs/Games`; the "Programs" submenu shows the ones
installed from the catalogue too.

### Switching off and restarting

Before you cut the power, choose "Switch off…" in the sign's menu. The system closes the programs, writes the files to
the disks and shows "The power can be switched off". Any key on that screen starts Malvina again. The same question has
"Restart".

![Switching off](../img/en/power.png)

A program with unsaved work asks about it as it does when you close it. "Cancel" in its question cancels the switching
off too. If a program does not answer, the system offers to close it by force.

## Files

Files is the file manager. On the left, the places (Documents, Programs, Trash, the volumes); on the right, the
folder's contents.

![Files](../img/en/files.png)

- A double click or Enter opens: a folder — goes inside, a `.mvx` program — runs it, a picture — in View, a sound
  — in Play, a text — in Notepad, a `.lua` / `.bas` / `.sh` script — runs it (the Terminal window appears only if
  the script writes something).
  A program for the bare machine (a demo) asks first: it takes the whole machine, Malvina closes; F12 brings it back.
- The right button on a file — a menu: Open, Open with, Cut, Copy, Rename, Move to Trash.
- Keys: Ctrl+C / Ctrl+X / Ctrl+V — copy, cut, paste; F2 — rename; Delete — to the Trash; Ctrl+Shift+N — a new
  folder; Ctrl+W — close the window.
- The Trash shows what is deleted on every disk; it goes back to its old place until the Trash is emptied.
- Programs shows both the image's programs (`/disk/Programs`) and those installed on the card (`/sd2/malvina/Programs`);
  the card's are marked "SD2", and when the image has one of the same name, the card's is the one that runs. Here and in the
  Trash the path field shows the place's name; where the selected file is shows in the status line. A typed
  `/disk/Programs` opens the image's folder alone.
- With an SD2 card the Documents are on it, in `/sd2/malvina/Documents`: a new system image does not touch them.

## The Terminal and the shell

The Terminal is a window with a command line. The `sh` shell runs in it: commands, redirections (`>`, `>>`, `<`),
pipes (`|`), `&&` and `||`, variables, scripts, background jobs (`&`). Tab completes names, the arrows go through
the history. Ctrl+C interrupts a program, Ctrl+D closes the shell.

![The Terminal](../img/en/terminal.png)

The commands live in `/disk/System/Bin`:

| what | commands |
|---|---|
| files and folders | `ls`, `cp`, `mv`, `rm`, `mkdir`, `rmdir`, `touch`, `find`, `du`, `df`, `pwd`, `basename`, `dirname` |
| text | `cat`, `more`, `less`, `head`, `tail`, `grep`, `sort`, `uniq`, `cut`, `tr`, `wc`, `tee`, `diff`, `cmp`, `hexdump`, `echo`, `seq` |
| processes | `ps`, `kill`, `sleep`, `env`, `which`, `xargs`, `date`, `true`, `false` |
| network | `ping`, `host`, `nslookup`, `ifconfig`, `wget`, `curl`, `nc`, `telnet`, `ftp`, `ssh`, `traceroute` |
| programs | `mc`, `edit`, `lua`, `basic`, `code` (`mcode`) |

`ssh user@server` opens the shell of another machine (or runs one command: `ssh user@server uptime`). It logs in with a
password; the server's key is shown the first time and kept in `System/Settings/ssh_hosts.cfg`, with another key `ssh`
does not go in. Connecting takes 10 to 15 seconds: the 68000 does the ciphers itself. The server needs an RSA or an ECDSA
key (Ed25519 alone will not do). Enter, then `~.` closes the connection.

`traceroute server` shows the routers on the way to a server. It works only with the ZiFi32 (Karabas Mini G), whose
Wi-Fi it takes away for some seconds.

`code` (or `mcode`) is Malvina Code, a joke AI assistant in the spirit of Claude Code: ask it anything, it will
"think" and answer with one of the phrases made up in advance; `/help` lists its commands, Ctrl+C quits. `/online`
(or `code --online`) sends the questions to karabas.uk, which has more phrases, and they know the time and the weather
(it needs the network: the ZiFi32 or the ESP8266). `/local` (or `code --local`) has the answers made up by its own
little language model (half a million parameters) right on the 68000, without the network: token by token, about three
a second, Esc stops it; `/offline` goes back to the canned phrases.

## Malvina Commander and the edit editor

Malvina Commander (`mc`, "Commander" in the menu) is a two-panel file manager for the keyboard, in the spirit of
Norton Commander and Far. Tab goes between the panels, Enter opens, the F keys at the bottom of the screen: F3 —
view, F4 — edit, F5 — copy, F6 — move or rename, F7 — a new folder, F8 — delete, F9 — the menu, F10 — quit; F2 —
the user menu. Ctrl+O hides the panels and shows the shell.

Alt+F1 and Alt+F2 change the volume of the left and the right panel. "Another FTP server…" is there too: the server opens in
the panel as a folder does, files and folders are copied both ways. FTP encrypts neither the files nor the password.

![Malvina Commander](../img/en/commander.png)

`edit FILE` is a text editor in the terminal (F4 in `mc` opens it too). The top line shows the file name, the line
and the column; the bottom one, a hint of the keys: F2 or Ctrl+S — save, F3 — select, F5 / F6 — copy / move the
block, F7 — find (Shift+F7 — the next), F8 — delete the block, F10, Esc or Ctrl+Q — quit (with a question if the
file changed), F1 — help. Ctrl+Z / Ctrl+Y (undo / redo), Ctrl+C / Ctrl+X / Ctrl+V, Ctrl+A and Shift with the arrows
work too.

![The edit editor](../img/en/edit.png)

## Programs

![Notepad](../img/en/notepad.png)

| program | what it does |
|---|---|
| Notepad | a simple text editor in a window: `.txt`, `.md`, `.log`, `.cfg`, `.ini` |
| Calculator | standard, scientific and programmer (bits, 32 bits); the history of the calculations |
| Clock | a clock, a stopwatch with laps, a timer with a bell |
| Paint | pencil, brush, eraser, fill, lines, rectangles, ellipses, polygons, spray, colour picker; PNG, BMP, JPEG |
| System monitor | processes, processor and memory load, disks; "Stop process…" closes a hung program |
| Character map | every character of the system's fonts by groups; a character or a line to the clipboard |
| Device check | gamepads and the board's buttons, a MIDI keyboard, the LED matrix (draw on it with the mouse), the USB port: what is connected and works |
| Screenshot | the whole screen, a window or an area; PrtSc, Alt+PrtSc (a window), Shift+PrtSc (an area) |
| View | PNG, JPEG, BMP pictures |
| Play | MOD, MIDI, WAV |
| Malvina's Workshop | a puzzle about chain reactions with a level designer (`/disk/Programs/Games`; in the build for testers) |
| Audius | music from the network (needs the ZiFi32 module) |
| IRC | an IRC client |
| Mines, Solitaire, Fifteen | games (`/disk/Programs/Games`) |
| Battleship, Durak, Chess, Checkers, Corners, Gomoku, Nardy, Noughts and crosses | games with an opponent: the computer, or over the net through karabas.uk (an invitation code); all but Durak also for two at one computer. Checkers: Russian, international (10 × 10) or English rules. Corners: 9 or 12 pieces to the far corner; by move 40 the own corner must be left. Gomoku: five in a row on 15 × 15 — five or more, five exactly, or renju (the points forbidden to black are marked). Nardy (long backgammon): once round the board, nobody is hit; a mars is 2 points; over the net the server throws the dice. Noughts and crosses: plain 3 × 3, vanishing (the fourth mark takes the oldest away) or nine fields (the square of a move names the field of the answer) |

![System monitor](../img/en/monitor.png)

![Calculator](../img/en/calculator.png)

![Clock](../img/en/clock.png)

![Paint](../img/en/paint.png)

![Character map](../img/en/charmap.png)

![Device check](../img/en/devices.png)

![View](../img/en/view.png)

![Play](../img/en/play.png)

![Mines](../img/en/mines.png)

![Solitaire](../img/en/solitaire.png)

![Fifteen](../img/en/fifteen.png)

## The catalogue of programs

![Catalogue of programs](../img/en/catalog.png)

Catalogue of programs installs and updates programs over the network. It needs the network and an SD2 card: the
programs go to the card, to `/sd2/malvina`, and the system image does not change. Without the card the built-in versions work.

- **Catalogue** — everything there is; below, about the chosen program and the button "Install".
- **Updates** — which programs have a newer version and what is new in them. "Update all" installs them all.
- **Installed** — what is on SD2 and what is built in. "Take the update away" brings the built-in version back.

"History of changes…" (a button under the chosen program, Ctrl+H) shows its versions, the newest first: which one is
installed, which are newer. The row Malvina shows the system's releases. A history is fetched when it is opened and stays
on SD2. When a program no longer runs on this system, the catalogue offers its last version made for it.

Once a day the system asks whether there are updates, if the catalogue was ever opened. When there are, an arrow appears
in the top bar. Nothing is installed by itself; the box "Check once a day" turns the check off.

The catalogue's signature and the sum of every file are checked on the machine: what was changed or damaged on the way
is not installed. If the connection is lost, install again: the files that came whole are not fetched twice.

If the programs come badly from karabas.uk or the catalogue does not open at all, choose "File", "Mirror…":

- **karabas.uk through Cloudflare** — as it is after the installation; the fastest as a rule.
- **karabas.uk directly** — past Cloudflare. Slower when the server is far.
- **An address of your own** — a copy of the catalogue on any HTTP server, for example `http://192.168.1.5:8080/malvina`.
  `https://` addresses do not work.

"Apply" fetches the catalogue from the new address first; if that fails, the one before stays. Only the chosen address is asked, for
the updates of the system too. A copy of your own needs `catalog.txt`, `system.txt` and the folder `files` from
`http://karabas.uk/store/malvina/`, unchanged: the signature is checked here as well.

You can also put a program on the card yourself, in `/sd2/malvina/Programs`: it appears in the menu with the others.

## File Sharing

"File Sharing" ("Programs", "Internet") shows the card SD2 to your home network as a folder. It needs the ZiFi32 (Karabas
Mini G). Press "Turn on" and open the address from the window on a computer: `\\192.168.1.120\SD2` in Windows,
`smb://192.168.1.120/SD2` in Linux and macOS. Closing the window stops the server.

- There is no password: while the server is on, the card is open to all in your network, the programs' settings in
  `malvina/Settings` too. Telega's pass to your chats (`telega.cfg`) is not given out: the folder does not show it. The tick "Read only" forbids changes from the network.
- Windows 11 Pro does not let guests in until it is set up; the program's "Help" says how.
- Copy from one computer at a time.
- Are the times of files shifted on the computer? Choose your time zone in Settings, "Date & time"; it is needed with the
  board's clock in local time too.

## Telega

"Telega" ("Programs", "Internet") shows the chats of Telegram. It is an unofficial client: the gateway on your computer talks to Telegram, and
Telega only to the gateway. How to set it up and to sign in: `tools/gate/README.md`; its page shows the code for Malvina.

- A click on a photo opens it in the Viewer; a click on a file takes it to `/sd2/Downloads`, one more click stops it.
- "+" sends a file from the card, up to 50 MB. It needs the ESP8266: through the ZiFi32 alone files are only taken.
- While a file is on its way no new messages come: the system does one transfer at a time.
- To answer a message: the right button, or Ctrl+↑.
- The messages come from the gateway unencrypted: only in your home network.

## Settings

![Settings](../img/en/settings.png)

| page | what is there |
|---|---|
| Language & keyboard | the system language, the keymaps, the switch keys (Ctrl+Shift by default), a field to try them |
| Appearance | the theme, light or dark; the font, normal or small; the place of the Dock; a change is seen at once, in all windows |
| Date and time | the date, the time, the time zone; the board's clock in local time or UTC; the time from the network |
| Sound | the master volume, the MIDI synthesizer and the system sounds, the volume icon in the top bar; playing from a MIDI keyboard while no program listens to it |
| Network | looking for Wi-Fi networks, joining with a password, the address, the number of links |
| Startup | the programs opened with the system, and their order; the list is empty at first, and the system starts with an empty desktop |
| About | processor, board, memory, video, disk, build |

A program built before the themes stays light inside its window, with the normal font. Text in columns (Terminal,
Notepad) does not get smaller with the small font.

The Sound page is there when the sound runs, the Network page always (without a Wi-Fi module it says "Not on this
board"). The settings are kept on the SD2 card, in `/sd2/malvina/Settings`, and outlive a new image; without a card, in
the image, in `/disk/System/Settings`. The Wi-Fi password is there too, as plain text: mind it when you give the card away.

![Appearance](../img/en/settings-look.png)

![Date and time](../img/en/settings-time.png)

![Sound](../img/en/settings-sound.png)

![Network](../img/en/settings-net.png)

![Startup](../img/en/settings-startup.png)

![About](../img/en/settings-about.png)

## The network

The network goes through the board's Wi-Fi module: ZiFi32 (ESP32) or ESP8266. In Settings, the Network page:
"Choose network…", pick a network from the list, type the password, "Connect". The network and the password are
kept, and at the next start the system joins it by itself. With ZiFi32, HTTPS and Audius work; with the ESP8266 —
HTTP, gopher and a slow HTTPS.

## Safe mode

If the system does not start or behaves oddly, start it in safe mode: press **F8** while the boot screen is shown, or
tick "Restart into safe mode" in the "Switch off…" window.

![Safe mode](../img/en/safe.png)

In this mode the look is the default one, nothing is pinned in the Dock, no programs open at the start, and the programs of the image run
instead of those from the catalogue. The language stays as chosen. The settings themselves do not change: after an
ordinary restart all is as before.

If an ordinary start still fails, tick what you need in the window and press "Repair and restart":

- **Put the settings back as they were in the image.** The old ones stay beside, in the folder `Settings.old`
  (`/sd2/malvina/Settings.old`, without a card `/disk/System/Settings.old`), until you do this once more. The language, the
  time zone, the keyboard layouts, the Wi-Fi network and the player's name in network games are kept.
- **Remove the programs installed from the catalogue.** They can be installed again. Your documents are not touched.

## When something goes wrong

- The system does not start: safe mode (F8 at the boot screen).

- A program does not answer — System monitor, pick it, "Stop process…".
- A script with no windows runs forever — System monitor stops it too.
- The whole machine does not answer — F12 (or Reset in the core's menu) restarts it; the files on the disks are
  not lost unless something was writing them at that moment.
- Testers: please send a screenshot (or a photo) and the steps that led to the error.
