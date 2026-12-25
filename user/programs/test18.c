// Creates and joins many threads and cycles malloc, free and calloc to test slot and heap reuse.
#include "stdio.h"
#include "stdlib.h"
#include "syscall.h"

// more rounds than MAX_THREADS: slots are reused; leaked kernel stacks would fill RAM
#define ROUNDS 600
#define BATCH 4

void worker(void* arg)
{
    int id = (int)arg;

    volatile int scratch[64];
    for (int i = 0; i < 64; i++) scratch[i] = id + i;

    thread_exit(scratch[0] * 2);
}

static int fail(const char* msg)
{
    putstr("[Thread/Heap Test] FAILURE: ");
    putstr(msg);
    putstr("\n");
    return 1;
}

int main()
{
    putstr("[Thread/Heap Test] Creating and joining threads in a loop...\n");

    // PHASE 1: one thread at a time
    for (int round = 0; round < ROUNDS; round++)
    {
        int tid = thread_create(worker, (void*)(round + 1));
        if (tid < 0) return fail("thread_create failed (sequential)");
        if (thread_join(tid) != (round + 1) * 2) return fail("wrong join result (sequential)");
    }

    // PHASE 2: full batches, all slots busy at once
    for (int round = 0; round < 3; round++)
    {
        int tids[BATCH];
        for (int i = 0; i < BATCH; i++)
        {
            tids[i] = thread_create(worker, (void*)(100 + i));
            if (tids[i] < 0) return fail("thread_create failed (batch)");
        }
        for (int i = 0; i < BATCH; i++)
        {
            if (thread_join(tids[i]) != (100 + i) * 2) return fail("wrong join result (batch)");
        }
    }
    putstr("[Thread/Heap Test] Threads OK.\n");

    // PHASE 3: realloc keeps the data
    int* arr = (int*)malloc(16 * sizeof(int));
    if (!arr) return fail("malloc returned NULL");
    for (int i = 0; i < 16; i++) arr[i] = i * 7;

    arr = (int*)realloc(arr, 4000 * sizeof(int));
    if (!arr) return fail("realloc grow returned NULL");
    for (int i = 0; i < 16; i++)
    {
        if (arr[i] != i * 7) return fail("realloc grow lost data");
    }
    for (int i = 16; i < 4000; i++) arr[i] = i * 7;

    arr = (int*)realloc(arr, 8 * sizeof(int));
    if (!arr) return fail("realloc shrink returned NULL");
    for (int i = 0; i < 8; i++)
    {
        if (arr[i] != i * 7) return fail("realloc shrink lost data");
    }
    free(arr);
    putstr("[Thread/Heap Test] realloc OK.\n");

    // PHASE 4: freed memory is reused, so the heap break must not move
    char* first = (char*)malloc(100000);
    if (!first) return fail("large malloc returned NULL");
    free(first);
    void* brk = sbrk(0);

    for (int i = 0; i < 50; i++)
    {
        char* p = (char*)malloc(100000);
        if (!p) return fail("large malloc returned NULL");
        p[0] = (char)i;
        p[99999] = (char)i;
        free(p);

        char* a = (char*)malloc(256);
        if (!a) return fail("malloc returned NULL");
        free(a);
    }
    if (sbrk(0) != brk) return fail("heap grew although every block was freed");

    // small neighbours must coalesce
    char* small[64];
    for (int i = 0; i < 64; i++)
    {
        small[i] = (char*)malloc(1000);
        if (!small[i]) return fail("malloc returned NULL");
    }
    for (int i = 0; i < 64; i += 2) free(small[i]);
    for (int i = 1; i < 64; i += 2) free(small[i]);
    char* big = (char*)malloc(90000);
    if (!big) return fail("malloc returned NULL");
    if (sbrk(0) != brk) return fail("freed neighbours were not coalesced");
    free(big);

    // calloc rejects overflowing sizes and zeroes memory
    if (calloc(0x10000, 0x10000) != NULL) return fail("calloc overflow not detected");
    int* zeros = (int*)calloc(100, sizeof(int));
    if (!zeros) return fail("calloc returned NULL");
    for (int i = 0; i < 100; i++)
    {
        if (zeros[i] != 0) return fail("calloc memory not zeroed");
    }
    free(zeros);
    putstr("[Thread/Heap Test] malloc/free reuse OK.\n");

    putstr("[Thread/Heap Test] SUCCESS.\n");
    return 0;
}
