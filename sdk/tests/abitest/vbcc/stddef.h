#ifndef _STDDEF_H
#define _STDDEF_H
typedef unsigned int size_t;
typedef int ptrdiff_t;
typedef long wchar_t;
typedef unsigned int wint_t;
#define NULL ((void*)0)
#define offsetof(t,m) ((size_t)&((t*)0)->m)
typedef long max_align_t;
#endif
