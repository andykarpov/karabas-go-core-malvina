#!/bin/bash
# О68 o68mail: mailcore.c on the PC against mailsrv.py (core.sh), then Mail.mvx in the emulator (mailmain.c) against the same server over
# TLS at localhost. Frames against ref/ (o65news/newscheck.py's way; O68_UPDATE=1 make o68mail: written, after a look; x*: only a look).
#   run.sh <build dir> <emulator> "<mail rebuild>" <fonts image> <SD2 image>        O68_MODES="ok drop": only these
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1 EMU=$2 REBUILD=$3 FONTS=$4 SD2=$5
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/mail/mailcore.c PROG=$SDK/apps/mail/mail.c
UPDATE=${O68_UPDATE:+--update}
export MTOOLS_SKIP_CHECK=1 TZ=UTC PYTHONDONTWRITEBYTECODE=1
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
[ -n "$O68_MODES" ] || echo "o68mail: core: $("$HERE/core.sh" "$CORE")" || exit 1
cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System/Certs ::System/Settings 2>/dev/null || true
python3 "$SDK/tools/mkta.py" "$T/roots.ta" --time 1780272000 "$SDK/tests/n1tlsc/certs/ca-rsa.pem" > /dev/null
mcopy -o -i "$T/base.img" "$T/roots.ta" ::System/Certs/roots.ta
mcopy -o -i "$T/base.img" "$SDK/apps/mail/ru.cat" ::System/Locale/ru/mail.cat
mcopy -o -i "$T/base.img" "$O4/view.mvx" ::Programs/View.mvx
mcopy -o -i "$T/base.img" "$O4/burrow.mvx" ::Programs/Burrow.mvx
passes() {   # $1 = Mail.mvx, $2 = mode
	local m=$2 o=$O4/o68_out_$2.txt net="--esp-net simnet" s=ok host=localhost
	rm -f -- "$T"/*_000.png "$O4/o68_check_$m.txt" "$T/ports" "$T/got" "$T/cfg"
	rm -rf -- "${T:?}/srv"
	mkdir "$T/srv"
	case $m in drop | lost) s=$m ;; name) host=127.0.0.1 ;; esac
	[ $m != ok ] || touch "$T/srv/new2"
	python3 -u "$HERE/mailsrv.py" $s "$T/srv" > "$T/ports" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
	set -- "$1" "$m" $(cut -d' ' -f2- "$T/ports")
	cp "$T/base.img" "$T/disk.img"
	cp "$SD2" "$T/sd2.img"
	echo "$m $3 $4 $5" > "$T/mode.txt"
	mcopy -o -i "$T/disk.img" "$T/mode.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Mail.mvx
	printf 'service other\naddress malina@example.org\nuser malina\nimap %s\nimapport %d\nsmtp %s\nsmtpport %d\npassword secret "1\\\n' $host $3 $host $4 > "$T/cfg0"
	[ $m != drop ] || { sed -i "s/^smtpport .*/smtpport $5/" "$T/cfg0"; echo "starttls 1" >> "$T/cfg0"; }
	[ $m != ask ] || sed -i /^password/d "$T/cfg0"
	[ $m = login ] || mcopy -o -i "$T/disk.img" "$T/cfg0" ::System/Settings/mail.cfg
	[ $m != zifi ] || net="--zifi --zifi-state 1 --esp-faults 2"          # no ESP8266
	(cd "$T" && timeout "${O68_TIMEOUT:-400}" "$EMU" --load "$O4/o68mail.mvx" --disk "$T/disk.img" --sd2 "$T/sd2.img" --frames 90000 --quiet --debug-fifo 8 \
		--rtc "2026-12-27 18:01:00" $net > "$o" 2>&1) || true
	kill "$SRV"; wait "$SRV" 2>/dev/null || true
	SRV=
	cp "$T/srv/imap.log" "$O4/o68_imap_$m.log"
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx "O68MAIL $m END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o" || return 1
	! grep -q SERVER "$T/srv/imap.log" || return 1
	if [ $m = ok ]; then
		mcopy -n -i "$T/sd2.img@@1M" "::malvina/Mail/Счёт.bin" "$T/got" || return 1
		python3 -c "import random, sys; sys.exit(open('$T/got', 'rb').read() != random.Random(5).randbytes(50001))" || return 1
		python3 "$HERE/answer.py" "$T/srv" > "$O4/o68_check_$m.txt" || return 1
	fi
	if [ $m = login ]; then mcopy -n -i "$T/disk.img" ::System/Settings/mail.cfg "$T/cfg" && cmp "$T/cfg0" "$T/cfg" && python3 -c "
import email, email.policy, sys
m = email.message_from_bytes(open('$T/srv/smtp.eml', 'rb').read(), policy=email.policy.default)
a = list(m.iter_attachments())
sys.exit([x.get_filename() for x in a] != ['mode.txt'] or a[0].get_payload(decode=True) != open('$T/mode.txt', 'rb').read() or 'Here' not in m.get_body().get_content())" || return 1; fi
	if [ $m = ask ]; then mcopy -n -i "$T/disk.img" ::System/Settings/mail.cfg "$T/cfg" && cmp "$T/cfg0" "$T/cfg" || return 1; fi
	[ $m != drop ] || grep -q "By STARTTLS" "$T/srv/smtp.eml" || return 1
	grep -v '^O68SHOT x' "$o" | sed 's/^O68SHOT/O65SHOT/' > "$T/shots.txt"
	python3 "$HERE/../o65news/newscheck.py" "$T/shots.txt" "$T" "$HERE/ref" $UPDATE > "$O4/o68_check_$m.txt" 2>&1
}
for m in ${O68_MODES:-ok login ask drop lost name zifi}; do
	s=$SECONDS
	passes "$O4/mail.mvx" $m && r=0 || r=1
	rm -rf -- "${O4:?}/o68_shots_$m"; mkdir -p "$O4/o68_shots_$m"; cp "$T"/*_000.png "$O4/o68_shots_$m/" 2>/dev/null || true
	[ $r = 0 ] || { grep -v ' ok$' "$O4/o68_out_$m.txt" | grep -v '^EMU ' | tail -30; cat "$O4/o68_check_$m.txt" 2>/dev/null || true
		echo "o68mail: FAILED ($m; frames: $O4/o68_shots_$m)"; exit 1; }
	echo "o68mail: $m: $(grep -c ' ok$' "$O4/o68_out_$m.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^newscheck: //' "$O4/o68_check_$m.txt")"
done

n=0
broken() {   # $1 = what, $2 = sed script, $3 = the source: into $T/m.c
	sed "$2" "$3" > "$T/m.c"
	cmp -s "$3" "$T/m.c" && { echo "o68mail: mutation '$1' changed nothing"; exit 1; }
	n=$((n + 1))
}
cmutant() {
	mut_gate "$CORE" || return 0
	broken "$1" "$2" "$CORE"
	CORE_W=-w "$HERE/core.sh" "$T/m.c" > "$T/m.txt" 2>&1 && { echo "o68mail: mutation '$1' NOT caught"; exit 1; }
	grep -q 'FAILED' "$T/m.txt" || { cat "$T/m.txt"; echo "o68mail: mutation '$1' does not build"; exit 1; }
	return 0
}
mutant() {   # of mail.c, in the emulator: $3 = the mode that must fail
	mut_gate "$PROG" || return 0
	broken "$1" "$2" "$PROG"
	$REBUILD MAIL_SRC="$T/m.c" MAIL_OUT="$T/m" > "$T/m.txt" 2>&1 || { cat "$T/m.txt"; echo "o68mail: mutation '$1' does not build"; exit 1; }
	UPDATE= MALVINA_EMU_STOP_WRONG=1 O68_TIMEOUT=90 passes "$T/m.mvx" "$3" && { echo "o68mail: mutation '$1' NOT caught"; exit 1; }
	return 0
}
. "$HERE/mutants.sh"
[ $n = 0 ] || echo "o68mail: $n mutations caught"
