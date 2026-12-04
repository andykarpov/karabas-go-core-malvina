#!/bin/bash
# О2: tools/libcsort.py must refuse a table that breaks the rules. Each case runs it on a changed copy
# of os/libc/table.txt (the real objects of the c build) and must fail naming what is wrong:
#   no struct8 line         div / ldiv return a struct by value (rule 2)
#   no complex rule         cexp takes and returns complex by value
#   no fopencookie rule     a struct argument by value (typedef'd: cookie_io_functions_t)
#   a rule matching nothing
#   no hsearch_r rule       struct entry by value
#   libcsort_check.sh <the make command line of the real c.def: its arguments after the script>
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
trap 'rm -rf -- "${T:?}"' EXIT
RULES=$SDK/os/libc/table.txt
n=0
refused() {   # $1 = what, $2 = sed script on table.txt, $3 = what the error must name
	sed "$2" "$RULES" > "$T/table.txt"
	cmp -s "$RULES" "$T/table.txt" && { echo "libcsort check: '$1' changed nothing"; exit 1; }
	if python3 "$SDK/tools/libcsort.py" --def "$T/c.def" --rules "$T/table.txt" "${ARGS[@]}" > "$T/out.txt" 2>&1; then
		echo "libcsort check: '$1' was accepted"; exit 1
	fi
	grep -q "$3" "$T/out.txt" || { cat "$T/out.txt"; echo "libcsort check: '$1': no '$3'"; exit 1; }
	n=$((n + 1))
}
ARGS=("$@")
set --
refused "no struct8 line" '/^struct8 /d' '^libcsort: div: a struct result by value'
refused "no complex rule" '/^out decl:complex /d' '^libcsort: cexp: a struct'
refused "no fopencookie rule" '/^out fopencookie /d' '^libcsort: fopencookie: a struct argument by value'
refused "a rule matching nothing" '$a out no_such_function_anywhere test' 'rule "out no_such_function_anywhere" matches nothing'
refused "no hsearch_r rule" '/^out hsearch_r /d' '^libcsort: hsearch_r: a struct argument by value'
echo "libcsort check: $n broken tables refused"
