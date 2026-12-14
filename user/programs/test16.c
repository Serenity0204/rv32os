#include "stdio.h"
#include "stdlib.h"
#include "syscall.h"

// 6 Megabytes of integers (1536 Pages)
// Physical RAM is 4MB, so touching all of it forces pages out to swap
// and reading it back forces them in again.
#define NUM_INTS (1536 * 1024)
#define INTS_PER_PAGE 1024
int large_array[NUM_INTS];

int main()
{
    putstr("[Swap Test] Touching 6MB of bss...\n");

    // PHASE 1: dirty one word per page
    for (int i = 0; i < NUM_INTS; i += INTS_PER_PAGE)
    {
        large_array[i] = i ^ 0x5A5A5A5A;
    }

    putstr("[Swap Test] Verifying (forces swap in)...\n");

    // PHASE 2: read back, untouched words in a page must still be zero
    for (int i = 0; i < NUM_INTS; i += INTS_PER_PAGE)
    {
        if (large_array[i] != (i ^ 0x5A5A5A5A) || large_array[i + 1] != 0)
        {
            putstr("[Swap Test] FAILURE: data corruption at index ");
            putint(i);
            putstr("\n");
            return 1;
        }
    }

    // PHASE 3: rewrite in reverse order and verify again (swapped pages swapped out again)
    for (int i = NUM_INTS - INTS_PER_PAGE; i >= 0; i -= INTS_PER_PAGE)
    {
        large_array[i] += 1;
    }
    for (int i = 0; i < NUM_INTS; i += INTS_PER_PAGE)
    {
        if (large_array[i] != (i ^ 0x5A5A5A5A) + 1)
        {
            putstr("[Swap Test] FAILURE: data corruption in second pass at index ");
            putint(i);
            putstr("\n");
            return 1;
        }
    }

    putstr("[Swap Test] SUCCESS: 6MB verified through swap.\n");
    return 0;
}
