#include "kernel.h"

// The "test" device of the QEMU virt machine: writing to it ends QEMU.
#define TEST_DEVICE (*(volatile uint32_t *)0x100000)
#define TEST_PASS 0x5555   // QEMU exit status 0
#define TEST_FAIL 0x3333   // QEMU exit status is in the upper 16 bits

void shutdown(int code)
{
    if (code == 0)
    {
        TEST_DEVICE = TEST_PASS;
    }
    else
    {
        TEST_DEVICE = ((uint32_t)code << 16) | TEST_FAIL;
    }

    // Not reached on QEMU.
    while (1)
    {
        asm volatile("wfi");
    }
}
