#!/bin/bash
# О70.4 o70ssh: common/sshcore.c on the PC (sshhost.c, BearSSL built for it) against sshsrv.py in its modes. Seconds.
#   core.sh <libbearssl.a of the PC> [sshcore.c]     CORE_W=-w: a mutant's warnings are nobody's business
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
LIB=$1 CORE=${2:-$SDK/apps/common/sshcore.c}
T=$(mktemp -d)
SRV=
trap '[ -z "$SRV" ] || kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
gcc -O1 -g -D_GNU_SOURCE -Wall -Wextra -Werror ${CORE_W:-} -fsanitize=address,undefined -fno-sanitize-recover=all -iquote "$SDK/apps/common" \
	-I"$SDK/third_party/bearssl-7bea48e/inc" -o "$T/sshhost" "$HERE/sshhost.c" "$CORE" "$LIB" || { echo "o70ssh: not built"; exit 2; }
n=0
die() { echo "$1"; [ ! -f "$T/err" ] || tail -4 "$T/err"; [ ! -f "$T/log" ] || tail -3 "$T/log"; echo "o70ssh: FAILED (core)"; exit 1; }
"$T/sshhost" -t > "$T/self.txt" 2>&1 || { rm -f "$T/err"; die "$(grep -v '^P ' "$T/self.txt" | head -5)"; }
python3 - "$T/self.txt" << 'E' || die "Poly1305 is not python's"
import sys
from cryptography.hazmat.primitives.poly1305 import Poly1305
n = 0
for l in open(sys.argv[1]):
    if l.startswith('P '):
        k, m, t = l.split()[1:]
        assert Poly1305.generate_tag(bytes.fromhex(k), bytes.fromhex(m[1:])).hex() == t
        n += 1
assert n == 400
E
n=411
mkdir "$T/keys"
server() {
	[ -z "$SRV" ] || { kill "$SRV"; wait "$SRV" 2>/dev/null || true; }
	: > "$T/port"
	python3 "$HERE/sshsrv.py" "$T/keys" "$1" > "$T/port" 2> "$T/log" &
	SRV=$!
	for i in $(seq 400); do [ -s "$T/port" ] && break; sleep 0.05; done
	MODE=$1
}
run() { timeout 15 "$T/sshhost" "$(cat "$T/port")" "$@" > "$T/out" 2> "$T/err" || true; }
want() {   # $1 = what, $2 = its last line (a pattern), $3 = its output, whole ("-": any), $4.. = lines told on the way
	local w=$1 r=$2 o=$3 x
	shift 3
	[[ "$(tail -1 "$T/err")" == $r ]] || die "$MODE: $w: '$(tail -1 "$T/err")', not '$r'"
	[ "$o" = - ] || [ "$(cat "$T/out")" = "$o" ] || die "$MODE: $w: its output is '$(head -c 300 "$T/out")', not '$o'"
	for x in "$@"; do grep -qF -- "$x" "$T/err" || die "$MODE: $w: not told: $x"; done
	n=$((n + 1))
}
on() { [ -z "$CORE_ONLY" ] || [[ " $CORE_ONLY " == *" $1 "* ]] || return 1; server "$1"; }
if on all; then
	run user secret - - 'hello world' < /dev/null; want "a command" "R 1 0 " "[hello world]" "key rsa-sha2-256 SHA256:" "server Test_1.0 for Malvina"
	grep -q '^key rsa-sha2-256 strict$' "$T/log" || die "not strict"
	run user secret ecdsa-sha2-nistp256 - 'exit 7' < /dev/null; want "its other key, a code" "R 1 7 " "" "key ecdsa-sha2-nistp256 SHA256:"
	head -c 100000 /dev/urandom > "$T/in"; run user secret - - cat < "$T/in"; want "cat 100000" "R 1 0 " -; cmp -s "$T/in" "$T/out" || die "cat: other bytes"
	CHOP=7 run user secret - - 'big 30000' < /dev/null; want "7 bytes at a time" "R 1 0 " -; [ "$(wc -c < "$T/out")" = 30000 ] || die "big: not 30000"
	run user secret - - err < /dev/null; want "stderr" "R 1 0 " "to out" "to err"
	run user secret - - kill < /dev/null; want "a signal" "R 1 -1 KILL: the command was stopped" "[kill]"
	run user secret - - mac < /dev/null; want "a changed packet" "R -2 -1 a packet changed on its way" ""
	printf 'ls\rexit\r' | run user secret - xterm-color -; want "the shell" "R 1 3 " $'pty xterm-color 80x24 030000007f00\r\n$ ls\r\n$ exit\r'
	printf 'size\rexit\r' | run user secret - xterm-color - 100x30; want "a new size" "R 1 3 " $'pty xterm-color 80x24 030000007f00\r\n$ size\r\n100x30\r\n$ exit\r'
	run user bad,secret - - x < /dev/null; want "the second password" "R 1 0 " "[x]" "Permission denied, please try again."
	run user a,b,c,secret - - x < /dev/null; want "3 wrong ones" "R -5 -1 permission denied" ""
	run user2 secret,secret,secret - - x < /dev/null; want "another name" "R -5 -1 permission denied" ""
	NOKEY=1 run user secret - - x < /dev/null; want "its key not accepted" "R -4 -1 the server's key is not accepted" ""; ! grep -q '^ask' "$T/err" || die "asked for the password"
fi
if on ec; then run user secret - - x < /dev/null; want "only an ECDSA key" "R 1 0 " "[x]"; fi
if on e37; then run user secret - - x < /dev/null; want "an RSA key with another exponent" "R 1 0 " "[x]"; fi
if on other; then run user secret - - x < /dev/null; want "RSA 2048" "R 1 0 " "[x]"; fi
if on ed; then run user secret - - x < /dev/null; want "only an Ed25519 key" "R -3 -1 the server's key is of no kind known here*" ""; fi
if on oldkex; then run user secret - - x < /dev/null; want "an old key exchange" "R -3 -1 the server has no curve25519*" ""; fi
if on nochacha; then run user secret - - x < /dev/null; want "no chacha20" "R -3 -1 the server has no chacha20*" ""; fi
for m in badsig ec+badsig e37+badsig; do if on $m; then run user secret - - x < /dev/null; want "a wrong signature" "R -4 -1 the server did not prove its key*" ""; ! grep -q '^ask\|^key' "$T/err" || die "went on"; fi; done
if on zero; then run user secret - - x < /dev/null; want "a zero key" "R -2 -1 a broken key exchange" ""; fi
if on cut; then run user secret - - x < /dev/null; want "cut" "R -1 -1 *" ""; fi
if on nostrict; then run user secret - - 'big 1000' < /dev/null; want "not strict" "R 1 0 " -; grep -q 'not strict' "$T/log" || die "strict"; fi
if on lie; then run user secret - - x < /dev/null; want "an IGNORE among the keys' packets" "R -2 -1 a packet between the keys' ones" ""; fi
if on early; then run user secret - - x < /dev/null; want "an IGNORE before them" "R -2 -1 a packet before the keys' ones" ""; fi
if on glue; then
	run user secret - - x < /dev/null; want "all together" "R 1 0 " "[x]"; run user secret - - 'exit 4' < /dev/null; want "a code" "R 1 4 " ""
	printf 'exit\r' | run user secret - xterm -; want "the shell" "R 1 3 " $'pty xterm 80x24 030000007f00\r\n$ exit\r'
fi
if on guess; then run user secret - - x < /dev/null; want "a wrong guess" "R 1 0 " "[x]"; fi
if on text+banner+noise; then
	head -c 9000 /dev/urandom > "$T/in"; run user secret - - cat < "$T/in"; want "words, a banner, noise" "R 1 0 " - 'say "Welcome[31m!' 'Привет'; cmp -s "$T/in" "$T/out" || die "cat: other bytes"
fi
if on http; then run user secret - - x < /dev/null; want "not SSH" "R -2 -1 this is not an SSH server" ""; fi
if on kbd; then
	run user secret,blue - - x < /dev/null; want "questions" "R 1 0 " "[x]" 'ask "Password: " 0' 'ask "Colour? " 1' 'say "Two questions'
	run user secret,red,secret,blue - - x < /dev/null; want "questions, again" "R 1 0 " "[x]" "Permission denied"
fi
if on pubkey; then run user secret - - x < /dev/null; want "keys only" "R -5 -1 the server takes no passwords, only keys" ""; fi
if on newpw; then run user secret - - x < /dev/null; want "a new password wanted" "R -2 -1 the server wants a new password*" ""; fi
if on refuse; then run user secret - - x < /dev/null; want "no session" "R -2 -1 the server opens no session" ""; fi
if on small; then head -c 3000 /dev/urandom > "$T/in"; run user secret - - cat < "$T/in"; want "its window: 100 bytes" "R 1 0 " -; cmp -s "$T/in" "$T/out" || die "cat: other bytes"; fi
if on rekey; then
	run user secret - - 'big 150000' < /dev/null; want "new keys on the way" "R 1 0 " -; [ "$(wc -c < "$T/out")" = 150000 ] || die "big: not 150000"
	head -c 90000 /dev/urandom > "$T/in"; run user secret - - cat < "$T/in"; want "new keys both ways" "R 1 0 " -; cmp -s "$T/in" "$T/out" || die "cat: other bytes"
fi
if [ -z "$CORE_ONLY" ]; then
	server fuzz1
	for i in $(seq ${FUZZ:-100}); do
		echo exit | run user secret,secret,secret - xterm - || true
		grep -q '^R ' "$T/err" || { grep 'ERROR\|runtime' "$T/err" | head -3; die "broken packets: number $i (fuzz1)"; }
		n=$((n + 1))
	done
fi
echo "$n checks ok"
