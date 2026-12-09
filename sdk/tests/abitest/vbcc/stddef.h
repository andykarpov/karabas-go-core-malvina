#ifndef _MV_VBCC_STDDEF_H
#define _MV_VBCC_STDDEF_H
typedef unsigned int size_t;
typedef int ptrdiff_t;
typedef long wchar_t;
typedef unsigned int wint_t;
#define NULL ((void*)0)
#define offsetof(t,m) __offsetof(t,m)   /* vbcc built-in; picolibc sys/cdefs.h redefines __offsetof: undone after it (a picolibc patch for vbcc in О12) */
typedef long max_align_t;
#endif
