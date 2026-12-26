# The gateway for Burrow

[Русская версия](README.ru.md)

Modern sites are built by scripts, and Burrow (the browser of Malvina OS) runs none. The gateway is a program on a computer of your
home network: it opens the site itself and gives Burrow the text, or a picture on which links and fields work.
Simple sites, Gopher and Gemini need no gateway.

There are two ways: a ready program (the easiest), or three Python files (for Linux, one without a screen too).

## What you need

- Burrow 1.6 (from the Catalogue of programs);
- a computer with Windows, macOS or Linux in the same network as Malvina, switched on while you browse;
- Google Chrome or Chromium; on Windows Edge will do, and it is there already. Without a browser the gateway gives text only, and
  sites built by scripts may come out empty.

The gateway has been checked with Malvina on Linux. On Windows and macOS it passes its tests with a real browser, but has not been tried with the board yet.

## The ready program

> The first release is being prepared. Until it is on the releases page, use the three Python files on Linux (below).

Download the file for your system from the [releases](https://github.com/andykarpov/karabas-go-core-malvina/releases), the release "The gateway of Burrow":

| System | File |
|---|---|
| Windows 10, 11 | `malvina-gate-windows-x86_64.exe` |
| macOS, Apple Silicon (M1 and later) | `malvina-gate-macos-arm64.zip` |
| macOS, Intel | `malvina-gate-macos-x86_64.zip` |
| Linux, x86-64 | `malvina-gate-linux-x86_64.tar.gz` |

Once started, it opens its page in your browser, with the address for Burrow. The program has no window: to come back to the page, start
it once more; to finish, press "Stop the gateway". "Start with the computer" is there too.

### Windows

1. Put the file where it will stay, in Documents for example, and start it.
2. The program is not signed, so Windows may say "Windows protected your PC": "More info" → "Run anyway".
3. The firewall asks about the network: allow **private** networks. If you refused, or it did not ask: Settings → Privacy & security →
   Windows Security → Firewall & network protection → Allow an app through firewall.
4. Your home network must be "private" in Windows, not "public": Settings → Network & internet → the properties of the network.

### macOS

1. Unpack the archive and move `Malvina Gate` to Applications.
2. The program is not signed, and macOS will not open it at once. Try to open it, then: System Settings → Privacy & Security →
   "Open Anyway" at the bottom.
3. If the system asks about incoming connections or the local network, allow it.

### Linux

```
tar xzf malvina-gate-linux-x86_64.tar.gz
./malvina-gate
```

It needs a system no older than Ubuntu 22.04. For the `ufw` firewall see below.

## By three Python files (Linux)

You need Python 3 with lxml, Pillow and NumPy, and a browser. Checked on Linux Mint 22 with Google Chrome and on Debian 12 with Chromium.

Debian:

```
sudo apt install python3-lxml python3-pil python3-numpy chromium curl
```

Ubuntu and Mint: the same without `chromium`; take Google Chrome from https://www.google.com/chrome/ instead (Ubuntu's Chromium
is a snap, the gateway has not been tried with it).

The gateway itself is three files in one folder:

```
mkdir -p ~/malvina-gate && cd ~/malvina-gate
curl -fO https://raw.githubusercontent.com/andykarpov/karabas-go-core-malvina/master/tools/gate/gate.py
curl -fO https://raw.githubusercontent.com/andykarpov/karabas-go-core-malvina/master/tools/gate/tiles.py
curl -fO https://raw.githubusercontent.com/andykarpov/karabas-go-core-malvina/master/tools/gate/chrome.py
```

### Running

```
python3 ~/malvina-gate/gate.py
```

It must say `gate: port 8059, Chrome for the pages of scripts`. If it says `no Chrome`, no browser was found: name it yourself,
`--chrome /path/to/browser`. Ctrl+C stops the gateway.

`hostname -I` shows the computer's address in the home network: it usually starts with `192.168.` or `10.`. Better reserve it
for this computer in the router's settings, or one day it will change.

If the `ufw` firewall is on, open the port to the home network (put in your own):

```
sudo ufw allow from 192.168.1.0/24 to any port 8059 proto tcp
```

## Setting up Burrow

1. "View → Gateway…", type the computer's address, for example `192.168.1.5`. Burrow adds the port 8059 itself.
2. "Check": it must say "The gateway answers", "Pages as text and as a picture: Chrome is there."
3. OK. When a site built by scripts comes up, Burrow asks how to open it.

| Keys | What they do |
|---|---|
| F6 | as text or as a picture; the picture is remembered for all sites |
| Shift+F6 | the page through the gateway or without it |
| Ctrl + − 0 | the zoom of a page as a picture, 50 to 200 % |

If a cookie window does not fit and its buttons are not seen, zoom out.

## Starting with the computer: the Python files

The ready program has a tick for it on its page. For the Python files there is a service.

Make the file `~/.config/systemd/user/malvina-gate.service`:

```
[Unit]
Description=Malvina web gateway

[Service]
ExecStart=/usr/bin/python3 %h/malvina-gate/gate.py
Restart=on-failure

[Install]
WantedBy=default.target
```

and switch it on:

```
systemctl --user daemon-reload
systemctl --user enable --now malvina-gate
```

The gateway will start when you log in. To have it without logging in: `sudo loginctl enable-linger $USER`.
What it says: `journalctl --user -u malvina-gate -f`.

## Updating

- The ready program: stop the gateway, put the new file in place of the old one, start it.
- The Python files: download the three files again with the same commands and restart the gateway (`systemctl --user restart malvina-gate`).

Burrow and the gateway are best updated together.

## Safety

- **Do not open the gateway's port to the internet.** It has no password and is meant for a home network: it answers private addresses only.
- From Malvina to the gateway all goes by plain HTTP, the sites' passwords too. Do not type them in a public or shared network.
- The gateway does not open addresses of the home network; Burrow takes those itself.
- The gateway's page opens only on the computer it runs on.
- Page addresses are not written to the log. Cookies live in memory and a temporary folder while the session does: half an hour idle, and they are gone.

## If it does not work

| What you see | What to check |
|---|---|
| "The gateway does not answer" | Is the gateway running; is the address right; is it the same network (a guest Wi-Fi is often separate); the firewall. From another device of the network `http://192.168.1.5:8059/v` must show `GATE 2 pictures` |
| "This is not the gateway" | Another program answers there: take another port, `--port 8060`, and the address `192.168.1.5:8060` |
| "Pages as text only: there is no Chrome." | Install a browser or name it with `--chrome` |
| "The gateway's program is too old" | Update the gateway |
| Boxes instead of letters | The computer lacks a font: `sudo apt install fonts-noto-core` |

Videos do not play: the page is a still picture. Sticky headers and a site's windows are seen only at the very top of the page (Home).
