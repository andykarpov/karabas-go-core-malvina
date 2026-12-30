# The Malvina gateway: for Burrow and Telega

[Русская версия](README.ru.md)

Modern sites are built by scripts, and Burrow (the browser of Malvina OS) runs none. The gateway is a program on a computer of your
home network: it opens the site itself and gives Burrow the text, or a picture on which links and fields work.
Simple sites, Gopher and Gemini need no gateway.

Since version 1.1 the chats of Telegram in the program Telega go through it too: [how to set up](#telega-the-chats-of-telegram).

There are two ways: a ready program (the easiest), or Python files (for Linux, one without a screen too).

## What you need

- Burrow 1.6.1 or later (from the Catalogue of programs);
- a computer with Windows, macOS or Linux in the same network as Malvina, switched on while you browse;
- Google Chrome or Chromium; on Windows Edge will do, and it is there already. Without a browser the gateway gives text only, and
  sites built by scripts may come out empty.

The gateway has been checked with Malvina on Linux. On Windows and macOS it passes its tests with a real browser, but has not been tried with the board yet.

## The ready program

Download the file for your system from the release ["The gateway of Burrow" 1.0](https://github.com/andykarpov/karabas-go-core-malvina/releases/tag/gate-v1.0):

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

## By Python files (Linux)

You need Python 3 with lxml, Pillow and NumPy, and a browser. Checked on Linux Mint 22 with Google Chrome and on Debian 12 with Chromium.

Debian:

```
sudo apt install python3-lxml python3-pil python3-numpy chromium curl
```

Ubuntu and Mint: the same without `chromium`; take Google Chrome from https://www.google.com/chrome/ instead (Ubuntu's Chromium
is a snap, the gateway has not been tried with it).

The gateway itself is five files in one folder (`tg.py` and `tgnet.py` are for Telega only):

```
mkdir -p ~/malvina-gate && cd ~/malvina-gate
curl -fO https://raw.githubusercontent.com/andykarpov/karabas-go-core-malvina/master/tools/gate/gate.py
curl -fO https://raw.githubusercontent.com/andykarpov/karabas-go-core-malvina/master/tools/gate/tiles.py
curl -fO https://raw.githubusercontent.com/andykarpov/karabas-go-core-malvina/master/tools/gate/chrome.py
curl -fO https://raw.githubusercontent.com/andykarpov/karabas-go-core-malvina/master/tools/gate/tg.py
curl -fO https://raw.githubusercontent.com/andykarpov/karabas-go-core-malvina/master/tools/gate/tgnet.py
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

## Telega: the chats of Telegram

Telega is an unofficial client: it uses the Telegram API. You sign in on the computer with the gateway; neither the number nor the password
is typed on Malvina. There are no secret chats and no calls.

1. Sign in at https://my.telegram.org, open "API development tools" and make an application: you need its `api_id` and `api_hash`.
   This key is your own, show it to nobody.
2. On the gateway's page, in the row "Telegram", type the key, the phone number and the code that comes in Telegram. With two-step
   verification on, its password is asked too.
3. Press "A code for Malvina", and type the computer's address and this code in Telega. It is good for 5 minutes, for one machine.

The Python files have no page. They need the library Telethon, in an environment of its own:

```
sudo apt install python3-venv
python3 -m venv --system-site-packages ~/malvina-gate/venv
~/malvina-gate/venv/bin/pip install telethon==1.46.0
~/malvina-gate/venv/bin/python ~/malvina-gate/gate.py --telegram-login
```

Sign in while the gateway is stopped. Start it afterwards by the same `~/malvina-gate/venv/bin/python`, in the service too (`%h/malvina-gate/venv/bin/python`).
The code for Malvina: `~/malvina-gate/venv/bin/python ~/malvina-gate/gate.py --telegram-code`.

To disconnect: "Disconnect Malvina" forgets the machines, "Sign out of Telegram" ends the sign-in itself. The phone can do that too: Settings →
Devices → `Malvina Gate`.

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
- The Python files: download the files again with the same commands and restart the gateway (`systemctl --user restart malvina-gate`).

Burrow and the gateway are best updated together.

## Safety

- **Do not open the gateway's port to the internet.** It is meant for a home network: it answers private addresses only, and for sites it asks no password.
- From Malvina to the gateway all goes by plain HTTP, the sites' passwords too. Do not type them in a public or shared network.
- The Telegram sign-in is kept on the computer with the gateway, in your user's settings folder (on Linux `~/.config/malvina-gate`). The file `telegram.json`
  there opens your whole account: do not copy it and give it to nobody.
- The chats go only to a machine that typed the code. But the messages go to it by plain HTTP: do not use Telega in a public or shared network.
- Messages are held in memory; they are not written to the disk or the log.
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
