// Four compute-bound threads add to a shared total and counter under a mutex (SMP test).
#include "stdio.h"
#include "syscall.h"

#define WORKERS 4
#define ITERS 60000
#define BUMPS 200

volatile unsigned total = 0;
volatile int counter = 0;
mutex_t lock;

// LCG sum, long enough to span many scheduler quanta
static unsigned compute(unsigned seed)
{
    unsigned x = seed;
    unsigned sum = 0;
    for (int i = 0; i < ITERS; i++)
    {
        x = x * 1103515245u + 12345u;
        sum += x >> 16;
    }
    return sum;
}

void worker(void* arg)
{
    unsigned result = compute((unsigned)arg);

    mutex_lock(&lock);
    total += result;
    mutex_unlock(&lock);

    for (int i = 0; i < BUMPS; i++)
    {
        mutex_lock(&lock);
        int temp = counter;
        counter = temp + 1;
        mutex_unlock(&lock);
    }
    thread_exit(0);
}

int main()
{
    putstr("[SMP Test] Starting 4 workers...\n");
    lock = mutex_create();

    int tids[WORKERS];
    for (int i = 0; i < WORKERS; i++)
    {
        tids[i] = thread_create(worker, (void*)(i + 1));
        if (tids[i] < 0)
        {
            putstr("[SMP Test] FAILURE: thread_create failed\n");
            return 1;
        }
    }
    for (int i = 0; i < WORKERS; i++) thread_join(tids[i]);

    unsigned expected = 0;
    for (int i = 0; i < WORKERS; i++) expected += compute(i + 1);

    if (total == expected && counter == WORKERS * BUMPS)
    {
        putstr("[SMP Test] SUCCESS.\n");
        return 0;
    }
    putstr("[SMP Test] FAILURE: counter ");
    putint(counter);
    putstr(", total ");
    putint((int)total);
    putstr(", expected ");
    putint((int)expected);
    putstr("\n");
    return 1;
}
