#!/bin/bash
# О9.8 make mutants: the files changed against master (committed on the branch, not committed, new), absolute
# paths, a line each, into $1. An empty list or a change of what runs every mutant (src/emu, tests/mutgate.sh)
# prints why; mutlist.sh then exits 2 for "all" (the emulator) or 3 for "none".
set -e
OUT=${1:?}
ROOT=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$ROOT"
base=$(git merge-base master HEAD)
{ git diff --name-only "$base"; git ls-files --others --exclude-standard; } | sort -u | sed "s|^|$ROOT/|" > "$OUT"
if grep -q "^$ROOT/src/emu/\|^$ROOT/sdk/tests/mutgate.sh$" "$OUT"; then
	echo "mutants: the emulator or tests/mutgate.sh changed: all mutants"; exit 2
fi
[ -s "$OUT" ] || { echo "mutants: nothing changed against master: no mutants run (make mutants MUT_ALL=1: all)"; exit 3; }
echo "mutants: $(wc -l < "$OUT") files changed against master: their mutants (a test's own files changed: all of its)"
