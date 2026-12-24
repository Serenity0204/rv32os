// Four threads malloc, fill, check and free blocks of random sizes: blocks never overlap and the heap stays small.
#include "stdio.h"
#include "stdlib.h"
#include "syscall.h"

#define THREADS 4
#define SLOTS 16
#define OPS 1500
#define MAX_SIZE 500
// at most 32 KB are live at any time
#define HEAP_BOUND (256 * 1024)

static int failures = 0;

static void worker(void* arg)
{
    int id = (int)arg;
    unsigned int seed = 1000u * id + 7u;
    unsigned char* blocks[SLOTS] = {0};
    int sizes[SLOTS] = {0};
    unsigned char tags[SLOTS] = {0};

    for (int op = 0; op < OPS; op++)
    {
        seed = seed * 1103515245u + 12345u;
        int slot = (seed >> 16) % SLOTS;
        for (int i = 0; i < sizes[slot]; i++)
        {
            if (blocks[slot][i] == tags[slot]) continue;
            __atomic_add_fetch(&failures, 1, __ATOMIC_SEQ_CST);
            break;
        }
        seed = seed * 1103515245u + 12345u;
        int size = 1 + (int)((seed >> 16) % MAX_SIZE);
        // mostly free and malloc, now and then realloc
        if ((seed >> 4) % 8 == 0 && blocks[slot])
            blocks[slot] = (unsigned char*)realloc(blocks[slot], size);
        else
        {
            free(blocks[slot]);
            blocks[slot] = (unsigned char*)((seed >> 8) % 8 == 0 ? calloc(1, size) : malloc(size));
        }
        if (!blocks[slot])
        {
            __atomic_add_fetch(&failures, 1, __ATOMIC_SEQ_CST);
            return;
        }
        sizes[slot] = size;
        tags[slot] = (unsigned char)(id * 61 + op);
        for (int i = 0; i < size; i++) blocks[slot][i] = tags[slot];
    }
    for (int slot = 0; slot < SLOTS; slot++) free(blocks[slot]);
}

int main()
{
    char* start = (char*)sbrk(0);
    // the second round reuses what the first one freed
    for (int round = 0; round < 2; round++)
    {
        int tids[THREADS];
        for (int i = 0; i < THREADS; i++) tids[i] = thread_create(worker, (void*)(i + 1));
        for (int i = 0; i < THREADS; i++)
        {
            if (tids[i] < 0) failures++;
            else thread_join(tids[i]);
        }
    }

    if (failures != 0)
    {
        putstr("[Main] FAILURE: a block was corrupted.\n");
        return 1;
    }
    if ((char*)sbrk(0) - start > HEAP_BOUND)
    {
        putstr("[Main] FAILURE: the heap grew too much.\n");
        return 1;
    }
    putstr("[Main] SUCCESS: malloc from four threads.\n");
    return 0;
}
