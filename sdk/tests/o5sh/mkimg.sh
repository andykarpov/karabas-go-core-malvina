#!/bin/bash
# О5.5 o5sh: the FAT16 image: /System/Bin/sh.mvx and tool.mvx under the names of its programs, /g, the scripts
#   mkimg.sh <image> <sh.mvx> <tool.mvx>
set -e
IMG=$1; SHX=$2; TOOL=$3
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O5SH "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System ::System/Bin ::g
mcopy -i "$IMG" "$SHX" ::System/Bin/sh.mvx
for p in cat wc spin stubborn code env1 yes showargs; do mcopy -i "$IMG" "$TOOL" "::System/Bin/$p.mvx"; done
: > "$T/empty.txt"
printf 'a\n' > "$T/a.txt"; printf 'b\n' > "$T/b.txt"; printf 'h\n' > "$T/.hidden"
mcopy -i "$IMG" "$T/a.txt" "$T/b.txt" "$T/.hidden" ::g
mcopy -i "$IMG" "$T/empty.txt" ::empty.txt
cat > "$T/s.sh" <<'S'
# a script
echo start $1
for a in "$@"; do
	echo "[$a]"
done
if [ $# = 2 ]; then echo two; fi
exit 4
echo never
S
printf 'LIBVAR=set\n' > "$T/lib.sh"
# source in source to the limit (8), the deepest with if in if 15 times
cat > "$T/r.sh" <<'S'
if [ "$1" != xxxxxxx ]; then
	. /disk/r.sh "x$1"
	echo "back $1"
else
S
for i in $(seq 15); do echo "if true; then" >> "$T/r.sh"; done
echo '. /disk/r.sh deeper; echo "deep $?"' >> "$T/r.sh"
for i in $(seq 15); do echo "fi" >> "$T/r.sh"; done
echo fi >> "$T/r.sh"
mcopy -i "$IMG" "$T/s.sh" "$T/lib.sh" "$T/r.sh" ::
# scripts run by name: #! and a name without .mvx in PATH, none (sh), a missing interpreter
printf '#!/disk/System/Bin/sh\r\necho hello $1 $#\n' > "$T/hello"
printf 'echo plain $1\n' > "$T/plain.sh"
printf '#!/nope\necho never\n' > "$T/badint"
mcopy -i "$IMG" "$T/hello" ::System/Bin/hello
printf '\000\001\002echo no\n' > "$T/bin.dat"
mcopy -i "$IMG" "$T/plain.sh" "$T/badint" "$T/bin.dat" ::
for i in $(seq 100); do echo "x=$i  # line $i of a script, assignments only"; done > "$T/long.sh"; echo 'echo $x' >> "$T/long.sh"
mcopy -i "$IMG" "$T/long.sh" ::
fsck.fat -n "$IMG" >/dev/null
