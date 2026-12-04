#!/bin/bash
# О2: what a program takes from the OS, and how.
#   - the helpers compilers call (libgcc, vbcc's os/libc/vbcc_rt.S) are slots of c: with their import
#     symbols gone, lt (gcc) and ltv (vbcc) must fail to link - a program has no copy to fall back on
#   - only a 32-bit absolute reference can be bound to an import: mkmvx2 refuses a PC-relative one
#     (bsr.w, lea (pc)), which ld would resolve silently against the import symbol's 0
#   importcheck.sh "<ld + flags>" <o2proc build dir> <o2 build dir> <kernel build dir> <cross>
set -e
LDCMD=$1; OP=$2; O2=$3; KB=$4; CROSS=$5
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
trap 'rm -rf -- "${T:?}"' EXIT
n=0
# the c imports without the helpers (their names: the report of tools/libcsort.py)
sed -n '/^== helpers/,$p' "$O2/c.def.txt" | sed -n 's/^\([A-Za-z0-9_]*\): .*/\1/p' > "$T/helpers.txt"
[ "$(wc -l < "$T/helpers.txt")" -gt 100 ] || { echo "importcheck: no helpers in $O2/c.def.txt"; exit 1; }
awk 'NR == FNR { h[$1] = 1; next } !($1 in h)' "$T/helpers.txt" "$O2/c_imports.ld" > "$T/c_imports.ld"
nolink() {   # $1 = program, $2 = its static part, $3 = what the error must name
	if $LDCMD -o "$T/$1.elf" "$OP/crt0.o" "$OP/$1.o" "$O2/$2" "$T/c_imports.ld" "$KB/exec_imports.ld" "$KB/dos_imports.ld" > "$T/out.txt" 2>&1; then
		echo "importcheck: $1 links without the helpers of c"; exit 1
	fi
	grep -q "$3" "$T/out.txt" || { cat "$T/out.txt"; echo "importcheck: $1: no '$3'"; exit 1; }
	n=$((n + 1))
}
nolink lt libcstatic.a "undefined reference to \`__[a-z]*di3'"
nolink ltv libcstaticv.a "undefined reference to \`_ieee"
refused() {  # $1 = what, $2 = the instruction, $3 = the relocation type mkmvx2 must name
	printf '\t.text\n\t.global _start\n_start:\t%s\n\trts\n' "$2" > "$T/p.S"
	"${CROSS}gcc" -m68000 -c -o "$T/p.o" "$T/p.S"
	$LDCMD -o "$T/p.elf" "$T/p.o" "$O2/c_imports.ld"
	if python3 "$SDK/tools/mkmvx2.py" "$T/p.elf" "$T/p.mvx" --imp "$O2/c.imp" --cross "$CROSS" > "$T/out.txt" 2>&1; then
		echo "importcheck: '$1' accepted"; exit 1
	fi
	grep -q "$3 to the import strlen (only 32-bit absolute" "$T/out.txt" || { cat "$T/out.txt"; echo "importcheck: '$1': no '$3'"; exit 1; }
	n=$((n + 1))
}
refused "bsr.w to an import" "bsr.w strlen" R_68K_PC16
refused "lea (pc) of an import" "lea strlen(%pc),%a0" R_68K_PC16
echo "importcheck: $n refused (no helper copy in programs, PC-relative imports)"
