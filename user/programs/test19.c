#include "stdio.h"
#include "syscall.h"

mutex_t lock;
volatile int holderReady = 0;
volatile int acquired = 0;

void holder(void* arg)
{
    (void)arg;
    mutex_lock(&lock);
    holderReady = 1;
    putstr("   [Holder] Locked the mutex, exiting without unlocking.\n");

    // keep the lock for a few quanta so the others block on it
    for (volatile int j = 0; j < 20000; j++);

    thread_exit(7);
}

void waiter(void* arg)
{
    (void)arg;
    while (!holderReady);

    mutex_lock(&lock);
    acquired++;
    putstr("   [Waiter] Got the mutex.\n");
    mutex_unlock(&lock);
    thread_exit(0);
}

int main()
{
    putstr("[Main] Starting Dead Owner Mutex Test...\n");

    lock = mutex_create();

    int t1 = thread_create(holder, (void*)0);
    while (!holderReady);
    int t2 = thread_create(waiter, (void*)0);

    // blocks until the holder dies and its lock is handed over
    mutex_lock(&lock);
    acquired++;
    putstr("[Main] Got the mutex.\n");
    mutex_unlock(&lock);

    int r1 = thread_join(t1);
    thread_join(t2);

    if (r1 == 7 && acquired == 2)
    {
        putstr("[Main] SUCCESS: mutex released by the dying thread.\n");
    }
    else
    {
        putstr("[Main] FAILURE. Expected 2 acquisitions after the holder died.\n");
    }

    return 0;
}
