#!/bin/bash
# О68: mailcore.c on the PC: core.sh <mailcore.c>: corehost.c under the sanitizers: the units, against mailsrv.py (ok, poor, lost), the
# server's words broken; the letters it sent, read by Python's email
HERE=$(cd "$(dirname "$0")" && pwd)
A=$HERE/../../apps
export DIR=$(mktemp -d) PYTHONDONTWRITEBYTECODE=1
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${DIR:?}"' EXIT
gcc -std=gnu99 -g -O1 -Wall -Wextra -Werror ${CORE_W:-} -fsanitize=address,undefined -fno-sanitize-recover=undefined -iquote "$A/mail" -iquote "$A/burrow" -I"$A/mail" -I"$A/burrow" \
	-o "$DIR/host" "$HERE/corehost.c" "$1" "$A/burrow/webcore.c" || exit 2
printf 'one\ntwo\n' > "$DIR/a.txt"
head -c 5000 "$HERE/letters.py" | tr '\n' '\0' > "$DIR/b.bin"
fail() { grep -a 'WRONG\|ERROR\|runtime error\|got \|want \|#[0-6] ' "$DIR/out.txt" | head -20; grep -a SERVER "$DIR/imap.log"; echo "FAILED ($1)"; exit 1; }
n=0
"$DIR/host" units > "$DIR/out.txt" 2>&1 || fail units
n=$((n + $(tail -1 "$DIR/out.txt" | cut -d' ' -f2)))
for m in ok poor lost; do
	rm -f -- "$DIR/ports" "$DIR"/*.eml
	python3 -u "$HERE/mailsrv.py" $m "$DIR" plain > "$DIR/ports" &
	SRV=$!
	for i in $(seq 100); do [ -s "$DIR/ports" ] && break; sleep 0.05; done
	timeout 60 "$DIR/host" $m $(cut -d' ' -f2- "$DIR/ports") > "$DIR/out.txt" 2>&1 || fail $m
	kill "$SRV"; wait "$SRV" 2>/dev/null
	SRV=
	! grep -q SERVER "$DIR/imap.log" || fail "$m: the server"
	n=$((n + $(tail -1 "$DIR/out.txt" | cut -d' ' -f2)))
	[ $m = lost ] || python3 "$HERE/sent.py" "$DIR" "$(grep '^sum' "$DIR/out.txt")" > "$DIR/out2.txt" 2>&1 || { cat "$DIR/out2.txt"; echo "FAILED ($m: the letters sent)"; exit 1; }
	[ $m = lost ] || timeout 120 "$DIR/host" fuzz "$DIR/$m.rec" 300 > "$DIR/out.txt" 2>&1 || fail "fuzz $m"
done
echo "$n checks, 600 broken answers"
