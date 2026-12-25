#include "user.h"

int main(void)
{
    // Ask the kernel to print its own memory for us.
    int result = write(1, (const void *)0x80000000, 16);
    printf("badptr: write of a kernel address returned %d\n", result);

    printf("badptr: writing to my own code\n");
    *(volatile uint32_t *)0x00010000 = 0;

    printf("badptr: not reached\n");
    return 0;
}
