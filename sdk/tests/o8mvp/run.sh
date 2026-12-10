#!/bin/bash
# О8.1 o8mvp: os/gfx/mvp.c on the PC against the packer (tests/o8mvp/mvptest.c, ASan), then the same against broken
# sources of mvp.c (each must fail).   run.sh <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
B=$1
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
for p in Boot Boot-flower Wallpaper; do
	python3 -c "import sys; sys.path.insert(0, '$SDK/tools'); import mvp; open('$T/$p.raw', 'wb').write(mvp.unpack(open('$SDK/os/pics/$p.mvp', 'rb').read()).astype('>u2').tobytes())"
done
python3 -c "
import sys; sys.path.insert(0, '$SDK/tools'); import mvp
px = mvp.unpack(open('$SDK/os/pics/Boot.mvp', 'rb').read())[100:148, 360:424]   # a piece of the portrait and the waves
open('$T/small.mvp', 'wb').write(mvp.pack(px)); open('$T/small.raw', 'wb').write(px.astype('>u2').tobytes())"
passes() {   # $1 = mvp.c
	gcc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror -I"$SDK/os/gfx" \
		-o "$T/t" "$HERE/mvptest.c" "$1" 2> "$T/cc.txt" || { cat "$T/cc.txt"; return 2; }
	"$T/t" "$T/small.mvp" "$T/small.raw" fuzz > "$T/out_0small.txt" 2>&1 || return 1
	for p in Boot Boot-flower Wallpaper; do "$T/t" "$SDK/os/pics/$p.mvp" "$T/$p.raw" > "$T/out_$p.txt" 2>&1 || return 1; done
}
passes "$SDK/os/gfx/mvp.c" || { cat "$T"/out_*.txt | tail -30; echo "o8mvp: FAILED"; exit 1; }
cat "$T"/out_*.txt | sed "s|$SDK/os/pics/||; s|$T/||"
[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = file under os/, $3 = sed script
	mut_gate "$SDK/os/$2" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$SDK/os/$2" > "$T/m.c"
	cmp -s "$SDK/os/$2" "$T/m.c" && { echo "o8mvp: mutation '$1' changed nothing"; exit 1; }
	if passes "$T/m.c" > /dev/null 2>&1; then echo "o8mvp: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "no check of a literal past the picture"   gfx/mvp.c 's/if (left < k || total - done < k) return -1;/if (left < k) return -1;/'
mutant "no check of a literal past the stream"    gfx/mvp.c 's/if (left < k || total - done < k) return -1;/if (total - done < k) return -1;/'
mutant "no check of a copy past the stream"       gfx/mvp.c 's/if (!left) return -1;//'
mutant "no check of a copy before the start"      gfx/mvp.c 's/if (d > done || total - done < k) return -1;/if (total - done < k) return -1;/'
mutant "no check of a copy past the picture"      gfx/mvp.c 's/if (d > done || total - done < k) return -1;/if (d > done) return -1;/'
mutant "the distance one short"                   gfx/mvp.c 's/uint32_t d = (uint32_t)RD(s) + 1;/uint32_t d = (uint32_t)RD(s);/'
mutant "a copy one pixel short"                   gfx/mvp.c 's/uint32_t k = (t \& 0x7FFF) + 2;/uint32_t k = (t \& 0x7FFF) + 1;/'
mutant "no sum"                                   gfx/mvp.c 's/if (sum != be32(f + 12)) return -1;//'
mutant "a short picture taken"                    gfx/mvp.c 's/return done == total ? 0 : -1;/return 0;/'
mutant "not MVP1 taken"                           gfx/mvp.c "s/f\[3\] != '1'/f[3] == 0/"
echo "o8mvp: $n mutants caught"
