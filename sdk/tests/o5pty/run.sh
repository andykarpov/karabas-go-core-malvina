#!/bin/bash
# О5.2 o5pty: terminals (os/exec/stream.c) in the emulator, then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O5=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O5PTY END 0 WRONG", no WRONG line, the kernel halts, nothing lost, no panic
	cp "$O5/disk.img" "$T/disk.img"
	timeout "${O5_TIMEOUT:-60}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 600 --quiet --debug-fifo 8 > "$O5/pty_out.txt" 2>&1 || true
	local o=$O5/pty_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O5PTY END' "$o")" = 1 ] \
		&& grep -qx 'O5PTY END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}

passes "$O5/o5pty.mvx" || { grep -v ' ok$' "$O5/pty_out.txt" | grep -v '^EMU '; echo "o5pty: FAILED"; exit 1; }
grep -c ' ok$' "$O5/pty_out.txt" | sed 's/^/o5pty: /; s/$/ checks ok/'
grep '^memory:\|^cost:' "$O5/pty_out.txt" | sed 's/^/o5pty: /'

[ -n "$O5_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o5pty: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o5pty: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o5pty: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "Backspace takes one byte"                 exec/stream.c 's/while (t->llen \&\& (t->line\[t->llen - 1\] \& 0xC0) == 0x80) t->llen--;/(void)0;/'
mutant "a read past its line"                     exec/stream.c 's/while (k < n \&\& k < \*r) b\[k++\] = ring_get(\&t->in);/while (k < n \&\& t->in.len) b[k++] = ring_get(\&t->in);/'
mutant "Ctrl+D ignored"                           exec/stream.c 's/else if (c == 4) commit(t, t->llen);/else if (c == 4) (void)0;/'
mutant "Ctrl+U takes one character"               exec/stream.c 's/else if (c == 0x15) while (t->llen) rub(t);/else if (c == 0x15) rub(t);/'
mutant "the output of the slave: no CR"          exec/stream.c 's/if (crlf \&\& c == .\\n.) { ring_put(\&t->out, .\\r.); room--; }/(void)0;/'
mutant "Ctrl+C: no signal"                        exec/stream.c 's/^\t\tif (fg_alive(t)) mv_signal(t->fg, MV_SIG_BREAK);$/\t\t(void)0;/'
mutant "the master closed: no signal"             exec/stream.c 's/if (e->side == S_MASTER \&\& !t->masters \&\& fg_alive(t))/if (0)/'
mutant "no MV_SIG_WINCH"                          exec/stream.c 's/if (fg_alive(t)) mv_signal(t->fg, MV_SIG_WINCH);/(void)0;/'
mutant "the slave sets the size too"              exec/stream.c 's/if (t \&\& side == S_MASTER) {/if (t) {/'
mutant "canonical off: the edited line lost"      exec/stream.c 's/for (uint16_t i = 0; i < t->llen; i++) if (!ring_put(\&t->in, t->line\[i\])) __mv_pty_dropped++;/(void)0;/'
mutant "poll: a line being edited ready"          exec/stream.c 's/? t->rn != 0 :/? (t->rn != 0 || t->llen) :/'
mutant "the master reads 0 with slaves open"      exec/stream.c 's/if (k || !t->slaves) {/if (1) {/'
mutant "the block of the terminal never freed"   exec/stream.c 's/^\t\tmv_free(t->in.buf);/\t\t(void)0;/'
mutant "the child adopts no terminal"             exec/stream.c 's/if (obj >= NPIPE) return pty_adopt(/if (0) return pty_adopt(/'
mutant "isatty of the slave 0"                    exec/fd.c 's/if (is_str(fd)) return __mv_stream_isatty(fd);/if (is_str(fd)) return 0;/'
mutant "echo without CRLF"                        exec/stream.c 's/int crlf = c == .\\n. \&\& (t->mode \& MV_TTY_CRLF);/int crlf = 0;/'
# not a mutant (2026-12-06): "Ctrl+C at the wait's end lost" (wait_now's second mv_wait) matters only when MV_SIG_BREAK
# comes in the very tick a timed wait ends; signal and wake are otherwise given together under forbid. It was caught
# by a chance of timing, lost when the kernel image grew (locale, О5.7): no test can aim at that tick.
echo "o5pty: $n mutations of the terminals caught"
