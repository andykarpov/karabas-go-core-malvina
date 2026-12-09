/* О0 draft: what gcc predefines and picolibc headers need, for vbcc (vbcc_pre.h is included first). Collected by trial; О12 turns it into the vbcc config of the SDK. */
#define __m68k__ 1
#define __mc68000__ 1
#define __ORDER_LITTLE_ENDIAN__ 1234
#define __ORDER_BIG_ENDIAN__ 4321
#define __BYTE_ORDER__ 4321
#define __FLOAT_WORD_ORDER__ 4321
#define __CHAR_BIT__ 8
#define __SIZEOF_INT__ 4
#define __SIZEOF_LONG__ 4
#define __SIZEOF_LONG_LONG__ 8
#define __SIZEOF_POINTER__ 4
#define __SIZEOF_SHORT__ 2
#define __SIZEOF_DOUBLE__ 8
#define __SIZEOF_FLOAT__ 4
#define __SIZEOF_SIZE_T__ 4
#define __SIZEOF_WCHAR_T__ 4
#define __SIZE_TYPE__ unsigned int
#define __PTRDIFF_TYPE__ int
#define __WCHAR_TYPE__ long
#define __WINT_TYPE__ unsigned int
#undef __noreturn
#undef __section
#undef __noinline
#define __has_feature(x) 0
#define __has_extension(x) 0
#define __has_builtin(x) 0
#define __has_attribute(x) 0
#define __has_c_attribute(x) 0
#define __has_include(x) 0
#define __attribute__(x)
#define __extension__
#define __inline inline
#define __restrict
#define __asm__(x)
#undef __restrict
#define restrict   /* vbcc reads restrict inside array brackets (picolibc time.h asctime_r) as a name; no ABI meaning */
#define __UINT_LEAST16_MAX__ 0xffff
#define __UINT_LEAST8_TYPE__ unsigned char
#define __INTMAX_C(c) c ## LL
#define __UINT8_MAX__ 0xff
#define __WINT_MAX__ 0xffffffffU
#define __SIZE_MAX__ 0xffffffffU
#define __WCHAR_MAX__ 0x7fffffffL
#define __UINT_FAST64_MAX__ 0xffffffffffffffffULL
#define __UINT_FAST8_MAX__ 0xff
#define __INT_LEAST8_WIDTH__ 8
#define __UINT_LEAST64_MAX__ 0xffffffffffffffffULL
#define __SHRT_MAX__ 0x7fff
#define __UINT_LEAST8_MAX__ 0xff
#define __UINTMAX_TYPE__ long long unsigned int
#define __UINT32_MAX__ 0xffffffffU
#define __INT_LEAST16_WIDTH__ 16
#define __SCHAR_MAX__ 0x7f
#define __WCHAR_MIN__ (-__WCHAR_MAX__ - 1)
#define __SHRT_WIDTH__ 16
#define __INT32_MAX__ 0x7fffffff
#define __INT_WIDTH__ 32
#define __INT_FAST32_MAX__ 0x7fffffff
#define __INTPTR_WIDTH__ 32
#define __UINT_LEAST32_MAX__ 0xffffffffU
#define __INT_FAST16_TYPE__ int
#define __INT_LEAST32_MAX__ 0x7fffffff
#define __WCHAR_WIDTH__ 32
#define __PTRDIFF_MAX__ 0x7fffffff
#define __LONG_LONG_MAX__ 0x7fffffffffffffffLL
#define __LONG_LONG_WIDTH__ 64
#define __INT16_MAX__ 0x7fff
#define __INT_FAST64_TYPE__ long long int
#define __UINT16_MAX__ 0xffff
#define __UINT8_TYPE__ unsigned char
#define __SCHAR_WIDTH__ 8
#define __INT_FAST32_TYPE__ int
#define __UINT_LEAST16_TYPE__ short unsigned int
#define __UINT64_MAX__ 0xffffffffffffffffULL
#define __INT8_TYPE__ signed char
#define __INT_LEAST16_TYPE__ short int
#define __UINTMAX_C(c) c ## ULL
#define __SIG_ATOMIC_MAX__ 0x7fffffff
#define __INT_FAST16_MAX__ 0x7fffffff
#define __UINT_FAST32_MAX__ 0xffffffffU
#define __UINT_LEAST64_TYPE__ long long unsigned int
#define __LONG_MAX__ 0x7fffffffL
#define __UINT_FAST16_TYPE__ unsigned int
#define __INT_FAST32_WIDTH__ 32
#define __SIZE_WIDTH__ 32
#define __INT_LEAST16_MAX__ 0x7fff
#define __INT64_MAX__ 0x7fffffffffffffffLL
#define __SIG_ATOMIC_WIDTH__ 32
#define __INT_LEAST64_TYPE__ long long int
#define __INT16_TYPE__ short int
#define __INT_LEAST8_TYPE__ signed char
#define __INT_FAST8_MAX__ 0x7f
#define __INTPTR_MAX__ 0x7fffffff
#define __PTRDIFF_WIDTH__ 32
#define __SIG_ATOMIC_MIN__ (-__SIG_ATOMIC_MAX__ - 1)
#define __INTPTR_TYPE__ int
#define __UINT16_TYPE__ short unsigned int
#define __UINTPTR_MAX__ 0xffffffffU
#define __INT_FAST64_WIDTH__ 64
#define __INT_FAST64_MAX__ 0x7fffffffffffffffLL
#define __UINT_FAST64_TYPE__ long long unsigned int
#define __INT_MAX__ 0x7fffffff
#define __INT64_TYPE__ long long int
#define __INT_LEAST64_MAX__ 0x7fffffffffffffffLL
#define __UINT_LEAST32_TYPE__ unsigned int
#define __WINT_WIDTH__ 32
#define __INT_LEAST8_MAX__ 0x7f
#define __INT_LEAST64_WIDTH__ 64
#define __INT_LEAST32_TYPE__ int
#define __UINT64_TYPE__ long long unsigned int
#define __INTMAX_MAX__ 0x7fffffffffffffffLL
#define __INT_FAST8_TYPE__ signed char
#define __INT_FAST8_WIDTH__ 8
#define __INTMAX_WIDTH__ 64
#define __INT8_MAX__ 0x7f
#define __LONG_WIDTH__ 32
#define __UINT_FAST32_TYPE__ unsigned int
#define __INT32_TYPE__ int
#define __INT_LEAST32_WIDTH__ 32
#define __INTMAX_TYPE__ long long int
#define __INT_FAST16_WIDTH__ 32
#define __UINTMAX_MAX__ 0xffffffffffffffffULL
#define __UINT32_TYPE__ unsigned int
#define __UINTPTR_TYPE__ unsigned int
#define __UINT_FAST16_MAX__ 0xffffffffU
#define __UINT_FAST8_TYPE__ unsigned char
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
#undef __WCHAR_MAX__
