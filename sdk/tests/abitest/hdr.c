#include "vbcc_pre.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <ctype.h>
#include <stdint.h>
#include <stdarg.h>
#include <time.h>
#include <math.h>
int main(void){ char b[20]; int64_t x=5; snprintf(b,sizeof b,"%d",(int)strlen("ab")); return isdigit(b[0])+errno+(int)x+(int)sqrt(4.0); }
