#!/bin/bash
# Н1.3: BearSSL's src/inner.h with MUL15 = one mulu.w (inline asm: gcc 13 calls __mulsi3 for a 16x16 product); a
# product by a constant stays C (shifts and adds; the x25519 reduction gives it a 24-bit operand). As tests/n1tls
# (build 16, Н1.0: every result = BearSSL on the PC). TG68K's mulu.w takes the same clocks for any operand.
#   mkinner.sh <bearssl src/inner.h> <out inner.h>
set -e
sed 's/^#if BR_CT_MUL15$/#if 0/; s/^#define MUL15(x, y)   ((uint32_t)(x) \* (uint32_t)(y))$/static inline uint32_t br_mulu16(uint32_t a, uint32_t b) { __asm__("mulu.w %1,%0" : "+d"(a) : "d"(b)); return a; }\n#define MUL15(x, y)   (__builtin_constant_p(y) ? (uint32_t)(x) * (uint32_t)(y) : br_mulu16((uint32_t)(x), (uint32_t)(y)))/' "$1" > "$2.tmp"
grep -q 'br_mulu16((uint32_t)(x)' "$2.tmp" || { echo "mkinner: MUL15 not found in $1"; rm -f -- "$2.tmp"; exit 1; }
mv -- "$2.tmp" "$2"
