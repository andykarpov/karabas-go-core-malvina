#!/bin/bash
# О19 o19llm: Malvina Code's model (apps/mcode/llm.c).
#   run.sh <build dir> <emulator> [--update]
# 1. host (LLM_CHECK: every accumulator against int64, ASan / UBSan) = tests/o19llm/ref.txt; 2. the emulator (68000,
# gcc -O2) = the host byte for byte; 3. the token ids = sdk/llm/bpe.py's (tok.json); 4. the shipped model
# (sdk/llm/code.mvl) on prompts.txt (long, odd, out of the corpus; greedy and sampled) under int64 checks and ASan =
# ref-code.txt; the file cut short anywhere: an error, no overflow; 5. mutants of llm.c: each must change the output.
set -e
O19=$1; EMU=$2
HERE=$(cd "$(dirname "$0")" && pwd); SDK=$(cd "$HERE/../.." && pwd)
cd "$SDK"
"$O19/llmtest_host" > "$O19/host.txt"
if [ "$3" = --update ]; then cp "$O19/host.txt" "$HERE/ref.txt"; echo "o19llm: ref.txt updated"; fi
fail() { echo "o19llm: FAILED: $*"; exit 1; }
cmp -s "$O19/host.txt" "$HERE/ref.txt" || { diff "$HERE/ref.txt" "$O19/host.txt" | head; fail "the host is not ref.txt"; }
timeout 300 "$EMU" --load "$O19/llmtest.mvx" --frames 100000 --quiet > "$O19/emu.txt" || true
cmp -s "$O19/host.txt" "$O19/emu.txt" || { diff "$O19/host.txt" "$O19/emu.txt" | head; fail "the emulator is not the host"; }
python3 - "$O19/host.txt" "$HERE/llmtest.c" "$SDK/llm/tok.json" <<'EOF' || fail "token ids are not bpe.py's"
import json, re, sys
sys.path.insert(0, 'llm')
import bpe
t = bpe.Tok(json.load(open(sys.argv[3], encoding='utf-8')))
src = open(sys.argv[2], encoding='utf-8').read()
qs = [bytes(x, 'utf-8').decode('unicode_escape').encode('latin-1').decode('utf-8')
      for x in re.findall(r'^\t"((?:[^"\\]|\\.)*)",$', src, re.M)]
got = [list(map(int, l.split(':')[1].split())) for l in open(sys.argv[1], encoding='utf-8') if re.match(r'q\d+:', l)]
assert len(qs) == len(got) == 4, (len(qs), len(got))
for q, g in zip(qs, got):
    if t.encode(q) != g: sys.exit('%r: %s != %s' % (q, t.encode(q), g))
EOF
gcc -O1 -g -DLLM_CHECK -fsanitize=address,undefined -fno-sanitize-recover=all -iquote apps/mcode -o "$O19/llmhost_asan" \
	tests/o19llm/llmhost.c apps/mcode/llm.c apps/mcode/local.c -lm
while IFS= read -r q; do
	echo "> $q"
	"$O19/llmhost_asan" llm/code.mvl ask "$q" 0 || fail "code.mvl: '$q'"
	"$O19/llmhost_asan" llm/code.mvl ask "$q" 205 7 || fail "code.mvl: '$q' sampled"
done < "$HERE/prompts.txt" > "$O19/code.txt"
if [ "$3" = --update ]; then cp "$O19/code.txt" "$HERE/ref-code.txt"; fi
cmp -s "$O19/code.txt" "$HERE/ref-code.txt" || { diff "$HERE/ref-code.txt" "$O19/code.txt" | head; fail "code.mvl: not ref-code.txt"; }
size=$(stat -c %s llm/code.mvl)
for n in 0 3 20 700 5000 60000 300000 $((size - 1)); do
	head -c "$n" llm/code.mvl > "$O19/cut.mvl"
	"$O19/llmhost_asan" "$O19/cut.mvl" enc hi > /dev/null 2> "$O19/cut.txt" && fail "code.mvl cut to $n bytes: taken"
	grep -q '^llm_init: -' "$O19/cut.txt" && ! grep -q 'Sanitizer' "$O19/cut.txt" || { cat "$O19/cut.txt"; fail "code.mvl cut to $n bytes"; }
done
n=0; caught=0
mutant() {   # $1 = what, $2 = sed script on llm.c
	T=$(mktemp -d)
	sed "$2" apps/mcode/llm.c > "$T/llm.c"
	if cmp -s apps/mcode/llm.c "$T/llm.c"; then rm -r -- "${T:?}"; fail "mutant '$1' did not apply"; fi
	cp apps/mcode/llm.h "$T/"
	gcc -DHOST -O1 -iquote "$T" -DMODEL='"tests/o19llm/tiny.mvl"' -o "$T/t" tests/o19llm/llmtest.c "$T/llm.c" tests/o19llm/blob.S 2> /dev/null \
		|| { rm -r -- "${T:?}"; fail "mutant '$1' not built"; }
	n=$((n + 1))
	if timeout 20 "$T/t" > "$T/out.txt" 2> /dev/null && cmp -s "$T/out.txt" "$HERE/ref.txt"; then echo "o19llm: mutant not caught: $1"
	else caught=$((caught + 1)); fi
	rm -r -- "${T:?}"
}
mutant "RoPE: the sign of sin"           's/ra = (a \* c\[i\] - b \* s\[i\]) >> 14/ra = (a * c[i] + b * s[i]) >> 14/'
mutant "RMSNorm: no gain"                's/m->a32\[i\] = (int32_t)y \* g\[i\];  /m->a32[i] = (int32_t)y << 10;/'
mutant "softmax: steps of 1/8"           's/int32_t k = (mx - m->att\[t\]) >> 4;/int32_t k = (mx - m->att[t]) >> 3;/'
mutant "attention: the last position not seen" 's/for (int t = 0; t <= pos; t++, k += D) {/for (int t = 0; t < pos || !t; t++, k += D) {/'
mutant "the K cache: no RoPE"            's/for (int h = 0; h < H; h++) rope(m, kc + h \* hd, hd, pos);/(void)0;/'
mutant "SiLU: the table shifted"         's/else s = m->tsilu\[(a >> 6) + 1024\];/else s = m->tsilu[(a >> 6) + 1023];/'
mutant "residual: the FFN not added"     '/matvec(&L->w2/,/m->x\[i\] += m->a32\[i\];/ s/m->x\[i\] += m->a32\[i\];/(void)0;/'
mutant "matvec: the row shift ignored"   's/out\[i\] = shl(acc, W->sh\[i\] + ev - T);/out[i] = shl(acc, ev - T - 7);/'
mutant "block: one bit fewer"            's/return block(m->a32, v, n, 12) - 20;/return block(m->a32, v, n, 11) - 20;/'
mutant "encode: merges by the first pair" 's/if ((int)ube16(g + 4) < brank) { brank = (int)ube16(g + 4); bk = k; } break; }/if (bk < 0) { brank = (int)ube16(g + 4); bk = k; } break; }/'
mutant "encode: a space never joins"     "s/if (\*s == ' ' \&\& s\[1\] \&\& !(s\[1\] >= 1/if (0 \&\& s[1] \&\& !(s[1] >= 1/"
mutant "pick: top-k sorted the wrong way" 's/while (j > 0 \&\& m->logit\[best\[j - 1\]\] < l) j--;/while (j > 0 \&\& m->logit[best[j - 1]] > l) j--;/'
mutant "pick: temperature ignored"       's/d = d > (1 << 20) ? 256 : d \* 16 \/ temp_q8;/d = d > (1 << 20) ? 256 : d * 16 \/ 256;/'
[ $caught = $n ] || fail "$((n - caught)) of $n mutants not caught"
echo "o19llm: OK (host = ref, emulator = host, ids = bpe.py, code.mvl = ref-code.txt, cut files refused, $n mutants caught)"
