#!/bin/bash
# О31 o31start: the starter (os/start/start.c) after the boot ROM on the emulator: startcheck.py. Then mutants.
#   run.sh <build/sdk/start> <emulator> <loader.rom>
set -e
. "$(dirname "$0")/../mutgate.sh"
HERE=$(cd "$(dirname "$0")" && pwd); SDK=$HERE/../..
O=$(realpath "$1"); EMU=$(realpath "$2"); ROM=$(realpath "$3")
SRC=$SDK/os/start/start.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
check() { mkdir "$2"; python3 -B "$HERE/startcheck.py" "$O" "$1" "$EMU" "$ROM" "$SDK/os/pics/Boot.mvp" "$2" > "$2/log" 2>&1; }
check "$O/start.mvx" "$T/ok" || { cat "$T/ok/log"; mkdir -p "$O/fail"; cp "$T"/ok/*/out.txt "$O/fail/" 2>/dev/null; echo "o31start: FAILED"; exit 1; }
tail -1 "$T/ok/log"
cp "$T/ok/fell/shot.png" "$O/fell_ru.png"; cp "$T/ok/fellen/shot.png" "$O/fell_en.png"
cmp "$O/fell_ru.png" "$T/ok/langcard/shot.png" || { echo "o31start: the card's language is not used"; exit 1; }
for k in ru en; do
	[ -n "$O31_UPDATE" ] && { mkdir -p "$HERE/ref"; cp "$O/fell_$k.png" "$HERE/ref/"; }
	cmp "$HERE/ref/fell_$k.png" "$O/fell_$k.png" || { echo "o31start: FAILED: the frame fell_$k (O31_UPDATE=1 after a look: $O/fell_$k.png)"; exit 1; }
done
[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script
	mut_gate "$SRC" || return 0
	n=$((n + 1))
	local d=$T/m$n
	sed "$2" "$SRC" > "$d.c"
	cmp -s "$SRC" "$d.c" && { echo "o31start: mutation '$1' changed nothing"; exit 1; }
	make -s -C "$SDK" start-mut STM_SRC="$d.c" STM_OUT="$d" > "$d.txt" 2>&1 || { cat "$d.txt"; echo "o31start: mutation '$1' does not build"; exit 1; }
	if check "$d.mvx" "$d"; then echo "o31start: mutation '$1' NOT caught"; exit 1; fi
}
mutant "the mark not written" 's/ && !state_put(SYS_TRY)) r = 0;/) r = 1;/'
mutant "a system that did not come up tried again" 's/if (sys == st.slot && (fell || st.phase == SYS_BAD)) sys = prev;//'
mutant "SYS_BAD not written" 's/(void)state_put(SYS_BAD);//'
mutant "safe mode starts the card's" 's/if (state_at && !safe)/if (state_at)/'
mutant "F8 while a kernel is read: not seen" 's/if (sys) ok = -1;//'
mutant "an older system over a newer image" 's/v_slot\[k\].ver > v_img.ver && //'
mutant "another image" 's/ && v_slot\[k\].base == v_img.ver//'
mutant "a cut kernel" 's/ && f_size(&fil) >= 32 + size//; s/|| got != k) ok = 0/) ok = 0/'
mutant "a kernel over the starter" 's/at + size <= (uint32_t)__start_at && //'
mutant "the state's sum" 's/ && sys_ok(&st))/)/'
[ $n = 0 ] || echo "o31start: $n mutants caught"
