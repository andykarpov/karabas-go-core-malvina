#!/bin/bash
# О2 heaptest: os/libc/malloc.c on the host (ASan, UBSan but alignment: 4-byte headers, 8-byte host
# pointers), then mutated copies of it: each must fail.
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../../os/libc/malloc.c
OUT=$1
mkdir -p "$OUT"
REN="-Dmalloc=h_malloc -Dfree=h_free -Dcalloc=h_calloc -Drealloc=h_realloc -Dcfree=h_cfree -Dmemalign=h_memalign -Daligned_alloc=h_aligned_alloc -Dposix_memalign=h_posix_memalign"
build() {   # $1 = malloc.c, $2 = the program
	gcc -O1 -g -fsanitize=address,undefined -fno-sanitize=alignment -fno-sanitize-recover=undefined -Wall -I"$HERE/host" $REN -c -o "$2.m.o" "$1"
	gcc -O1 -g -fsanitize=address,undefined -Wall -I"$HERE/host" -o "$2" "$HERE/heaptest.c" "$2.m.o"
}
build "$SRC" "$OUT/heaptest"
"$OUT/heaptest"
n=0
mutant() {   # $1 = what, $2 = sed script
	mut_gate "$SRC" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$SRC" > "$OUT/m.c"
	cmp -s "$SRC" "$OUT/m.c" && { echo "heaptest: mutation '$1' changed nothing"; exit 1; }
	build "$OUT/m.c" "$OUT/m" 2>/dev/null
	if "$OUT/m" > "$OUT/m.txt" 2>&1; then echo "heaptest: mutation '$1' PASSED"; exit 1; fi
	n=$((n + 1))
}
mutant "free blocks not merged with the next" '/^static void put(/,/^}/s/== (uint8_t \*)b->next) {/== (uint8_t *)b->next \&\& 0) {/'
mutant "free blocks not merged with the one before" '/^static void put(/,/^}/s/if (prev \&\& (uint8_t \*)prev + SIZE(prev->h) == (uint8_t \*)b) {/if (0) {/'
mutant "a split leaves no rest"              's/if (SIZE(b->h) - need >= sizeof(struct fb)) {/if (0) {/'
mutant "a split keeps the whole size"        's/^\t\tb->h = need;$//'
mutant "chunks not of the process"           's/mv_alloc(CHUNK, MV_MEM_PROCESS)/mv_alloc(CHUNK, 0)/'
mutant "the list outside forbid"             '/^void free(void \*p)$/,/^}/s/^\tmv_forbid();$//'
mutant "realloc copies too little"           's/memcpy(q, p, old < n ? old : n);/memcpy(q, p, (old < n ? old : n) \/ 2);/'
echo "heaptest: $n mutations of the heap caught"
