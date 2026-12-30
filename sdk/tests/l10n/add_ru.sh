#!/bin/sh
# О6.3: a test image in Russian - the programs' ru catalogs in /System/Locale/ru and (unless --no-cfg) a locale.cfg of
# "lang = ru" (the built-in language is English: the tests written for the Russian texts keep them).
#   add_ru.sh <image> [--no-cfg]
# L10N_LANGS="ru uk ol zm" (О33): the catalogs of these languages (default: ru; the board's image has them all).
set -e
IMG=$1
SDK=$(cd "$(dirname "$0")/../.." && pwd)
export MTOOLS_SKIP_CHECK=1
mmd -i "$IMG" ::System 2>/dev/null || true
mmd -i "$IMG" ::System/Locale 2>/dev/null || true
for l in ${L10N_LANGS:-ru}; do
mmd -i "$IMG" "::System/Locale/$l" 2>/dev/null || true
for c in wm:os/wm ui:os/ui commander:apps/mc editor:apps/edit commands:apps/cmd settings:apps/settings files:apps/files terminal:apps/term view:apps/view play:apps/play calculator:apps/calc notepad:apps/notepad clock:apps/clock paint:apps/paint monitor:apps/monitor charmap:apps/charmap devices:apps/devices power:apps/power screenshot:apps/screenshot mines:apps/mines ships:apps/ships durak:apps/durak chess:apps/chess checkers:apps/checkers corners:apps/corners gomoku:apps/gomoku nardy:apps/nardy tictac:apps/tictac solitaire:apps/cards fifteen:apps/fifteen irc:apps/irc audius:apps/audius catalog:apps/catalog basic:apps/basic mcode:apps/mcode burrow:apps/burrow plasma:apps/plasma videotex:apps/videotex bbs:apps/bbs weather:apps/weather news:apps/news mesh:apps/mesh telega:apps/telega tnfs:apps/tnfs share:apps/share mail:apps/mail; do
	f=$SDK/${c#*:}/$l.cat
	[ -f "$f" ] && mcopy -o -i "$IMG" "$f" "::System/Locale/$l/${c%%:*}.cat"
done
done
if [ "$2" != --no-cfg ]; then
	mmd -i "$IMG" ::System/Settings 2>/dev/null || true
	T=$(mktemp)
	printf 'lang = %s\n' "${L10N_LANG:-ru}" > "$T"   # L10N_LANG: another language for a look
	mcopy -o -i "$IMG" "$T" ::System/Settings/locale.cfg
	rm -f -- "$T"
fi
