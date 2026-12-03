/* The smallest program: printf goes to the debug console (USB serial on the board, the terminal in
 * the emulator); returning from main goes back to the loader. */
#include <stdio.h>

int main(void)
{
	printf("Hello from Malvina!\n");
	for (int i = 1; i <= 3; i++) printf("%d x %d = %d\n", i, i, i * i);
	printf("pi = %.6f\n", 3.14159265358979);
	return 0;
}
