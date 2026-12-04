# О2 o2proc: what a pass is (sourced by run.sh and libc_mutants.sh; $EMU, $OP set): exactly one
# "O2PROC END 0 WRONG", "KERNEL HALT 0", the three crashes the test makes, no PANIC, no refused mv_free,
# nothing lost on the console, the lines of the sio programs.
passes() {   # $1 = .mvx
	timeout 120 "$EMU" --load "$1" --frames 900 --quiet --debug-fifo 8 > "$OP/run_out.txt" 2>&1 || true
	local o=$OP/run_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:' "$o" && [ "$(grep -c '^O2PROC END' "$o")" = 1 ] && grep -qx 'O2PROC END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& grep -q "^CRASH task .* 'argsv': illegal instruction (vector 4)" "$o" \
		&& grep -q "^CRASH task .* 'needbad': illegal instruction (vector 4)" "$o" \
		&& grep -q "^CRASH task .* 'needslow': illegal instruction (vector 4)" "$o" && ! grep -q 'PANIC\|mv_free:' "$o" \
		&& ! grep -q 'foreign task' "$o" && sio_lines "$o"
}
sio_lines() {   # the console lines of tests/o2proc/sio.c (gcc: A B P R, vbcc: C D Q S): whole, each once
	local t
	for t in A B C D; do [ "$(grep -cx "${t}1 ${t}2" "$1")" = 1 ] || return 1; done
	for t in P Q R S; do
		# the flush at exit sends "T: no newline" with no newline: other text may follow on its line
		[ "$(grep -o "$t: no newline" "$1" | wc -l)" = 1 ] && [ "$(grep -o "\[atexit $t\]" "$1" | wc -l)" = 1 ] || return 1
	done
}

