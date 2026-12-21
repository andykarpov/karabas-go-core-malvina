# О9.8: which mutants run, for every tests/*/ script with mutants (sourced; mut_gate before a mutant's sed).
#   MUTANTS not 1         none (make check, make <test>: the checks only)
#   MUT_CHANGED=FILE      only the mutants of the files listed in FILE (absolute paths, a line each; make mutants: the
#                         files changed against master), all of them when the test's own directory is among them
#   MUTANTS=1 alone       all (make mutants MUT_ALL=1; MUTANTS=1 make <test>: that test's)
# mut_gate SOURCE: 0 run the mutant of SOURCE, 1 skip it
MUT_TEST_DIR=$(cd "$(dirname "$0")" && pwd)
# A skip says so once per script ("... 0 mutants caught" alone would read as a pass).
MUT_SAID=
mut_skip() {
	[ -n "$MUT_SAID" ] || echo "$(basename "$MUT_TEST_DIR")/$(basename "$0"): $1"
	MUT_SAID=1
	return 1
}
mut_gate() {
	[ "${MUTANTS:-0}" != 1 ] && { mut_skip "mutants off (make check; make mutants runs them)"; return 1; }
	[ -z "${MUT_CHANGED:-}" ] && return 0
	grep -q -- "^$MUT_TEST_DIR/" "$MUT_CHANGED" && return 0
	grep -qxF -- "$(realpath -m -- "$1")" "$MUT_CHANGED" && return 0
	mut_skip "mutants of the files unchanged against master skipped"
}
