/* loadertest: a program that ends with status 7 (the loader prints it from the boot mailbox) */
#include <stdio.h>
int main(void) { puts("exit7 runs"); return 7; }
