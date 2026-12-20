#!/bin/bash
# О2 loadtest (PC, seconds): the MVX2 converter (tools/mkmvx2.py) + loader (os/exec/mvx2load.c).
#  1. golden: the linktest program (gcc + vbcc) and its library -> MVX2 -> loaded at two bases =
#     what bind.py (the О0 prototype, run in the emulator by linktest) makes, byte for byte;
#  2. damaged files: each must give an error (AddressSanitizer: no access out of bounds);
#  3. 20000 random corruptions of the header and tables: never a crash, never a read past the file.
#   loadtest.sh <linktest dir> <out dir> <cross prefix> <libgcc.a>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
LT=$1; O=$2; CROSS=$3; LIBGCC=$4
HERE=$(cd "$(dirname "$0")" && pwd); SDK=$HERE/../..
mkdir -p "$O"
gcc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror -I"$SDK/os/exec" \
	-o "$O/loadhost" "$HERE/loadhost.c" "$SDK/os/exec/mvx2load.c"
# the library linked by the OS script (bss after the image, __bss_start), the program as linktest has it
${CROSS}ld -T "$SDK/ld/os_mvx2.ld" --emit-relocs --build-id=none --no-warn-rwx-segments -z noexecstack -e 0 \
	-o "$O/demo_lib.elf" "$LT/demo_table.o" "$LT/demo_lib.o" "$LIBGCC"
python3 "$SDK/tools/mkmvx2.py" "$O/demo_lib.elf" "$O/demo.mvx" --lib 250 --cross "$CROSS" >/dev/null
python3 "$SDK/tools/mkmvx2.py" "$LT/prog.elf" "$O/prog.mvx" --imp "$LT/demo.imp" --cross "$CROSS" >/dev/null
fail() { echo "loadtest: $*"; exit 1; }
# 0. TLS data of its own: refused (only the c library has a TLS block, --tls)
printf '__thread int own_tls = 5;\nint get(void) { return own_tls; }\nint _start(void) { return get(); }\n' > "$O/tls_prog.c"
${CROSS}gcc -m68000 -O1 -ftls-model=local-exec -c -o "$O/tls_prog.o" "$O/tls_prog.c"
${CROSS}ld -T "$SDK/ld/os_mvx2.ld" --emit-relocs --build-id=none --no-warn-rwx-segments -z noexecstack -o "$O/tls_prog.elf" "$O/tls_prog.o" --defsym __m68k_read_tp=0 2>/dev/null \
	|| fail "the TLS program does not link"
python3 "$SDK/tools/mkmvx2.py" "$O/tls_prog.elf" "$O/tls_prog.mvx" --cross "$CROSS" >/dev/null 2>&1 && fail "a program with TLS data of its own was accepted"
python3 "$SDK/tools/mkmvx2.py" "$O/tls_prog.elf" "$O/tls_prog.mvx" --tls --cross "$CROSS" >/dev/null || fail "--tls refused"
# 1. golden
for base in 0x10000 0x23400; do
	msg=$(python3 "$SDK/tools/bind.py" "$LT/prog.elf" "$O/demo_lib.elf" "$LT/demo.imp" "$O/ref.mvx" --base $base --cross "$CROSS")
	lbase=$(echo "$msg" | sed -n 's/.*library at \([0-9A-F]*\).*/0x\1/p')
	"$O/loadhost" "$O/demo.mvx" $lbase "$O/prog.mvx" $base "$O" > /dev/null || fail "golden load at $base failed"
	python3 - "$O/ref.mvx" "$O/prog.bin" "$O/lib.bin" $base $lbase <<'PY' || fail "golden at $base differs from bind.py"
import sys
ref = open(sys.argv[1], 'rb').read()[32:]
p, l = open(sys.argv[2], 'rb').read(), open(sys.argv[3], 'rb').read()
base, lbase = int(sys.argv[4], 0), int(sys.argv[5], 0)
lo = lbase - base
pl = len(p) if len(p) <= lo else lo
assert ref[:pl] == p[:pl] and p[pl:].strip(b'\0') == b'', 'program'
assert ref[lo:lo + len(l)] == l, 'library'
PY
done
# 1a. requires (О28, OS-API 96): the highest slot used, not the library's last: a newer library with one more call changes nothing
{ cat "$LT/demo.imp"; echo "__imp_demo_newer 250 4000"; } > "$O/newer.imp"
python3 "$SDK/tools/mkmvx2.py" "$LT/prog.elf" "$O/prog_newer.mvx" --name prog --imp "$O/newer.imp" --cross "$CROSS" >/dev/null
cmp -s "$O/prog.mvx" "$O/prog_newer.mvx" || fail "a slot that the program does not use changes it"
python3 - "$O/prog.mvx" <<'PY' || fail "requires: not the highest slots used"
import struct, sys
P = open(sys.argv[1], 'rb').read()
h = struct.unpack('>IHHIIIIIIIIIHBBII2I', P[:64])
at = 64 + h[4] + 4 * h[8]
top = {}
for k in range(h[9]):
    _, lid, _, slot = struct.unpack_from('>IBBH', P, at + 8 * k)
    top[lid] = max(top.get(lid, 0), slot)
at += 8 * h[9]
assert h[10] and {lid: n for lid, _, n in (struct.unpack_from('>BBH', P, at + 4 * k) for k in range(h[10]))} == top
PY
# 1b. --icon: after the strings, the 48 x 48 of an exact picture as it is (each channel >> 4), the 40 x 40 after it
python3 - "$O/icon.png" <<'PY'
import sys
from PIL import Image
im = Image.new('RGBA', (48, 48))
im.putdata([(x * 5, y * 5, (x ^ y) * 4, 255 if (x + y) % 7 else 0x80) for y in range(48) for x in range(48)])
im.save(sys.argv[1])
PY
python3 "$SDK/tools/mkmvx2.py" "$LT/prog.elf" "$O/prog_icon.mvx" --name prog --imp "$LT/demo.imp" --icon "$O/icon.png" --cross "$CROSS" >/dev/null
"$O/loadhost" --one "$O/demo.mvx" "$O/prog_icon.mvx" | grep -qx 0 || fail "a program with an icon refused"
python3 - "$O/prog.mvx" "$O/prog_icon.mvx" "$O/icon.png" <<'PY' || fail "--icon: not where / what it should be"
import struct, sys
from PIL import Image
P, Q = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
at = struct.unpack_from('>I', Q, 56)[0]
assert at == len(P) and Q[64:at] == P[64:] and len(Q) == at + 48 * 48 * 2 + 40 * 40 * 2, 'place'
px = list(Image.open(sys.argv[3]).convert('RGBA').getdata())
want = b''.join(struct.pack('>H', (a >> 4) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | b >> 4) for r, g, b, a in px)
assert Q[at:at + 4608] == want, '48 x 48'
PY
# 2 + 3. damaged files
python3 - "$O/prog.mvx" "$O/demo.mvx" "$O/loadhost" "$O" <<'PY' || fail "damaged files"
import struct, subprocess, sys, random
prog, lib, host, out = sys.argv[1:5]
P = open(prog, 'rb').read()
h = list(struct.unpack('>IHHIIIIIIIIIHBBII2I', P[:64]))
isz, nrel, nimp, nreq = h[4], h[8], h[9], h[10]
R, I, Q = 64 + isz, 64 + isz + 4 * nrel, 64 + isz + 4 * nrel + 8 * nimp
ICON = 48 * 48 * 2 + 40 * 40 * 2
def run(data):
    open(out + '/bad.mvx', 'wb').write(data)
    r = subprocess.run([host, '--one', lib, out + '/bad.mvx'], capture_output=True, text=True)
    if r.returncode or 'ERROR' in r.stderr or 'runtime error' in r.stderr:
        print(r.stderr[-2000:]); sys.exit('loader crashed / out of bounds')
    return int(r.stdout)
def hdr(kw):
    x = list(h)
    for k, v in kw.items(): x[k] = v
    return struct.pack('>IHHIIIIIIIIIHBBII2I', *x)
def word(data, off, v): return data[:off] + struct.pack('>I', v) + data[off + 4:]
def half(data, off, v): return data[:off] + struct.pack('>H', v) + data[off + 2:]
assert run(P) == 0
cases = {
    'truncated by one byte': P[:-1 - h[11]] if h[11] else P[:-1],
    'the header only': P[:64],
    'wrong magic': b'MVX1' + P[4:],
    'image larger than the file': hdr({4: len(P)}) + P[64:],
    'odd image size': hdr({4: isz + 2}) + P[64:],
    'relocations past the end': hdr({8: nrel + 1000}) + P[64:],
    'imports past the end': hdr({9: 0x40000000}) + P[64:],
    'requires past the end': hdr({10: 0xFFFFFFFF}) + P[64:],
    'odd entry': hdr({7: h[7] | 1}) + P[64:],
    'entry past the image': hdr({7: isz}) + P[64:],
    'odd relocation': word(P, R, struct.unpack_from('>I', P, R)[0] | 1),
    'relocation past the image': word(P, R + 4 * (nrel - 1), isz - 2),
    'relocations not ascending': word(P, R + 4, 0) if nrel > 1 else word(P, R, isz),
    'odd import site': word(P, I, struct.unpack_from('>I', P, I)[0] | 1),
    'import site past the image': word(P, I, isz),
    'import slot 0': half(P, I + 6, 0),
    'import slot beyond the library': half(P, I + 6, 9999),
    'import of an empty slot': half(P, I + 6, 8),
    'import of a library not required': P[:I + 4] + bytes([7]) + P[I + 5:],
    'required library missing': P[:Q] + bytes([7]) + P[Q + 1:],
    'too few slots in the library': half(P, Q + 2, 9999),
    # the icon (correction 52): even, after the strings, whole in the file
    'icon odd': hdr({17: len(P) + 1}) + P[64:] + bytes(1 + ICON),
    'icon inside the strings': hdr({17: len(P) - 4}) + P[64:] + bytes(ICON),
    'icon past the end': hdr({17: len(P) + 2}) + P[64:] + bytes(ICON),
    'icon at 0xFFFFFFFE': hdr({17: 0xFFFFFFFE}) + P[64:] + bytes(ICON),
}
assert run(hdr({17: len(P)}) + P[64:] + bytes(ICON)) == 0, 'a right icon refused'
assert run(hdr({17: len(P) + 2}) + P[64:] + bytes(2 + ICON)) == 0, 'a right icon (2 bytes later) refused'
bad = [n for n, d in cases.items() if run(d) >= 0]
if bad: sys.exit('accepted: ' + ', '.join(bad))
r = subprocess.run([host, '--fuzz', lib, prog, '20000'], capture_output=True, text=True)
if r.returncode or 'ERROR' in r.stderr or 'runtime error' in r.stderr:
    print(r.stderr[-2000:]); sys.exit('fuzz: loader crashed / out of bounds')
print(f'{len(cases)} damaged files refused, 20000 random ones: no crash ({r.stdout.split()[1]} still loadable)')
PY
# 4. the test must catch a wrong loader: each mutation of mvx2load.c must fail one of the parts above
[ -n "$LOADTEST_MUTANT" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed expression
	M=$O/ldmut; mkdir -p "$M"; cp "$SDK/os/exec/mvx2load.h" "$M/"
	mut_gate "$SDK/os/exec/mvx2load.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$SDK/os/exec/mvx2load.c" > "$M/mvx2load.c"
	cmp -s "$SDK/os/exec/mvx2load.c" "$M/mvx2load.c" && fail "mutation '$1' changed nothing"
	n=$((n + 1))
	mkdir -p "$M/sdk/os/exec" "$M/sdk/os/include/os" "$M/sdk/tests/o2" "$M/sdk/tools" "$M/sdk/ld"
	cp "$SDK/os/include/os/mvx2.h" "$M/sdk/os/include/os/"
	cp "$M/mvx2load.c" "$M/mvx2load.h" "$M/sdk/os/exec/"; cp "$HERE"/* "$M/sdk/tests/o2/"
	cp "$SDK/tests/mutgate.sh" "$M/sdk/tests/"   # О9.8: the copy's loadtest.sh sources it
	cp "$SDK"/tools/*.py "$M/sdk/tools/"; cp "$SDK/ld/os_mvx2.ld" "$M/sdk/ld/"
	if LOADTEST_MUTANT=1 "$M/sdk/tests/o2/loadtest.sh" "$LT" "$M/out" "$CROSS" "$LIBGCC" > /dev/null 2>&1; then fail "mutation '$1' passed"; fi
}
mutant "relocation bound" 's/(r \& 1) || r > isz - 4 ||/(r \& 1) ||/'
mutant "import site bound" 's/if ((site \& 1) || site > isz - 4) return MVX2_EFORMAT;//'
mutant "addend dropped" 's/be16(e + 6)) + be32(w));/be16(e + 6)));/'
mutant "relocation by 0" 's/put32(w, be32(w) + base);/put32(w, be32(w));/'
mutant "requires not checked" 's/if (!l || l->nslots < be16(req + 4 \* i + 2)) return MVX2_ENOLIB;//'
mutant "icon past the file" 's/icon < end || len < MVX2_ICON_BYTES || icon > len - MVX2_ICON_BYTES/icon < end/'
mutant "icon in the strings" 's/(icon \& 1) || icon < end ||/(icon \& 1) ||/'
echo "loadtest: golden at 2 bases = bind.py; damaged files refused (the icon too), ASan clean; $n mutations of the loader caught"
