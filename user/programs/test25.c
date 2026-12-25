// Shrinking the heap with sbrk gives the memory back, and the pages above the break are gone.
// ram: 8
#include "stdio.h"
#include "syscall.h"

#define PAGE 4096
#define KEEP (3 * PAGE + 100)          // the break ends up inside a page
#define CHUNK (6 * 1024 * 1024)        // more than the frame pool, so part of it is swapped
#define ROUNDS 5                       // 30 MB in total, far beyond RAM + swap
#define WORDS (PAGE / (int)sizeof(int))

static int fail(const char* what)
{
    putstr("[Main] FAILURE: ");
    putstr(what);
    putstr("\n");
    return 1;
}

static int refused(int increment)
{
    char* before = sbrk(0);
    return (int)sbrk(increment) == -1 && sbrk(0) == before;
}

int main()
{
    char* base = sbrk(0);
    if ((int)base == -1 || sbrk(KEEP) != base || sbrk(0) != base + KEEP) return fail("sbrk");

    if (!refused(0x7FFFFFFF) || !refused(-0x7FFFFFFF - 1) || !refused(-0x2000000) || !refused(-(KEEP + 1)))
        return fail("an increment out of range was accepted");

    for (int i = 0; i < KEEP; i++) base[i] = (char)(i % 127);

    // the first whole page above the break
    int* above = (int*)(base + 4 * PAGE);
    int pages = (CHUNK - (4 * PAGE - KEEP)) / PAGE;

    for (int round = 0; round < ROUNDS; round++)
    {
        if (sbrk(CHUNK) != base + KEEP) return fail("grow");
        for (int i = 0; i < pages; i++)
        {
            int* page = above + i * WORDS;
            if (page[0] != 0 || page[WORDS - 1] != 0) return fail("a new page is not zero");
            page[0] = i + 1;
            page[WORDS - 1] = round + 1;
        }
        for (int i = 0; i < pages; i++)
        {
            int* page = above + i * WORDS;
            if (page[0] != i + 1 || page[WORDS - 1] != round + 1) return fail("heap data lost");
        }
        if (sbrk(-CHUNK) != base + KEEP + CHUNK || sbrk(0) != base + KEEP) return fail("shrink");

        for (int i = 0; i < KEEP; i++)
        {
            if (base[i] != (char)(i % 127)) return fail("data below the break changed");
        }
    }
    putstr("[Main] SUCCESS: sbrk gave the memory back.\n");

    // map the page and cache its translation right before it goes away
    sbrk(PAGE);
    above[0] = 1;
    sbrk(-PAGE);

    putstr("[Main] Reading above the break, the process should be killed...\n");
    int value = *(volatile int*)above;

    putstr("[Main] FAILURE: read above the break returned ");
    putint(value);
    putstr("\n");
    return 0;
}
