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
	gcc -O1 -g -fsanitize=address,undefined -fno-sanitize=alignment -fno-sanitize-recover=undefined -Wall -I"$HERE/host" -I"$HERE/../../os/libc" $REN -c -o "$2.m.o" "$1"
	gcc -O1 -g -fsanitize=address,undefined -Wall -I"$HERE/host" -o "$2" "$HERE/heaptest.c" "$2.m.o"
}
build "$SRC" "$OUT/heaptest"
"$OUT/heaptest"
n=0
mutant() {   # $1 = what, $2 = sed script
	mut_gate "$SRC" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$SRC" > "$OUT/m.c"
	cmp -s "$SRC" "$OUT/m.c" && { echo "heaptest: mutation '$1' changed nothing"; exit 1; }
	build "$OUT/m.c" "$OUT/m" 2>/dev/null || { echo "heaptest: mutation '$1' does not build"; exit 1; }
	if "$OUT/m" > "$OUT/m.txt" 2>&1; then echo "heaptest: mutation '$1' PASSED"; exit 1; fi
	n=$((n + 1))
}
mutant "free blocks not merged with the next" 's/	if (!(nx->h \& USED)) { unlink_b(H, nx); size += SIZE(nx->h); }/	(void)nx;/'
mutant "free blocks not merged with the one before" 's/	if (h \& PFREE) {                       /	if (0) {/'
mutant "a split leaves no rest"              's/	if (size - need >= MIN) {   \(              \/\* split\)/	if (0) {\1/'
mutant "a whole block keeps PFREE after it"  's/		NEXT(b)->h \&= ~PFREE;/		;/'
mutant "no footer"                           's/	((uint32_t \*)((uint8_t \*)b + size))\[-1\] = size;/	;/'
mutant "unlink of a bin's head lost"         's/		if (!(BIN(H, i) = b->next)) H->map/		if (!(b->next)) H->map/' 
mutant "free: header read before forbid"  '/^void free(void \*p)$/,/^}/s/^	h = b->h;$//'
mutant "realloc: header read before forbid" 's/		h = b->h;                             \/\* PFREE: read again under forbid \*\///'
mutant "freed twice: merged twice"         's/	b->h = size;                              \/\* not used, even when merged into the one before \*\///'
mutant "the map not cleared"               's/if (!(BIN(H, i) = b->next)) H->map\[i >> 5\] \&= ~(1u << (i \& 31));/BIN(H, i) = b->next;/'
mutant "chunks not of the process"           's/mv_alloc(CHUNK, MV_MEM_PROCESS)/mv_alloc(CHUNK, 0)/'
mutant "the list outside forbid"             '/^void free(void \*p)$/,/^}/s/^\tmv_forbid();$//'
mutant "realloc in place: rest lost"         '/^void \*realloc/,/^}/s/				link_in(H, r);/				(void)r;/' 
mutant "realloc copies too little"           's/memcpy(q, p, old < n ? old : n);/memcpy(q, p, (old < n ? old : n) \/ 2);/'
echo "heaptest: $n mutations of the heap caught"
