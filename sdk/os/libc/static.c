/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS libc (О2): the static part, linked into every program next to crt0 (libcstatic.a, with
 * picolibc's getopt and getsubopt). What a program reaches directly as data (signgam; getopt's optind
 * ...) is its own, one per process; results of 16 bytes (lldiv, imaxdiv) are no slot of the table:
 * gcc and vbcc return them differently, so programs of vbcc get this file built by vbcc (libcstaticv.a). */
#ifdef __VBCC__
#include "vbcc_pre.h"                    /* what gcc predefines and picolibc headers need */
#endif
#include <stdlib.h>
#include <inttypes.h>
#include <math.h>

int signgam;

double lgamma(double x) { return lgamma_r(x, &signgam); }
double gamma(double x) { return lgamma_r(x, &signgam); }
float lgammaf(float x) { return lgammaf_r(x, &signgam); }
float gammaf(float x) { return lgammaf_r(x, &signgam); }

lldiv_t lldiv(long long n, long long d) { lldiv_t r = { n / d, n % d }; return r; }
imaxdiv_t imaxdiv(intmax_t n, intmax_t d) { imaxdiv_t r = { n / d, n % d }; return r; }
